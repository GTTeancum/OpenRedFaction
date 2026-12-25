#ifndef RF_SCENE_WORLD_PLAYER_RESTORE_INCLUDED
#define RF_SCENE_WORLD_PLAYER_RESTORE_INCLUDED
#include "rf/prepare_memory.h"
/* Defined in scene_remote_checkpoint.inc (included later by scene.c). */
static uint32_t scene_weapon_modes_checkpoint_catalog(const void *,uint32_t);
/* Player candidate with static or exact authored-mover support; no gameplay
 * publication. Boot integration restores inventory/equipment before input. */
typedef struct scene_world_player_stage {
    rf_player_checkpoint player;rf_weapon_modes_checkpoint modes;
    rf_physics_body_state body;rf_entity_room_state room;rf_physics_support_contact support;
    float support_velocity[3];
    float basis[9],eye[9];rf_checkpoint_placement placement;rf_physics_sphere seat_scratch;
    const scene_npc_checkpoint_restore_stage *npcs;
    const scene_npc_seat_checkpoint_stage *seats;
    const scene_vehicle_checkpoint_record *vehicle;
} scene_world_player_stage;
uint32_t rf_scene_world_player_probe[3]; /* prepare step, status, room */
static int scene_world_player_pair(void *context,uint32_t index,rf_checkpoint_placement *p,uint32_t *retired)
{
    const scene_world_player_stage *s=context;
    if(!index){*p=s->placement;*retired=0;return RF_OK;}
    return scene_npc_checkpoint_restore_placement((void*)s->npcs,index-1,p,retired);
}
static int scene_world_player_npc_overlap_allowed(void *context,uint32_t i,uint32_t j,
    uint32_t a,uint32_t b,double distance2,double radius)
{
    const scene_world_player_stage *s=context;
    if(!i&&j&&s&&s->npcs&&j-1<s->npcs->count){
        const rf_npc_checkpoint_record *npc=&s->npcs->entries[j-1].saved;
        double depth=radius-sqrt(distance2);
        /* RFNS2 proves this live NPC is the same Jeep's authored driver;
         * RFVC/RFPL already admitted the living player at interface_2. Their
         * broad body spheres may overlap without relaxing any other pair. */
        if(s->player.player.health>0&&!npc->retired&&!npc->dead_pose&&npc->health>0&&
           scene_jeep_gunner_checkpoint_pair(s->seats,s->vehicle,npc->uid))return 1;
        /* An unpiloted gunner may remain beside its released driver's corpse.
         * Require the saved authored seat identity and bounded corpse contact,
         * not merely a dead NPC near an occupied vehicle. */
        if(s->player.player.health>0&&!npc->retired&&npc->dead_pose&&npc->health<=0&&
           scene_jeep_gunner_checkpoint_dead_pair(s->seats,s->npcs,s->vehicle,j-1))return 1;
#ifndef RF_IMAGE_XBOX_NATIVE
        {const char *enabled=getenv("RF_REPLAY_WORLD_RESTORE_PROBE");
         if(enabled&&!strcmp(enabled,"1"))
             printf("WORLD_RESTORE_PLAYER_PAIR uid%u sphere%u/%u depth%.9g active%u follow%u health%.9g\n",
                 npc->uid,a,b,depth,npc->move.active,npc->move.follow,(double)npc->health);}
#endif
        /* Broad collision spheres can overlap during ordinary player/NPC
         * contact even before the NPC enters pursuit (L1S1 guard 8462).
         * Preserve only shallow live contact; an active pursuer may use the
         * same .75-unit allowance as an NPC/NPC pursuit pair. */
        if(s->player.player.health>0&&!npc->retired&&!npc->dead_pose&&npc->health>0&&
           (depth<=.5||(npc->move.active&&npc->move.follow==2&&depth<=.75)))return 1;
        return 0;
    }
    if(!i||!j)return 0;
    /* NPC/NPC pairs were already admitted (and counted) by the NPC stage's
     * ordinary-load overlap policy; this re-check must not be stricter. */
    (void)a;(void)b;(void)distance2;(void)radius;return 1;
}
/* Optional RFEN7 cache is admitted only with its exact staged attached or
 * independently simulated host. The latter requires the prior RFSV join.
 * Saved health/visibility govern restoration; current identity governs binding.
 * This adds no ground or world-clearance exemption. */
