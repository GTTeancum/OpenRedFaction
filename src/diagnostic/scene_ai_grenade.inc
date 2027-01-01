#ifndef RF_SCENE_AI_GRENADE_INCLUDED
#define RF_SCENE_AI_GRENADE_INCLUDED
/* Include after scene_grenade_gameplay.inc. Real timed/gravity grenades.
 * Fixed pool owns flights beyond thrower death/removal. */
#define SCENE_AI_GRENADE_CAPACITY 8u
typedef struct scene_ai_grenade_projectile {
    scene_grenade_projectile projectile;uint32_t source;float damage;
} scene_ai_grenade_projectile;
static scene_ai_grenade_projectile scene_ai_grenades[SCENE_AI_GRENADE_CAPACITY];
/* launches, contacts, detonations, live, pool refusals */
uint32_t rf_scene_ai_grenades[5];
/* A grenade still in the hand. */
typedef struct scene_ai_grenade_hand {float left,target[3];uint32_t source;} scene_ai_grenade_hand;
static scene_ai_grenade_hand scene_ai_grenade_hands[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_ai_grenade_hand_pending(void)
{uint32_t i;for(i=0;i<RF_CAMPAIGN_ACTOR_SLOTS;i++)if(scene_ai_grenade_hands[i].left>0)return 1;return 0;}
static uint32_t scene_ai_grenade_pending(void)
{uint32_t i;if(scene_ai_grenade_hand_pending())return 1;for(i=0;i<SCENE_AI_GRENADE_CAPACITY;i++)if(scene_ai_grenades[i].projectile.flight.lifecycle.active)return 1;return 0;}
/* Parent factors existing shared explosion implementation into this entry,
 * preserving its player-source wrapper for current callers. */
static int scene_explosion_blast_source(scene_stream *,uint32_t,const float *,float,float,uint32_t,int32_t);
static int scene_ai_grenade_throw(campaign_npc_body *owner,const float target[3])
{
    scene_ai_grenade_projectile pending={0};float direction[3];uint32_t i,draw;int status;
    for(i=0;i<SCENE_AI_GRENADE_CAPACITY && scene_ai_grenades[i].projectile.flight.lifecycle.active;i++);
    if(i==SCENE_AI_GRENADE_CAPACITY){++rf_scene_ai_grenades[4];return RF_OK;}
    status=rf_random_next(&combat_pain_random,&draw);if(status)return status;
    rf_grenade_character_aim(owner->look.orientation,owner->eye_position,target,draw,direction);
    /* 409593: a character's goes off at the first touch. */
    status=rf_grenade_flight_launch(&pending.projectile.flight,owner->eye_position,direction,campaign_grenade.speed,
        campaign_grenade.collision_radius,campaign_grenade.lifetime,0,0x10u);if(status)return status;
    pending.source=owner->registration.handle;pending.damage=combat_enemy_primary_damage(campaign_primary+5);
    scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_NPC_GRENADE,i);
    scene_ai_grenades[i]=pending;
    scene_projectile_flight_audio_start(SCENE_FLIGHT_AUDIO_NPC_GRENADE,i,pending.projectile.flight.position);
    ++rf_scene_ai_grenades[0];++rf_scene_ai_grenades[3];return RF_OK;
}
/* 426197..426273: the attack is paid for and seen at once, and the grenade
 * leaves the hand its weapon's $Impact Delay later (409340). */
