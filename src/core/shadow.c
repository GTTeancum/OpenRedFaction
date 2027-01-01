#include "rf/shadow.h"
#include "rf/vpp.h"
#include <math.h>
#include <string.h>
float rf_shadow_fade(float distance)
{
    if(!(distance<13.f))return 0;
    return distance<7.5f?1.f:(float)(1.0-((double)distance-7.5)/5.5);
}
/* 4facb0: rows times the vector's parts. */
static void turned(const float v[3],const float m[9],float out[3])
{
    float value[3];uint32_t k;
    for(k=0;k<3;k++)value[k]=(float)((double)v[0]*m[k]+(double)v[1]*m[3+k]+(double)v[2]*m[6+k]);
    memcpy(out,value,sizeof(value));
}
/* 4162f0 */
static void plane(const float normal[3],const float point[3],float out[4])
{
    memcpy(out,normal,12);
    out[3]=(float)-((double)normal[0]*point[0]+(double)normal[1]*point[1]+(double)normal[2]*point[2]);
}
int rf_shadow_build(rf_shadow *s,const float center[3],const float right[3],float radius,float alpha)
{
    static const float sides[4][2]={{-1,0},{0,1},{1,0},{0,-1}},corners[4][2]={{-1,-1},{-1,1},{1,1},{1,-1}};
    static const float up[3]={0,1,0},down[3]={0,-1,0};float low[3],normal[3],half,reach;uint32_t i,k;
    if(!s || !center || !right || !(radius>0) || !isfinite(radius) || !isfinite(alpha))return RF_RANGE;
    for(k=0;k<3;k++)if(!isfinite(center[k]) || !isfinite(right[k]))return RF_RANGE;
    memcpy(s->light,center,12);s->light[1]=(float)(center[1]+(double)radius*3.0);
    memcpy(low,center,12);low[1]=(float)(center[1]-(double)radius*2.5);
    s->height=s->light[1]-low[1];s->alpha=alpha;
    /* 4caf9a up x right, with right as it is */
    memcpy(s->turn,right,12);memcpy(s->turn+3,up,12);s->turn[6]=right[2];s->turn[7]=0;s->turn[8]=-right[0];
    {
        /* 509320: the cone that just holds a ball of the radius at the center;
         * 4cac58 and 4caf46 halve its opening once more than that takes */
        double ratio=((double)s->light[1]-center[1])/radius;half=(float)asin(1.0/ratio);
    }
    s->tangent=(float)tan((double)half*.5);
    s->size=(float)((double)s->height/((double)s->light[1]-center[1])*.9f);
    reach=(float)((double)s->height*s->tangent);
    plane(down,low,s->planes[0]);plane(up,center,s->planes[5]);
    for(i=0;i<4;i++) {
        double length;float value[3]={sides[i][0],s->tangent,sides[i][1]};
        length=sqrt((double)value[0]*value[0]+(double)value[1]*value[1]+(double)value[2]*value[2]);
        for(k=0;k<3;k++)normal[k]=(float)(value[k]/length);
        turned(normal,s->turn,normal);plane(normal,s->light,s->planes[1+i]);
    }
    for(i=0;i<4;i++) {
        float value[3]={corners[i][0]*reach,0,corners[i][1]*reach};
        turned(value,s->turn,value);for(k=0;k<3;k++)value[k]+=low[k];
        for(k=0;k<3;k++){if(!i || value[k]<s->minimum[k])s->minimum[k]=value[k];if(!i || value[k]>s->maximum[k])s->maximum[k]=value[k];}
    }
    s->minimum[1]=low[1];s->maximum[1]=center[1];
    return RF_OK;
}
static double outside(const float p[4],const float v[3])
{return (double)p[0]*v[0]+(double)p[1]*v[1]+(double)p[2]*v[2]+p[3];}
uint32_t rf_shadow_face(const rf_shadow *s,float normal_y,uint32_t face_flags,int32_t portal,
    const float (*vertices)[3],uint32_t count,float out[RF_SHADOW_VERTICES][3],float uv[RF_SHADOW_VERTICES][2])
{
    float work[2][RF_SHADOW_VERTICES][3];uint32_t n=count,at=0,i,j,k;double divisor;
    if(!s || !vertices || !out || !uv || portal>0 || (face_flags&0x44u) || normal_y<.1f || n<3 || n>=RF_SHADOW_VERTICES)return 0;
    memcpy(work[0],vertices,n*12);
    for(i=0;i<6;i++) {
        float (*in)[3]=work[at],(*to)[3]=work[at^1];uint32_t m=0;
        for(j=0;j<n;j++) {
            const float *a=in[j],*b=in[(j+1)%n];double da=outside(s->planes[i],a),db=outside(s->planes[i],b);
            uint32_t keep=!(da>1e-4f),next=!(db>1e-4f);
            if(m+2>RF_SHADOW_VERTICES)return 0;
            if(keep)memcpy(to[m++],a,12);
            if(keep!=next) {
                float t=(float)(da/(da-db));
                for(k=0;k<3;k++)to[m][k]=(float)(a[k]+(float)((double)(float)((double)b[k]-a[k])*t));
                ++m;
            }
        }
        n=m;at^=1;if(n<3)return 0;
    }
    divisor=(double)s->height*s->tangent*2;
    for(i=0;i<n;i++) {
        float d[3];memcpy(out[i],work[at][i],12);
        for(k=0;k<3;k++)d[k]=out[i][k]-s->light[k];
        turned(d,s->turn,d); /* 4ca76e turns it once more where one would expect it back */
        uv[i][0]=(float)((double)d[0]*s->size/divisor+.5);uv[i][1]=(float)((double)d[2]*s->size/divisor+.5);
    }
    return n;
}
