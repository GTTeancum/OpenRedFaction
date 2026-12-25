#ifndef RF_SCENE_ROBOT_BLIND_INCLUDED
#define RF_SCENE_ROBOT_BLIND_INCLUDED
/* 405af0 (and 406cc0 for fighters) drops the target of EVERY thinking entity,
 * not only soldiers, once it has been out of sight for the class's "$Blind
 * Pursuit Time" (718): Meca Turret 5 s, Drone 20 s, mutants and reepers 30 s,
 * Tankbot 120 s. scene_blind_pursuit.inc owns humanoids on foot; this covers
 * the rest. Drivable vehicles keep scene_vehicle_ai.inc. The clock is not
 * saved: a load restarts the grace period.
 * Include after scene_ai_sight_rules.inc. */
static struct {uint32_t handle,target,seen;} scene_robot_blind[256];
uint32_t rf_scene_robot_blind[4]; /* targets dropped, last UID, last class seconds, clocks started */
static int scene_robot_blind_tick(scene_stream *s,uint32_t slot,uint32_t frame,const float player_eye[3])
{
    campaign_npc_body *o=campaign_npc_bodies+slot;uint32_t target,seconds,cls,blocked=1,other,i,j,handle=o->registration.handle;
    const float *points[2];float ray[3];int status;
    if(rf_scene_mp[0]||slot>=256||slot>=campaign_seeds.records.count)return RF_OK;
    cls=campaign_seeds.items[slot].class_index;seconds=cls<640?scene_blind_others[cls]:0;
    target=scene_blind_target_handle(o);
    if(!seconds||o->blind.present||!target||target==UINT32_MAX||!o->registration.view||o->damage.effects.health<=0){
        scene_robot_blind[slot].handle=0;return RF_OK;}
    if(scene_robot_blind[slot].handle!=handle||scene_robot_blind[slot].target!=target||frame<scene_robot_blind[slot].seen){
        scene_robot_blind[slot].handle=handle;scene_robot_blind[slot].target=target;scene_robot_blind[slot].seen=frame;
        ++rf_scene_robot_blind[3];return RF_OK;
    }
    /* Time only runs in the attack mode with the mind awake. */
    if((o->object_flags&(2u|0x4000u))||campaign_npc_ai_suppressed(o)||o->script_animation.freeze||o->ai_mode.action_280==1||
       scene_npc_seat_attached(handle)||scene_turret_operator_suppresses(handle)||scene_turret_generated_activation_suppresses(handle)||
       scene_cutscene_frozen()){++scene_robot_blind[slot].seen;return RF_OK;}
    if((frame+slot)%30==0) { /* 402180: the target's body, then its eyes */
        points[0]=points[1]=NULL;
        if(target==campaign_player_object.handle){points[0]=scene_actor_body.state.position;points[1]=player_eye;}
        else if(scene_blind_target_slot(target,&other)&&!(campaign_npc_bodies[other].object_flags&(2u|0x4000u))){
            points[0]=campaign_npc_bodies[other].body.state.position;points[1]=campaign_npc_bodies[other].eye_position;}
        else if(!scene_blind_target_slot(target,&other)){scene_robot_blind[slot].seen=frame;return RF_OK;} /* vehicle: own rules */
        for(i=0;i<2&&points[i]&&blocked;i++){
            for(j=0;j<3;j++)ray[j]=points[i][j]-o->eye_position[j];
            status=combat_obstructed(s,o->eye_position,ray,&blocked);if(status)return status;
        }
        if(!blocked)scene_robot_blind[slot].seen=frame;
    }
    if(frame-scene_robot_blind[slot].seen<=seconds*60||scene_blind_paid(handle)||
       ((o->ai_mode.flags_530|o->view.flags_7d0|o->firing.flags_7d0)&0x80u))return RF_OK;
    scene_pursuit_token_invalidate_owner(o);scene_ai_drone_smash_cancel_source(handle);
    if(o->script_move.active&&o->script_move.follow==2)campaign_pursuit_stop(o);
    o->combat_target=o->combat_alert=o->combat_scripted=0;
    o->combat_burst_remaining=o->combat_due=o->combat_navigation_due=0;scene_robot_blind[slot].handle=0;
    ++rf_scene_robot_blind[0];rf_scene_robot_blind[1]=campaign_seeds.records.items[slot].record.uid;rf_scene_robot_blind[2]=seconds;
    return scene_patrol_return(o,scene_patrol_now(frame));
}
#endif
