/* Specks in water that has plankton (scene_plankton.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"plankton line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t draws,bad;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    (void)context;++draws;
    if(count<3 || image!=&scene_plankton.picture.image || mode!=RF_PARTICLE_GLOW_MODE || (v->argb>>24)<6 || (v->argb>>24)>128)++bad;
    return RF_OK;
}
int main(void)
{
    static scene_stream s;static rf_liquid_room rooms[2]={{-10,20,1},{-10,20,1}};static rf_liquid_view views[2];static unsigned char pixel[4];
    rf_visibility_camera_parameters p={{640,480,0,0,1,90,1000,1},{50,2,-3},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};
    scene_corona_context c={0};uint32_t i,k,far=0;float drift[3];
    CHECK(!rf_visibility_camera_setup(&p,&s.particle_camera));rf_scene_view_squeeze=1;
    c.stream=&s;c.sink=sink;s.liquid_rooms=rooms;s.liquid_views=views;s.swim_room_count=2;views[1].plankton=1;
    CHECK(!scene_plankton_draw(&c) && !draws); /* nothing loaded */
    scene_plankton.picture.image.rgba=pixel;scene_plankton.picture.image.width=scene_plankton.picture.image.height=1;scene_plankton.picture.width=scene_plankton.picture.height=1;
    scene_plankton.motes=malloc(RF_PLANKTON_COUNT*sizeof(*scene_plankton.motes));CHECK(scene_plankton.motes);
    rf_plankton_start(scene_plankton.motes,RF_PLANKTON_COUNT,&scene_plankton.random);
    s.particle_frame=10;scene_fog_room=0;CHECK(!scene_plankton_draw(&c) && !draws); /* clear water */
    scene_fog_room=1;rooms[1].depth=11;CHECK(!scene_plankton_draw(&c) && !draws);rooms[1].depth=20; /* eye above it */
    /* They gather at the edge at once, drift in by themselves and never get away. */
    for(i=0;i<2000;i++){s.particle_frame=11+i;draws=0;CHECK(!scene_plankton_draw(&c));CHECK((i<1500 || draws>20) && draws<RF_PLANKTON_COUNT/2+100 && !bad);memcpy(drift,scene_plankton.drift,12);}
    for(i=0;i<RF_PLANKTON_COUNT;i++)for(k=0;k<3;k++)far|=!(fabsf(scene_plankton.motes[i].position[k]-p.origin[k])<6.8f);
    CHECK(!far && rf_scene_plankton[1]==2000 && rf_scene_plankton[2]==draws);
    for(i=0;i<13;i++){s.particle_frame=2011+i;CHECK(!scene_plankton_draw(&c));}
    CHECK(memcmp(drift,scene_plankton.drift,12)); /* the water turns */
    memset(&scene_plankton.picture,0,sizeof(scene_plankton.picture));scene_plankton_close();draws=0;CHECK(!scene_plankton_draw(&c) && !draws);
    puts("SCENE_PLANKTON PASS");return 0;
}
