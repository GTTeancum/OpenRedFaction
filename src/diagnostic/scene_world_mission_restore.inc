#ifndef RF_SCENE_WORLD_MISSION_RESTORE_INCLUDED
#define RF_SCENE_WORLD_MISSION_RESTORE_INCLUDED
#include "rf/prepare_memory.h"
#include "rf/prepare_storage.h"
/* Paused-scene staging for mission stores and live trigger/pickup bindings.
 * Caller validates the entire world before assignment-only publication. */
typedef struct scene_world_mission_trigger {rf_runtime_trigger before,next;uint32_t removed;} scene_world_mission_trigger;
typedef struct scene_world_mission_pickup {uint32_t before_slot,next_slot,uid;uint8_t before_taken,next_taken,before_state,next_state;} scene_world_mission_pickup;
typedef struct scene_world_mission_stage {
    scene_airlock_restore_state airlock;
    rf_campaign_goals goals;rf_campaign_local_goals local;
    rf_campaign_pickups pickups,startup;rf_campaign_triggers triggers;
    uint8_t pickup_states[RF_CAMPAIGN_PICKUP_SLOTS],pickup_states_before[RF_CAMPAIGN_PICKUP_SLOTS];
    scene_stream *stream;rf_runtime_trigger *trigger_owner;
    uint32_t trigger_count,pickup_count,bytes;uint8_t *taken_owner,*state_owner;uint32_t *slot_owner;
    scene_world_mission_trigger *live_triggers;scene_world_mission_pickup *live_pickups;
} scene_world_mission_stage;
static inline void scene_world_mission_close_storage(scene_world_mission_stage **out,const rf_prepare_storage *provider)
{if(out){(void)rf_prepare_storage_release(provider,NULL,NULL,*out,RF_OK);*out=NULL;}}
static inline void scene_world_mission_close(scene_world_mission_stage **out)
{scene_world_mission_close_storage(out,NULL);}
static int scene_world_mission_key(const char (*levels)[64],uint32_t nl,const rf_campaign_object_record *items,
    uint32_t count,uint32_t uid,uint32_t *slot)
{
    uint32_t i,found=UINT32_MAX;
    for(i=0;i<count;i++){
        if(items[i].level>=nl)return RF_FORMAT;
        if(items[i].uid==uid&&scene_npc_checkpoint_level_equal(levels[items[i].level],campaign_current_level)){
            if(found!=UINT32_MAX)return RF_FORMAT;found=i;
        }
    }
    if(found==UINT32_MAX)return RF_NOT_FOUND;*slot=found;return RF_OK;
}
/* Last rejected mission-restore check: source line, status. */
uint32_t rf_scene_world_mission_reject[2];
static inline int scene_world_mission_prepare_with_movers_storage_accounted(scene_stream *stream,const rf_world_checkpoint *world,int32_t now,
    uint32_t budget,const rf_group_runtime_entry *airlock_entries,uint32_t airlock_entry_count,
    const rf_geometry_collision_world *airlock_world,scene_world_mission_stage **out,const rf_prepare_memory *memory,const rf_prepare_storage *provider)
{
    scene_world_mission_stage *s=NULL;const rf_world_checkpoint_slice *v;uint32_t i,j,slot;uint64_t cost;int status;
    if(!out||*out||!stream||!world||now<0||now>RF_TIMER_PERIOD||
       campaign_triggers.count>RF_CAMPAIGN_TRIGGER_SLOTS||stream->pickups.count>RF_CAMPAIGN_PICKUP_SLOTS||
       (campaign_triggers.count&&!campaign_triggers.items)||
       (stream->pickups.count&&(!stream->pickups.items||!stream->pickup_slots||!stream->pickup_taken))){rf_scene_world_mission_reject[0]=__LINE__;return RF_RANGE;}
    cost=sizeof(*s)+(uint64_t)campaign_triggers.count*sizeof(*s->live_triggers)+(uint64_t)stream->pickups.count*sizeof(*s->live_pickups);
    if(cost>budget||cost>UINT32_MAX){rf_scene_world_mission_reject[0]=__LINE__;return RF_RANGE;}
    {void *allocation=NULL;status=rf_prepare_storage_allocate(provider,memory,NULL,(size_t)cost,&allocation);
     if(status){rf_scene_world_mission_reject[0]=__LINE__;return status;}s=allocation;}s->bytes=(uint32_t)cost;
    s->stream=stream;s->trigger_owner=campaign_triggers.items;s->trigger_count=campaign_triggers.count;s->pickup_count=stream->pickups.count;
    memcpy(s->pickup_states_before,campaign_pickup_states,sizeof(s->pickup_states_before));
    s->taken_owner=stream->pickup_taken;s->state_owner=stream->pickup_state;s->slot_owner=stream->pickup_slots;
    s->live_triggers=(scene_world_mission_trigger*)(s+1);s->live_pickups=(scene_world_mission_pickup*)(s->live_triggers+s->trigger_count);
    v=world->sections+RF_WORLD_GOALS-1;status=rf_campaign_goals_checkpoint_decode(v->data,v->bytes,world->identity,&s->goals,&s->local);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
    v=world->sections+RF_WORLD_PICKUPS-1;
    status=rf_campaign_pickups_checkpoint_decode_states(v->data,v->bytes,world->identity,&s->pickups,
        s->pickup_states,RF_CAMPAIGN_PICKUP_SLOTS);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
    /* Bind every current-level override to an actual authored item, including
     * a retired one. Other-section identities remain with the existing ledger. */
    for(i=0;i<s->pickups.count;i++)if(s->pickup_states[i]&&
       scene_npc_checkpoint_level_equal(s->pickups.levels[s->pickups.items[i].level],campaign_current_level)){
        uint32_t matches=0;
        for(j=0;j<stream->pickups.count;j++)matches+=stream->pickups.items[j].uid==s->pickups.items[i].uid;
        if(matches!=1){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
    }
    v=world->sections+RF_WORLD_STARTUP-1;status=rf_campaign_pickups_checkpoint_decode(v->data,v->bytes,world->identity,&s->startup);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
    v=world->sections+RF_WORLD_TRIGGER-1;status=rf_campaign_triggers_checkpoint_decode(v->data,v->bytes,world->identity,&s->triggers);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
    status=scene_airlock_restore_prepare(&s->triggers,airlock_entries,airlock_entry_count,airlock_world,&s->airlock);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
    for(i=0;i<s->trigger_count;i++){
        scene_world_mission_trigger *r=s->live_triggers+i;rf_runtime_trigger *t=campaign_triggers.items+i;
        /* A Remove_Object reached from the first frame (player start inside its
         * trigger) can retire this owner before the load runs. That is only
         * compatible with a save in which it is removed too. */
        void *registered=rf_object_registry_lookup(&campaign_registry,t->handle);
        if(!t->authored||(registered&&registered!=t)){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
        for(j=0;j<i;j++)if(campaign_triggers.items[j].authored->record.uid==t->authored->record.uid){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
        status=scene_world_mission_key(s->triggers.levels,s->triggers.level_count,s->triggers.items,s->triggers.count,(uint32_t)t->authored->record.uid,&slot);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
        if(!s->triggers.items[slot].retired){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
        {rf_campaign_trigger_state saved=s->triggers.states[slot];
            r->removed=!!(saved.object_flags&SCENE_WORLD_TRIGGER_REMOVED);
            if(!registered&&!r->removed){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
            /* The marker belongs to RFTC, never to the live trigger flags. */
            saved.object_flags&=~SCENE_WORLD_TRIGGER_REMOVED;
            if(r->removed&&(!(saved.flags&16u)||!(saved.object_flags&2u))){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
            r->before=r->next=*t;status=rf_runtime_trigger_restore(&r->next,now,&saved);if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
    }
    for(i=0;i<s->pickup_count;i++){
        scene_world_mission_pickup *r=s->live_pickups+i;r->uid=(uint32_t)stream->pickups.items[i].uid;
        r->before_state=s->state_owner?s->state_owner[i]:0;
        if(r->before_state>2){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
        for(j=0;j<i;j++)if(s->live_pickups[j].uid==r->uid){status=RF_FORMAT;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
        status=scene_world_mission_key(s->pickups.levels,s->pickups.level_count,s->pickups.items,s->pickups.count,r->uid,&slot);
        /* Unsupported authored item classes have no runtime pickup owner and
         * are never registered by campaign_pickups_restore. Preserve that
         * source-bound absence; supported missing records still reject. */
        if(status==RF_NOT_FOUND && pickup_class(stream->pickups.items[i].class_name)<0 &&
           !stream->pickup_taken[i] && !stream->pickup_slots[i]){
            r->before_slot=r->next_slot=0;r->before_taken=r->next_taken=0;continue;
        }
        if(status){rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}
        r->before_slot=stream->pickup_slots[i];r->before_taken=stream->pickup_taken[i];r->next_slot=slot;r->next_taken=(uint8_t)s->pickups.items[slot].retired;
        r->next_state=s->pickup_states[slot];
        if(r->next_state&&!s->state_owner){status=RF_NOT_FOUND;{rf_scene_world_mission_reject[0]=__LINE__;rf_scene_world_mission_reject[1]=(uint32_t)status;goto fail;}}
    }
    *out=s;return RF_OK;
fail:(void)rf_prepare_storage_release(provider,NULL,NULL,s,RF_OK);return status;
}
static inline int scene_world_mission_prepare_with_movers_accounted(scene_stream *stream,const rf_world_checkpoint *world,int32_t now,
    uint32_t budget,const rf_group_runtime_entry *airlock_entries,uint32_t airlock_entry_count,
    const rf_geometry_collision_world *airlock_world,scene_world_mission_stage **out,const rf_prepare_memory *memory)
{return scene_world_mission_prepare_with_movers_storage_accounted(stream,world,now,budget,airlock_entries,airlock_entry_count,airlock_world,out,memory,NULL);}
static inline int scene_world_mission_prepare_with_movers(scene_stream *stream,const rf_world_checkpoint *world,int32_t now,
    uint32_t budget,const rf_group_runtime_entry *airlock_entries,uint32_t airlock_entry_count,
    const rf_geometry_collision_world *airlock_world,scene_world_mission_stage **out)
{return scene_world_mission_prepare_with_movers_accounted(stream,world,now,budget,airlock_entries,airlock_entry_count,airlock_world,out,NULL);}
/* Preserve the existing paused-current-world API for read-only probes. Actual
 * saved-world loads must use prepare_with_movers with staged controller poses. */
static inline int scene_world_mission_prepare(scene_stream *stream,const rf_world_checkpoint *world,int32_t now,
    uint32_t budget,scene_world_mission_stage **out)
{return scene_world_mission_prepare_with_movers(stream,world,now,budget,campaign_group_runtime.items,campaign_group_runtime.count,stream?stream->collision:NULL,out);}
static inline int scene_world_mission_validate(const scene_world_mission_stage *s)
{
    uint32_t i;if(!s||!s->stream||s->trigger_owner!=campaign_triggers.items||s->trigger_count!=campaign_triggers.count||
        s->stream->pickups.count!=s->pickup_count||s->taken_owner!=s->stream->pickup_taken||s->state_owner!=s->stream->pickup_state||s->slot_owner!=s->stream->pickup_slots)return RF_FORMAT;
    if(scene_airlock_restore_validate(&s->airlock))return RF_FORMAT;
    if(memcmp(campaign_pickup_states,s->pickup_states_before,sizeof(s->pickup_states_before)))return RF_FORMAT;
    for(i=0;i<s->trigger_count;i++)if(memcmp(s->trigger_owner+i,&s->live_triggers[i].before,sizeof(rf_runtime_trigger))||
        (rf_object_registry_lookup(&campaign_registry,s->trigger_owner[i].handle)!=s->trigger_owner+i&&
         (!s->live_triggers[i].removed||rf_object_registry_lookup(&campaign_registry,s->trigger_owner[i].handle))))return RF_FORMAT;
    for(i=0;i<s->pickup_count;i++)if(s->live_pickups[i].uid!=(uint32_t)s->stream->pickups.items[i].uid||
        s->live_pickups[i].before_slot!=s->slot_owner[i]||s->live_pickups[i].before_taken!=s->taken_owner[i]||
        s->live_pickups[i].before_state!=(s->state_owner?s->state_owner[i]:0))return RF_FORMAT;
    return RF_OK;
}
/* No callbacks, dispatch or fallible operations. Must follow full-world validation. */
static inline void scene_world_mission_assign_owners(const scene_world_mission_stage *s)
{
    uint32_t i;rf_scene_mission_goals=s->goals;campaign_local_goals=s->local;
    rf_scene_campaign_pickups=s->pickups;memcpy(campaign_pickup_states,s->pickup_states,sizeof(campaign_pickup_states));
    /* Lookup caches must observe the newly published world, even when a
     * restored topology happens to reuse the old generation number. */
    campaign_dry_sweep_invalidate();
    s->stream->pickup_draw_world=NULL;
    s->stream->world_projection.valid=0;
    memset(s->stream->player_room_lookup,0,sizeof(s->stream->player_room_lookup));
    campaign_startup_inventory=s->startup;campaign_trigger_history=s->triggers;
    for(i=0;i<s->trigger_count;i++){
        s->trigger_owner[i]=s->live_triggers[i].next;
        if(s->live_triggers[i].removed)(void)rf_object_registry_remove(&campaign_registry,s->trigger_owner[i].handle);
    }
    for(i=0;i<s->pickup_count;i++){
        s->slot_owner[i]=s->live_pickups[i].next_slot;s->taken_owner[i]=s->live_pickups[i].next_taken;
        /* Restore alongside retirement without replaying Item_Pickup_State. */
        if(s->state_owner)s->state_owner[i]=s->live_pickups[i].next_state;
    }
}
/* Complete standalone component commit. The full-world loader deliberately
 * splits the ordinary assignments from final post-storage airlock publication. */
static inline void scene_world_mission_assign(const scene_world_mission_stage *s)
{scene_world_mission_assign_owners(s);scene_airlock_restore_assign(&s->airlock);}
static inline int scene_world_mission_probe(scene_stream *stream,const rf_world_checkpoint *world,int32_t now)
{
#ifndef RF_IMAGE_XBOX_NATIVE
    scene_world_mission_stage *stage=NULL;int status;const char *enabled=getenv("RF_REPLAY_WORLD_RESTORE_PROBE");
    if(!enabled||strcmp(enabled,"1"))return RF_OK;
    status=scene_world_mission_prepare(stream,world,now,1024u*1024u,&stage);
    if(!status)status=scene_world_mission_validate(stage);
    printf("WORLD_RESTORE_MISSION status%d bytes%u triggers%u pickups%u no_publication1\n",status,stage?stage->bytes:0,stage?stage->trigger_count:0,stage?stage->pickup_count:0);
    scene_world_mission_close(&stage);return status;
#else
    (void)stream;(void)world;(void)now;return RF_OK;
#endif
}
#endif
