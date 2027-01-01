#ifndef RF_SCENE_VIEW_FX_SPRITES_INC
#define RF_SCENE_VIEW_FX_SPRITES_INC
/* The flat pictures of scene_view_fx.inc. */
static int scene_view_fx_marks_draw(scene_corona_context *c,const scene_view_fx_player *p)
{
    const scene_stream *s=c->stream;const rf_player_weapon *w=s->player_weapon[11];const rf_visibility_view *world=&s->particle_camera.view;
    rf_model_projection view;rf_model_clip_projection clip;uint32_t i,t,j,k;int32_t bone=-1;int status;
    const uint32_t mode=RF_PARTICLE_GLOW_MODE&~(31u<<20); /* 4ab47c: over the shield, whatever its depth */
    if(!w || !scene_view_fx.mark.count || !p->mark_count)return RF_OK;
    for(i=0;i<w->bone_count;i++)if(!strcmp(w->bones[i].name,"fk-shield"))bone=(int32_t)i;
    if(bone<0)return RF_OK;
    status=scene_player_weapon_view_prepare(w,&view,&clip);if(status)return status;
    for(i=0;i<p->mark_count;i++)for(t=0;t<p->marks[i].count;t++) {
        rf_particle_billboard_vertex q[4];rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];rf_particle_vertex_environment e={0};const float *pose=w->pose[bone];
        for(j=0;j<3;j++) {
            const float *v=p->marks[i].vertices[t][j].position;float point[3],eye[3];
            for(k=0;k<3;k++)point[k]=v[0]*pose[k]+v[1]*pose[3+k]+v[2]*pose[6+k]+pose[9+k];
            if(!scene_view_point_eye(s,&view,point,eye,NULL))break;
            for(k=0;k<3;k++)q[j].position[k]=world->origin[k]+world->basis[k]*eye[0]+world->basis[3+k]*eye[1]+world->basis[6+k]*eye[2];
            memcpy(q[j].uv,p->marks[i].vertices[t][j].uv,8);
        }
        if(j<3)continue;
        q[3]=q[2];status=rf_particle_world_quad(&s->particle_camera,q,&polygon);if(status)return status;
        if(polygon.count<3)continue;
        e.rgba=0x40ffffffu;e.vertex_color=e.vertex_alpha=1;e.depth_scale=e.reciprocal_scale=world->scale[2];e.uv_scale[0]=e.uv_scale[1]=1;
        for(k=0;k<polygon.count;k++){status=rf_particle_vertex_encode(&e,polygon.vertices+k,vertices+k);if(status)return status;}
        status=c->sink(c->context,vertices,polygon.count,scene_view_fx.mark.images,mode);if(status)return status;
    }
    return RF_OK;
}
static float scene_view_fx_swell(float age) /* 4abfa9 */
{float fall=(.4f-age)*5;return !(age<.4f)?0:age<.2f?sqrtf(age*5):fall*fall;}
static int scene_view_fx_sprites(scene_corona_context *c)
{
    const scene_view_fx_player *p=scene_view_fx_players+scene_pass_human();const rf_visibility_view *view=&c->stream->particle_camera.view;
    const scene_muzzle_player *flash=scene_flash_player+scene_pass_human();float point[3];uint32_t k;
    if(!c->sink || p->shatter || !flash->visible)return RF_OK; /* visible: the weapon was drawn this frame */
    if(campaign_equipped_slot==11)return scene_view_fx_marks_draw(c,p);
    if(campaign_equipped_slot==7 && p->tags&1u && scene_view_fx.rail.count && p->shot_age<.4f && scene_view_fx_recoiling(c->stream)) {
        for(k=0;k<3;k++)point[k]=view->origin[k]+view->basis[k]*p->eye[0][0]+view->basis[3+k]*p->eye[0][1]+view->basis[6+k]*p->eye[0][2];
        return scene_flash_picture(c,&scene_view_fx.rail,0,point,0,scene_view_fx_swell(p->shot_age)*p->scale*2,0xffffff80u);
    }
    if(campaign_equipped_slot==12 && scene_view_fx.boom.count && scene_view_fx.boom.rate && campaign_fusion_id>=0 && campaign_fusion_id<64) {
        float whole=(float)scene_view_fx.boom.count/(float)scene_view_fx.boom.rate;uint32_t at;
        if(!(p->shot_age<whole))return RF_OK;
        at=(uint32_t)(p->shot_age/whole*(float)scene_view_fx.boom.count);if(at>=scene_view_fx.boom.count)at=scene_view_fx.boom.count-1;
        for(k=0;k<3;k++)point[k]=view->origin[k]+view->basis[k]*flash->eye[0]+view->basis[3+k]*flash->eye[1]+view->basis[6+k]*flash->eye[2];
        ++rf_scene_view_fx[4];
        return scene_flash_picture(c,&scene_view_fx.boom,at,point,0,scene_flash.radius[campaign_fusion_id][0]*flash->scale,0xffffffffu);
    }
    return RF_OK;
}
/* 4ac02b: with the rail driver's sprite, 64 of 255 strong at its height. */
static int scene_view_fx_screen(rf_scene_particle_sink sink,void *context)
{
    const scene_view_fx_player *p=scene_view_fx_players;rf_particle_draw_vertex v[4]={{0}};uint32_t i,alpha;
    if(!sink || !particle_draw_stream || campaign_equipped_slot!=7 || p->shatter || !(p->tags&1u) || !(p->shot_age<.4f) || !scene_view_fx_recoiling(particle_draw_stream))return RF_OK;
    alpha=(uint32_t)(scene_view_fx_swell(p->shot_age)*64);if(!alpha)return RF_OK;
    for(i=0;i<4;i++){v[i].screen[0]=(i==1 || i==2)?640.f:0;v[i].screen[1]=i>=2?480.f:0;v[i].reciprocal_w=1;v[i].argb=alpha<<24|0x80ffffu;}
    return sink(context,v,4,NULL,0x18000);
}
#endif
