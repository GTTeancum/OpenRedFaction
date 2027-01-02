#ifndef RF_SCENE_AI_ROCKET_INC
#define RF_SCENE_AI_ROCKET_INC
/* NPC-owned real rocket flights. Include after explosion/rocket sweep helpers.
 * Parent skips generic ammo debit and hitscan once launch succeeds. Aim is a
 * straight line from current eye to target; no predictive/homing policy. */
#include "scene_ai_projectile_collision.inc"
#define SCENE_AI_ROCKET_CAPACITY 8u
typedef struct scene_ai_rocket_projectile {
    rf_weapon_flight flight;rf_weapon_flight_liquid_state liquid;
    uint32_t source;int32_t weapon;float damage,basis[9];
    const rf_weapon_explosive_definition *definition;
} scene_ai_rocket_projectile;
static scene_ai_rocket_projectile scene_ai_rockets[SCENE_AI_ROCKET_CAPACITY];
static uint32_t scene_ai_missile_service_depth; /* Stack-owned; world reset cannot reopen saving. */
/* launches, impacts, expired, live, pool refusals */
uint32_t rf_scene_ai_rockets[5];
uint32_t rf_scene_ai_rocket_timing[3]; /* latest launch, impact, expiry frames */
static void scene_ai_rocket_reset(void)
{scene_projectile_flight_audio_stop_family(SCENE_FLIGHT_AUDIO_NPC_ROCKET);
 for(uint32_t i=0;i<SCENE_AI_ROCKET_CAPACITY;i++)(void)scene_projectile_trail_stop(scene_actor_collision_owner,SCENE_TRAIL_AI_ROCKET,i);
 memset(scene_ai_rockets,0,sizeof(scene_ai_rockets));memset(rf_scene_ai_rockets,0,sizeof(rf_scene_ai_rockets));memset(rf_scene_ai_rocket_timing,0,sizeof(rf_scene_ai_rocket_timing));}
static uint32_t scene_ai_rocket_pending(void)
{uint32_t i;for(i=0;i<SCENE_AI_ROCKET_CAPACITY;i++)if(scene_ai_rockets[i].flight.active)return 1;return 0;}
/* Legacy save/export paths have no Drone variant. RFAP9 alone owns it;
 * the settled-only callers keep this refusal, never relabeling a flight. */
static uint32_t scene_ai_drone_missile_save_blocked(void)
{
    uint32_t i;
    for(i=0;i<SCENE_AI_ROCKET_CAPACITY;i++) {
        if(scene_ai_rockets[i].flight.active &&
           scene_ai_rockets[i].definition==&campaign_drone_missile)return 1;
    }
    return 0;
}
/* Successful timeline publication only: retire outgoing Drone flights before
 * the optional RFAP9 owner publishes. Empty/legacy loads cannot retain a
 * frame-zero launch after independent cooldown reset. Other missiles remain. */
