#ifndef RF_SCENE_THROW_POINT_INC
#define RF_SCENE_THROW_POINT_INC
/* Where the player lets go of a grenade, a remote charge or a gas canister.
 * RF.exe 4a1f50 (called at 4a289e for just those three weapons):
 *   4a1f8c..4a1fab looks along the eye's forward for two units;
 *   4a1fd6 (4a20f0) takes the first prop (5c9360), then the first actor
 *          (5cb060) on that line, never the thrower itself;
 *   4a2030..4a20ba a wall nearer than that wins;
 *   the release point is nine tenths of the way to what was found (58952c),
 *   or one unit ahead of the eye when nothing was (4a20c7..4a20e3).
 * The created weapon object then flies at the forward times $Velocity alone
 * (4c78ea..4c7908): the thrower's own speed is not added.
 * 4a565a..4a56d3: a remote charge aimed at a wall within the same two units is
 * always placed, whichever button was pressed. */
#define SCENE_THROW_REACH 2.0f
static int scene_throw_point(scene_stream *s,const float eye[3],const float forward[3],float out[3])
{
    rf_weapon_flight_contact vehicle;rf_collision_solid_hit wall={0};
    float delta[3],end[3],nearest=1,fraction;uint32_t i,k,prop,found=0,matched=0;int status;
    if(!s || !eye || !forward || !out)return RF_RANGE;
    for(k=0;k<3;k++){delta[k]=forward[k]*SCENE_THROW_REACH;end[k]=eye[k]+delta[k];}
    status=campaign_clutter_firearm_select(eye,delta,1,&prop,&nearest);if(status)return status;
    found=prop!=UINT32_MAX;
    if(!found) {
        nearest=1;
        for(i=0;campaign_npc_bodies && i<campaign_npc_body_count;i++) {
            const campaign_npc_body *npc=campaign_npc_bodies+i;
            if(!npc->registration.view || (npc->object_flags&(2u|0x4000u)) || !npc->body.allocated_bytes)continue;
            if(combat_body(eye,delta,&npc->body,nearest,&fraction) && fraction<nearest){nearest=fraction;found=1;}
        }
        status=scene_driller_firearm_select(campaign_player_object.handle,eye,delta,nearest,&vehicle,&matched);if(status)return status;
        if(matched && vehicle.hit.fraction<nearest){nearest=vehicle.hit.fraction;found=1;}
    }
    status=rf_geometry_collision_ray(s->collision,&campaign_movers,eye,end,0,&wall,&matched);if(status)return status;
    if(matched && (!found || wall.hit.fraction<nearest)){nearest=wall.hit.fraction;found=1;}
    for(k=0;k<3;k++)out[k]=found?eye[k]+delta[k]*(nearest*.9f):eye[k]+forward[k];
    return RF_OK;
}
static int scene_throw_wall_near(scene_stream *s,const float eye[3],const float forward[3],uint32_t *near_wall)
{
    float end[3];uint32_t k;
    for(k=0;k<3;k++)end[k]=eye[k]+forward[k]*SCENE_THROW_REACH;
    return rf_geometry_collision_ray(s->collision,&campaign_movers,eye,end,1,NULL,near_wall);
}
#endif
