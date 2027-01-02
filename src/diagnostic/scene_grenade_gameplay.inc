/* First-pass player grenade adapter. Fixed storage and fixed60Hz; authored
 * speed/radius/fuse/blast settings, recovered release and contact-mode gates.
 * Flight bounce policy is shared port code, not a retail rigid-body claim.
 * Projectile rendering, liquid response and removed resting support are separate. */
#include "rf/grenade_flight.h"
#include "rf/grenade_throw.h"
#include "scene_grenade_contact.inc"
#define SCENE_GRENADE_CAPACITY 8u
typedef struct scene_grenade_projectile {
    rf_grenade_flight flight;
    rf_weapon_flight_contact last_contact;
    uint32_t has_contact;
} scene_grenade_projectile;
static scene_grenade_projectile scene_grenades[SCENE_GRENADE_CAPACITY];
static uint8_t scene_grenade_human[SCENE_GRENADE_CAPACITY]; /* which human's pass flies it */
static rf_grenade_throw scene_grenade_throw;
/* starts, releases, bounces, detonations, live, pool exhaustion, limited, status */
uint32_t rf_scene_grenades[8];
/* Sweep calls, matches, zero fractions, non-incoming matches; last capped
 * step: frame, slot, fraction, normal xyz, velocity xyz, room, face, resting;
 * then settled ticks, new settlements, detonations while resting, last settle frame.
 * Floats are stored as raw words; diagnosis only, no flight-policy changes. */
uint32_t rf_scene_grenade_contact_trace[20];
static int scene_thrown_sweep(void *context,const float start[3],const float delta[3],
    float radius,uint32_t glass,rf_weapon_flight_contact *contact,uint32_t *matched)
{
    uint32_t liquid=0;
    /* No liquid entry query bit: grenades retain gravity and cross water for now. */
    int status=scene_rocket_sweep(context,start,delta,radius,4u|(radius<.05f?0x100u:0)|glass,contact,&liquid,matched);
    ++rf_scene_grenade_contact_trace[0];
    if(!status && *matched){
        float dot=delta[0]*contact->hit.normal[0]+delta[1]*contact->hit.normal[1]+delta[2]*contact->hit.normal[2];
        ++rf_scene_grenade_contact_trace[1];
        if(contact->hit.fraction==0)++rf_scene_grenade_contact_trace[2];
        if(dot>=0)++rf_scene_grenade_contact_trace[3];
    }
    return status;
}
/* 0x400: a grenade goes on through an intact pane (4c4c64). Sticky remote
 * charges (info+264 bit 1000000, 4c4f39) stay on the glass instead. */
static int scene_grenade_sweep(void *context,const float start[3],const float delta[3],
    float radius,rf_weapon_flight_contact *contact,uint32_t *matched)
{return scene_thrown_sweep(context,start,delta,radius,0x400u,contact,matched);}
static int scene_remote_charge_sweep(void *context,const float start[3],const float delta[3],
    float radius,rf_weapon_flight_contact *contact,uint32_t *matched)
{return scene_thrown_sweep(context,start,delta,radius,0,contact,matched);}
static int scene_grenade_detonate(scene_stream *s,uint32_t frame,
    const scene_grenade_projectile *grenade,const rf_grenade_flight_event *event)
{
    rf_weapon_flight_contact contact={0};rf_collision_room_location location;int status;
    if(grenade->has_contact)contact=grenade->last_contact;
    else contact.hit.normal[1]=1;
    /* A timed explosion is centered on the current grenade, not an old bounce.
     * Center/room admission permits nearby terrain cuts even without a direct hit. */
    memcpy(contact.hit.point,event->position,12);contact.hit.fraction=0;
    contact.object=UINT32_MAX;contact.face=UINT32_MAX;
    status=rf_geometry_collision_world_locate(s->collision,event->position,&location);if(status)return status;
    contact.room=location.room;
    if(campaign_grenade.impact_count!=1)return RF_FORMAT;
    status=scene_impact_start_sized(s,&contact,frame,campaign_grenade.impact_radius[0]);if(status)return status;
    scene_impact_sound(event->position,frame);
    status=scene_explosion_blast(s,frame,event->position,campaign_primary[5].damage,campaign_grenade.damage_radius);if(status)return status;
    status=scene_weapon_terrain(s,frame,&contact,campaign_grenade.crater_radius,1);if(status)return status;
    ++rf_scene_grenades[3];
    if(rf_scene_combat_trace)printf("GRENADE_DETONATE %u %.9g %.9g %.9g\n",frame,event->position[0],event->position[1],event->position[2]);
    return RF_OK;
}
/* Include after explosion helpers and before campaign_combat_tick. Call once per
 * simulation frame after weapon cycling, even off-weapon, and return from legacy
 * magazine/hitscan handling when slot5 is selected. selected must also gate life,
 * ownership and explicit unarmed state. trigger_bits uses RF_GRENADE_THROW_*. */