static void scene_ai_drone_missile_reset(void)
{
    uint32_t i,live=0;
    for(i=0;i<SCENE_AI_ROCKET_CAPACITY;i++) {
        if(scene_ai_rockets[i].definition==&campaign_drone_missile) {
            scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_NPC_ROCKET,i);
            (void)scene_projectile_trail_stop(scene_actor_collision_owner,SCENE_TRAIL_AI_ROCKET,i);
            memset(scene_ai_rockets+i,0,sizeof(scene_ai_rockets[i]));
        }
        live+=scene_ai_rockets[i].flight.active!=0;
    }
    rf_scene_ai_rockets[3]=live;
}
static int scene_ai_missile_launch_inner(campaign_npc_body *owner,const float target[3],
    int32_t weapon,const rf_weapon_explosive_definition *definition,float damage)
{
    scene_ai_rocket_projectile shot={0};float direction[3],origin[3],up[3]={0,1,0};double length=0;uint32_t i,k;int status;
    const rf_weapon_acquire_definition *ammo;
    if(!owner || !target || !definition || weapon<0 || weapon>=64 ||
       (uint32_t)weapon>=campaign_weapon_supply.names.count || !isfinite(damage) || damage<0)return RF_RANGE;
    ammo=campaign_weapon_supply.definitions+weapon;
    if(!owner->inventory.owned[weapon] || ammo->ammo_type<0 || ammo->ammo_type>=32 ||
       (ammo->magazine>0?owner->inventory.loaded[weapon]:owner->inventory.reserve[ammo->ammo_type])<=0)return RF_NOT_FOUND;
    for(i=0;i<SCENE_AI_ROCKET_CAPACITY && scene_ai_rockets[i].flight.active;i++){}
    if(i==SCENE_AI_ROCKET_CAPACITY){++rf_scene_ai_rockets[4];return RF_NOT_FOUND;}
    for(k=0;k<3;k++){direction[k]=target[k]-owner->eye_position[k];length+=(double)direction[k]*direction[k];}
    if(!isfinite(length))return RF_RANGE;if(length<1e-12)return RF_NOT_FOUND;length=sqrt(length);
    for(k=0;k<3;k++)direction[k]=(float)(direction[k]/length);
    /* 41b040: it leaves the launcher's muzzle, aimed from there. */
    scene_npc_shot_line(owner,weapon,UINT32_MAX,target,0,origin,direction);
    status=rf_weapon_flight_launch(&shot.flight,origin,direction,definition->speed,definition->lifetime,definition->collision_radius);if(status)return status;
    if(fabsf(direction[1])>.99f){up[0]=1;up[1]=0;}
    shot.basis[0]=up[1]*direction[2]-up[2]*direction[1];shot.basis[1]=up[2]*direction[0]-up[0]*direction[2];shot.basis[2]=up[0]*direction[1]-up[1]*direction[0];
    length=sqrt((double)shot.basis[0]*shot.basis[0]+(double)shot.basis[1]*shot.basis[1]+(double)shot.basis[2]*shot.basis[2]);
    for(k=0;k<3;k++){shot.basis[k]=(float)(shot.basis[k]/length);shot.basis[6+k]=direction[k];}
    shot.basis[3]=direction[1]*shot.basis[2]-direction[2]*shot.basis[1];shot.basis[4]=direction[2]*shot.basis[0]-direction[0]*shot.basis[2];shot.basis[5]=direction[0]*shot.basis[1]-direction[1]*shot.basis[0];
    shot.source=owner->registration.handle;shot.weapon=weapon;shot.damage=damage;shot.definition=definition;
    shot.liquid.query_flags=0x1004u|(definition->collision_radius<.05f?0x100u:0);
    status=rf_weapon_consume_shot(&owner->inventory,campaign_weapon_supply.definitions,
        campaign_weapon_supply.names.count,weapon);if(status)return status;
    scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_NPC_ROCKET,i);
    scene_ai_rockets[i]=shot;
    status=scene_projectile_trail_start(scene_actor_collision_owner,SCENE_TRAIL_AI_ROCKET,i,weapon,&scene_ai_rockets[i].flight,scene_ai_rockets[i].basis,combat_frame);if(status)return status;
    /* Optional audio starts only after real reserve debit and publication.
     * Drone copies its own authored spatial profiles without mutating the
     * shared Rocket sample. Tankbot presentation remains outside this slice. */
    if(definition==&campaign_rocket)scene_projectile_flight_audio_start(SCENE_FLIGHT_AUDIO_NPC_ROCKET,i,shot.flight.position);
    else if(definition==&campaign_drone_missile)scene_drone_missile_audio_accepted(i,shot.flight.position);
    ++rf_scene_ai_rockets[0];++rf_scene_ai_rockets[3];rf_scene_ai_rocket_timing[0]=combat_frame;
    scene_mp_round_count(shot.source,0);return RF_OK;
}
static int scene_ai_missile_launch(campaign_npc_body *owner,const float target[3],
    int32_t weapon,const rf_weapon_explosive_definition *definition,float damage)
{
    int status;++scene_ai_missile_service_depth;
    status=scene_ai_missile_launch_inner(owner,target,weapon,definition,damage);
    --scene_ai_missile_service_depth;return status;
}
static int scene_ai_rocket_launch(campaign_npc_body *owner,const float target[3])
{return scene_ai_missile_launch(owner,target,campaign_rocket_id,&campaign_rocket,
    combat_enemy_primary_damage(campaign_primary+4));}
