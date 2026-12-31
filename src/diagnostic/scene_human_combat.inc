/* Two-player split screen, stage 5 (docs/SPLIT-SCREEN-2P.md): one human
 * hurting the other. Each human's shots, throws and flying projectiles run in
 * its own pass with it live, so the victim here is always the parked human;
 * the damage service (campaign_player_damage_apply) makes it live for the
 * request and restores the shooter. One player: scene_human_other is 0. */
uint32_t rf_scene_human_hits[4]; /* direct hits, blast hits, last amount bits, last source */
static void scene_mp_round_count(uint32_t source,uint32_t hit);
static int scene_human_other(scene_human_ref *out)
{return scene_player2_live && scene_human_get(rf_scene_player_context[0]&1u?0:1,out) && out->health>0;}
static const rf_physics_body *scene_human_other_body(void)
{return (const rf_physics_body *)scene_player_other(&scene_actor_body);}
/* One damage request on the parked human, with the hit marker for the live
 * one when it fired. */
static int scene_human_other_damage(uint32_t frame,float amount,int32_t kind,uint32_t source,float *applied)
{
    scene_human_ref other;uint32_t bits;float seconds=(float)frame/60,result=0;int status;
    int32_t now=(int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD);
    combat_feedback feedback={now,0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
        combat_random,combat_notify,combat_playing,combat_play,&feedback};
    rf_damage_request request={amount,source,kind,0,UINT32_MAX,0};
    if(applied)*applied=0;
    if(amount<=0 || !scene_human_other(&other))return RF_OK;
    memcpy(&bits,&seconds,4);
    status=rf_scene_player_damage_audio(other.handle,&request,1,bits,now,&combat_pain_random,&effects,&result);
    if(!status)status=feedback.status;if(status)return status;
    if(result>0){memcpy(rf_scene_human_hits+2,&result,4);rf_scene_human_hits[3]=source;
        if(source==campaign_player_object.handle)combat_hit_frame=frame;}
    if(applied)*applied=result;
    return RF_OK;
}
/* Is the parked human the first thing on start..start+delta*limit? Bots,
 * props and walls in front refuse it, and the caller's own path handles them. */
static int scene_human_ray_first(scene_stream *stream,const float start[3],const float delta[3],
    float limit,float *fraction,uint32_t *first)
{
    scene_human_ref other;float nearest,at;uint32_t i,prop,blocked;int status;*first=0;
    if(!scene_human_other(&other) || !combat_body(start,delta,scene_human_other_body(),limit,&nearest) || nearest>limit)return RF_OK;
    for(i=0;i<campaign_npc_body_count;i++) {
        const campaign_npc_body *npc=campaign_npc_bodies+i;
        if(!npc->registration.view || (npc->object_flags&(2|0x4000)) || !npc->body.allocated_bytes ||
           npc->damage.effects.health<=0 || (npc->view.flags_810&1))continue;
        if(combat_body(start,delta,&npc->body,nearest,&at) && at<nearest)return RF_OK;
    }
    status=campaign_clutter_firearm_select(start,delta,nearest,&prop,&at);if(status)return status;
    if(prop!=UINT32_MAX)return RF_OK;
    status=combat_shot_obstructed(stream,start,delta,nearest,&blocked);if(status)return status;
    if(!blocked){*fraction=nearest;*first=1;}
    return RF_OK;
}
/* A bullet, blade or baton on this step's stretch of its path; *hit when it
 * struck the parked human first and is spent. */
static int scene_human_ray_damage(scene_stream *stream,uint32_t frame,const float start[3],const float delta[3],
    float limit,float amount,int32_t kind,uint32_t source,uint32_t *hit)
{
    float fraction,applied;int status=scene_human_ray_first(stream,start,delta,limit,&fraction,hit);
    if(status || !*hit)return status;
    ++rf_scene_human_hits[0];scene_mp_round_count(source,1);
    scene_hurt_by_shot(delta);
    return scene_human_other_damage(frame,amount,kind,source,&applied);
}
/* Rail round: pierces everything, one hit per body. */
static int scene_human_rail_damage(uint32_t frame,const float start[3],const float delta[3],float amount,
    int32_t kind,uint32_t source,uint32_t *struck)
{
    scene_human_ref other;float fraction,applied;*struck=0;
    if(!scene_human_other(&other) || !combat_body(start,delta,scene_human_other_body(),1,&fraction))return RF_OK;
    *struck=other.handle;++rf_scene_human_hits[0];scene_mp_round_count(source,1);
    scene_hurt_by_shot(delta);
    return scene_human_other_damage(frame,amount,kind,source,&applied);
}
/* Whose pass is running: projectiles in the shared pools fly in the pass of
 * the human that launched them, so that human is live for their hits. */
static uint32_t scene_pass_human(void){return !scene_follow_primary && scene_player2_live?1u:0u;}
