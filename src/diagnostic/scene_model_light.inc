/* Light on models. Original 52fa40/52dad0 light every model without baked
 * vertex colours: the level's ambient light, a fixed main light and fill in
 * the model's own colour, and the nearest moving light that reaches it.
 * Characters carry the colour of the floor they stand on (4a0c49..4a0c64),
 * their weapons and bodies take it over (4221b0, 4abb2f, 416b56), and
 * everything else uses the ambient light as its colour (52fa72). */
uint32_t rf_scene_model_lights[4]; /* models lit, of them by a moving light, floors sampled, floors kept */
static uint32_t scene_model_ambient(const scene_stream *s)
{
    uint32_t color=0xff000000u,i;
    for(i=0;i<3;i++) {
        /* A level with a sun never sets the ambient light: it stays at 1. */
        float value=s->light_directional==1?1.f:s->light_ambient[i];
        color|=(uint32_t)(255.f*(value<0?0:value>1?1:value))<<(i*8);
    }
    return color;
}
/* color 0 is a model without its own. basis places the model; facing turns
 * the two fixed lights and is NULL for models that leave 500f80's identity.
 * view_weapon raises the moving light to eye height (flag 400). */
static void scene_model_light(const scene_stream *s,uint32_t color,const float *facing,const float *basis,
    const float position[3],uint32_t view_weapon,rf_model_lighting *lights)
{
    enum { MOVING=32 };
    rf_model_lighting_input input={0};rf_model_local_light local[MOVING];float colors[MOVING][3];uint32_t i,k,left,count=0;
    if(!color)color=scene_model_ambient(s);
    input.flags=view_weapon?0x400u:0;input.alternate=campaign_cutscene_runtime.active!=0;input.gain=1.5f; /* 5a6fb4 */
    for(k=0;k<3;k++) {
        input.color[k]=(uint8_t)(color>>(k*8));input.ambient[k]=s->light_directional==1?1.f:s->light_ambient[k];
        input.model_rotation[k*4]=1;
    }
    if(facing)memcpy(input.model_rotation,facing,36);
    memcpy(input.light_rotation,basis,36);memcpy(input.position,position,12);
    /* Moving lights follow the authored ones, which keep their first slots. */
    if(s->lights)for(i=s->lights->count,left=s->lights->pool.count-s->lights->count;left && i<s->lights->pool.capacity && count<MOVING;i++) {
        const rf_vfx_light_candidate *light=s->lights->pool.sources+i;float reach=0,delta;
        if(!light->source.type)continue;
        --left;if(!light->enabled || !light->light_class || light->source.type!=2)continue;
        for(k=0;k<3;k++){delta=light->source.position[k]-position[k];reach+=delta*delta;}
        if(!(reach<=light->source.radius*light->source.radius))continue;
        memcpy(local[count].position,light->source.position,12);local[count].radius_squared=light->source.radius*light->source.radius;
        local[count].enabled=1;memcpy(colors[count++],light->source.color,12);
    }
    if(rf_model_lighting_setup(&input,local,(const float (*)[3])colors,count,lights)){memset(lights,0,sizeof(*lights));lights->ambient[0]=lights->ambient[1]=lights->ambient[2]=255;}
    ++rf_scene_model_lights[0];rf_scene_model_lights[1]+=count!=0;
}
/* 4a0c49: the lightmap under a character standing on the level itself, kept
 * while it falls, rides a mover or stands on a prop. */
static void scene_floor_light_update(scene_stream *s,scene_floor_light *light,const float position[3],uint32_t standing)
{
    rf_geometry_resident_lightmap_context maps={s->geometry,scene_floor_lightmaps};
    const float down[3]={0,-4,0};rf_geometry_world_hit hit;uint32_t matched,color;
    if(!standing || !maps.maps || !s->collision){++rf_scene_model_lights[3];return;}
    if(!light->sampled || memcmp(light->at,position,12)) {
        if(rf_geometry_collision_world_ray(s->collision,0x460u,position,down,1,&hit,&matched) || !matched)return;
        memcpy(light->at,position,12);memcpy(light->point,hit.hit.point,12);light->face=hit.face;light->sampled=1;
    }
    /* Faces cut by the player's explosives have no lightmap of their own yet:
     * the character keeps the light it had. Faces without one read as white. */
    if(light->face>=s->geometry->faces)return;
    if(rf_geometry_corpse_resident_color(&maps,light->face,light->point,&color))return;
    light->color=color|0xff000000u;++rf_scene_model_lights[2];
}
/* Walkers standing on the level take its light; fliers and the falling keep
 * what they have (the level's ambient light until they first land). */
static uint32_t scene_npc_light(scene_stream *s,campaign_npc_body *owner)
{
    scene_floor_light *light;
    if(!scene_npc_lights)return 0;
    light=scene_npc_lights+(owner-campaign_npc_bodies);
    scene_floor_light_update(s,light,owner->body.state.position,
        !(owner->body.state.flags&0x600000u) && owner->support.material>=0);
    return light->color;
}
static scene_floor_light scene_player_lights[2];
static uint32_t scene_player_light(scene_stream *s,uint32_t player,const rf_physics_body_state *body)
{
    scene_floor_light_update(s,scene_player_lights+(player&1u),body->position,!(body->flags&0x600000u));
    return scene_player_lights[player&1u].color;
}
/* The weapon in view, held at the eye (4abb2f). */
static void scene_view_weapon_light(scene_stream *s,rf_model_lighting *lights)
{
    scene_model_light(s,scene_player_light(s,rf_scene_player_context[0],&scene_actor_body.state),scene_actor_body.state.orientation,
        (const float *)actor_look.eye_orientation,rf_scene_gameplay_eye,1,lights);
}
/* What hangs from its tags takes the plain light (4ac222, 4abd64). */
static void scene_view_part_light(scene_stream *s,const float pose[12],rf_model_lighting *lights)
{
    const float *eye=(const float *)actor_look.eye_orientation;float basis[9],position[3];uint32_t i,k;
    for(i=0;i<3;i++)for(k=0;k<3;k++)basis[i*3+k]=pose[i*3]*eye[k]+pose[i*3+1]*eye[3+k]+pose[i*3+2]*eye[6+k];
    for(k=0;k<3;k++)position[k]=rf_scene_gameplay_eye[k]+pose[9]*eye[k]+pose[10]*eye[3+k]+pose[11]*eye[6+k];
    scene_model_light(s,0,NULL,basis,position,0,lights);
}