static int scene_ai_tankbot_missile_launch(campaign_npc_body *owner,const float target[3])
{
    int32_t weapon=rf_weapon_name_find(&campaign_weapon_supply.names,"Tankbot Missile");
    if(!scene_tankbot_missile_resources || !owner || owner->view.weapons[1]!=weapon)return RF_NOT_FOUND;
    return scene_ai_missile_launch(owner,target,weapon,&campaign_tankbot_missile,
        combat_enemy_primary_damage(&campaign_tankbot_missile_primary));
}
static int scene_ai_drone_missile_launch(campaign_npc_body *owner,const float target_eye[3])
{
    const rf_weapon_acquire_definition *ammo;int32_t weapon;
    if(!scene_drone_missile_resources || !owner || !target_eye ||
       campaign_weapon_supply.names.count>64)return RF_NOT_FOUND;
    weapon=rf_weapon_name_find(&campaign_weapon_supply.names,"Drone Missile");
    if(weapon<0 || weapon>=64 || (uint32_t)weapon>=campaign_weapon_supply.names.count ||
       owner->view.weapons[1]!=weapon || !owner->inventory.owned[weapon])return RF_NOT_FOUND;
    ammo=campaign_weapon_supply.definitions+weapon;
    if(ammo->ammo_type<0 || ammo->ammo_type>=32 || ammo->magazine!=0 || ammo->capacity!=12 ||
       owner->inventory.loaded[weapon]!=0 || owner->inventory.reserve[ammo->ammo_type]<=0)return RF_NOT_FOUND;
    /* Existing shared eye-origin fallback: no invented muzzle tag, spread,
     * homing or replacement inventory. Only accepted publication debits one
     * real reserve round; the autonomous owner supplies its separate timer. */
    return scene_ai_missile_launch(owner,target_eye,weapon,&campaign_drone_missile,
        combat_enemy_primary_damage(&campaign_drone_missile_primary));
}
static int scene_ai_rocket_tick_inner(scene_stream *stream,uint32_t frame)
{
    uint32_t i;int status;rf_scene_ai_rockets[3]=0;
    for(i=0;i<SCENE_AI_ROCKET_CAPACITY;i++){
        scene_ai_rocket_projectile *shot=scene_ai_rockets+i;rf_weapon_flight_liquid_event move;
        const rf_weapon_explosive_definition *definition=shot->definition;
        /* Accepted family receipt survives contact callbacks; never require a
         * still-living source, held pair or authored UID at impact. Tankbot's
         * RFAP variant2 and RFAP9 variant3 restore family and raw damage;
         * flight ownership does not depend on a still-pending cooldown. */
        const uint32_t current_player_difficulty=definition==&campaign_tankbot_missile ||
            definition==&campaign_drone_missile;
        rf_weapon_flight_liquid_policy policy={0,0,-1,-1};scene_ai_projectile_query query={stream,shot->source};
        if(!shot->flight.active)continue;
        if(!definition)return RF_RANGE;
        float flown_from[3];memcpy(flown_from,shot->flight.position,12);
        status=rf_weapon_flight_step_liquid(&shot->flight,1.f/60,&shot->liquid,&policy,scene_ai_projectile_sweep,&query,&move);
        if(!status)status=scene_glass_flight(stream,shot->weapon,flown_from,shot->flight.position);
        if(status){scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_NPC_ROCKET,i);return status;}
        scene_projectile_flight_audio_step(SCENE_FLIGHT_AUDIO_NPC_ROCKET,i,
            shot->flight.active && (definition==&campaign_rocket || definition==&campaign_drone_missile),shot->flight.position);
        status=scene_projectile_trail_update(stream,SCENE_TRAIL_AI_ROCKET,i,&shot->flight,frame);if(status)return status;
        if(move.has_liquid){status=scene_water_splash_round(stream,shot->weapon,move.liquid_contact.hit.point,move.liquid_effect.size,frame);if(status)return status;}
        if(move.terminal.kind==2){++rf_scene_ai_rockets[2];rf_scene_ai_rocket_timing[2]=frame;}
        if(move.terminal.kind==1){
            rf_weapon_flight_contact *contact=&move.terminal.contact;uint32_t tag=contact->object;
            ++rf_scene_ai_rockets[1];rf_scene_ai_rocket_timing[1]=frame;
            if((tag&0xffff0000u)==SCENE_ACTOR_ROCKET_OWNER){
                uint32_t index=tag&0xffffu,consumed;
                if(index>=campaign_npc_body_count)return RF_RANGE;
                status=scene_nano_weapon_contact(campaign_npc_bodies+index,shot->weapon,shot->damage,contact->hit.point,&consumed);
                if(status)return status;if(consumed)continue;
            }
            status=definition==&campaign_drone_missile?scene_drone_missile_impact_start(stream,contact,frame):
                scene_impact_start_sized(stream,contact,frame,definition->impact_count?definition->impact_radius[0]:1.5f);
            if(status)return status;scene_impact_sound(contact->hit.point,frame);
            if(tag!=UINT32_MAX && (tag&SCENE_DETACHED_ROCKET_OWNER)){
                status=scene_detached_sources_damage(stream,(tag>>16)&0x7fff,tag&0xffff,shot->damage);if(status)return status;
            }
            {
                uint32_t handled=0;float applied=0;
                scene_hurt_by_shot(shot->flight.velocity);
                status=scene_driller_projectile_damage(contact,shot->source,shot->damage,3,frame,&handled,&applied);
                if(status)return status;
            }
            {uint32_t handled;status=scene_clutter_projectile_damage(contact,shot->damage,3,&handled);if(status)return status;}
            if((tag&0xffff0000u)==SCENE_HUMAN_ROCKET_OWNER){
                scene_mp_round_count(shot->source,1);
                scene_hurt_by_shot(shot->flight.velocity);
                status=scene_human_other_damage(frame,shot->damage,3,shot->source,NULL);if(status)return status;
            }
            if(tag==SCENE_AI_PROJECTILE_PLAYER || (tag&0xffff0000u)==SCENE_ACTOR_ROCKET_OWNER){
                uint32_t target,index=tag&0xffffu,entered,bits;float amount=0,difficulty=1,seconds=(float)frame/60;
                combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60),0};
                rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,combat_random,combat_notify,combat_playing,combat_play,&feedback};
                rf_damage_request request={shot->damage,shot->source,3,0,UINT32_MAX,0};memcpy(&bits,&seconds,4);
                scene_mp_round_count(shot->source,1);
                if(tag==SCENE_AI_PROJECTILE_PLAYER){
                    target=campaign_player_object.handle;
                    if(current_player_difficulty){
                        status=combat_enemy_player_difficulty(stream,target,&request,&difficulty);if(status)return status;
                    }
                    scene_hurt_by_shot(shot->flight.velocity);
                    status=rf_scene_player_damage(target,&request,difficulty,bits,&effects,&amount);
                }
                else{if(index>=campaign_npc_body_count)return RF_RANGE;target=campaign_npc_bodies[index].registration.handle;
                    status=rf_scene_npc_damage(target,&request,1,bits,&effects,&amount);}
                if(status)return status;if(feedback.status)return feedback.status;
                if(tag!=SCENE_AI_PROJECTILE_PLAYER && campaign_npc_bodies[index].damage.effects.health<=0){
                    status=rf_scene_npc_death_entry(target,&entered);if(status)return status;if(entered){status=combat_death_start(index);if(status)return status;}}
            }
            {float origin[3];uint32_t k;
             /* Match player rockets: move the radial origin off the contacted
              * surface so it does not occlude its own cover rays. */
             for(k=0;k<3;k++)origin[k]=contact->hit.point[k]+contact->hit.normal[k]*.01f;
             /* Original4c62b5 obtains fresh base damage after direct damage.
              * Scale each final player request once, never this raw blast. */
             status=current_player_difficulty?
                 scene_explosion_blast_source_current_player(stream,frame,origin,shot->damage,definition->damage_radius,shot->source,3):
                 scene_explosion_blast_source(stream,frame,origin,shot->damage,definition->damage_radius,shot->source,3);
             if(status)return status;}

            status=scene_weapon_terrain(stream,frame,contact,definition->crater_radius,1);if(status)return status;
            scene_decal_blast(stream,shot->weapon,contact);
        }
        if(shot->flight.active)++rf_scene_ai_rockets[3];
    }
    return RF_OK;
}
static int scene_ai_rocket_tick(scene_stream *stream,uint32_t frame)
{
    int status;++scene_ai_missile_service_depth;
    status=scene_ai_rocket_tick_inner(stream,frame);--scene_ai_missile_service_depth;return status;
}
static uint32_t scene_ai_secondary_checkpoint_busy(void)
{
    if(scene_ai_missile_service_depth||scene_ai_drone_secondary_launching||scene_ai_tankbot_secondary_launching)return 1;
    for(uint32_t i=0;i<SCENE_AI_DRONE_SECONDARY_CAPACITY;i++)
        if(scene_ai_drone_secondary_cooldowns[i].phase&&scene_ai_drone_secondary_cooldowns[i].phase!=2)return 1;
    return 0;
}
static uint32_t scene_ai_secondary_checkpoint_pending(void)
{
    return scene_ai_secondary_checkpoint_busy()||scene_ai_drone_secondary_save_pending()||
        scene_ai_tankbot_secondary_save_pending()||scene_ai_drone_missile_save_blocked();
}
#endif
