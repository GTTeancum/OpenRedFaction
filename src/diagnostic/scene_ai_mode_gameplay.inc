#ifndef RF_SCENE_AI_MODE_GAMEPLAY_INCLUDED
#define RF_SCENE_AI_MODE_GAMEPLAY_INCLUDED
/* Runtime labels corroborated by reference/dashfaction/game_patch/rf/ai.h;
 * event34 translates authored0..5 to1,2,4,5,11,-1 in event.c. Port scheduler
 * policy below implements catatonic, waiting/default and motion awareness.
 * Waypoints4 resumes only an existing event or qualified actor-default path;
 * no implicit destination is invented. Collecting5 remains unsupported. Turret13 cleanup and
 * linked vehicle occupants remain deferred. Requires owner.ai_mode field. */
/* applied, catatonic applied, last scheduler mode, last registered mode */
uint32_t rf_scene_ai_mode_publication[4];
static uint32_t campaign_enemy_mode_admits(const campaign_npc_body *owner,
    uint32_t target_moving,uint32_t gunshot)
{
    int32_t action=owner->ai_mode.action_280;
    /* Waypoint orders keep scanning (4059f0 -> 403a80). Goto_Player does not:
     * mode 10 (404dc0) only tests its own arrival, and is no listener. */
    if(owner->script_move.active && owner->script_move.follow==1 && !owner->combat_alert &&
       !owner->combat_scripted && !rf_scene_mp[0])return 0;
    if(action==14)return 0; /* Dedicated medic scheduler, including idle speech/clip ownership. */
    if(action==1)return 0; /* Catatonic remains inert even when shot/noise alerts it. */
    if(action==11 && !owner->combat_alert && !owner->combat_scripted)
        return !gunshot && target_moving; /* First pass motion-only acquisition. */
    return 1;
}
static int campaign_ai_mode_apply(campaign_npc_body *owner,int32_t action,int32_t now)
{
    rf_entity_ai_transition_state next;uint32_t node=0,j;int status;
    if(!owner || now<0 || now>RF_TIMER_PERIOD)return RF_RANGE;
    if(action!=1 && action!=2 && action!=4 && action!=11 && action!=-1)return RF_NOT_FOUND;
    if(scene_medic_flight_command_overlap(owner)&&action!=1&&action!=2)return RF_NOT_FOUND;
    if(owner->ai_mode.action_280==13 || owner->view.linked_handle!=-1) {
        if(!scene_npc_seat_attached(owner->registration.handle)||action==4)return RF_NOT_FOUND;
    }
    if(action==4) {
        if(!owner->script_move.path.indices || !owner->script_move.path.count ||
           owner->script_move.path_index>=owner->script_move.path.count ||
           !campaign_navigation.nodes)return RF_NOT_FOUND;
        node=rf_level_waypoint_node(&owner->script_move.path,owner->script_move.path_index);
        if(node>=campaign_navigation.count)return RF_NOT_FOUND;
        for(j=0;j<3;j++)if(!isfinite(campaign_navigation.nodes[node].candidate.position[j]))return RF_RANGE;
    }
    next=owner->ai_mode;
    status=rf_entity_ai_set_action(&next,action,UINT32_MAX,UINT32_MAX,(float)now,0,0);if(status)return status;
    status=scene_guard_retreat_cancel(owner,now,SCENE_GUARD_CANCEL_RESTORE_ORDINARY);if(status)return status;
    scene_pursuit_token_invalidate_owner(owner); /* accepted mode publication suffix */
    scene_ai_drone_smash_cancel_source(owner->registration.handle);
    campaign_pursuit_stop(owner);
    owner->combat_scripted=owner->combat_target=owner->combat_alert=0;scene_blind_clear(owner);
    owner->combat_burst_remaining=owner->combat_due=owner->combat_navigation_due=0;
    if(action==1){owner->script_move.active=0;owner->script_move.stop=1;owner->navigation.retained.count=0;}
    if(action==4) {
        owner->script_move.active=1;owner->script_move.stop=0;owner->script_move.follow=0;
        owner->script_move.route_index=1;owner->script_move.retry=0;owner->navigation.retained.count=0;
        memcpy(owner->script_move.target,campaign_navigation.nodes[node].candidate.position,12);
    }
    if(owner->medic.pending){owner->medic.pending=0;}
    owner->ai_mode=next;
    /* Both fields represent original entity+520 (AI-relative+280). Keep
     * animation, pain and death consumers in sync with combat scheduling. */
    owner->view.action_520=next.action_280;
    scene_npc_sleep_mode(owner,action==1);
    ++rf_scene_ai_mode_publication[0];rf_scene_ai_mode_publication[1]+=next.action_280==1;
    rf_scene_ai_mode_publication[2]=(uint32_t)next.action_280;
    rf_scene_ai_mode_publication[3]=(uint32_t)owner->view.action_520;
    return RF_OK;
}
static int campaign_set_ai_mode_live(void *context,uint32_t handle,int32_t action,int32_t now)
{
    uint32_t i;(void)context;
    if(now<0 || now>RF_TIMER_PERIOD)return RF_RANGE;
    for(i=0;i<campaign_npc_body_count;i++) {
        campaign_npc_body *owner=campaign_npc_bodies+i;
        if(owner->registration.handle!=handle || !owner->registration.view ||
           rf_object_registry_lookup(&campaign_registry,handle)!=&owner->registration)continue;
        if(owner->damage.effects.health<=0 || (owner->view.flags_810&1))return RF_NOT_FOUND;
        return campaign_ai_mode_apply(owner,action,now);
    }
    return RF_NOT_FOUND;
}
#endif