static int scene_world_player_point_host_valid_with_secondary(const scene_passive_vehicle_checkpoint_stage *stage,
    const scene_secondary_vehicle_checkpoint_stage *secondary,uint32_t index,uint32_t uid,const float velocity[3])
{
    const scene_passive_vehicle_saved *saved;const scene_passive_vehicle *owner;
    if(!stage||!velocity||stage->version!=2||index>=stage->count||
       index>=campaign_passive_vehicle_count||!stage->rows)return RF_FORMAT;
    saved=stage->rows+index;owner=campaign_passive_vehicles+index;
    if(!uid||uid==UINT32_MAX||saved->uid!=uid||owner->uid!=uid||
       !saved->loaded||!saved->has_damage||saved->destroyed||
       !isfinite(saved->health)||saved->health<=0||(saved->object_flags&(2u|0x4000u))||
       rf_object_registry_lookup(&campaign_registry,owner->handle)!=owner||
       owner->damage.state.effects.handle!=owner->handle)return RF_FORMAT;
    if(saved->attached){if(!owner->group_owned)return RF_FORMAT;}
    else if(scene_secondary_vehicle_checkpoint_support(secondary,uid,owner->handle))return RF_FORMAT;
    for(uint32_t i=0;i<3;i++)if(!isfinite(velocity[i])||fabsf(velocity[i])>10000.f)return RF_FORMAT;
    return RF_OK;
}
/* Existing attached-host callers retain their original narrower contract. */
static int scene_world_player_point_host_valid(const scene_passive_vehicle_checkpoint_stage *stage,
    uint32_t index,uint32_t uid,const float velocity[3])
{return scene_world_player_point_host_valid_with_secondary(stage,NULL,index,uid,velocity);}
/* A player saved while swimming has no floor. The saved position itself says so:
 * it is at or below the surface of its liquid room. The first swim update
 * (scene_player_swim) puts the restored player back into the swimming mode. */
