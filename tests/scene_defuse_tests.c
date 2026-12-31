/* The final bomb's panel in the scene: codes, door, drawing, both endings. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"defuse line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t draws,seen[RF_DEFUSE_PICTURES],rects;static uint32_t last_white;static float door_bottom;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i;(void)context;(void)mode;if(count!=4)return RF_RANGE;
    if(!image){++rects;last_white=v[0].argb;return RF_OK;}
    ++draws;for(i=0;i<RF_DEFUSE_PICTURES;i++)if(image==&scene_defuse_art.pictures[i].image){++seen[i];if(i==RF_DEFUSE_DOOR)door_bottom=v[2].screen[1];}
    return RF_OK;
}
static int press(uint32_t frame,uint32_t direction)
{
    rf_scene_input in={0};int status;
    if(direction==RF_DEFUSE_UP)in.move[1]=1;if(direction==RF_DEFUSE_DOWN)in.move[1]=-1;
    if(direction==RF_DEFUSE_LEFT)in.cycle_weapon=2;if(direction==RF_DEFUSE_RIGHT)in.cycle_weapon=1;
    status=campaign_defuse_input(frame,&in);
    if(!status){rf_scene_input none={0};status=campaign_defuse.active?campaign_defuse_input(frame+1,&none):RF_OK;}
    return status;
}
int main(void)
{
    static uint8_t pixel[4];static scene_stream stream;rf_level_event event={0};uint32_t i,frame=1;rf_scene_input none={0};
    particle_draw_stream=&stream;campaign_spawn=1;
    for(i=0;i<RF_DEFUSE_PICTURES;i++){scene_picture *p=scene_defuse_art.pictures+i;p->width=p->height=40;p->image.width=p->image.height=64;p->image.rgba=pixel;}
    for(i=0;i<SCENE_DEFUSE_SOUNDS;i++)scene_defuse_art.samples[i]=-1;
    scene_defuse_art.ready=1;event.uid=18307;campaign_player_damage.state.effects.health=100;rf_scene_campaign_countdown.difficulty=1;
    CHECK(!scene_script_defuse(NULL,&event,1234) && campaign_defuse.active && campaign_defuse.panel.seconds==46.77f);
    {rf_defuse_state other;rf_defuse_open(&other,1,1235);CHECK(memcmp(other.solution,campaign_defuse.panel.solution,11));}
    /* The code is not on the panel until it has been found. */
    CHECK(!rf_scene_draw_endgame(sink,NULL) && draws==14);
    for(i=RF_DEFUSE_DULL;i<RF_DEFUSE_PICTURES;i++)CHECK(!seen[i]);
    CHECK(!press(frame,(campaign_defuse.panel.solution[0]+1)%4) && campaign_defuse.errors==1);frame+=2;
    for(i=0;i<4;i++){CHECK(!press(frame,campaign_defuse.panel.solution[i]));frame+=2;}
    CHECK(campaign_defuse.panel.inner && campaign_defuse.panel.door_moving);
    CHECK(!press(frame,campaign_defuse.panel.solution[4]) && !campaign_defuse.panel.progress);frame+=2; /* the door is still moving */
    for(i=0;i<60;i++)CHECK(!campaign_defuse_input(frame++,&none));
    CHECK(!campaign_defuse.panel.door_moving);draws=0;memset(seen,0,sizeof(seen));CHECK(!rf_scene_draw_endgame(sink,NULL));
    CHECK(seen[RF_DEFUSE_DOOR]==1 && door_bottom==316 && seen[16]+seen[17]+seen[18]+seen[19]==4);
    for(i=4;i<11;i++){CHECK(!campaign_defuse.completed && !press(frame,campaign_defuse.panel.solution[i]));frame+=2;}
    CHECK(campaign_defuse.panel.solved && campaign_defuse.completed && !campaign_defuse.active && rf_scene_defuse[2]==11 && rf_scene_defuse[6]==1);
    /* Out of time: white, the hit, then fading away before the game goes on. */
    memset(&campaign_defuse,0,sizeof(campaign_defuse));memset(&campaign_endgame,0,sizeof(campaign_endgame));rf_scene_defuse_fixed_seed=5;
    CHECK(!scene_script_defuse(NULL,&event,0));campaign_defuse.panel.seconds=.01f;CHECK(!campaign_defuse_input(frame++,&none) && campaign_defuse.panel.expired && !rf_scene_defuse[13]);
    for(i=0;i<20;i++)CHECK(!campaign_defuse_input(frame++,&none));
    draws=rects=0;CHECK(!rf_scene_draw_endgame(sink,NULL) && draws==14 && rects>=2 && last_white>>24==141);
    for(i=0;i<20;i++)CHECK(!campaign_defuse_input(frame++,&none));
    CHECK(rf_scene_defuse[13]==1 && campaign_defuse.failed && campaign_defuse.active);
    draws=0;CHECK(!rf_scene_draw_endgame(sink,NULL) && !draws);
    for(i=0;i<181;i++)if(campaign_defuse.active)CHECK(!campaign_defuse_input(frame++,&none));
    CHECK(!campaign_defuse.active && rf_scene_defuse[13]==1);
    for(i=0;i<RF_DEFUSE_PICTURES;i++)scene_defuse_art.pictures[i].image.rgba=NULL;
    puts("PASS defuse: hidden code, door, placement, solved and out of time");return 0;
}
