#ifndef RF_SCENE_DROP_LIMIT_INC
#define RF_SCENE_DROP_LIMIT_INC
/* 459af0: every 1.5 s, when more than six things that people dropped lie in
 * the level (4587e0: weapons and the items they carried, 4203b5 and 42b25a),
 * the oldest (458830) goes in a second's fade (459b50, 458f30). It can be
 * taken until then. Multiplayer has its own in scene_mp_pickups.inc. */
static struct {uint32_t started,check;struct {int32_t born,fading;uint8_t was;} things[RF_CAMPAIGN_ACTOR_SLOTS][2];} scene_drop_limit;
uint32_t rf_scene_drop_limit[3]; /* lying in this level, fades started, gone */
static uint32_t *scene_drop_limit_state(uint32_t slot,uint32_t item)
{return item?&rf_scene_defeated_actors.item_drops[slot].state:&rf_scene_defeated_actors.drops[slot].state;}
/* 0 when not fading, else 1-255 (459020). */
static uint32_t scene_drop_limit_alpha(uint32_t slot,uint32_t item)
{
    int32_t left;
    if(rf_scene_mp[0] || slot>=RF_CAMPAIGN_ACTOR_SLOTS || !scene_drop_limit.started || !scene_drop_limit.things[slot][item].fading)return 0;
    left=1000-(campaign_blackout_now-scene_drop_limit.things[slot][item].fading);
    return left<=3?1:left>=1000?255:(uint32_t)((float)left*.255f+.5f);
}
static int scene_drop_limit_tick(uint32_t frame)
{
    uint32_t i,item,count=0,oldest=UINT32_MAX,count_slots=rf_scene_defeated_actors.count;int32_t now=campaign_blackout_now;int status,current;
    if(!frame){memset(&scene_drop_limit,0,sizeof(scene_drop_limit));memset(rf_scene_drop_limit,0,sizeof(rf_scene_drop_limit));}
    if(rf_scene_mp[0])return RF_OK;
    if(count_slots>RF_CAMPAIGN_ACTOR_SLOTS)return RF_RANGE;
    if(!scene_drop_limit.started){scene_drop_limit.started=1;scene_drop_limit.check=(uint32_t)now;}
    for(i=0;i<count_slots;i++) {
        if(rf_scene_defeated_actors.drops[i].state!=1 && rf_scene_defeated_actors.item_drops[i].state!=1) {
            scene_drop_limit.things[i][0].was=scene_drop_limit.things[i][1].was=0;continue;}
        status=scene_death_item_current_slot(i,&current);if(status)return status;if(!current)continue;
        for(item=0;item<2;item++) {
            uint32_t *state=scene_drop_limit_state(i,item);
            if(*state!=1){scene_drop_limit.things[i][item].was=0;continue;}
            if(!scene_drop_limit.things[i][item].was){scene_drop_limit.things[i][item].was=1;scene_drop_limit.things[i][item].born=now;scene_drop_limit.things[i][item].fading=0;}
            if(scene_drop_limit.things[i][item].fading) {
                if(now-scene_drop_limit.things[i][item].fading>=1000){*state=2;scene_drop_limit.things[i][item].was=0;++rf_scene_drop_limit[2];}
                continue;
            }
            ++count;
            if(oldest==UINT32_MAX || scene_drop_limit.things[i][item].born<scene_drop_limit.things[oldest>>1][oldest&1].born)oldest=i*2+item;
        }
    }
    rf_scene_drop_limit[0]=count;
    if(now-(int32_t)scene_drop_limit.check<1500)return RF_OK;
    scene_drop_limit.check=(uint32_t)now;
    if(count>6){scene_drop_limit.things[oldest>>1][oldest&1].fading=now?now:1;++rf_scene_drop_limit[1];}
    return RF_OK;
}
#endif
