#ifndef RF_SCENE_VEHICLE_CRUSH_INC
#define RF_SCENE_VEHICLE_CRUSH_INC
/* RF.exe 427550 -> 41a000: when a "crusher" class (Driller, APC, Jeep and
 * Fighter; not the submarine) touches a flesh body while its squared speed is
 * over one half, 429790 deals 1,000,000 of damage type 9 with the victim's
 * squash sound, and the contact is dropped, so the hull drives straight on.
 * The step only collects victims; damage waits for the step to finish, since
 * a death changes the very bodies being swept. */
#define SCENE_VEHICLE_CRUSH_MAX 8u
static uint32_t scene_vehicle_crush_handles[SCENE_VEHICLE_CRUSH_MAX],scene_vehicle_crush_count;
uint32_t rf_scene_vehicle_crush[6]; /* collected, killed, last victim UID, last hull handle, last frame, status */
static uint32_t scene_vehicle_crush_pending(uint32_t handle)
{
    for(uint32_t i=0;i<scene_vehicle_crush_count;i++)if(scene_vehicle_crush_handles[i]==handle)return 1;
    return 0;
}
static int scene_vehicle_crush_collect(const scene_vehicle_collision *c,const rf_vehicle_rigid_state *state,const float next[3])
{
    rf_collision_body_query query;uint32_t i,k;float speed=0;int status;
    if(!c->crusher)return RF_OK;
    for(k=0;k<3;k++)speed+=state->velocity[k]*state->velocity[k];
    if(!(speed>.5f))return RF_OK;
    scene_vehicle_collision_body(c,state->position,next,state->orientation,&query);
    {   /* the player on foot */
        rf_geometry_body_hit hit={0};uint32_t found=0,handle=campaign_player_object.handle;float gap=0,d,reach=c->radius+scene_actor_body.state.bounds.radius+1.f;
        for(k=0;k<3;k++){d=scene_actor_body.state.position[k]-state->position[k];gap+=d*d;}
        if(campaign_player_object.view&&scene_actor_body.allocated_bytes&&gap<reach*reach&&campaign_player_damage.state.effects.health>0&&
           campaign_player_view.linked_handle==-1&&!(campaign_player_view.flags_7c&(2u|0x4000u))&&handle!=c->crusher&&
           !scene_vehicle_crush_pending(handle)&&!scene_secondary_vehicle_rider(c->crusher,handle)&&scene_vehicle_crush_count<SCENE_VEHICLE_CRUSH_MAX){
            status=scene_vehicle_wreck_actor_sweep(&scene_actor_body,handle,c->crusher,&query,&hit,&found);if(status)return status;
            if(found){scene_vehicle_crush_handles[scene_vehicle_crush_count++]=handle;++rf_scene_vehicle_crush[0];rf_scene_vehicle_crush[3]=c->crusher;}
        }
    }
    for(i=0;i<campaign_npc_body_count&&scene_vehicle_crush_count<SCENE_VEHICLE_CRUSH_MAX;i++){
        const campaign_npc_body *o=campaign_npc_bodies+i;rf_geometry_body_hit hit={0};uint32_t found=0,handle;
        float reach,d,gap=0;
        if(!scene_vehicle_entry_npc_live(o)||o->collision_material!=3||o->view.linked_handle!=-1)continue;
        handle=o->registration.handle;
        if(scene_vehicle_crush_pending(handle)||scene_npc_seat_related(handle,c->crusher)||
           scene_secondary_vehicle_rider(c->crusher,handle))continue;
        reach=c->radius+o->body.state.bounds.radius+1.f;
        for(k=0;k<3;k++){d=o->body.state.position[k]-state->position[k];gap+=d*d;}
        if(!(gap<reach*reach))continue;
        status=scene_vehicle_wreck_actor_sweep(&o->body,handle,c->crusher,&query,&hit,&found);if(status)return status;
        if(!found)continue;
        scene_vehicle_crush_handles[scene_vehicle_crush_count++]=handle;
        ++rf_scene_vehicle_crush[0];rf_scene_vehicle_crush[3]=c->crusher;
    }
    return RF_OK;
}
static int scene_vehicle_crush_flush(uint32_t frame)
{
    uint32_t count=scene_vehicle_crush_count,i,j,entered,clock_bits;float seconds=(float)frame/60;int status=RF_OK;
    combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60),0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
        combat_random,combat_notify,combat_playing,combat_play,&feedback};
    static rf_random_state random={1};rf_scene_npc_contact_destroy_services services;
    scene_vehicle_crush_count=0;memcpy(&clock_bits,&seconds,4);
    services=(rf_scene_npc_contact_destroy_services){&effects,&random,1,clock_bits};
    for(i=0;i<count&&!status;i++)if(scene_vehicle_crush_handles[i]==campaign_player_object.handle) {
        if(!(campaign_player_damage.state.effects.health>0))continue;
        status=rf_scene_npc_contact_destroy(scene_vehicle_crush_handles[i],&services);if(!status)status=feedback.status;
        if(!status&&!(campaign_player_damage.state.effects.health>0)){++rf_scene_vehicle_crush[1];rf_scene_vehicle_crush[4]=frame;}
    } else for(j=0;j<campaign_npc_body_count;j++){
        campaign_npc_body *o=campaign_npc_bodies+j;
        if(o->registration.handle!=scene_vehicle_crush_handles[i]||!scene_vehicle_entry_npc_live(o))continue;
        if(o->damage.effects.health<=0)break;
        status=rf_scene_npc_contact_destroy(o->registration.handle,&services);if(!status)status=feedback.status;
        if(!status&&o->damage.effects.health<=0){
            entered=0;status=rf_scene_npc_death_entry(o->registration.handle,&entered);
            if(!status&&entered){
                ++rf_scene_vehicle_crush[1];rf_scene_vehicle_crush[2]=campaign_seeds.records.items[j].record.uid;
                rf_scene_vehicle_crush[4]=frame;status=combat_death_start(j);
            }
        }
        break;
    }
    if(status)rf_scene_vehicle_crush[5]=(uint32_t)status;
    return status;
}
#endif
