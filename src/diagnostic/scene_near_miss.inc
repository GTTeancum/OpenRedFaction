#ifndef RF_SCENE_NEAR_MISS_INC
#define RF_SCENE_NEAR_MISS_INC
/* Shots that reach the player but only pass close by: 4c5dd3 tries 4c8840
 * before a round harms the player or the vehicle the player drives, and a round
 * let off is gone with the weapon's "$Near Miss Sound:" (4c89bb) where it was.
 * The place each shooter remembers is set with its target (409050). */
enum {SCENE_SHOT_AIMS=576};
static struct {uint32_t handle,target,alert;rf_shot_aim aim;} scene_shot_aims[SCENE_SHOT_AIMS];
static rf_random_state scene_near_miss_random={1};
uint32_t rf_scene_near_miss[3]; /* tried, let off, sounds */
static void scene_near_miss_reset(void){memset(scene_shot_aims,0,sizeof(scene_shot_aims));memset(rf_scene_near_miss,0,sizeof(rf_scene_near_miss));}
static uint32_t scene_near_miss_line(int32_t weapon,const char *line,const char *value)
{
    uint32_t wet=!strncmp(line,"$Near Miss Underwater:",22),n=0;char *out=scene_near_miss_sounds[weapon][wet];
    if(!wet && strncmp(line,"$Near Miss Sound:",17))return 0;
    if(*value=='"')++value;
    while(value[n] && value[n]!='"' && n<63){out[n]=value[n];++n;}
    out[n]=0;return 1;
}
static const campaign_npc_body *scene_near_miss_npc(uint32_t handle)
{
    uint32_t i;for(i=0;handle && i<campaign_npc_body_count;i++)if(campaign_npc_bodies[i].registration.view && campaign_npc_bodies[i].registration.handle==handle)return campaign_npc_bodies+i;
    return NULL;
}
static uint32_t scene_shot_aim(uint32_t handle)
{
    uint32_t i,start=handle%SCENE_SHOT_AIMS;
    for(i=0;i<SCENE_SHOT_AIMS;i++) {
        uint32_t at=(start+i)%SCENE_SHOT_AIMS;
        if(scene_shot_aims[at].handle==handle || !scene_shot_aims[at].handle)return at;
    }
    return start;
}
static int32_t scene_near_miss_now(uint32_t frame){return (int32_t)((uint64_t)frame*1000/60);}
/* A guard that takes up a target notes where it stands. */
static void scene_near_miss_tick(uint32_t frame)
{
    uint32_t i;
    for(i=0;i<campaign_npc_body_count;i++) {
        const campaign_npc_body *o=campaign_npc_bodies+i,*other;uint32_t at,target;
        if(!o->registration.view || !o->registration.handle)continue;
        at=scene_shot_aim(o->registration.handle);target=o->combat_target?o->combat_target:campaign_player_object.handle;
        if(scene_shot_aims[at].handle==o->registration.handle && scene_shot_aims[at].alert==(o->combat_alert!=0) && scene_shot_aims[at].target==target)continue;
        if(!o->combat_alert && scene_shot_aims[at].handle!=o->registration.handle)continue; /* nothing noted yet */
        scene_shot_aims[at].handle=o->registration.handle;scene_shot_aims[at].alert=o->combat_alert!=0;scene_shot_aims[at].target=target;
        if(!o->combat_alert)continue;
        other=target==campaign_player_object.handle?NULL:scene_near_miss_npc(target);
        memcpy(scene_shot_aims[at].aim.place,other?other->body.state.position:scene_actor_body.state.position,12);
        scene_shot_aims[at].aim.since_ms=scene_near_miss_now(frame);
    }
}
/* 1: the round is spent without harm. from: the shooter's place where the
 * caller has it, else looked up. */
static uint32_t scene_near_miss_shot(scene_stream *s,uint32_t shooter,const float *from,int32_t weapon,const float point[3],uint32_t frame)
{
    const campaign_npc_body *npc=scene_near_miss_npc(shooter);const scene_turret_owner *turret=NULL;
    uint32_t at,missed=0,difficulty=rf_scene_campaign_countdown.difficulty,wet;double surface;const char *name;
    if(scene_mp_requested() || weapon<0 || weapon>=64 || scene_tracer_weapons[weapon].velocity<100 || shooter==campaign_player_object.handle ||
       !scene_actor_body.allocated_bytes || difficulty>3)return 0;
    if(!from && npc)from=npc->body.state.position;
    if(!from && (turret=scene_turret_lookup(shooter))!=NULL)from=turret->position;
    if(!from)return 0; /* 4c8858: nobody fired it */
    at=scene_shot_aim(shooter);
    if(scene_shot_aims[at].handle!=shooter) {
        memset(scene_shot_aims+at,0,sizeof(scene_shot_aims[at]));scene_shot_aims[at].handle=shooter;scene_shot_aims[at].target=campaign_player_object.handle;
        scene_shot_aims[at].alert=npc?npc->combat_alert!=0:1;
        memcpy(scene_shot_aims[at].aim.place,scene_actor_body.state.position,12);scene_shot_aims[at].aim.since_ms=scene_near_miss_now(frame);
    }
    ++rf_scene_near_miss[0];
    if(rf_shot_near_miss(&scene_shot_aims[at].aim,from,scene_actor_body.state.position,npc?npc->view.flags_814&4u:0,difficulty,
        scene_near_miss_now(frame),&scene_near_miss_random,&missed) || !missed)return 0;
    ++rf_scene_near_miss[1];
    wet=scene_tracer_weapons[weapon].bullet && scene_water_surface(s,point,&surface) && point[1]<=surface && from[1]>surface; /* 4c98b0 */
    name=scene_near_miss_sounds[weapon][wet];
    if(name[0]){combat_sound(name,point);++rf_scene_near_miss[2];}
    return 1;
}
/* The same for a contact with a vehicle: only the one the player drives. */
static uint32_t scene_near_miss_vehicle(scene_stream *s,uint32_t shooter,const float *from,int32_t weapon,const rf_weapon_flight_contact *contact,uint32_t frame)
{
    const scene_driller_damage_runtime *owner=scene_driller_damage_owner;
    if(!scene_driller_damage_runtime_valid(owner) || !scene_driller_active(s) || contact->object!=SCENE_DRILLER_PROJECTILE_OWNER ||
       contact->face!=owner->entry->registration.handle)return 0;
    return scene_near_miss_shot(s,shooter,from,weapon,contact->hit.point,frame);
}
/* A vehicle's round, whose way back leads to where it was fired. */
static uint32_t scene_near_miss_flight(scene_stream *s,uint32_t shooter,int32_t weapon,const rf_weapon_flight *flight,const rf_weapon_flight_contact *contact,uint32_t frame)
{
    float from[3],flown;uint32_t k;
    if(weapon<0 || weapon>=64)return 0;
    flown=scene_tracer_weapons[weapon].lifetime-(float)flight->remaining;if(!(flown>0))flown=0;
    for(k=0;k<3;k++)from[k]=contact->hit.point[k]-flight->velocity[k]*flown;
    return contact->object==SCENE_AI_PROJECTILE_PLAYER?scene_near_miss_shot(s,shooter,from,weapon,contact->hit.point,frame):
        scene_near_miss_vehicle(s,shooter,from,weapon,contact,frame);
}
#endif