static uint32_t scene_world_player_wet(scene_stream *s,const float position[3])
{
    rf_collision_room_location room;
    if(!s->collision||!s->liquid_rooms||rf_geometry_collision_world_locate(s->collision,position,&room)||
       room.room>=s->swim_room_count||!isfinite(s->liquid_rooms[room.room].depth))return 0;
    return position[1]<=s->liquid_rooms[room.room].minimum_y+s->liquid_rooms[room.room].depth;
}
static inline int scene_world_player_prepare_accounted(scene_stream *stream,const scene_world_restore_stage *world,
    uint32_t support_uid,const float *support_point_velocity,const scene_vehicle_checkpoint_record *vehicle,
    const scene_passive_vehicle_checkpoint_stage *passive,scene_world_player_stage *out,const rf_prepare_memory *memory)
{
    scene_world_player_stage s={0};rf_player_checkpoint_catalog catalog;scene_checkpoint_world_context context;
    scene_checkpoint_clutter_support prop_support={world,scene_actor_body.state.flags};
    rf_collision_room_location location;const rf_world_checkpoint_slice *v;uint32_t passive_index=UINT32_MAX;int status;
    if(!stream||!world||!world->npcs||!out||!scene_actor_body.allocated_bytes||!scene_actor_body.spheres.count)return RF_RANGE;
    if(support_point_velocity&&!support_uid)return RF_FORMAT;
    rf_scene_world_player_probe[0]=1;
    status=scene_checkpoint_player_catalog_mode(&catalog,1);if(status)return status;
    rf_scene_world_player_probe[0]=2;
    v=world->envelope.sections+RF_WORLD_PLAYER-1;status=rf_player_checkpoint_decode(v->data,v->bytes,&catalog,&s.player);if(status)return status;
    if(vehicle && vehicle->value.vehicle.player_occupied){
        status=rf_player_checkpoint_seated_profile_validate(&s.player,&catalog,vehicle->profile,
            scene_vehicle_checkpoint_typed(vehicle));
        if(status)return status;
    }else{status=rf_player_checkpoint_validate(&s.player,&catalog,s.basis,s.eye);if(status)return status;}
    rf_scene_world_player_probe[0]=3;
    v=world->envelope.sections+RF_WORLD_WEAPON_MODES-1;
    status=rf_weapon_modes_checkpoint_decode(v->data,v->bytes,scene_weapon_modes_checkpoint_catalog(v->data,v->bytes),&s.modes);if(status)return status;
    rf_scene_world_player_probe[0]=4;
    status=scene_weapon_modes_checkpoint_prepare(stream,&s.player.player,&s.modes);if(status)return status;
    if(vehicle && vehicle->value.vehicle.player_occupied){
        if(support_uid)return RF_FORMAT;
        status=scene_vehicle_checkpoint_player_placement_accounted(stream,vehicle,&s.player,&s.placement,&s.seat_scratch,memory);if(status)return status;
        memcpy(s.basis,s.placement.basis,36);memcpy(s.eye,s.placement.basis,36);
    }else scene_checkpoint_placement(stream,&s.player,s.basis,&s.placement);
    context=world->world;
    context.allow_no_contact=!support_uid&&!(vehicle&&vehicle->value.vehicle.player_occupied)&&
        scene_world_player_wet(stream,s.player.position);context.authored_position=NULL;context.authored_basis=NULL;
    /* Static prop support does not persist an owner handle. Candidate RFPC
     * visibility/retirement controls the floor, while all clearance guards and
     * the exact authored mover/vehicle support paths remain unchanged. */
    context.static_support=NULL;context.static_support_context=NULL;
    if(!support_uid&&!(vehicle&&vehicle->value.vehicle.player_occupied)){
        context.static_support=scene_checkpoint_clutter_compose;context.static_support_context=&prop_support;
    }
    context.player_route_contact=1;
    context.authored_props=NULL;context.authored_static_unchanged=0;
    context.spawn_shell_uid=0;context.spawn_shell_position=stream->world_checkpoint_level?
        stream->world_checkpoint_level->player_position:NULL;context.support_uid=support_uid;
    context.spawn_basis=stream->world_checkpoint_level?stream->world_checkpoint_level->player_orientation[0]:NULL;
    if(world->world.authored_static_unchanged){
        context.authored_static_unchanged=1;context.authored_props=world->authored_prop_views;
    }
    if(stream->world_checkpoint_level&&
       ((scene_npc_checkpoint_level_equal(world->envelope.level,"L18S1.rfl")&&
         scene_npc_checkpoint_level_equal(campaign_current_level,"L18S1.rfl"))||
        (scene_npc_checkpoint_level_equal(world->envelope.level,"L17S4.rfl")&&
         scene_npc_checkpoint_level_equal(campaign_current_level,"L17S4.rfl")))&&
       !world->envelope.sections[RF_WORLD_DESTRUCTION-1].bytes){
        context.authored_static_unchanged=1;context.authored_props=world->authored_prop_views;
        context.spawn_shell_uid=scene_npc_checkpoint_level_equal(campaign_current_level,"L18S1.rfl")?10469:13627;
        context.spawn_shell_position=stream->world_checkpoint_level->player_position;
    }
    context.dt=scene_step_seconds;context.class_speed=rf_scene_actor_movement_values.speed;
    rf_scene_world_player_probe[0]=5;
    status=rf_geometry_collision_world_locate(context.world,s.player.position,&location);if(status)return status;
    rf_scene_world_player_probe[1]=location.room;
    if(location.room==UINT32_MAX||location.room>=context.world->room_count)return RF_NOT_FOUND;
    context.reference_room=location.room;
    if(vehicle && vehicle->value.vehicle.player_occupied){
        s.placement.world=context.world;s.placement.replaced_room=location.room;
        status=rf_checkpoint_world_placement_check(&s.placement,NULL);if(status)return status;
        s.room.room=location.room;
        memcpy(s.room.query_position,s.player.position,12);
    }else{rf_scene_world_player_probe[0]=6;
        if(support_uid)for(uint32_t i=0;i<campaign_passive_vehicle_count;i++)
            if(campaign_passive_vehicles[i].uid==support_uid){passive_index=i;break;}
        if(support_point_velocity){
            status=scene_world_player_point_host_valid_with_secondary(passive,world->secondary,
                passive_index,support_uid,support_point_velocity);if(status)return status;
        }else if(passive_index!=UINT32_MAX){
            /* New independent support always writes RFEN7, including pure
             * translation. Absence cannot silently replace its cache by zero. */
            status=scene_secondary_vehicle_checkpoint_support(world->secondary,support_uid,
                campaign_passive_vehicles[passive_index].handle);
            if(!status)return RF_FORMAT;if(status!=RF_NOT_FOUND)return status;
        }
        status=passive_index!=UINT32_MAX?
            scene_world_passive_support_place(stream,&context,&s.placement,passive,
                passive_index,campaign_player_object.handle,(uint32_t)campaign_player_view.linked_handle,&s.room,&s.support):
            scene_checkpoint_world_place(&context,&s.placement,&s.room,&s.support);
        /* A player saved mid-jump or against geometry may not fit exactly:
         * accept no floor contact, then nudge up, then take the saved spot
         * unchecked; physics settles the body on the first steps. */
        if(status==RF_NOT_FOUND&&passive_index==UINT32_MAX&&!support_uid){
            static const float lift[4]={.125f,.25f,.5f,1.f};
            scene_checkpoint_world_context loose=context;loose.allow_no_contact=1;
            status=scene_checkpoint_world_place(&loose,&s.placement,&s.room,&s.support);
            for(uint32_t k=0;status==RF_NOT_FOUND&&k<4;k++){
                float at[3]={s.player.position[0],s.player.position[1]+lift[k],s.player.position[2]};
                status=scene_world_restore_fit_at(&loose,&s.placement,at,&s.room,&s.support);
                if(!status){memcpy(s.player.position,at,12);memcpy(s.placement.position,at,12);}
            }
            if(status==RF_NOT_FOUND)status=scene_world_restore_accept_at(&loose,s.player.position,location.room+1,&s.room,&s.support);
            if(!status)++rf_scene_world_player_probe[2];
        }
        if(status)return status;}
    if(support_uid&&passive_index==UINT32_MAX){
        uint32_t i,found=0;
        for(i=0;i<context.movers->count;i++)if((uint32_t)context.movers->uids[i]==support_uid &&
            context.movers->views[i].object_id==s.support.handle){
            memcpy(s.support_velocity,context.movers->poses[i].velocity,12);++found;
        }
        if(found!=1)return RF_FORMAT;
    }
    if(support_point_velocity){
        if(passive_index==UINT32_MAX||s.support.handle!=campaign_passive_vehicles[passive_index].handle)return RF_FORMAT;
        memcpy(s.support_velocity,support_point_velocity,12);
    }
    rf_scene_world_player_probe[0]=7;
    s.npcs=world->npcs;s.seats=world->seats;s.vehicle=vehicle;
    status=scene_npc_checkpoint_pair_fit_allowed(s.npcs->count+1,scene_world_player_pair,
        &s,scene_world_player_npc_overlap_allowed);if(status)return status;
    rf_scene_world_player_probe[0]=8;
    s.body=scene_actor_body.state;memcpy(s.body.position,s.player.position,12);memcpy(s.body.next_position,s.player.position,12);
    memcpy(s.body.orientation,s.basis,36);memcpy(s.body.next_orientation,s.basis,36);memcpy(s.body.velocity,s.player.velocity,12);
    status=rf_physics_spheres_bounds(scene_actor_body.spheres.items,scene_actor_body.spheres.count,s.body.position,&s.body.bounds);if(status)return status;
    status=rf_physics_tensor_world(s.body.local_tensor,s.basis,s.body.world_tensor);if(status)return status;
    *out=s;
    if(vehicle && vehicle->value.vehicle.player_occupied && out->placement.spheres==&s.seat_scratch)
        out->placement.spheres=&out->seat_scratch;
    return RF_OK;
}
static inline int scene_world_player_prepare(scene_stream *stream,const scene_world_restore_stage *world,
    uint32_t support_uid,const float *support_point_velocity,const scene_vehicle_checkpoint_record *vehicle,
    const scene_passive_vehicle_checkpoint_stage *passive,scene_world_player_stage *out)
{return scene_world_player_prepare_accounted(stream,world,support_uid,support_point_velocity,vehicle,passive,out,NULL);}
#include "scene_medic_flight_player_checkpoint.inc"
#endif
