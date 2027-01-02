#include "rf/grenade_throw.h"
#include "rf/frame_clock.h"
static int valid(const rf_grenade_throw *s)
{
    return s && s->phase<=2 && s->held<=3 && s->alternate<=1 &&
        s->cooldown<=RF_GRENADE_THROW_WAIT_MAX && s->ticks<=RF_GRENADE_THROW_RELEASE_MAX;
}
int rf_grenade_throw_step(rf_grenade_throw *state,const rf_grenade_throw_rules *rules,uint32_t trigger,uint32_t selected,
    int32_t reserve,rf_grenade_throw_event *out)
{
    rf_grenade_throw next;rf_grenade_throw_event event={0,0};uint32_t edges;
    uint32_t pressed,k;
    if(!valid(state) || !rules || !out || trigger>3 || selected>1 || reserve<0)return RF_RANGE;
    for(k=0;k<2;k++)if(!rules->release[k] || rules->release[k]>RF_GRENADE_THROW_RELEASE_MAX || rules->wait[k]>RF_GRENADE_THROW_WAIT_MAX)return RF_RANGE;
    next=*state;edges=trigger&~next.held;next.held=trigger;
    RF_TICK_DOWN(next.cooldown);pressed=rules->semi_automatic?edges:trigger;
    if(next.phase==1){
        if(!selected){next.phase=0;next.ticks=0;}
        else{
            RF_TICK_DOWN(next.ticks);
            if(!next.ticks){
                if(reserve>0){next.phase=2;event.kind=RF_GRENADE_THROW_RELEASE;event.alternate=next.alternate;}
                else next.phase=0;
            }
        }
    }else if(next.phase==0 && selected && pressed && (!next.cooldown || rules->semi_automatic) && reserve>0){
        next.alternate=(pressed&RF_GRENADE_THROW_ALTERNATE)!=0;
        next.phase=1;next.ticks=rules->release[next.alternate];next.cooldown=rules->wait[next.alternate];
        event.kind=RF_GRENADE_THROW_START;event.alternate=next.alternate;
    }
    *state=next;*out=event;return RF_OK;
}
int rf_grenade_throw_resolve(rf_grenade_throw *state,uint32_t spawned,int32_t *reserve)
{
    rf_grenade_throw next;
    if(!valid(state) || state->phase!=2 || !reserve || *reserve<0 || spawned>1 ||
        (spawned && !*reserve))return RF_RANGE;
    next=*state;next.phase=0;next.ticks=0;
    if(spawned)--*reserve;
    *state=next;return RF_OK;
}
