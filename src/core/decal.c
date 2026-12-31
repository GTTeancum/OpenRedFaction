#include "rf/decal.h"
#include "rf/collision.h"
#include <float.h>
#include <math.h>
#include <string.h>
static double dot3(const float a[3],const float b[3])
{return ((double)a[0]*b[0]+(double)a[1]*b[1])+(double)a[2]*b[2];}
static double side(const float plane[4],const float point[3]){return dot3(plane,point)+plane[3];}
void rf_decal_prepare(rf_decal *d)
{
    /* Basis row, sign and extent of each plane, in the original's order. */
    static const uint8_t rows[3]={1,2,0};uint32_t i,j;float radius=d->extent[0];
    for(i=0;i<3;i++) {
        const float *axis=d->basis+rows[i]*3;float half=(float)((double)d->extent[rows[i]]*.5);
        for(j=0;j<2;j++) {
            float *plane=d->planes[i*2+j],point[3];uint32_t k;
            for(k=0;k<3;k++) {
                float step=(float)((double)axis[k]*half);
                point[k]=j?d->position[k]-step:d->position[k]+step;plane[k]=j?-axis[k]:axis[k];
            }
            plane[3]=(float)-dot3(plane,point);
        }
    }
    if(d->extent[1]>radius)radius=d->extent[1];
    if(d->extent[2]>radius)radius=d->extent[2];
    radius=(float)((double)radius*.5*1.7320508f);
    for(i=0;i<3;i++){d->minimum[i]=d->position[i]-radius;d->maximum[i]=d->position[i]+radius;}
}
static int overlap(const float amin[3],const float amax[3],const float bmin[3],const float bmax[3])
{
    uint32_t i;for(i=0;i<3;i++)if(amin[i]>bmax[i] || amax[i]<bmin[i])return 0;
    return 1;
}
/* 4d20f0: distance to the face itself, not to its plane. */
static double face_distance(const float plane[4],const float point[3],const float (*v)[3],uint32_t count)
{
    float foot[3],off=(float)side(plane,point);double best=DBL_MAX;uint32_t i,k,inside=0;
    for(i=0;i<3;i++)foot[i]=point[i]-(float)((double)plane[i]*off);
    if(!rf_collision_polygon_contains(plane,foot,v,count,&inside) && inside)
        {float d[3];for(i=0;i<3;i++)d[i]=point[i]-foot[i];return sqrt(dot3(d,d));}
    for(i=0;i<count;i++) {
        const float *a=v[i],*b=v[(i+1)%count];float edge[3],away[3];double length,t;
        for(k=0;k<3;k++){edge[k]=b[k]-a[k];away[k]=point[k]-a[k];}
        length=dot3(edge,edge);t=length>0?dot3(away,edge)/length:0;t=t<0?0:t>1?1:t;
        for(k=0;k<3;k++)away[k]=(float)(away[k]-edge[k]*t);
        length=sqrt(dot3(away,away));if(length<best)best=length;
    }
    return best;
}
int rf_decal_near(const rf_decal *d,const float plane[4],const float minimum[3],const float maximum[3],
    uint32_t face_flags,int32_t portal,const float (*vertices)[3],uint32_t count)
{
    float radius=d->extent[0],low[3],high[3];uint32_t i;
    if(d->extent[1]>radius)radius=d->extent[1];
    if(d->extent[2]>radius)radius=d->extent[2];
    radius=(float)((double)radius*.5);
    /* The supplied basis still points out of the surface here. */
    if(portal>0 || face_flags&(4u|0x10u) || count<3 || !(dot3(plane,d->basis+6)>-.5))return 0;
    for(i=0;i<3;i++){low[i]=d->position[i]-radius;high[i]=d->position[i]+radius;}
    return overlap(minimum,maximum,low,high) && face_distance(plane,d->position,vertices,count)<radius;
}
static void cross(const float a[3],const float b[3],float out[3])
{
    float value[3];
    value[0]=(float)((double)a[1]*b[2]-(double)a[2]*b[1]);value[1]=(float)((double)a[2]*b[0]-(double)a[0]*b[2]);
    value[2]=(float)((double)a[0]*b[1]-(double)a[1]*b[0]);memcpy(out,value,sizeof(value));
}
static float unit(float v[3])
{
    double length=sqrt(dot3(v,v));uint32_t i;
    if(length==0)return 0;
    for(i=0;i<3;i++)v[i]=(float)(v[i]/length);
    return (float)length;
}
/* 4fcfa0 */
void rf_decal_basis(const float f[3],float b[9])
{
    memcpy(b+6,f,12);b[1]=0;
    if(fabsf(f[0])<.0001f && fabsf(f[2])<.0001f) {
        b[0]=1;b[2]=0;b[3]=b[4]=0;b[6]=b[8]=0;b[7]=f[1]<0?-1.f:1.f;b[5]=-b[7];
    } else {
        b[0]=f[2];b[2]=-f[0];unit(b);cross(b+6,b,b+3);
    }
}
void rf_decal_orient(rf_decal *d,const float normals[3],const float turn[3])
{
    float inward[3];uint32_t i;
    if(normals[0]==0 && normals[1]==0 && normals[2]==0)return;
    memcpy(inward,normals,12);unit(inward);
    for(i=0;i<3;i++)inward[i]=-inward[i];
    if(d->flags&RF_DECAL_SPIN) {
        float right[3];cross(turn,inward,right);
        if(unit(right)!=0) {
            /* 4fd170 */
            memcpy(d->basis+6,inward,12);unit(d->basis+6);memcpy(d->basis,right,12);
            cross(d->basis+6,d->basis,d->basis+3);
            if(unit(d->basis+3)!=0){cross(d->basis+3,d->basis+6,d->basis);return;}
        }
    }
    rf_decal_basis(inward,d->basis);
}
/* 54a1c0: one plane; points up to .0001 outside still count as inside. */
static uint32_t clip_plane(const float plane[4],const float (*in)[3],uint32_t count,float (*out)[3])
{
    uint32_t i,k,n=0;
    for(i=0;i<count;i++) {
        const float *a=in[i],*b=in[(i+1)%count];
        uint32_t inside=!(side(plane,a)>(double).0001f),next=!(side(plane,b)>(double).0001f);
        if(inside && n<RF_DECAL_VERTICES)memcpy(out[n++],a,12);
        if(inside!=next && n<RF_DECAL_VERTICES) {
            float da=(float)-dot3(a,plane);double db=-dot3(b,plane);
            float t=(float)(((double)plane[3]-da)/(db-da));
            for(k=0;k<3;k++){float delta=b[k]-a[k];delta=(float)((double)delta*t);out[n][k]=a[k]+delta;}
            ++n;
        }
    }
    return n;
}
uint32_t rf_decal_clip(const rf_decal *d,const float plane[4],const float minimum[3],const float maximum[3],
    uint32_t face_flags,int32_t portal,const float (*vertices)[3],uint32_t count,float out[RF_DECAL_VERTICES][3])
{
    float work[2][RF_DECAL_VERTICES][3],nearest[3],farthest[3];uint32_t i,n,at=0;
    /* Portals, liquid, scrolling (0x10, 4d6910), 0x80 and invisible (0x2000)
     * surfaces take no marks. */
    if(portal>0 || face_flags&(4u|0x10u|0x80u|0x2000u) || count<3 || count>RF_DECAL_VERTICES)return 0;
    if(!overlap(minimum,maximum,d->minimum,d->maximum))return 0;
    for(i=0;i<3;i++) { /* 5399a0: the plane must cross the box */
        nearest[i]=plane[i]>0?d->minimum[i]:d->maximum[i];farthest[i]=plane[i]>0?d->maximum[i]:d->minimum[i];
    }
    if(side(plane,nearest)>0 || side(plane,farthest)<0)return 0;
    if(dot3(d->basis+6,plane)>-.25)return 0;
    memcpy(work[0],vertices,count*12);n=count;
    for(i=0;i<6;i++) {
        n=clip_plane(d->planes[i],(const float (*)[3])work[at],n,work[at^1]);at^=1;
        if(n<3)return 0;
    }
    memcpy(out,work[at],n*12);return n;
}
static float clamp01(float v){return v<0?0:v>1?1:v;}
void rf_decal_uv(const rf_decal *d,const float (*p)[3],uint32_t count,float (*uv)[2])
{
    uint32_t i,k;float scale[2]={1,1};
    if(d->flags&RF_DECAL_LEVEL) {
        if(d->flags&RF_DECAL_TILE_U)scale[0]=(float)((double)d->extent[0]/d->extent[1]*d->tiling);
        else if(d->flags&RF_DECAL_TILE_V)scale[1]=(float)((double)d->extent[1]/d->extent[0]*d->tiling);
    }
    for(i=0;i<count;i++) {
        uv[i][0]=(float)(-(side(d->planes[5],p[i])/d->extent[0])*scale[0]);
        uv[i][1]=(float)(-(side(d->planes[0],p[i])/d->extent[1])*scale[1]);
        if(!(d->flags&RF_DECAL_LEVEL))for(k=0;k<2;k++)uv[i][k]=clamp01(uv[i][k]);
    }
    /* 4d67d0: a tiled axis restarts at the whole number under its smallest value. */
    if(d->flags&RF_DECAL_LEVEL && d->flags&(RF_DECAL_TILE_U|RF_DECAL_TILE_V)) {
        uint32_t axis=(d->flags&(RF_DECAL_TILE_U|RF_DECAL_TILE_V))==RF_DECAL_TILE_U?0:1,outside=0;float low=FLT_MAX,base;
        for(i=0;i<count;i++){outside|=uv[i][axis]<0 || uv[i][axis]>1;if(uv[i][axis]<low)low=uv[i][axis];}
        if(outside){base=floorf(low);for(i=0;i<count;i++)uv[i][axis]-=base;}
    }
}
