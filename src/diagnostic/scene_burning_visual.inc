#ifndef RF_SCENE_BURNING_VISUAL_INC
#define RF_SCENE_BURNING_VISUAL_INC
/* What a fire looks, sounds and spreads like, 42e910..42f580. Three "humanoid
 * fire 1" emitters, between the lower legs, at the spine and at the head, and
 * a "humanoid fire 2" at the spine; the looping "Burn Entity" sound; every 225
 * ms (42f0cf) a quarter second of burning to whoever stands within two units.
 * On death it stays with the body (42f510): once the body lies still the fire
 * shrinks, its flames end after 12 seconds and the rest within 17 (42f2f0).
 * The bodies' darkening (4171a2) is left out: nothing read from it was found
 * in the original's drawing. Include after scene_burning.inc and
 * scene_object_emitters.inc; the tick follows scene_burning_tick. */
enum {SCENE_FIRE_NONE,SCENE_FIRE_ALIVE,SCENE_FIRE_DYING,SCENE_FIRE_BODY,SCENE_FIRE_KEY=0x30,SCENE_FIRE_NEAR=32};
static struct {
    struct {rf_burn_record burn;uint32_t stage,actor;int32_t sound;} fires[RF_BURN_SLOTS];
    scene_stream *stream;int32_t deadline;
} scene_fire;
/* fires with flames made, updates, put out, flames or bodies missed, burning now */
uint32_t rf_scene_burning_visual[5];
uint32_t rf_scene_fire_spread[3]; /* passes, people hurt, players hurt */
static uint32_t scene_fire_busy(uint32_t slot){return slot<RF_BURN_SLOTS && scene_fire.fires[slot].stage!=SCENE_FIRE_NONE;}
/* 42eb20 */
static uint32_t scene_fire_bones(uint32_t actor,int32_t indices[4])
{
    rf_entity_pose *pose=NULL;const rf_entity_skeleton *skeleton;rf_model_name names[50];uint32_t i;
    if(campaign_model_pose(actor,&pose) || !pose || pose->skeleton>=campaign_skeletons.count)return 0;
    skeleton=campaign_skeletons.items+pose->skeleton;if(skeleton->count>50 || (skeleton->count && !skeleton->bones))return 0;
    for(i=0;i<skeleton->count;i++){names[i].data=skeleton->bones[i].name;names[i].length=strlen(names[i].data);}
    return !rf_burn_resolve_bones(names,skeleton->count,indices);
}
static uint32_t scene_fire_light(uint32_t slot,uint32_t actor)
{
    int32_t bones[4];
    if(slot>=RF_BURN_SLOTS || scene_fire_busy(slot) || !scene_fire_bones(actor,bones)){++rf_scene_burning_visual[3];return 0;}
    memset(scene_fire.fires+slot,0,sizeof(scene_fire.fires[slot]));
    memcpy(scene_fire.fires[slot].burn.attachments,bones,sizeof(bones));scene_fire.fires[slot].burn.volume=1;
    scene_fire.fires[slot].actor=actor;scene_fire.fires[slot].sound=-1;scene_fire.fires[slot].stage=SCENE_FIRE_ALIVE;return 1;
}
static void scene_fire_silence(uint32_t slot)
{
    int32_t n=scene_fire.fires[slot].sound;scene_fire.fires[slot].sound=-1;
    if(n<0 || n>=(int32_t)RF_AMBIENT_SLOTS)return;
    if(campaign_ambient_slots[n].voice>=0)campaign_ambient_stop_voice(campaign_ambient_slots+n,campaign_ambient_slots[n].voice);
    campaign_ambient_slots[n].sample=campaign_ambient_slots[n].voice=-1;
}
/* 42ed20. The first emitter belongs to the trail entry that names the owner;
 * where that is gone, so is the particle state they were in. */
