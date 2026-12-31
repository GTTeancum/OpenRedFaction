#include "rf/glass.h"
#include "rf/effect.h"
#include "rf/entity.h"
#include "rf/geomod.h"
#include <math.h>
#include <string.h>
static double glass_range(rf_random_state *random,float low,float high)
{
    uint32_t draw;rf_random_next(random,&draw);
    return ((double)high-low)*((double)draw/32768.0)+low;
}
static int glass_finite(const float *v,uint32_t count)
{while(count--)if(!isfinite(v[count]))return 0;return 1;}
static double glass_unit(float v[3])
{
    double length=sqrt((double)v[0]*v[0]+(double)v[1]*v[1]+(double)v[2]*v[2]);uint32_t i;
    if(length>0)for(i=0;i<3;i++)v[i]=(float)(v[i]*(1.0/length));
    return length;
}
/* 4faf30: magnitudes in descending order, then a cheap length estimate. */
static double glass_estimate(const float offset[3])
{
    float a[3],swap;double tail;uint32_t i,j;
    for(i=0;i<3;i++)a[i]=fabsf(offset[i]);
    for(i=1;i<3;i++)for(j=i;j && a[j]>a[j-1];j--){swap=a[j];a[j]=a[j-1];a[j-1]=swap;}
    tail=(double)a[2]*.125+(double)a[1]*.25;return (tail+tail*.5)+a[0];
}
int rf_glass_shot(float *life,float damage,uint32_t flags_264,uint32_t flags_268,uint32_t grenade,uint32_t *broken)
{
    if(!life || !broken || !isfinite(*life) || !isfinite(damage))return RF_RANGE;
    *broken=0;if(flags_264&(0x40u|0x1000000u))return RF_OK;
    if(grenade || (flags_268&0x40u))damage=1000;
    *life-=damage;*broken=*life<=0;return RF_OK;
}
int rf_glass_blast(float *life,const float minimum[3],const float maximum[3],
    const float center[3],float radius,float damage,uint32_t *broken)
{
    double squared=0,share;uint32_t i;
    if(!life || !minimum || !maximum || !center || !broken || !isfinite(*life) || !glass_finite(minimum,3) ||
       !glass_finite(maximum,3) || !glass_finite(center,3) || !isfinite(radius) || radius<=0 || !isfinite(damage))return RF_RANGE;
    *broken=0;
    for(i=0;i<3;i++)if(center[i]+radius<minimum[i] || center[i]-radius>maximum[i])return RF_OK;
    for(i=0;i<3;i++){float middle=(minimum[i]+maximum[i])*.5f,gap=middle-center[i];squared+=(double)gap*gap;}
    share=(radius-sqrt(squared))/radius;if(share>0)*life=(float)(*life-share*damage);
    *broken=*life<0;return RF_OK;
}
int rf_glass_grid_open(const float corners[4][3],const float uv[4][2],const float normal[3],
    rf_random_state *random,rf_glass_grid *grid)
{
    float side[2][3],length[2],step[2],up[3],back[3],dot[2]={0,0};uint32_t i,j,k,n[2],rectangle;rf_random_state next;
    if(!corners || !uv || !normal || !random || !grid)return RF_RANGE;
    if(!glass_finite(corners[0],12) || !glass_finite(uv[0],8) || !glass_finite(normal,3))return RF_FORMAT;
    for(k=0;k<3;k++){side[0][k]=corners[3][k]-corners[0][k];side[1][k]=corners[1][k]-corners[0][k];back[k]=-normal[k];}
    memcpy(up,side[1],12);
    {float a[3],b[3],c[3];memcpy(a,side[0],12);memcpy(b,side[1],12);for(k=0;k<3;k++)c[k]=corners[2][k]-corners[1][k];
     length[0]=(float)glass_unit(a);length[1]=(float)glass_unit(b);glass_unit(c);
     for(k=0;k<3;k++){dot[0]+=a[k]*b[k];dot[1]+=b[k]*c[k];}}
    if(!(length[0]>0) || !(length[1]>0) || !(glass_unit(back)>0))return RF_FORMAT;
    rectangle=fabsf(dot[0])<.0001f && fabsf(dot[1])<.0001f; /* 490d59..490d95 */
    for(k=0;k<2;k++) {
        double cells=floor((double)length[k]*4);n[k]=cells+2>RF_GLASS_GRID?RF_GLASS_GRID:(uint32_t)cells+2;
        step[k]=length[k]/(float)(n[k]-1);
    }
    /* 4fd0a0(-normal, side): forward is the back of the face, up the second side. */
    glass_unit(up);
    memcpy(grid->basis+6,back,12);
    for(k=0;k<3;k++)grid->basis[k]=up[(k+1)%3]*back[(k+2)%3]-up[(k+2)%3]*back[(k+1)%3];
    if(!(glass_unit(grid->basis)>0))return RF_FORMAT;
    for(k=0;k<3;k++)grid->basis[3+k]=back[(k+1)%3]*grid->basis[(k+2)%3]-back[(k+2)%3]*grid->basis[(k+1)%3];
    grid->count[0]=n[0];grid->count[1]=n[1];next=*random;
    for(i=0;i<n[0];i++)for(j=0;j<n[1];j++) {
        grid->points[i][j].uv[0]=i+1==n[0]?length[0]:i*step[0];grid->points[i][j].uv[1]=j+1==n[1]?length[1]:j*step[1];
    }
    /* Draw order: both long borders together, both short ones, then the interior. */
    for(i=1;i+1<n[0];i++){grid->points[i][0].uv[0]=(float)(glass_range(&next,-.45f,.45f)*step[0]+i*step[0]);
        grid->points[i][n[1]-1].uv[0]=(float)(glass_range(&next,-.45f,.45f)*step[0]+i*step[0]);}
    for(j=1;j+1<n[1];j++){grid->points[0][j].uv[1]=(float)(glass_range(&next,-.45f,.45f)*step[1]+j*step[1]);
        grid->points[n[0]-1][j].uv[1]=(float)(glass_range(&next,-.45f,.45f)*step[1]+j*step[1]);}
    for(i=1;i+1<n[0];i++)for(j=1;j+1<n[1];j++) {
        grid->points[i][j].uv[1]=(float)((glass_range(&next,-.45f,.45f)+j)*step[1]);
        grid->points[i][j].uv[0]=(float)((glass_range(&next,-.45f,.45f)+i)*step[0]);
    }
    for(i=0;i<n[0];i++)for(j=0;j<n[1];j++) {
        rf_glass_point *p=grid->points[i]+j;float x=p->uv[0],y=p->uv[1],s=x/length[0],t=y/length[1];
        if(rectangle) { /* 492932..49299e: opposite-corner texture span on each side */
            for(k=0;k<3;k++)p->position[k]=(float)((double)grid->basis[k]*x+(double)grid->basis[3+k]*y+corners[0][k]);
            p->uv[0]=(uv[2][0]-uv[0][0])*x/length[0]+uv[0][0];p->uv[1]=(uv[2][1]-uv[0][1])*y/length[1]+uv[0][1];
        } else {
            for(k=0;k<3;k++)p->position[k]=(1-s)*((1-t)*corners[0][k]+t*corners[1][k])+s*((1-t)*corners[3][k]+t*corners[2][k]);
            for(k=0;k<2;k++)p->uv[k]=(1-s)*((1-t)*uv[0][k]+t*uv[1][k])+s*((1-t)*uv[3][k]+t*uv[2][k]);
        }
    }
    *random=next;return RF_OK;
}
static int glass_spin(rf_glass_shard *shard,rf_random_state *random)
{
    int status=rf_particle_cone_sample(-1,random,shard->axis);if(status)return status;
    shard->spin=(float)glass_range(random,3.14159274f,6.28318548f);return RF_OK;
}
int rf_glass_shard_open(const rf_glass_grid *grid,uint32_t i,uint32_t j,rf_random_state *random,rf_glass_shard *shard)
{
    static const unsigned char cell[4][2]={{0,0},{0,1},{1,1},{1,0}};rf_glass_shard value={0};uint32_t k,m;int status;
    if(!grid || !random || !shard || grid->count[0]>RF_GLASS_GRID || grid->count[1]>RF_GLASS_GRID ||
       i+1>=grid->count[0] || j+1>=grid->count[1])return RF_RANGE;
    for(k=0;k<4;k++)for(m=0;m<3;m++)value.position[m]+=grid->points[i+cell[k][0]][j+cell[k][1]].position[m];
    for(m=0;m<3;m++)value.position[m]*=.25f;
    memcpy(value.basis,grid->basis,36);
    for(k=0;k<4;k++) {
        const rf_glass_point *p=&grid->points[i+cell[k][0]][j+cell[k][1]];float offset[3],length;
        for(m=0;m<3;m++)offset[m]=p->position[m]-value.position[m];
        for(m=0;m<3;m++)
            value.corners[k][m]=offset[0]*value.basis[m*3]+offset[1]*value.basis[m*3+1]+offset[2]*value.basis[m*3+2];
        length=(float)glass_estimate(offset);if(length>value.radius)value.radius=length;
        memcpy(value.uv[k],p->uv,8);
    }
    status=glass_spin(&value,random);if(status)return status;
    value.bounces=(int32_t)floor(glass_range(random,3,6));
    value.room=value.rest=UINT32_MAX;*shard=value;return RF_OK;
}
int rf_glass_shard_respin(rf_glass_shard *shard,rf_random_state *random)
{
    int status;if(!shard || !random)return RF_RANGE;
    status=glass_spin(shard,random);if(status)return status;
    shard->bounces=(int32_t)floor(glass_range(random,3,6));shard->rest=UINT32_MAX;return RF_OK;
}
int rf_glass_shard_launch(rf_glass_shard *shard,const float point[3],const float *direction,rf_random_state *random)
{
    float axis[3],away[3];double distance;uint32_t k;int status;
    if(!shard || !point || !random || !glass_finite(point,3) || (direction && !glass_finite(direction,3)))return RF_RANGE;
    for(k=0;k<3;k++)away[k]=shard->position[k]-point[k];
    distance=glass_unit(away);shard->hang=0;
    if(!direction) { /* 4920f0(shard,point,0) */
        if(!(distance>0))return RF_OK;
        status=rf_particle_cone_oriented(away,.97f,random,axis);if(status)return status;
        for(k=0;k<3;k++)shard->velocity[k]=axis[k]*4;return RF_OK;
    }
    status=rf_particle_cone_oriented(direction,.97f,random,axis);if(status)return status;
    if((float)distance<.5f) {
        float speed=(float)glass_range(random,1,8);
        for(k=0;k<3;k++)shard->velocity[k]=axis[k]*speed;
    } else {
        int32_t delay=(int32_t)glass_range(random,100,500);
        delay-=(int32_t)((float)distance*-200.0);
        memset(shard->velocity,0,12);shard->hang=(float)(delay*.001);
    }
    return RF_OK;
}
int rf_glass_shard_blast(rf_glass_shard *shard,const float center[3],float radius,rf_random_state *random,uint32_t *thrown)
{
    float away[3],axis[3];uint32_t k;int status;
    if(!shard || !center || !random || !thrown || !glass_finite(center,3) || !isfinite(radius))return RF_RANGE;
    *thrown=0;for(k=0;k<3;k++)away[k]=shard->position[k]-center[k];
    if(!(glass_estimate(away)<radius) || !(glass_unit(away)>0))return RF_OK;
    shard->bounces=(int32_t)floor(glass_range(random,3,5));shard->hang=0;
    status=rf_particle_cone_oriented(away,.97f,random,axis);if(status)return status;
    for(k=0;k<3;k++)shard->velocity[k]=axis[k]*10;
    *thrown=1;return RF_OK;
}
int rf_glass_shard_contact(rf_glass_shard *shard,const float point[3],const float normal[3],
    float dt,float gravity,rf_random_state *random,uint32_t *settled)
{
    rf_geomod_debris_bounce bounce;uint32_t k;int status;
    if(!shard || !point || !normal || !random || !settled || !glass_finite(point,3) || !glass_finite(normal,3))return RF_RANGE;
    *settled=0;
    if(normal[1]>=.7f && --shard->bounces<=0) {
        float axis[3],basis[3][3];
        status=rf_particle_cone_oriented(normal,.95f,random,axis);if(status)return status;
        status=rf_entity_navigation_basis(axis,basis);if(status)return status;
        memcpy(shard->basis,basis,36);
        for(k=0;k<3;k++){shard->position[k]=point[k]+normal[k]*.001f;shard->position[k]+=normal[k]*.001f;}
        *settled=1;return RF_OK;
    }
    /* 49169a..4917bc is the rock debris response 48fac9 instruction for instruction. */
    status=rf_geomod_debris_contact(shard->velocity,normal,dt,gravity,random,&bounce);if(status)return status;
    memcpy(shard->velocity,bounce.velocity,12);memcpy(shard->axis,bounce.spin_axis,12);shard->spin=bounce.spin_rate;
    return RF_OK;
}
int rf_glass_shard_turn(rf_glass_shard *shard,float dt,float gravity)
{
    int status;if(!shard)return RF_RANGE;
    status=rf_geomod_debris_gravity(shard->velocity[1],gravity,dt,&shard->velocity[1]);if(status)return status;
    return rf_geomod_debris_rotate(shard->basis,shard->axis,shard->spin,dt,shard->basis);
}
