/* How many dropped things lie around (scene_drop_limit.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"drop limit line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    rf_campaign_actors *a=&rf_scene_defeated_actors;uint32_t i,frame=0;
    strcpy(campaign_current_level,"here");strcpy(a->levels[0],"here");strcpy(a->levels[1],"there");a->level_count=2;a->count=12;
    campaign_blackout_now=5000;CHECK(!scene_drop_limit_tick(frame++));
    /* Nine elsewhere are not counted; here, six are allowed. */
    for(i=0;i<4;i++){a->items[i].level=1;a->drops[i].state=1;a->item_drops[i].state=1;}
    for(i=4;i<9;i++){campaign_blackout_now+=100;a->drops[i].state=1;CHECK(!scene_drop_limit_tick(frame++));}
    a->item_drops[6].state=1;campaign_blackout_now=8000;CHECK(!scene_drop_limit_tick(frame++) && rf_scene_drop_limit[0]==6 && !rf_scene_drop_limit[1]);
    a->drops[9].state=1;campaign_blackout_now=9000;CHECK(!scene_drop_limit_tick(frame++) && rf_scene_drop_limit[0]==7 && !rf_scene_drop_limit[1]); /* looked at 8 s */
    campaign_blackout_now=9500;CHECK(!scene_drop_limit_tick(frame++) && rf_scene_drop_limit[1]==1);
    CHECK(scene_drop_limit_alpha(4,0)==255 && !scene_drop_limit_alpha(5,0) && !scene_drop_limit_alpha(4,1));
    campaign_blackout_now=10000;CHECK(!scene_drop_limit_tick(frame++) && scene_drop_limit_alpha(4,0)==128 && a->drops[4].state==1 && rf_scene_drop_limit[0]==6);
    campaign_blackout_now=10500;CHECK(!scene_drop_limit_tick(frame++) && a->drops[4].state==2 && rf_scene_drop_limit[2]==1);
    campaign_blackout_now=12500;CHECK(!scene_drop_limit_tick(frame++) && rf_scene_drop_limit[1]==1);
    /* Two more: the oldest two go, one each 1.5 s. */
    a->item_drops[10].state=a->item_drops[11].state=1;
    while(campaign_blackout_now<20000){campaign_blackout_now+=50;CHECK(!scene_drop_limit_tick(frame++));}
    CHECK(a->drops[5].state==2 && a->drops[6].state==2 && a->drops[7].state==1 && a->item_drops[6].state==1 && rf_scene_drop_limit[2]==3 && rf_scene_drop_limit[0]==6);
    for(i=0;i<4;i++)CHECK(a->drops[i].state==1 && a->item_drops[i].state==1);
    puts("SCENE_DROP_LIMIT PASS");return 0;
}
