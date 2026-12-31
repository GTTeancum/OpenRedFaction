#include "rf/clutter_damage.h"
#include "rf/timer.h"
#include <math.h>
#include <float.h>
static int valid(const rf_clutter_gameplay_definition *d,
    const rf_clutter_damage_state *s,float damage,int32_t type,
    const rf_clutter_damage_result *out)
{
    if(!d || !s || !out || !isfinite(s->health) || !isfinite(damage) ||
       type< -1 || type>10 || (type>=0 && !isfinite(d->damage_factors[type])))return RF_RANGE;
    return RF_OK;
}
static void describe(rf_clutter_damage_result *r)
{
    r->health_break_due=r->state.health<=0;
    r->retirement_marked=(r->state.object_flags&2)!=0;
}
int rf_clutter_damage_apply(const rf_clutter_gameplay_definition *d,
    const rf_clutter_damage_state *s,float damage,int32_t type,
    rf_clutter_damage_result *out)
{
    rf_clutter_damage_result r;double effective,health;int status=valid(d,s,damage,type,out);
    if(status)return status;
    effective=(double)damage*(type<0?1.0:(double)d->damage_factors[type]);
    health=(double)s->health-effective;
    if(!isfinite(health) || health>FLT_MAX || health< -FLT_MAX)return RF_RANGE;
    r.state=*s;r.state.health=(float)health;r.admitted=1;
    /*41029c stores float but41029f compares the still-live x87 intermediate. */
    if(health<=0)r.state.killing_type=type;
    describe(&r);*out=r;return RF_OK;
}
int rf_clutter_damage_receive(const rf_clutter_gameplay_definition *d,
    const rf_clutter_damage_state *s,float damage,int32_t type,
    uint32_t override_protection,rf_clutter_damage_result *out)
{
    rf_clutter_damage_result r;int status=valid(d,s,damage,type,out);
    if(status)return status;
    r.state=*s;r.admitted=0;
    if(damage>=.001f){
        r.state.object_flags|=0x200000u;
        if(override_protection || !(r.state.object_flags&4u)){
            status=rf_clutter_damage_apply(d,&r.state,damage,type,&r);
            if(status)return status;
        }
    }
    describe(&r);*out=r;return RF_OK;
}
int rf_prop_break_step(uint32_t class_flags,int32_t killing_type,uint32_t has_remains,int32_t explosion,uint32_t explosion_particles,
    int32_t now,int32_t *class_timer,rf_prop_break *state,uint32_t *actions)
{
    uint32_t done=0,debris=1;int32_t timer;rf_prop_break next;int status,over;
    if(!class_timer || !state || !actions)return RF_RANGE;
    timer=*class_timer;next=*state;
    if(explosion!=-1) {
        status=rf_timer_expired(timer,now,&over);if(status)return status;
        if(over){status=rf_timer_set(&timer,now,50);if(status)return status;done|=RF_PROP_EXPLODE;}
    }
    if(class_flags&0x10u) {
        if(killing_type<0 || killing_type>2)has_remains=0;
        else {debris=0;if(!next.splintered){next.splintered=1;done|=RF_PROP_SHARDS;}}
    }
    if(has_remains) {
        if(next.deadline<0){status=rf_timer_set(&next.deadline,now,75);if(status)return status;}
        else {status=rf_timer_expired(next.deadline,now,&over);if(status)return status;if(over)done|=RF_PROP_REPLACE|RF_PROP_DEAD;}
    } else done|=RF_PROP_DEAD|(debris && !(explosion!=-1 && explosion_particles)?RF_PROP_DEBRIS:0);
    *class_timer=timer;*state=next;*actions=done;return RF_OK;
}
