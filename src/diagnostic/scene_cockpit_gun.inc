#ifndef RF_SCENE_COCKPIT_GUN_INC
#define RF_SCENE_COCKPIT_GUN_INC
/* 4a8360: the Fighter's gun in its cockpit, and the flash before it. Include
 * after scene_undercover_gameplay.inc and scene_driller_cockpit.inc. */
#define SCENE_COCKPIT_GUN_FASTEST 25.1327419f /* 589898, a turn is 6.28 */
uint32_t rf_scene_cockpit_gun[3]; /* frames drawn, flashes, speed bits */
/* 4a83ff..4a8454: up to speed in a quarter of a second, a second to stop. */
static void scene_cockpit_gun_turn(float *angle,float *speed,uint32_t firing,float elapsed)
{
    if(firing)*speed+=elapsed*4*SCENE_COCKPIT_GUN_FASTEST;else *speed-=elapsed*SCENE_COCKPIT_GUN_FASTEST;
    *speed=fminf(SCENE_COCKPIT_GUN_FASTEST,fmaxf(0,*speed));
    *angle+=elapsed**speed;
}
/* Turned about the driver's forward (4fbf30), at the cockpit's own place. */
static void scene_cockpit_gun_pose(const float place[3],float angle,const float eye[3],const float basis[9],float pose[12])
{
    float c=cosf(angle),s=sinf(angle);uint32_t k;
    for(k=0;k<3;k++) {
        pose[k]=basis[k]*c+basis[3+k]*s;pose[3+k]=basis[3+k]*c-basis[k]*s;pose[6+k]=basis[6+k];
        pose[9+k]=eye[k]+place[0]*basis[k]+place[1]*basis[3+k]+place[2]*basis[6+k];
    }
}
static int scene_cockpit_gun_draw(scene_stream *s,uint32_t firing,float elapsed,const float eye[3],const float basis[9])
{
    scene_driller_cockpit *o=s->driller_cockpit;rf_model_clip_projection projection={0};rf_model_lighting lights={0};float pose[12];int status;
    if(!o || !o->gun || !o->gun_textures)return RF_OK;
    scene_cockpit_gun_turn(&o->gun_angle,&o->gun_speed,firing,elapsed);
    o->gun_angle=fmodf(o->gun_angle,6.28318548f); /* port: the original lets it grow */
    memcpy(rf_scene_cockpit_gun+2,&o->gun_speed,4);
    scene_cockpit_gun_pose(o->mount,o->gun_angle,eye,basis,pose);
    projection.scale[0]=320;projection.scale[1]=240;projection.clamp=1;
    scene_model_light(s,0,NULL,pose,pose+9,0,&lights);
    status=scene_view_static_parts(s,&s->npc_view,&projection,&lights,&o->gun->render,&o->gun->materials,o->gun_base,o->gun_textures,pose);
    if(!status)++rf_scene_cockpit_gun[0];return status;
}
/* 4a8509..4a8594, while the shot's 50 ms last: the weapon's own picture, in
 * place of the glare that others see. */
static uint32_t scene_cockpit_gun_flash(const scene_stream *s,float point[3])
{
    const scene_driller_cockpit *o=s->driller_cockpit;float pose[12];
    if(!o || !o->gun || rf_scene_vehicle_enabled!=5 || !scene_driller_active(s))return 0;
    scene_cockpit_gun_pose(o->flash,0,s->rocket_camera.player_position,scene_actor_body.state.orientation,pose);
    memcpy(point,pose+9,12);++rf_scene_cockpit_gun[1];return 1;
}
#endif
