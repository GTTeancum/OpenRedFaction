/* The Rail Driver's trail and slug (scene_rail_trail.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"rail trail line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t trails,slugs,glows;static float left,right;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i;(void)context;if(count<3)return RF_RANGE;
    if(image==&scene_rail_trail_image && mode==RF_PARTICLE_GLOW_MODE){++trails;left=1e9f;right=-1e9f;for(i=0;i<count;i++){left=fminf(left,v[i].screen[0]);right=fmaxf(right,v[i].screen[0]);}}
    else if(image==&scene_slug_picture.image && mode==0x06010c41u)++slugs;else if(image==&scene_slug_glow.image && mode==0x06010c41u)++glows;else return RF_RANGE;
    return RF_OK;
}
int main(void)
{
    static scene_stream s;static unsigned char pixel[4];static char names[1][32]={"rail_gun"};const float eye[3]={-5,0,10},path[3]={60,0,0};uint32_t i;
    rf_visibility_camera_parameters p={{640,480,0,0,1,90,1000,1},{0,0,0},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};(void)names;
    CHECK(!rf_visibility_camera_setup(&p,&s.particle_camera));rf_scene_view_squeeze=1;rf_tick_frames=1;
    scene_rail_trail_image.width=scene_rail_trail_image.height=1;scene_rail_trail_image.rgba=pixel;scene_rail_trail_ready=1;
    scene_slug_picture.image=scene_slug_glow.image=scene_rail_trail_image;scene_slug_picture.width=scene_slug_picture.height=scene_slug_glow.width=scene_slug_glow.height=1;
    scene_slug.head=.2f;scene_slug.tail=.1f;scene_slug.length=2;scene_slug_weapon=3;scene_tracer_weapons[3].velocity=60;
    scene_player_muzzle_slot=UINT32_MAX;
    /* A round in flight pulls the trail's tip along; the slug shows with its red glow. */
    scene_precision_rounds[2].active=scene_precision_rounds[2].rail=1;scene_precision_rounds[2].weapon=3;memcpy(scene_precision_rounds[2].origin,eye,12);memcpy(scene_precision_rounds[2].path,path,12);
    scene_rail_trail_fire(&s,3,eye,path,2);CHECK(scene_rail_trails[0].active && rf_scene_rail_trail[0]==1);
    for(i=0;i<10;i++)scene_rail_trail_tick();
    CHECK(scene_rail_trails[0].trail.tip[0]>eye[0]+50 && scene_rail_trails[0].trail.tip[0]<eye[0]+60); /* 60/60*(1+..+10) */
    scene_precision_rounds[2].flown_fraction=.1f;CHECK(!scene_rail_trail_draw(&s,sink,NULL) && trails==2 && slugs==1 && glows==1);
    CHECK(left<200 && right>400);
    /* Gone: the trail stays where it is, and fades away. */
    scene_precision_rounds[2].active=0;{float tip=scene_rail_trails[0].trail.tip[0];scene_rail_trail_tick();CHECK(tip==scene_rail_trails[0].trail.tip[0]);}
    slugs=0;CHECK(!scene_rail_trail_draw(&s,sink,NULL) && !slugs);
    for(i=0;i<36;i++)scene_rail_trail_tick();
    CHECK(scene_rail_trails[0].active);scene_rail_trail_tick();scene_rail_trail_tick();CHECK(!scene_rail_trails[0].active);
    /* The same slot with another round does not pull an old trail. */
    scene_rail_trail_fire(&s,3,eye,path,2);++scene_precision_serials[2];scene_precision_rounds[2].active=1;{float tip=scene_rail_trails[0].trail.tip[0];scene_rail_trail_tick();CHECK(tip==scene_rail_trails[0].trail.tip[0]);}
    puts("SCENE_RAIL_TRAIL PASS");return 0;
}
