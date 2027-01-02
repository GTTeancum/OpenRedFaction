#include "rf/grenade_throw.h"
#include "rf/frame_clock.h"
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    const rf_grenade_throw_rules rules={{102,96},{180,150},0},clicks={{102,96},{180,150},1};
    rf_grenade_throw_rules bad=rules;
    rf_grenade_throw s={0},before;rf_grenade_throw_event e,saved;int32_t reserve=2;
    uint32_t i,alt;
    for(alt=0;alt<2;++alt){
        uint32_t delay=rules.release[alt],wait=rules.wait[alt];
        memset(&s,0,sizeof(s));reserve=2;
        CHECK(!rf_grenade_throw_step(&s,&rules,alt?2:1,1,reserve,&e));CHECK(e.kind==1 && e.alternate==alt);
        CHECK(s.cooldown==wait); /* Both timers start with the press. */
        for(i=1;i<delay;++i){CHECK(!rf_grenade_throw_step(&s,&rules,0,1,reserve,&e));CHECK(!e.kind);}
        CHECK(!rf_grenade_throw_step(&s,&rules,0,1,reserve,&e));CHECK(e.kind==2 && e.alternate==alt && reserve==2);
        CHECK(!rf_grenade_throw_resolve(&s,1,&reserve));CHECK(reserve==1 && s.cooldown==wait-delay);
        CHECK(rf_grenade_throw_resolve(&s,1,&reserve)==RF_RANGE && reserve==1);
        for(i=delay+1;i<wait;++i){CHECK(!rf_grenade_throw_step(&s,&rules,1,1,reserve,&e));CHECK(!e.kind);}
        CHECK(s.cooldown==1);
        CHECK(!rf_grenade_throw_step(&s,&rules,1,1,reserve,&e));CHECK(e.kind==1); /* Held button throws again. */
    }
    /* No duplicate release while the caller has yet to answer. */
    memset(&s,0,sizeof(s));CHECK(!rf_grenade_throw_step(&s,&rules,1,1,1,&e));
    for(i=0;i<102;++i)CHECK(!rf_grenade_throw_step(&s,&rules,0,1,1,&e));CHECK(e.kind==2);
    CHECK(!rf_grenade_throw_step(&s,&rules,0,1,1,&e));CHECK(!e.kind && s.phase==2);
    /* A failed spawn keeps the round. */
    reserve=1;CHECK(!rf_grenade_throw_resolve(&s,0,&reserve));CHECK(reserve==1 && !s.phase);
    /* Selection change cancels the windup; the wait goes on. */
    memset(&s,0,sizeof(s));CHECK(!rf_grenade_throw_step(&s,&rules,3,1,1,&e));CHECK(e.kind==1 && e.alternate);
    CHECK(!rf_grenade_throw_step(&s,&rules,1,0,1,&e));CHECK(!s.phase && s.cooldown==149);
    CHECK(!rf_grenade_throw_step(&s,&rules,1,1,1,&e));CHECK(!e.kind);
    /* semi_automatic: one throw a press, and a new press does not wait. */
    memset(&s,0,sizeof(s));CHECK(!rf_grenade_throw_step(&s,&clicks,1,1,2,&e));
    for(i=0;i<102;++i)CHECK(!rf_grenade_throw_step(&s,&clicks,1,1,2,&e));CHECK(e.kind==2);
    reserve=2;CHECK(!rf_grenade_throw_resolve(&s,1,&reserve));
    CHECK(!rf_grenade_throw_step(&s,&clicks,1,1,reserve,&e));CHECK(!e.kind);
    CHECK(!rf_grenade_throw_step(&s,&clicks,0,1,reserve,&e));CHECK(!rf_grenade_throw_step(&s,&clicks,1,1,reserve,&e));CHECK(e.kind==1);
    /* Last reserve removed during windup cancels release, never underflows. */
    memset(&s,0,sizeof(s));CHECK(!rf_grenade_throw_step(&s,&rules,1,1,1,&e));
    for(i=0;i<102;++i)CHECK(!rf_grenade_throw_step(&s,&rules,0,1,0,&e));CHECK(!e.kind && !s.phase);
    /* 30 updates a second take the same time. */
    rf_tick_frames=2;memset(&s,0,sizeof(s));CHECK(!rf_grenade_throw_step(&s,&rules,1,1,1,&e));
    for(i=1;i<51;++i){CHECK(!rf_grenade_throw_step(&s,&rules,0,1,1,&e));CHECK(!e.kind);}
    CHECK(!rf_grenade_throw_step(&s,&rules,0,1,1,&e));CHECK(e.kind==2);rf_tick_frames=1;
    before=s;saved=e;CHECK(rf_grenade_throw_step(&s,&rules,4,1,1,&e)==RF_RANGE);
    bad.release[1]=0;CHECK(rf_grenade_throw_step(&s,&bad,1,1,1,&e)==RF_RANGE);
    CHECK(!memcmp(&before,&s,sizeof(s)) && !memcmp(&saved,&e,sizeof(e)));
    puts("grenade primary/alternate release, acknowledgement/ammo, cooldown/cancel passed");return 0;
}
