#ifndef SCENE_SUBMARINE_HOMING_INC
#define SCENE_SUBMARINE_HOMING_INC
#include "scene_submarine_weapon.inc"
/* 4c69a0/4c6d70/4c6ef0/4c6f60: every fifth of a second a missile without a
 * target takes the nearest one in its view cone (full angle), scanning range
 * and sight, friend or foe, and then keeps it. From the next step on it turns:
 * a thirtieth of a second's worth over Turn Time of its speed is added toward
 * the target and the speed restored. Within three units of a target it no
 * longer faces it bursts, and so it does at the end of its life.
 * LOS callback must use actual collision and exclude the launching host/driver. */
typedef struct scene_submarine_homing_candidate {
    uint32_t handle,alive,hostile,submerged;float position[3];
    uint32_t has_middle;float middle[3]; /* what it steers at, if not position (the eyes) */
} scene_submarine_homing_candidate;
typedef int (*scene_submarine_homing_los)(void *,const float start[3],const float end[3],
    uint32_t target,uint32_t source,uint32_t driver,uint32_t *clear);
typedef int (*scene_submarine_homing_reader)(void *,uint32_t index,scene_submarine_homing_candidate *out);
static float scene_submarine_homing_distance(const float delta[3])
{
    float a=fabsf(delta[0]),b=fabsf(delta[1]),c=fabsf(delta[2]),t;double part; /* 4fa7a0 */
    if(a<b){t=a;a=b;b=t;}if(b<c){t=b;b=c;c=t;}if(a<b){t=a;a=b;b=t;}
    part=(double)c*.125+(double)b*.25;return (float)(part*.5+part+a);
}
static uint32_t scene_submarine_homing_admits(const scene_submarine_homing_candidate *c,const scene_submarine_weapon_round *round)
{return c->alive && c->hostile && c->submerged && c->handle!=UINT32_MAX && c->handle!=round->source && c->handle!=round->driver;}
static int scene_submarine_homing_scan(scene_submarine_weapon_round *round,
    const scene_submarine_weapon_definition *definition,float dt,
    scene_submarine_homing_reader reader,void *reader_context,uint32_t count,
    scene_submarine_homing_los los,void *context,uint32_t *target)
{
    scene_submarine_weapon_round next;scene_submarine_homing_candidate c;double speed=0,length=0,dot=0;
    float delta[3];uint32_t i,k,clear;int status;
    if(!round||!definition||!target||(count&&!reader)||count>1024||!isfinite(dt)||dt<0||dt>.05f)return RF_RANGE;
    if(!isfinite(definition->turn_seconds)||definition->turn_seconds<=0||!isfinite(definition->view_degrees)||
       definition->view_degrees<=0||definition->view_degrees>360||!isfinite(definition->scan_range)||definition->scan_range<=0||
       !isfinite(definition->wakeup)||definition->wakeup<0||!isfinite(definition->lifetime)||definition->lifetime<=0||
       !isfinite(round->flight.remaining))return RF_FORMAT;
    if(!round->flight.active||definition->lifetime-round->flight.remaining<definition->wakeup||!dt){*target=UINT32_MAX;return RF_OK;}
    if(count&&!los)return RF_RANGE;
    for(k=0;k<3;k++){
        if(!isfinite(round->flight.position[k])||!isfinite(round->flight.velocity[k]))return RF_FORMAT;
        speed+=(double)round->flight.velocity[k]*round->flight.velocity[k];
    }
    if(!isfinite(speed)||speed<1e-12)return RF_FORMAT;
    speed=sqrt(speed);next=*round;
    if(!round->target) {
        float best=definition->scan_range;const double cone=cos((double)definition->view_degrees*.01745329238474369*.5);
        next.scan_wait-=dt;
        if(next.scan_wait>0){*round=next;*target=UINT32_MAX;return RF_OK;}
        for(i=0;i<count;i++) {
            float distance;
            memset(&c,0,sizeof(c));c.handle=UINT32_MAX;status=reader(reader_context,i,&c);if(status)return status;
            if(!scene_submarine_homing_admits(&c,round))continue;
            for(k=0,length=dot=0;k<3;k++){
                if(!isfinite(c.position[k]))return RF_FORMAT;
                delta[k]=c.position[k]-round->flight.position[k];length+=(double)delta[k]*delta[k];dot+=(double)delta[k]*round->flight.velocity[k];
            }
            distance=scene_submarine_homing_distance(delta);
            if(!isfinite(distance)||!(distance<best)||!(length>0)||dot<cone*speed*sqrt(length))continue;
            status=los(context,round->flight.position,c.position,c.handle,round->source,round->driver,&clear);if(status)return status;
            if(clear>1)return RF_FORMAT;
            if(!clear && c.has_middle){status=los(context,round->flight.position,c.middle,c.handle,round->source,round->driver,&clear);if(status)return status;}
            if(!clear)continue;
            best=distance;next.target=c.handle;
        }
        next.scan_wait=.2f;*round=next;*target=next.target?next.target:UINT32_MAX;return RF_OK;
    }
    for(i=0;i<count;i++) {
        memset(&c,0,sizeof(c));c.handle=UINT32_MAX;status=reader(reader_context,i,&c);if(status)return status;
        if(c.handle==round->target)break;
    }
    if(i==count){*target=UINT32_MAX;return RF_OK;} /* gone: it flies on */
    for(k=0;k<3;k++){delta[k]=(c.has_middle?c.middle:c.position)[k]-round->flight.position[k];
        if(!isfinite(delta[k]))return RF_FORMAT;length+=(double)delta[k]*delta[k];dot+=(double)delta[k]*round->flight.velocity[k];}
    *target=c.handle;length=sqrt(length);if(!(length>0))return RF_OK;
    {
        const float turn=(float)(1/(double)definition->turn_seconds*((double)dt*30.00029945373535)*(float)speed);double after=0;float keep;
        for(k=0;k<3;k++){next.flight.velocity[k]=(float)(next.flight.velocity[k]+(float)((float)(delta[k]/length)*(double)turn));
            after+=(double)next.flight.velocity[k]*next.flight.velocity[k];}
        if(!(after>1e-12))return RF_OK;
        keep=(float)((float)speed/sqrt(after));
        for(k=0;k<3;k++)next.flight.velocity[k]=(float)((double)next.flight.velocity[k]*keep);
    }
    if(length<=3 && dot<.9*speed*length)next.flight.remaining=fmin(next.flight.remaining,1e-5);
    *round=next;return RF_OK;
}
/* 4c6b9d: a missile whose time is up bursts where it is. */
static uint32_t scene_submarine_homing_spent(const scene_submarine_weapon_round *round,rf_weapon_flight_event *event)
{
    float length=0;uint32_t k;
    if(event->kind!=2 || round->flight.remaining>0)return 0;
    for(k=0;k<3;k++)length+=round->flight.velocity[k]*round->flight.velocity[k];
    length=sqrtf(length);if(!(length>0))return 0;
    memset(&event->contact,0,sizeof(event->contact));event->kind=1;event->contact.object=event->contact.room=event->contact.face=UINT32_MAX;
    memcpy(event->contact.hit.point,round->flight.position,12);
    for(k=0;k<3;k++)event->contact.hit.normal[k]=-round->flight.velocity[k]/length;
    return 1;
}
static int scene_submarine_homing_array_read(void *context,uint32_t index,scene_submarine_homing_candidate *out)
{
    *out=((const scene_submarine_homing_candidate *)context)[index];return RF_OK;
}
static inline int scene_submarine_homing_step(scene_submarine_weapon_round *round,
    const scene_submarine_weapon_definition *definition,float dt,
    const scene_submarine_homing_candidate *candidates,uint32_t count,
    scene_submarine_homing_los los,void *context,uint32_t *target)
{
    if(count&&!candidates)return RF_RANGE;
    return scene_submarine_homing_scan(round,definition,dt,scene_submarine_homing_array_read,
        (void *)candidates,count,los,context,target);
}
#endif