static void scene_fire_flames_end(uint32_t slot)
{
    scene_stream *s=scene_fire.stream;rf_burn_record *r=&scene_fire.fires[slot].burn;uint32_t i;
    if(r->emitters[0] && s && s->particles.state && scene_trail_find(SCENE_FIRE_KEY<<16|slot)) {
        for(i=1;i<4;i++)if(r->emitters[i])(void)rf_emitter_pool_release(&s->particles.state->emitters,r->emitters[i]-1);
        (void)scene_projectile_trail_stop(s,SCENE_FIRE_KEY,slot);
    }
    memset(r->emitters,0,sizeof(r->emitters));
}
static void scene_fire_out(uint32_t slot)
{
    if(!scene_fire_busy(slot))return;
    scene_fire_flames_end(slot);scene_fire_silence(slot);
    memset(scene_fire.fires+slot,0,sizeof(scene_fire.fires[slot]));scene_fire.fires[slot].sound=-1;++rf_scene_burning_visual[2];
}
static void scene_fire_died(uint32_t slot){if(scene_fire_busy(slot))scene_fire.fires[slot].stage=SCENE_FIRE_DYING;}
static void scene_fire_reset(void)
{uint32_t i;for(i=0;i<RF_BURN_SLOTS;i++)scene_fire_out(i);scene_fire.deadline=-1;}
/* The level and its particles go away. */
static void scene_fire_close(void)
{
    uint32_t i;scene_fire.stream=NULL;scene_fire_reset();
    for(i=0;i<5;i++)rf_scene_burning_visual[i]=0;
    memset(rf_scene_fire_spread,0,sizeof(rf_scene_fire_spread));
}
static rf_corpse *scene_fire_corpse(uint32_t actor)
{
    uint32_t i;for(i=0;i<RF_CORPSE_CAPACITY;i++)if((campaign_live_corpses.pool.active_mask&(1u<<i)) &&
        campaign_live_corpses.slots[i].corpse.update.model==actor+1)return &campaign_live_corpses.slots[i].corpse;
    return NULL;
}
static int scene_fire_flames(scene_stream *s,uint32_t slot,const float position[3],const float basis[9],const float velocity[3],
    uint32_t room,const rf_entity_pose *pose,int32_t now,rf_burn_attachment_result *result)
{
    rf_burn_record *r=&scene_fire.fires[slot].burn;rf_burn_attachment_runtime runtime={0};scene_trail_entry *e;uint32_t i,index;int status;
    e=scene_trail_find(SCENE_FIRE_KEY<<16|slot);if(!e)memset(r->emitters,0,sizeof(r->emitters));
    if(!e) {
        for(i=0;i<SCENE_TRAIL_ENTRIES && scene_trail_entries[i].key;i++){}
        if(i==SCENE_TRAIL_ENTRIES){++rf_scene_burning_visual[3];return RF_NOT_FOUND;}
        e=scene_trail_entries+i;memset(e,0,sizeof(*e));e->handle=scene_trail_handle(i);
    }
    memcpy(e->parent.position,position,12);memcpy(e->parent.basis,basis,36);memcpy(e->parent.velocity,velocity,12);
    e->parent.remaining_life=1;e->parent.handle=e->handle;e->room=room;
    if(!e->key) {
        for(i=0;i<4;i++) {
            status=rf_emitter_pool_create(&s->particles.state->emitters,scene_trail_templates+scene_carried.fire[i==3]-1,(int32_t)e->handle,
                room,1,now,&e->parent,&s->particles.state->random,&index);
            if(status) { /* all four or none */
                while(i--)(void)rf_emitter_pool_release(&s->particles.state->emitters,r->emitters[i]-1);
                memset(r->emitters,0,sizeof(r->emitters));memset(e,0,sizeof(*e));++rf_scene_burning_visual[3];return status;
            }
            r->emitters[i]=index+1;
        }
        e->slot=r->emitters[0]-1;e->key=SCENE_FIRE_KEY<<16|slot;++rf_scene_burning_visual[0];
    }
    runtime.pose=(const float (*)[12])pose->matrices;runtime.bone_count=pose->bone_count;runtime.emitters=&s->particles.state->emitters;
    runtime.world=s->collision;runtime.parent=&e->parent;runtime.random=&s->particles.state->random;runtime.owner=(int32_t)e->handle;
    runtime.now_ms=now;runtime.parent_room=room;runtime.global_enabled=1;runtime.frame_seconds=scene_step_seconds;
    status=rf_burn_attachments_resolved(r,&runtime,result);if(!status)++rf_scene_burning_visual[1];return status;
}
/* 42f1ef */
static void scene_fire_sound(uint32_t slot,const float position[3])
{
    int32_t *n=&scene_fire.fires[slot].sound,group,sample;uint32_t looping=0,k;const rf_audio_parameters *p;double d=0;
    for(k=0;k<3;k++){double x=(double)position[k]-campaign_listener_position[k];d+=x*x;}
    if(*n>=0) {
        p=rf_audio_bank_parameters(&campaign_audio_bank,(uint32_t)campaign_ambient_slots[*n].sample);
        if(!p || d>((double)p->far_distance+4)*((double)p->far_distance+4)){scene_fire_silence(slot);return;}
        rf_ambient_slot_position(campaign_ambient_slots,1,*n,position);
        rf_ambient_slot_volume(campaign_ambient_slots,1,*n,scene_fire.fires[slot].burn.volume);return;
    }
    if(rf_foley_find(&campaign_foley,"Burn Entity",&group) || (sample=scene_carried_sound(group,&looping))<0 ||
       !(p=rf_audio_bank_parameters(&campaign_audio_bank,(uint32_t)sample)) || d>(double)p->far_distance*p->far_distance)return;
    *n=rf_ambient_slot_start(campaign_ambient_slots,1,sample,position,scene_fire.fires[slot].burn.volume);
}
typedef struct scene_fire_hurt {uint32_t frame;int status;} scene_fire_hurt;
static uint32_t scene_fire_spared(void *context,uint32_t stage,rf_burn_spread_target *target){(void)context;(void)stage;(void)target;return 0;}
static float scene_fire_divisor(void *context,float low,float high){(void)context;return combat_random(NULL,low,high);}
static void scene_fire_burns(void *context,rf_burn_spread_target *target,float amount,uint32_t source,uint32_t global,uint32_t uid)
{
    scene_fire_hurt *c=context;uint32_t bits,index=0,entered=0;float seconds=(float)c->frame/60,applied=0,scale=1;campaign_npc_body *owner;
    int32_t now=(int32_t)((uint64_t)c->frame*1000/60%RF_TIMER_PERIOD);combat_feedback feedback={now,0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
        combat_random,combat_notify,combat_playing,combat_play,&feedback};
    rf_damage_request request={amount,source,4,0,UINT32_MAX,0};(void)global;(void)uid;
    if(c->status)return;
    memcpy(&bits,&seconds,4);owner=scene_burning_owner(target->handle,&index);
    if(!owner) {
        c->status=rf_scene_mp[0]?RF_OK:scene_player_difficulty_multiplier(rf_scene_campaign_countdown.difficulty,&scale);
        if(!c->status)c->status=rf_scene_player_damage_audio(target->handle,&request,scale,bits,now,&combat_pain_random,&effects,&applied);
        if(!c->status)c->status=feedback.status;
        if(c->status==RF_NOT_FOUND)c->status=RF_OK;
        ++rf_scene_fire_spread[2];return;
    }
    owner->damage.effects.flags_814|=0x2000u; /* 42f17b; the damage clears it */
    c->status=rf_scene_npc_damage(target->handle,&request,1,bits,&effects,&applied);if(!c->status)c->status=feedback.status;
    ++rf_scene_fire_spread[1];
    if(c->status || owner->damage.effects.health>0)return;
    c->status=rf_scene_npc_death_entry(target->handle,&entered);
    if(!c->status && entered){++rf_scene_burning[3];c->status=combat_death_start(index);}
}
/* 42f0cf..42f1d6. Gathered here: only who is near enough to matter. */
static int scene_fire_reach(scene_stream *s,uint32_t slot,const float spine[3],uint32_t actor,uint32_t source,uint32_t frame)
{
    rf_burn_spread_target near[SCENE_FIRE_NEAR],self={0};rf_burn_record r=scene_fire.fires[slot].burn;scene_fire_hurt hurt={frame,0};
    rf_burn_spread_backend backend={scene_fire_spared,scene_fire_divisor,scene_fire_burns,&hurt};uint32_t i,n=0;int status;scene_human_ref other;
    r.target=source;
    for(i=0;i<campaign_npc_body_count && n+2<SCENE_FIRE_NEAR;i++) {
        const campaign_npc_body *o=campaign_npc_bodies+i;const float *p=o->body.state.position;
        if(i==actor || !o->registration.view || !o->body.allocated_bytes || !(o->damage.effects.health>0) || (o->view.flags_810&1u) ||
           (o->object_flags&(2u|0x4000u)) || o->view.class_type==1 || scene_npc_seat_attached(o->registration.handle))continue;
        if((double)(p[0]-spine[0])*(p[0]-spine[0])+(double)(p[1]-spine[1])*(p[1]-spine[1])+(double)(p[2]-spine[2])*(p[2]-spine[2])>4.1)continue;
        memset(near+n,0,sizeof(near[n]));memcpy(near[n].position,p,12);near[n].class_health=o->damage.effects.class_health;near[n++].handle=o->registration.handle;
    }
    if(campaign_player_damage.state.effects.health>0 && !scene_driller_active(s) && !scene_turret_player_active()) {
        memset(near+n,0,sizeof(near[n]));memcpy(near[n].position,scene_actor_body.state.position,12);
        near[n].class_health=campaign_player_damage.state.effects.class_health;near[n++].handle=campaign_player_object.handle;
    }
    if(scene_human_other(&other) && scene_human_other_body()) {
        memset(near+n,0,sizeof(near[n]));memcpy(near[n].position,scene_human_other_body()->state.position,12);
        near[n].class_health=campaign_player_damage.state.effects.class_health;near[n++].handle=other.handle;
    }
    if(!n)return RF_OK;
    for(i=0;i<n;i++)near[i].next=i+1<n?near+i+1:NULL;
    status=rf_burn_spread(near,&self,spine,&r,0,UINT32_MAX,SCENE_FIRE_NEAR,&backend);
    return status?status:hurt.status;
}
static uint32_t *scene_fire_body_flags(void *context,uint32_t actor){rf_corpse *c=scene_fire_corpse(actor);(void)context;return c?&c->update.fade.flags_29c:NULL;}
static int scene_fire_absent(void *context,uint32_t actor){(void)context;(void)actor;return 0;}
static void scene_fire_no_reaction(void *context,uint32_t actor){(void)context;(void)actor;}
static void scene_fire_burnt(void *context,uint32_t token){(void)context;scene_fire_out(token-1);}
static int scene_burning_visual_tick(scene_stream *stream,uint32_t frame)
{
    static const rf_burn_fade_owner_backend fade={scene_fire_body_flags,scene_fire_absent,scene_fire_no_reaction,scene_fire_burnt,NULL};
    uint32_t i,k,source;int status,due;const int32_t now=scene_trail_now(frame);
    if(!stream)return RF_RANGE;
    if(!frame)memset(rf_scene_burning_visual,0,sizeof(rf_scene_burning_visual));
    scene_fire.stream=stream;rf_scene_burning_visual[4]=0;
    status=rf_timer_expired(scene_fire.deadline,now,&due);if(status)return status;
    for(i=0;i<RF_BURN_SLOTS;i++) {
        const scene_burning_record *live=scene_burning_records+i;rf_entity_pose *pose=NULL;const campaign_model_owner *m;rf_corpse *body=NULL;
        rf_burn_attachment_result at={{0},0};float velocity[3]={0};uint32_t actor,room,flames;
        if(live->left && !scene_fire_busy(i)) { /* out of a checkpoint */
            if(!scene_burning_owner(live->target,&actor) || !scene_fire_light(i,actor))continue;
        }
        if(!scene_fire_busy(i))continue;
        actor=scene_fire.fires[i].actor;source=live->target;
        if(actor>=campaign_model_owner_count || actor>=campaign_npc_body_count || campaign_model_pose(actor,&pose) || !pose || !pose->matrices ||
           campaign_model_pose_ready(actor,pose)){scene_fire_out(i);continue;}
        m=campaign_model_owners+actor;
        if(scene_fire.fires[i].stage!=SCENE_FIRE_ALIVE) {
            body=scene_fire_corpse(actor);
            if(!body && (!campaign_npc_bodies[actor].registration.view || (campaign_npc_bodies[actor].object_flags&(2u|0x4000u)))){scene_fire_out(i);continue;}
            source=body?body->deletion.handle:campaign_npc_bodies[actor].registration.handle;
            if(body && scene_fire.fires[i].stage==SCENE_FIRE_DYING && pose->playback.completion.frozen) { /* 42f562 */
                scene_fire.fires[i].stage=SCENE_FIRE_BODY;scene_fire.fires[i].burn.fading=1;scene_fire.fires[i].burn.elapsed=0;body->update.fade.flags_29c|=0x200u;
            }
            if(!body && scene_fire.fires[i].stage==SCENE_FIRE_BODY){scene_fire_out(i);continue;}
        }
        scene_fire.fires[i].burn.target=actor; /* what the fade's lookup gets */
        memcpy(velocity,body?body->velocity:campaign_npc_bodies[actor].body.state.velocity,12);
        room=body?scene_carried_room(stream,body->update.position):m->room==UINT32_MAX?0:m->room+1;
        flames=stream->particles.state && stream->collision && scene_carried.fire[0] && scene_carried.fire[1];
        if(flames) {
            status=scene_fire_flames(stream,i,m->position,m->basis,velocity,room,pose,now,&at);
            if(status && status!=RF_NOT_FOUND)return status;flames=!status;
            if(flames)scene_trail_find(SCENE_FIRE_KEY<<16|i)->source=source;
        }
        if(!flames) { /* the spine alone, 42ef3e */
            rf_model_bone_query bone;if(rf_model_query_bone((const float (*)[12])pose->matrices,pose->bone_count,scene_fire.fires[i].burn.attachments[2],&bone))continue;
            memcpy(at.spine,bone.position,12);at.spread_age_eligible=scene_fire.fires[i].burn.elapsed<=12;
        }
        ++rf_scene_burning_visual[4];
        if(due && at.spread_age_eligible) {
            float spine[3];
            for(k=0;k<3;k++)spine[k]=m->position[k]+at.spine[0]*m->basis[k]+at.spine[1]*m->basis[3+k]+at.spine[2]*m->basis[6+k];
            ++rf_scene_fire_spread[0];status=scene_fire_reach(stream,i,spine,actor,source,frame);if(status)return status;
            if(!scene_fire_busy(i))continue;
        }
        scene_fire_sound(i,m->position);
        if(scene_fire.fires[i].stage!=SCENE_FIRE_BODY)continue;
        scene_fire.fires[i].burn.elapsed+=scene_step_seconds;
        if(flames){status=rf_burn_fade_resolved(&scene_fire.fires[i].burn,&stream->particles.state->emitters,i+1,scene_fire.deadline,now,&fade);if(status)return status;}
        else if(scene_fire.fires[i].burn.elapsed>17)scene_fire_out(i);
    }
    return due || scene_fire.deadline==-1?rf_timer_set(&scene_fire.deadline,now,225):RF_OK;
}
#endif
