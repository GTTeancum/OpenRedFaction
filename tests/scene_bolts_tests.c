/* Electric arcs in a level: when they strike, where they go and how they are drawn. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"bolts line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t draws,modes[2];static float low[2],high[2];
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i,k;(void)context;if(count<3 || image!=&campaign_bolt_images[0].image)return RF_RANGE;
    ++draws;++modes[mode==RF_PARTICLE_GLOW_MODE];
    for(i=0;i<count;i++)for(k=0;k<2;k++){low[k]=fminf(low[k],v[i].screen[k]);high[k]=fmaxf(high[k],v[i].screen[k]);}
    return RF_OK;
}
int main(void)
{
    static scene_stream s;static scene_bolt items[1];static unsigned char pixel[4];uint32_t i,hash,uid=77,struck=0;int32_t now=1000;
    rf_visibility_camera_parameters p={{640,480,0,0,1,90,1000,1},{0,0,0},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};
    rf_level_bolt *r=&items[0].record;
    CHECK(!rf_visibility_camera_setup(&p,&s.particle_camera));rf_scene_view_squeeze=1;
    campaign_bolt_images[0].image.rgba=pixel;campaign_bolt_images[0].image.width=campaign_bolt_images[0].image.height=1;
    campaign_bolts=items;campaign_bolt_count=1;strcpy(r->bitmap,"bolt.tga");r->uid=uid;r->enabled=1;memset(r->color,255,4);
    r->position[0]=-3;r->position[2]=10;items[0].endpoint[0]=3;items[0].endpoint[2]=10;items[0].endpoint_found=1;
    r->orientation_disk[7]=1;r->leading_values[0]=r->leading_values[1]=.5f;r->leading_values[2]=.2f;r->leading_values[3]=.05f;r->mid_word=6;
    r->trailing_values[0]=.2f;r->trailing_values[2]=.3f;r->tail_word=RF_BOLT_AT_ONCE|RF_BOLT_GLOWS;
    CHECK(!scene_bolts_draw(&s,sink,NULL) && !draws);
    low[0]=low[1]=1e9f;high[0]=high[1]=-1e9f;
    campaign_bolts_tick(now,1.f/60.f);CHECK(!scene_bolts_draw(&s,sink,NULL));
    CHECK(draws==6 && modes[1]==6 && rf_scene_bolt_draw[2]==6);
    CHECK(low[0]<230 && low[0]>150 && high[0]>410 && high[0]<490 && low[1]>150 && high[1]<330); /* from end to end, not far off */
    hash=rf_scene_bolt_draw[4];CHECK(!scene_bolts_draw(&s,sink,NULL) && hash==rf_scene_bolt_draw[4]); /* one tick, one shape */
    campaign_bolts_tick(now+=17,1.f/60.f);CHECK(!scene_bolts_draw(&s,sink,NULL) && hash!=rf_scene_bolt_draw[4]);
    /* One every fifth of a second, for .3 s each: always one or two. */
    for(i=0;i<300;i++){uint32_t k,live=0;campaign_bolts_tick(now+=17,1.f/60.f);for(k=0;k<4;k++)live+=items[0].state.strands[k].left>0;struck|=1u<<live;}
    CHECK(!(struck&~6u) && struck&2u && struck&4u);
    campaign_blackout_now=now;CHECK(!campaign_bolt_state(NULL,&uid,1,0));draws=0;CHECK(!scene_bolts_draw(&s,sink,NULL) && !draws);
    for(i=0;i<30;i++)campaign_bolts_tick(now+=17,1.f/60.f);
    CHECK(!scene_bolts_draw(&s,sink,NULL) && !draws);
    campaign_blackout_now=now;CHECK(!campaign_bolt_state(NULL,&uid,1,1));campaign_bolts_tick(now+=17,1.f/60.f);CHECK(!scene_bolts_draw(&s,sink,NULL) && draws==6);
    puts("SCENE_BOLTS PASS");return 0;
}
