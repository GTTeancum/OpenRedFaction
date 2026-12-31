/* Which shots at the player are let off: slow rounds and nobody's never, on the
 * easiest setting all at first, fewer as the player stays in one place. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"near miss line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t share(scene_stream *s,uint32_t shooter,uint32_t frame,uint32_t step)
{
    static const float point[3]={0,1,0};uint32_t i,n=0;
    for(i=0;i<1000;i++)n+=scene_near_miss_shot(s,shooter,NULL,1,point,frame+i*step);
    return n;
}
int main(void)
{
    static scene_stream s;static campaign_npc_body guards[2];static const float point[3]={0,1,0},far[3]={20,0,0};uint32_t n;
    CHECK(scene_near_miss_line(1,"$Near Miss Sound:","\"Whizz\"  // by") && scene_near_miss_line(1,"$Near Miss Underwater:","\"Wet\"") && !scene_near_miss_line(1,"$Name:","\"x\""));
    CHECK(!strcmp(scene_near_miss_sounds[1][0],"Whizz") && !strcmp(scene_near_miss_sounds[1][1],"Wet"));
    scene_tracer_weapons[1].velocity=300;scene_tracer_weapons[2].velocity=50;scene_actor_body.allocated_bytes=1;campaign_player_object.handle=9;
    campaign_npc_bodies=guards;campaign_npc_body_count=2;
    guards[0].registration.handle=5;guards[0].registration.view=&guards[0].view;guards[0].body.state.position[2]=15;
    guards[1].registration.handle=6;guards[1].registration.view=&guards[1].view;guards[1].body.state.position[2]=2;
    rf_scene_campaign_countdown.difficulty=0;
    CHECK(!scene_near_miss_shot(&s,5,NULL,2,point,0) && !scene_near_miss_shot(&s,77,NULL,1,point,0) && !scene_near_miss_shot(&s,9,NULL,1,point,0));
    CHECK(!scene_near_miss_shot(&s,6,NULL,1,point,0)); /* two metres away */
    /* The memory starts with the alert. */
    scene_near_miss_tick(60);guards[0].combat_alert=1;scene_near_miss_tick(120);CHECK(scene_shot_aims[scene_shot_aim(5)].aim.since_ms==2000);
    scene_near_miss_tick(180);CHECK(scene_shot_aims[scene_shot_aim(5)].aim.since_ms==2000);
    CHECK(share(&s,5,120,0)==1000); /* easy, just seen */
    n=share(&s,5,120+72,0);CHECK(n>540 && n<740); /* 1.2 s on: 1.44/sqrt(15) are hits */
    CHECK(!share(&s,5,120+180,0)); /* three seconds in one place */
    memcpy(scene_actor_body.state.position,far,12);CHECK(share(&s,5,120+180,0)==1000); /* moved on */
    rf_scene_campaign_countdown.difficulty=3;n=share(&s,5,120+180,0);CHECK(n>340 && n<460);
    CHECK(rf_scene_near_miss[1]==rf_scene_near_miss[2]);
    printf("SCENE_NEAR_MISS PASS\n");return 0;
}