static int scene_grenades_tick(scene_stream *s,uint32_t frame,const float position[3],
    const float forward[3],uint32_t selected,uint32_t trigger_bits,uint32_t *released)
{
    rf_grenade_throw_event action;int status;uint32_t i;int32_t ammo,*reserve;
    if(released)*released=0;
    if(!frame){scene_projectile_flight_audio_stop_family(SCENE_FLIGHT_AUDIO_PLAYER_GRENADE);memset(scene_grenades,0,sizeof(scene_grenades));memset(&scene_grenade_throw,0,sizeof(scene_grenade_throw));memset(rf_scene_grenades,0,sizeof(rf_scene_grenades));}
    if(!frame)memset(rf_scene_grenade_contact_trace,0,sizeof(rf_scene_grenade_contact_trace));
    if(scene_follow_primary)rf_scene_grenades[4]=0;
    for(i=0;i<SCENE_GRENADE_CAPACITY;i++)if(scene_grenades[i].flight.lifecycle.active && scene_grenade_human[i]==scene_pass_human()){
        rf_grenade_flight_event event;float flown_from[3];memcpy(flown_from,scene_grenades[i].flight.position,12);
        status=rf_grenade_flight_step_objects(&scene_grenades[i].flight,1.f/60,scene_gravity.vector,
            .45f,scene_grenade_sweep,scene_grenade_object_contact,s,&event);
        if(status){scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_PLAYER_GRENADE,i);rf_scene_grenades[7]=(uint32_t)status;return status;}
        status=scene_trigger_shot(s,frame,flown_from,scene_grenades[i].flight.position);if(status)return status;
        status=scene_glass_flight(s,campaign_grenade_id,flown_from,scene_grenades[i].flight.position);if(status)return status;
        status=scene_water_flight(s,campaign_grenade_id,flown_from,scene_grenades[i].flight.position);if(status)return status;
        scene_projectile_flight_audio_step(SCENE_FLIGHT_AUDIO_PLAYER_GRENADE,i,
            scene_grenades[i].flight.lifecycle.active,scene_grenades[i].flight.position);
        if(event.object_contact){uint32_t exploded;float flown[3];
            for(uint32_t k=0;k<3;k++)flown[k]=event.contact.hit.point[k]-flown_from[k];
            status=scene_grenade_contact_damage(s,frame,&event.contact,scene_grenades[i].flight.lifecycle.instance_flags,
                campaign_player_object.handle,campaign_primary[5].damage,flown,&exploded);if(status)return status;
            rf_scene_grenades[3]+=exploded;continue;
        }
        if(event.contacts){scene_grenades[i].last_contact=event.contact;scene_grenades[i].has_contact=1;
            rf_scene_grenades[2]+=event.contacts;combat_sound("Grenade Bounce",event.position);}
        rf_scene_grenades[6]+=event.limited;
        if(event.limited){
            rf_scene_grenade_contact_trace[4]=frame;rf_scene_grenade_contact_trace[5]=i;
            memcpy(rf_scene_grenade_contact_trace+6,&event.contact.hit.fraction,4);
            memcpy(rf_scene_grenade_contact_trace+7,event.contact.hit.normal,12);
            memcpy(rf_scene_grenade_contact_trace+10,scene_grenades[i].flight.velocity,12);
            rf_scene_grenade_contact_trace[13]=event.contact.room;
            rf_scene_grenade_contact_trace[14]=event.contact.face;
            rf_scene_grenade_contact_trace[15]=scene_grenades[i].flight.resting;
        }
        if(scene_grenades[i].flight.resting){
            ++rf_scene_grenade_contact_trace[16];
            if(event.contacts && !event.object_contact){++rf_scene_grenade_contact_trace[17];rf_scene_grenade_contact_trace[19]=frame;}
            if(event.detonate)++rf_scene_grenade_contact_trace[18];
        }
        if(event.detonate){status=scene_grenade_detonate(s,frame,scene_grenades+i,&event);if(status){rf_scene_grenades[7]=(uint32_t)status;return status;}}
        if(scene_grenades[i].flight.lifecycle.active)++rf_scene_grenades[4];
    }
    if(campaign_grenade_id<0)return RF_OK;
    ammo=campaign_weapon_supply.definitions[campaign_grenade_id].ammo_type;
    if(ammo<0 || ammo>=32)return RF_RANGE;
    reserve=campaign_player_inventory.reserve+ammo;
    {rf_grenade_throw_rules rules={{scene_throw_release[SCENE_THROW_GRENADE][0],scene_throw_release[SCENE_THROW_GRENADE][1]},
        {scene_throw_wait(campaign_primary[5].fire_seconds),scene_throw_wait(campaign_primary[5].alt_fire_seconds)},!!campaign_primary[5].semi_automatic};
     status=rf_grenade_throw_step(&scene_grenade_throw,&rules,trigger_bits,selected,*reserve,&action);if(status)return status;}
    if(action.kind==RF_GRENADE_THROW_START){
        ++rf_scene_combat[0];campaign_last_alt=action.alternate;++rf_scene_grenades[0];
        combat_sound(action.alternate?"grenade twist throw":"grenade pinpull toss",position);
        if(rf_scene_combat_trace)printf("GRENADE_START %u %u %d\n",frame,action.alternate,*reserve);
    }else if(action.kind==RF_GRENADE_THROW_RELEASE){
        scene_grenade_projectile pending={0};uint32_t spawned=0;
        for(i=0;i<SCENE_GRENADE_CAPACITY && scene_grenades[i].flight.lifecycle.active;i++){}
        if(i<SCENE_GRENADE_CAPACITY && *reserve>0){
            float from[3];status=scene_throw_point(s,position,forward,from);if(status)return status;
            status=rf_grenade_flight_launch(&pending.flight,from,forward,campaign_grenade.speed,
                campaign_grenade.collision_radius,campaign_grenade.lifetime,0,action.alternate?0x10u:0);
            if(status)return status;
            spawned=1;
        }else if(i==SCENE_GRENADE_CAPACITY)++rf_scene_grenades[5];
        status=rf_grenade_throw_resolve(&scene_grenade_throw,spawned,reserve);if(status)return status;
        if(spawned){scene_projectile_flight_audio_stop(SCENE_FLIGHT_AUDIO_PLAYER_GRENADE,i);
            scene_grenades[i]=pending;scene_grenade_human[i]=(uint8_t)scene_pass_human();
            scene_projectile_flight_audio_start(SCENE_FLIGHT_AUDIO_PLAYER_GRENADE,i,scene_grenades[i].flight.position);
            if(released)*released=1;++rf_scene_grenades[1];++rf_scene_grenades[4];
            if(rf_scene_combat_trace)printf("GRENADE_RELEASE %u %u %u %d %.9g %.9g %.9g\n",frame,i,action.alternate,*reserve,pending.flight.position[0],pending.flight.position[1],pending.flight.position[2]);}
        campaign_ammo_publish();
    }
    return RF_OK;
}
