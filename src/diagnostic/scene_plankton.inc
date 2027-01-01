#ifndef RF_SCENE_PLANKTON_INC
#define RF_SCENE_PLANKTON_INC
/* 4980f0: specks that drift in front of an eye under water, where the level's
 * author gave the water plankton. Cosmetic: never saved. Split screen shows
 * them to the first player only. Include after scene_muzzle_flash.inc. */
static struct {
    rf_plankton_mote *motes;scene_picture picture;rf_random_state random;
    float drift[3];uint32_t due,frame;
} scene_plankton={.random={1}};
uint32_t rf_scene_plankton[3]; /* ready, frames, specks drawn last */
static void scene_plankton_close(void)
{free(scene_plankton.motes);scene_plankton.motes=NULL;scene_picture_close(&scene_plankton.picture);scene_plankton.due=scene_plankton.frame=0;}
static int scene_plankton_open(const scene_stream *s,rf_vpp *maps,uint32_t map_count)
{
    uint32_t i,wet=0;int status;
    scene_plankton_close();memset(rf_scene_plankton,0,sizeof(rf_scene_plankton));
    for(i=0;s->liquid_views && i<s->swim_room_count;i++)wet|=s->liquid_views[i].plankton;
    if(!wet || !map_count)return RF_OK;
    status=scene_picture_open(&scene_plankton.picture,maps,maps+1,map_count-1,"glowball.tga",128u*128u*4u);
    if(status)return status==RF_NOT_FOUND || status==RF_FORMAT || status==RF_RANGE?RF_OK:status; /* only the specks go missing */
    scene_plankton.motes=malloc(RF_PLANKTON_COUNT*sizeof(*scene_plankton.motes));if(!scene_plankton.motes)return RF_RANGE;
    rf_plankton_start(scene_plankton.motes,RF_PLANKTON_COUNT,&scene_plankton.random);rf_scene_plankton[0]=1;return RF_OK;
}
static int scene_plankton_draw(scene_corona_context *c)
{
    const scene_stream *s=c->stream;const rf_visibility_view *view=&s->particle_camera.view;const float *eye=view->origin;
    uint32_t i,k,frame=s->particle_frame,ticks,drawn=0,wait;float surface,seconds;int status;
    rf_particle_vertex_environment e={0};rf_particle_render_environment re={1,1,0,2};rf_particle_render_states states={0};
    if(!scene_plankton.motes || !c->sink || scene_pass_human())return RF_OK;
    if(!s->liquid_views || scene_fog_room>=s->swim_room_count || !s->liquid_views[scene_fog_room].plankton)return RF_OK;
    surface=s->liquid_rooms[scene_fog_room].minimum_y+s->liquid_rooms[scene_fog_room].depth;if(!(surface>=eye[1]))return RF_OK;
    ticks=frame>scene_plankton.frame?frame-scene_plankton.frame:frame<scene_plankton.frame?1:0;if(ticks>6)ticks=6;
    scene_plankton.frame=frame;seconds=(float)ticks/60.f;
    if(frame>=scene_plankton.due || scene_plankton.due-frame>12) {
        if(rf_plankton_drift(&scene_plankton.random,scene_plankton.drift,&wait))return RF_OK;
        scene_plankton.due=frame+wait*60/1000;
    }
    status=rf_particle_render_decode(RF_PARTICLE_GLOW_MODE,&re,&states);if(status)return status;
    e.vertex_color=states.vertex_color;e.vertex_alpha=states.vertex_alpha;e.depth_scale=e.reciprocal_scale=view->scale[2];
    e.uv_scale[0]=(float)scene_plankton.picture.width/(float)scene_plankton.picture.image.width;
    e.uv_scale[1]=(float)scene_plankton.picture.height/(float)scene_plankton.picture.image.height;
    for(i=0;i<RF_PLANKTON_COUNT;i++) {
        rf_plankton_mote *m=scene_plankton.motes+i;rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
        if(!rf_plankton_step(m,eye,view->basis+6,surface,scene_plankton.drift,campaign_forces.items,campaign_forces.count,seconds,&scene_plankton.random))continue;
        if(rf_particle_world_billboard(&s->particle_camera,m->position,0,m->radius,1,1,&polygon) || !polygon.count || polygon.count>12)continue;
        memcpy(&e.rgba,m->color,4);
        for(k=0;k<polygon.count;k++){status=rf_particle_vertex_encode(&e,polygon.vertices+k,vertices+k);if(status)return status;}
        status=c->sink(c->context,vertices,polygon.count,&scene_plankton.picture.image,RF_PARTICLE_GLOW_MODE);if(status)return status;
        ++drawn;
    }
    ++rf_scene_plankton[1];rf_scene_plankton[2]=drawn;return RF_OK;
}
#endif
