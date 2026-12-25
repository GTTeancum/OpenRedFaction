#ifndef RF_SCENE_CORPSE_CARRY_INCLUDED
#define RF_SCENE_CORPSE_CARRY_INCLUDED
/* Player body carrying, reconstructed from the original Use handler 4a1660.
 *  - 4a1660: while carrying (entity+0x75c != -1) any Use drops (409a90) before
 *    any other target is considered; a refused drop plays the fail sound and
 *    still consumes the press.
 *  - 4897d0 corpse loop (single player only, 6fc4d8 == 0): candidate point is
 *    the corpse follow point (48ac70) or its origin; approximate distance
 *    < 2.5 (589480), facing dot > 0.85 (double 589820); score distance/dot
 *    competes with every other Use target.
 *  - 4a1660 case 0, type 7: LOS eye->corpse (498e80) blocked returns
 *    unconsumed; otherwise 409760.
 *  - 409760: human corpse only (class flag 0x20000), not already carrying;
 *    hides the corpse (48a570 sets object 0x4000), holsters the weapon (428f00)
 *    and stores the handle.
 *  - 409d80 drop check: ray from the player origin along the facing for
 *    2*class radius + 0.6 (58946c) must be clear, and no clutter of class flag
 *    4 may sit in front within that reach.
 *  - 409a90: corpse placed at origin + facing*1.5 (0x3fc00000), y + 0.5
 *    (5893c0), physics enabled (29c|=0x20) so it falls; drop motion (+0x2bc)
 *    restarted, 0x4000 cleared, the handle cleared and the weapon drawn again
 *    (428e90).
 * Port differences, labelled: the corpse is snapped to the floor under the
 * drop point (our corpses do not simulate a fall); the class radius is the
 * corpse's own sphere radius; the clutter-in-front test is not reproduced.
 * Sounds: 409760 plays flat global 0x20, 4a1739 flat global 2 (505560). */
static void scene_corpse_carry_sound(int32_t sample)
{(void)campaign_sound_start(sample,scene_actor_body.state.position,1,0,0,0);}
static void scene_corpse_carry_holster(scene_stream *s,uint32_t holstered)
{
    if(!!scene_player_weapon_holstered()==!!holstered)return;
    scene_player_holster_set(holstered);
    scene_scope_owner_reset(0);scene_scanner_enabled=0;
    scene_weapon_empty_audio_forget();scene_machine_pistol_audio_close();scene_hmg_audio_close();
    scene_rifle_audio_stop(scene_actor_body.state.position);scene_weapon_loop_audio_close();
    if(s){s->player_pose_frame=0;s->player_slot=UINT32_MAX;s->player_shots=rf_scene_combat[0];s->player_reload=0;}
}
/* Lowest point of the player's collision spheres, for the floor offset. */
static float scene_corpse_carry_player_foot(void)
{
    const rf_physics_body_state *st=&scene_actor_body.state;float low=st->position[1];
    for(uint32_t i=0;scene_actor_body.spheres.items&&i<scene_actor_body.spheres.count;i++){
        const rf_physics_sphere *p=scene_actor_body.spheres.items+i;
        float y=st->position[1]+p->center[0]*st->orientation[1]+p->center[1]*st->orientation[4]+
            p->center[2]*st->orientation[7]-p->radius;
        if(y<low)low=y;
    }
    return low;
}
/* Flattened player facing (409a90 builds it from the entity orientation). */
static int scene_corpse_carry_facing(const float forward[3],float out[3])
{
    float length;out[0]=forward[0];out[1]=0;out[2]=forward[2];
    length=sqrtf(out[0]*out[0]+out[2]*out[2]);
    if(!isfinite(length)||length<1e-4f)return 0;
    out[0]/=length;out[2]/=length;return 1;
}
/* 409a90; check!=0 runs 409d80 first. Returns 1 when the corpse was dropped. */
static uint32_t scene_corpse_carry_drop(scene_stream *s,const float forward[3],uint32_t check)
{
    rf_corpse_owned *o=scene_corpse_carried();rf_corpse *c;rf_geometry_world_hit hit;
    float facing[3]={0,0,1},point[3],delta[3],pending[3]={0},offset;uint32_t matched=0,slot,i;
    const float *origin=scene_actor_body.state.position;
    if(!o)return 0;c=&o->corpse;
    if(forward&&!scene_corpse_carry_facing(forward,facing)){facing[0]=0;facing[2]=1;}
    if(check&&campaign_alpha_world){
        float reach=2.f*(isfinite(c->physics_radius)?c->physics_radius:.5f)+.6f;
        for(i=0;i<3;i++)delta[i]=facing[i]*reach;
        if(!rf_geometry_collision_world_ray(campaign_alpha_world,0x460,origin,delta,1,&hit,&matched)&&matched){
            ++rf_scene_corpse_carry[2];return 0;
        }
    }
    for(i=0;i<3;i++)point[i]=origin[i]+facing[i]*1.5f;
    /* Floor snap in place of the original fall: keep the player's centre-to-
     * foot offset above the floor found under the drop point. */
    offset=origin[1]-scene_corpse_carry_player_foot();
    if(campaign_alpha_world){
        float down[3]={0,-20.f,0},start[3]={point[0],origin[1]+.5f,point[2]};matched=0;
        if(!rf_geometry_collision_world_ray(campaign_alpha_world,0x460,start,down,1,&hit,&matched)&&matched&&
           isfinite(hit.hit.point[1]))point[1]=hit.hit.point[1]+offset;
    }
    for(i=0;i<3;i++)if(!isfinite(point[i]))return 0;
    memcpy(c->update.position,point,12);memcpy(o->body.state.position,point,12);
    slot=c->update.model?c->update.model-1:UINT32_MAX;
    if(slot<campaign_model_owner_count){
        extern rf_entity_room_state rf_scene_actor_room_state;
        memcpy(campaign_model_owners[slot].position,point,12);
        campaign_model_owners[slot].room=rf_scene_actor_room_state.room?rf_scene_actor_room_state.room-1:UINT32_MAX;
    }
    c->update.fade.object_flags_7c&=~0x4000u;
    if(c->drop_motion>=0&&!rf_scene_corpse_play(c,c->drop_motion))c->update.motion_2b8=c->drop_motion;
    rf_scene_corpse_carry[7]=(uint32_t)rf_scene_corpse_evaluate(c,pending);
    if(!rf_scene_corpse_carry[7])rf_scene_corpse_carry[7]=(uint32_t)rf_scene_corpse_pose(o);
    scene_corpse_carry_slot=-1;scene_corpse_carry_handle=0;
    if(campaign_player_damage.state.effects.health>0)scene_corpse_carry_holster(s,0);
    ++rf_scene_corpse_carry[check?1:3];return 1;
}
/* 409760. */
static uint32_t scene_corpse_carry_pickup(scene_stream *s,uint32_t slot)
{
    rf_corpse_owned *o;uint32_t cls;
    if(scene_corpse_carried()||slot>=RF_CORPSE_CAPACITY||!(campaign_live_corpses.pool.active_mask&(1u<<slot)))return 0;
    o=campaign_live_corpses.slots+slot;cls=o->corpse.class_index;
    if(cls>=campaign_seeds.class_count||!(campaign_seeds.classes[cls].physics.flags&0x20000u)){++rf_scene_corpse_carry[5];return 0;}
    o->corpse.update.fade.object_flags_7c|=0x4000u;
    scene_corpse_carry_slot=(int32_t)slot;scene_corpse_carry_handle=o->corpse.deletion.handle;
    scene_corpse_carry_holster(s,1);scene_corpse_carry_sound(0x20);
    ++rf_scene_corpse_carry[0];return 1;
}
/* Per-frame upkeep: keep the weapon holstered while carrying and drop the
 * body where the player dies (42cd60 clears entity+0x75c on death). */