static int scene_ai_grenade_launch(campaign_npc_body *owner,const float target[3])
{
    int32_t ammo;uint32_t slot;float delay;
    if(!owner || !target || campaign_grenade_id<0 || campaign_grenade_id>=64)return RF_RANGE;
    if(!owner->inventory.owned[campaign_grenade_id])return RF_NOT_FOUND;
    ammo=campaign_weapon_supply.definitions[campaign_grenade_id].ammo_type;
    if(ammo<0 || ammo>=32)return RF_RANGE;
    if(owner->inventory.reserve[ammo]<=0)return RF_NOT_FOUND;
    for(slot=0;slot<SCENE_AI_GRENADE_CAPACITY && scene_ai_grenades[slot].projectile.flight.lifecycle.active;slot++);
    if(slot==SCENE_AI_GRENADE_CAPACITY){++rf_scene_ai_grenades[4];return RF_NOT_FOUND;}
    slot=campaign_npc_bodies && owner>=campaign_npc_bodies && owner<campaign_npc_bodies+campaign_npc_body_count?(uint32_t)(owner-campaign_npc_bodies):UINT32_MAX;
    delay=scene_tracer_weapons[campaign_grenade_id].impact_delay;--owner->inventory.reserve[ammo];
    if(slot>=RF_CAMPAIGN_ACTOR_SLOTS || !(delay>0) || delay>60)return scene_ai_grenade_throw(owner,target);
    scene_ai_grenade_hands[slot].left=delay;scene_ai_grenade_hands[slot].source=owner->registration.handle;
    memcpy(scene_ai_grenade_hands[slot].target,target,12);return RF_OK;
}
static int scene_ai_grenade_hands_tick(void)
{
    uint32_t i;int status;
    for(i=0;i<RF_CAMPAIGN_ACTOR_SLOTS;i++)if(scene_ai_grenade_hands[i].left>0) {
        scene_ai_grenade_hand *h=scene_ai_grenade_hands+i;campaign_npc_body *o=campaign_npc_bodies+i;
        if(i>=campaign_npc_body_count || !o->registration.view || o->registration.handle!=h->source || o->damage.effects.health<=0 || (o->view.flags_810&1u) ||
           o->view.weapons[0]!=campaign_grenade_id){h->left=0;continue;}
        if(o->combat_target==campaign_player_object.handle)memcpy(h->target,scene_actor_body.state.position,12);
        h->left-=scene_step_seconds;if(h->left>1e-4f)continue;
        h->left=0;status=scene_ai_grenade_throw(o,h->target);if(status)return status;
    }
    return RF_OK;
}
static void scene_ai_grenade_reset(void)
{scene_projectile_flight_audio_stop_family(SCENE_FLIGHT_AUDIO_NPC_GRENADE);memset(scene_ai_grenade_hands,0,sizeof(scene_ai_grenade_hands));memset(scene_ai_grenades,0,sizeof(scene_ai_grenades));memset(rf_scene_ai_grenades,0,sizeof(rf_scene_ai_grenades));}
static int scene_ai_grenade_tick(scene_stream *stream,uint32_t frame)
{
    uint32_t i;int status=scene_ai_grenade_hands_tick();if(status)return status;rf_scene_ai_grenades[3]=0;
    for(i=0;i<SCENE_AI_GRENADE_CAPACITY;i++) {
        scene_ai_grenade_projectile *shot=scene_ai_grenades+i;rf_grenade_flight_event event;
        scene_ai_projectile_query query={stream,shot->source};
        if(!shot->projectile.flight.lifecycle.active)continue;
        float flown_from[3];memcpy(flown_from,shot->projectile.flight.position,12);
        status=rf_grenade_flight_step_objects(&shot->projectile.flight,1.f/60,scene_gravity.vector,.45f,scene_ai_projectile_solid_sweep,scene_grenade_object_contact,&query,&event);
        if(!status)status=scene_glass_flight(stream,campaign_grenade_id,flown_from,shot->projectile.flight.position);
        if(!status)status=scene_water_flight(stream,campaign_grenade_id,flown_from,shot->projectile.flight.position);
        if(status){scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_NPC_GRENADE,i);return status;}
        scene_projectile_flight_audio_step(SCENE_FLIGHT_AUDIO_NPC_GRENADE,i,
            shot->projectile.flight.lifecycle.active,shot->projectile.flight.position);
        if(event.object_contact){uint32_t exploded;float flown[3];
            for(uint32_t k=0;k<3;k++)flown[k]=event.contact.hit.point[k]-flown_from[k];
            rf_scene_ai_grenades[1]+=event.contacts;
            status=scene_grenade_contact_damage(stream,frame,&event.contact,shot->projectile.flight.lifecycle.instance_flags,
                shot->source,shot->damage,flown,&exploded);if(status)return status;
            rf_scene_ai_grenades[2]+=exploded;continue;
        }
        if(event.contacts){rf_scene_ai_grenades[1]+=event.contacts;shot->projectile.last_contact=event.contact;shot->projectile.has_contact=1;combat_sound("Grenade Bounce",event.position);}
        if(shot->projectile.flight.lifecycle.active)++rf_scene_ai_grenades[3];
        if(event.detonate) {
            ++rf_scene_ai_grenades[2];
            rf_weapon_flight_contact contact={0};rf_collision_room_location location;
            if(shot->projectile.has_contact)contact=shot->projectile.last_contact;else contact.hit.normal[1]=1;
            memcpy(contact.hit.point,event.position,12);contact.object=contact.face=UINT32_MAX;
            status=rf_geometry_collision_world_locate(stream->collision,event.position,&location);if(status)return status;contact.room=location.room;
            status=scene_impact_start(stream,&contact,frame);if(status)return status;
            scene_impact_sound(event.position,frame);
            status=scene_explosion_blast_source(stream,frame,event.position,shot->damage,campaign_grenade.damage_radius,shot->source,3);if(status)return status;
            status=scene_weapon_terrain(stream,frame,&contact,campaign_grenade.crater_radius,1);if(status)return status;
        }
    }
    return RF_OK;
}
#endif
