/* A four-wheeled hull driven about a walled yard: rf_vehicle_rigid_step with the
 * scene's hull sweep and the authored kind of springs. */
#include "rf/geometry.h"
#include "rf/vehicle_suspension.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int campaign_body_query_batch_for(const rf_geometry_collision_world *w,
    const rf_collision_body_query *q,rf_geometry_body_hit *h,uint32_t *f,
    rf_collision_sweep_batch *b,const rf_geometry_collision_movers *m)
{(void)w;(void)q;(void)h;(void)f;(void)b;(void)m;return RF_RANGE;}
#include "../src/diagnostic/scene_vehicle_collision.inc"
static int scene_vehicle_crush_collect(const scene_vehicle_collision *c,const rf_vehicle_rigid_state *s,const float next[3])
{(void)c;(void)s;(void)next;return RF_OK;}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"vehicle walls line %d: %s\n",__LINE__,#x);return 1;}}while(0)
/* floor, then four walls 15 units from the middle */
static const float planes[5][4]={{0,1,0,0},{1,0,0,-15},{-1,0,0,-15},{0,0,1,-15},{0,0,-1,-15}};
static scene_vehicle_collision hull;static rf_vehicle_spring springs[4];static rf_vehicle_rigid_parameters car;
static uint32_t contacts;static float hardest;
static float gap(uint32_t p,const float *at){return planes[p][0]*at[0]+planes[p][1]*at[1]+planes[p][2]*at[2]-planes[p][3];}
static int query(void *context,const rf_collision_body_query *q,rf_geometry_body_hit *h,uint32_t *found)
{
    uint32_t i,j,k,p;float best=q->limit;(void)context;*found=0;
    for(i=0;i<q->count;i++)for(p=0;p<5;p++) {
        float start[3],end[3],a,b,t;
        for(j=0;j<3;j++){start[j]=q->start[j];end[j]=q->end[j];
            for(k=0;k<3;k++){start[j]+=q->spheres[i].center[k]*((const float *)q->matrix)[k*3+j];end[j]+=q->spheres[i].center[k]*((const float *)q->matrix)[k*3+j];}}
        a=gap(p,start)-q->spheres[i].radius;b=gap(p,end)-q->spheres[i].radius;
        if(b>=a || b>=0 || a<=-q->spheres[i].radius)continue;
        t=a>0?a/(a-b):0;if(t>best)continue;
        best=t;*found=1;memset(h,0,sizeof(*h));h->contact.fraction=t;memcpy(h->contact.normal,planes[p],12);h->solid=UINT32_MAX;h->room=1;h->sphere=i;
        for(j=0;j<3;j++)h->contact.point[j]=start[j]+(end[j]-start[j])*t-planes[p][j]*(q->spheres[i].radius+fminf(a,0));
    }
    return RF_OK;
}
static int wheel(void *context,const float start[3],const float end[3],float radius,rf_vehicle_spring_hit *hit)
{
    float a=start[1]-radius,b=end[1]-radius;(void)context;
    if(b>=0)return RF_OK;
    hit->matched=1;hit->fraction=a>0?a/(a-b):0;hit->material=1;hit->material_id=1;return RF_OK;
}
static int support(void *context,const rf_vehicle_rigid_state *s,rf_vehicle_rigid_support *out)
{
    rf_vehicle_suspension_result r;int status;(void)context;
    status=rf_vehicle_suspension_sample(s,car.mass,springs,4,wheel,NULL,&r);if(!status)*out=r.support;return status;
}
static int sweep(void *context,const rf_vehicle_rigid_state *s,const rf_vehicle_rigid_proposal *p,rf_vehicle_rigid_hit *h,uint32_t *found)
{int status=scene_vehicle_collision_sweep(context,s,p,h,found);contacts+=*found;return status;}
static void crash(void *context,float speed){(void)context;if(speed>hardest)hardest=speed;}
static float inside(const rf_vehicle_rigid_state *s)
{
    float worst=99;uint32_t i,j,k,p;
    for(i=0;i<hull.count;i++)for(p=0;p<5;p++){float at[3];
        for(j=0;j<3;j++){at[j]=s->position[j];for(k=0;k<3;k++)at[j]+=hull.spheres[i].center[k]*s->orientation[k*3+j];}
        worst=fminf(worst,gap(p,at)-hull.spheres[i].radius);}
    return worst;
}
int main(void)
{
    static rf_collision_body_sphere body[6]={{{0,.2f,1.5f},.9f},{{0,.2f,-1.5f},.9f},{{1,-.4f,1.4f},.4f},{{-1,-.4f,1.4f},.4f},{{1,-.4f,-1.4f},.4f},{{-1,-.4f,-1.4f},.4f}};
    rf_vehicle_rigid_backend backend={&hull,support,NULL,sweep,crash};rf_vehicle_rigid_state s,start={0};
    rf_vehicle_rigid_command c={0};uint32_t i,frame,seed=12345;float worst=99,still=0;
    hull.spheres=body;hull.count=6;hull.radius=3;hull.query=query;
    for(i=0;i<4;i++){memcpy(springs[i].center,body[2+i].center,12);springs[i].radius=.4f;springs[i].constant=8;springs[i].length=.5f;}
    car=(rf_vehicle_rigid_parameters){1000,15,10,1.5f,3,9.8f,.1f};
    start.position[1]=1.3f;start.orientation[0]=start.orientation[4]=start.orientation[8]=1;
    start.inverse_inertia[0]=1/1900.f;start.inverse_inertia[4]=1/2200.f;start.inverse_inertia[8]=1/700.f;
    /* It settles on its wheels and stays. */
    s=start;for(frame=0;frame<600;frame++)CHECK(!rf_vehicle_rigid_step(&s,&car,&c,1/60.f,&backend));
    CHECK(fabsf(s.position[0])<.01f && fabsf(s.position[2])<.01f && s.orientation[4]>.999f && s.position[1]>.8f && fabsf(s.velocity[1])<.05f);
    start=s;
    /* Nose first into a wall: it stops short, is not turned and can back out. */
    c=(rf_vehicle_rigid_command){1,0,1,0};contacts=0;
    for(frame=0;frame<240;frame++)CHECK(!rf_vehicle_rigid_step(&s,&car,&c,1/60.f,&backend));
    CHECK(contacts && inside(&s)>-.02f && s.position[2]>11 && fabsf(s.orientation[6])<.05f && fabsf(s.velocity[2])<3);
    c.throttle=-1;for(frame=0;frame<120;frame++)CHECK(!rf_vehicle_rigid_step(&s,&car,&c,1/60.f,&backend));
    CHECK(s.position[2]<8);
    /* A glancing hit swings the nose along the wall. */
    s=start;s.orientation[0]=s.orientation[8]=cosf(.9f);s.orientation[6]=sinf(.9f);s.orientation[2]=-sinf(.9f);s.position[0]=8;c.throttle=1;
    for(frame=0;frame<90;frame++)CHECK(!rf_vehicle_rigid_step(&s,&car,&c,1/60.f,&backend));
    CHECK(inside(&s)>-.02f && s.orientation[6]<sinf(.9f)-.05f && s.position[2]>3);
    /* Anyhow at 60 and 30 updates a second: never through a wall, never held for good. */
    for(i=0;i<8;i++){
        float dt=i&1?1/30.f:1/60.f,quiet=0;s=start;
        for(frame=0;frame<3000;frame++){
            float before[3];uint32_t k;float moved=0;memcpy(before,s.position,12);
            if(!(frame%40)){seed=seed*1103515245u+12345u;c.throttle=(seed>>16&3)?1.f:-1.f;c.turn=(float)((int)(seed>>18&7)-3)/3;if(c.turn>1)c.turn=1;c.slow_turn=i>>1&1;}
            CHECK(!rf_vehicle_rigid_step(&s,&car,&c,dt,&backend));
            for(k=0;k<3;k++)moved+=fabsf(s.position[k]-before[k]);
            quiet=moved<1e-4f?quiet+dt:0;still=fmaxf(still,quiet);worst=fminf(worst,inside(&s));
        }
    }
    printf("deepest %.4f, longest standstill %.2f s, hardest landing %.1f\n",worst,still,hardest);
    /* A turning corner may dip into a wall for a moment, never to a wheel's middle. */
    CHECK(worst>-.3f && still<3);
    puts("SCENE_VEHICLE_WALLS PASS");return 0;
}