static void scene_corpse_carry_tick(void)
{
    rf_corpse_owned *o=scene_corpse_carried();
    if(!o)return;
    o->corpse.update.fade.object_flags_7c|=0x4000u;
    if(campaign_player_damage.state.effects.health<=0){(void)scene_corpse_carry_drop(NULL,NULL,0);return;}
    if(!scene_player_weapon_holstered())scene_player_holster_set(1);
}
/* 42cd60: the carried body is deleted, not put down, and the hands are free. */
static void scene_corpse_carry_remove(void)
{
    rf_corpse_owned *o=scene_corpse_carried();
    if(!o)return;
    o->corpse.update.fade.object_flags_7c|=2u;
    scene_corpse_carry_slot=-1;scene_corpse_carry_handle=0;
    if(campaign_player_damage.state.effects.health>0)scene_corpse_carry_holster(NULL,0);
    ++rf_scene_cutscene_rules[3];
}
/* Use-press handling. Called from scene_use_prepare once the eye pose is
 * known. Returns 1 when the press was handled here. */
static int scene_corpse_carry_use(scene_stream *s,const float eye[3],const float forward[3],float *best,uint32_t *handled)
{
    uint32_t pick=UINT32_MAX,i,blocked=0;int status;
    *handled=0;
    if(scene_corpse_carried()){
        scene_use_claim();
        if(!scene_corpse_carry_drop(s,forward,1))scene_corpse_carry_sound(2);
        scene_use_edge.selected=UINT32_MAX;scene_use_edge.kind=0;*handled=1;return RF_OK;
    }
    if(rf_scene_mp[0])return RF_OK;
    for(i=0;i<RF_CORPSE_CAPACITY;i++)if(campaign_live_corpses.pool.active_mask&(1u<<i)){
        const rf_corpse_owned *o=campaign_live_corpses.slots+i;const rf_corpse *c=&o->corpse;
        float delta[3],length=0,dot=0,distance,score;
        if(o->construction!=RF_CORPSE_CONSTRUCT_COMPLETE||c->deletion.lifecycle||
           (c->update.fade.object_flags_7c&(2u|0x4000u)))continue;
        for(uint32_t j=0;j<3;j++){delta[j]=c->update.position[j]-eye[j];length+=delta[j]*delta[j];}
        distance=scene_use_approximate_length(delta);
        if(!isfinite(distance)||!(distance<2.5f)||!(length>0))continue;
        length=sqrtf(length);
        for(uint32_t j=0;j<3;j++)dot+=delta[j]/length*forward[j];
        if(!isfinite(dot)||!(dot>.85f))continue;
        score=distance/dot;if(!(score<*best))continue;
        *best=score;pick=i;
    }
    if(pick==UINT32_MAX)return RF_OK;
    {
        const rf_corpse *c=&campaign_live_corpses.slots[pick].corpse;float delta[3];
        for(i=0;i<3;i++)delta[i]=c->update.position[i]-eye[i];
        status=combat_shot_obstructed(s,eye,delta,1,&blocked);if(status)return status;
    }
    scene_use_edge.selected=UINT32_MAX;scene_use_edge.kind=0;
    if(blocked){++rf_scene_corpse_carry[6];*handled=1;return RF_OK;} /* unconsumed, as 4a1660 returns 0 */
    scene_use_claim();
    if(!scene_corpse_carry_pickup(s,pick))scene_corpse_carry_sound(2);
    *handled=1;return RF_OK;
}
#endif
