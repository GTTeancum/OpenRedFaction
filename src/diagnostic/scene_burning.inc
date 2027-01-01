#ifndef RF_SCENE_BURNING_INC
#define RF_SCENE_BURNING_INC
/* Characters on fire, 42e910..42f2a2: at most eight at once (RF_BURN_SLOTS),
 * until they die or are removed. Neither time nor water puts them out. Each
 * frame costs class health/random(5,8) per second, credited through
 * burn_source (41a46e). Flames, sound, bodies that burn on and the fire's
 * spread are in scene_burning_visual.inc. Existing damage admission excludes
 * player ignition and determines armor/fire immunity. The table keeps the 64
 * rows that checkpoints know; left is SCENE_BURNING_LIVE while burning.
 * Include after combat feedback callbacks and combat_death_start. */
#define SCENE_BURNING_LIVE 300u
#include "rf/burn.h"
#define SCENE_BURNING_CAPACITY 64u
typedef struct scene_burning_record {
    uint32_t target,source,left,phase;
    uint32_t source_uid; /* Nonzero: historical authored NPC, independent of source liveness. */
} scene_burning_record;
#include "scene_burning_source_identity.inc"
/* scene_burning_visual.inc: 42e9b8 finds the bones, or it cannot burn;
 * out now; its owner has died. */
static uint32_t scene_fire_light(uint32_t slot,uint32_t actor);
static uint32_t scene_fire_busy(uint32_t slot);
static void scene_fire_out(uint32_t slot);
static void scene_fire_died(uint32_t slot);
static void scene_fire_reset(void);
static scene_burning_record scene_burning_records[SCENE_BURNING_CAPACITY];
/* ignitions, damage pulses, retirements, deaths, capacity refusals */
uint32_t rf_scene_burning[5];
static campaign_npc_body *scene_burning_owner(uint32_t target,uint32_t *index)
{
    uint32_t i;for(i=0;i<campaign_npc_body_count;i++){
        campaign_npc_body *owner=campaign_npc_bodies+i;
        if(owner->registration.view && owner->registration.handle==target &&
           rf_object_registry_lookup(&campaign_registry,target)==&owner->registration){if(index)*index=i;return owner;}
    }return NULL;
}
static void scene_burning_retire(uint32_t slot)
{
    scene_burning_record *r=scene_burning_records+slot;campaign_npc_body *owner;
    if(!r->left)return;owner=scene_burning_owner(r->target,NULL);
    if(owner && owner->damage.effects.burn==slot+1){owner->damage.effects.burn=0;owner->damage.burn_source=UINT32_MAX;}
    memset(r,0,sizeof(*r));++rf_scene_burning[2];scene_fire_out(slot);
}
/* The fire goes with the body. 42f27d: of the three deaths that burning picks
 * from each frame, the last one plays. */
static int32_t scene_burning_death(uint32_t target)
{
    uint32_t i,draw=0;campaign_npc_body *owner;
    for(i=0;i<SCENE_BURNING_CAPACITY;i++)if(scene_burning_records[i].left && scene_burning_records[i].target==target) {
        static const int32_t actions[3]={5,14,15};
        owner=scene_burning_owner(target,NULL);
        if(owner && owner->damage.effects.burn==i+1){owner->damage.effects.burn=0;owner->damage.burn_source=UINT32_MAX;}
        memset(scene_burning_records+i,0,sizeof(*scene_burning_records));++rf_scene_burning[2];scene_fire_died(i);
        rf_random_next(&combat_pain_random,&draw);return actions[draw%3];
    }
    return -1;
}
static void scene_burning_extinguish(uint32_t target)
{uint32_t i;for(i=0;i<SCENE_BURNING_CAPACITY;i++)if(scene_burning_records[i].left && scene_burning_records[i].target==target)scene_burning_retire(i);}
static void scene_burning_release_all(void)
{uint32_t i;for(i=0;i<SCENE_BURNING_CAPACITY;i++)scene_burning_retire(i);}
static void scene_burning_reset(void)
{scene_burning_release_all();scene_fire_reset();memset(rf_scene_burning,0,sizeof(rf_scene_burning));}
static uint32_t scene_burning_save_pending(void)
{uint32_t i;for(i=0;i<SCENE_BURNING_CAPACITY;i++)if(scene_burning_records[i].left)return 1;return 0;}
static uint32_t scene_burning_create(uint32_t target,uint32_t source)
{
    uint32_t i,actor=0;campaign_npc_body *owner=scene_burning_owner(target,&actor);
    if(!owner || owner->damage.effects.health<=0 || !isfinite(owner->damage.effects.class_health) ||
       owner->damage.effects.class_health<=0 || (owner->object_flags&(2u|0x4000u)) || (owner->view.flags_810&1u))return 0;
    for(i=0;i<SCENE_BURNING_CAPACITY;i++)if(scene_burning_records[i].left && scene_burning_records[i].target==target)return i+1;
    for(i=0;i<RF_BURN_SLOTS && (scene_burning_records[i].left || scene_fire_busy(i));i++){}
    if(i==RF_BURN_SLOTS){++rf_scene_burning[4];return 0;}
    if(!scene_fire_light(i,actor))return 0;
    scene_burning_records[i]=(scene_burning_record){target,source,SCENE_BURNING_LIVE,0,scene_burning_source_uid(source)};
    owner->damage.burn_source=source;
    ++rf_scene_burning[0];return i+1;
}
static int scene_burning_tick(scene_stream *stream,uint32_t frame)
{
    uint32_t i,bits;float seconds=(float)frame/60;int status;
    combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60),0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
        combat_random,combat_notify,combat_playing,combat_play,&feedback};
    if(!stream)return RF_RANGE;memcpy(&bits,&seconds,4);
    for(i=0;i<SCENE_BURNING_CAPACITY;i++)if(scene_burning_records[i].left){
        scene_burning_record *r=scene_burning_records+i;uint32_t index,entered;float amount=0;
        campaign_npc_body *owner=scene_burning_owner(r->target,&index);
        if(!owner || owner->damage.effects.burn!=i+1 || owner->damage.effects.health<=0 ||
           (owner->object_flags&(2u|0x4000u)) || (owner->view.flags_810&1u)){scene_burning_retire(i);continue;}
        r->source=scene_burning_source_native(r);owner->damage.burn_source=r->source;
        r->left=SCENE_BURNING_LIVE;r->phase=0;
        {rf_damage_request request={0};
            request.amount=owner->damage.effects.class_health/combat_random(NULL,5,8)*scene_step_seconds;request.kind=4;
            request.source=request.auxiliary_uid=UINT32_MAX;owner->damage.burn_source=r->source;
            status=rf_scene_npc_damage(r->target,&request,1,bits,&effects,&amount);if(status)return status;if(feedback.status)return feedback.status;
            ++rf_scene_burning[1];
            if(owner->damage.effects.health<=0){uint32_t target=r->target;
                status=rf_scene_npc_death_entry(target,&entered);if(status)return status;
                if(entered){++rf_scene_burning[3];status=combat_death_start(index);if(status)return status;}
                else scene_burning_retire(i);
            }
        }
    }
    return RF_OK;
}
#endif
