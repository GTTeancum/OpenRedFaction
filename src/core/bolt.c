#include "rf/bolt.h"
#include "rf/level.h"
#include "rf/entity.h"
#include "rf/timer.h"
#include <math.h>
#include <string.h>
static double bolt_range(rf_random_state *random,float low,float high) /* 504e40 */
{uint32_t draw=0;rf_random_next(random,&draw);return (double)draw/32768.0*((double)high-low)+low;}
static void bolt_direction(rf_random_state *random,float out[3]) /* 4fad10 */
{
    uint32_t draw=0;double turn;float across;
    out[2]=(float)bolt_range(random,-1,1);rf_random_next(random,&draw);turn=(double)draw/32768.0*6.2831854820251465;
    across=(float)sqrt(1.0-(double)out[2]*out[2]);out[0]=(float)(cos(turn)*across);out[1]=(float)(sin(turn)*across);
}
static void bolt_scale(float v[3],float by){uint32_t k;for(k=0;k<3;k++)v[k]=(float)((double)v[k]*by);}
static void bolt_unit(float v[3])
{
    double length=sqrt((double)v[0]*v[0]+(double)v[1]*v[1]+(double)v[2]*v[2]);uint32_t k;
    if(length>0)for(k=0;k<3;k++)v[k]=(float)((double)v[k]/length);else{v[0]=1;v[1]=v[2]=0;}
}
static void bolt_wait(rf_bolt *b,int32_t now,rf_random_state *random)
{(void)rf_timer_set(&b->due,now,(int32_t)(bolt_range(random,b->wait[0],b->wait[1])*1000.0));}
static void bolt_strike(rf_bolt *b,int32_t now,rf_random_state *random) /* 48ce10 */
{
    uint32_t i,k;
    for(i=0;i<RF_BOLT_STRANDS;i++)if(!(b->strands[i].left>0)) {
        rf_bolt_strand *s=b->strands+i;
        for(k=0;k<2;k++) {
            if(b->flags&(k?RF_BOLT_STEADY_END:RF_BOLT_STEADY_START)){memcpy(s->offset[k],b->control[k],12);memset(s->velocity[k],0,12);continue;}
            bolt_direction(random,s->offset[k]);bolt_scale(s->offset[k],(float)bolt_range(random,0,b->reach[k]));
            bolt_direction(random,s->velocity[k]);bolt_scale(s->velocity[k],(float)bolt_range(random,(float)((double)b->reach[k]*.5),b->reach[k]));
        }
        memcpy(s->curve[0],b->position,12);s->left=(float)bolt_range(random,b->life[0],b->life[1]);break;
    }
    bolt_wait(b,now,random);
}
int rf_bolt_open(const struct rf_level_bolt *r,int32_t now,rf_random_state *random,rf_bolt *out)
{
    rf_bolt b={0};uint32_t k;
    if(!r || !random || !out)return RF_RANGE;
    for(k=0;k<4;k++)if(!isfinite(r->leading_values[k]) || !isfinite(r->trailing_values[k]))return RF_FORMAT;
    memcpy(b.position,r->position,12);
    for(k=0;k<3;k++)b.control[0][k]=(float)((double)r->orientation_disk[6+k]*r->leading_values[0]); /* its up axis */
    b.control[1][1]=r->leading_values[1];b.width=r->leading_values[2];b.shake=r->leading_values[3];
    for(k=0;k<2;k++) {
        b.reach[k]=(float)sqrt((double)b.control[k][0]*b.control[k][0]+(double)b.control[k][1]*b.control[k][1]+(double)b.control[k][2]*b.control[k][2]);
        b.wait[k]=k?r->trailing_values[1]+r->trailing_values[0]:fmaxf(0,r->trailing_values[0]-r->trailing_values[1]);
        b.life[k]=k?r->trailing_values[3]+r->trailing_values[2]:fmaxf(0,r->trailing_values[2]-r->trailing_values[3]);
    }
    b.pieces=r->mid_word;if(!b.pieces || b.pieces>0x7fffffffu)b.pieces=1;if(b.pieces>RF_BOLT_PIECES)b.pieces=RF_BOLT_PIECES;
    b.flags=r->tail_word;b.enabled=r->enabled!=0;b.due=-1;memcpy(b.color,r->color,4);
    if(b.flags&RF_BOLT_AT_ONCE)bolt_strike(&b,now,random);else bolt_wait(&b,now,random);
    *out=b;return RF_OK;
}
void rf_bolt_enable(rf_bolt *b,uint32_t on,int32_t now)
{uint32_t i;b->enabled=on!=0;if(on)(void)rf_timer_set(&b->due,now,0);else for(i=0;i<RF_BOLT_STRANDS;i++)b->strands[i].left=0;}
void rf_bolt_tick(rf_bolt *b,int32_t now,float seconds,const float end[3],const float end_basis[9],rf_random_state *random)
{
    uint32_t i,j,k;int expired=0;
    if(b->enabled && b->due>=0 && !rf_timer_expired(b->due,now,&expired) && expired)bolt_strike(b,now,random);
    for(i=0;i<RF_BOLT_STRANDS;i++)if(b->strands[i].left>0) {
        rf_bolt_strand *s=b->strands+i;float last[3];
        for(j=0;j<2;j++)for(k=0;k<3;k++){float step=(float)((double)s->velocity[j][k]*seconds);s->offset[j][k]=(float)((double)s->offset[j][k]+step);}
        memcpy(s->curve[3],end,12);memcpy(last,s->offset[1],12);
        if(b->flags&RF_BOLT_STEADY_END)for(k=0;k<3;k++)
            last[k]=(float)((double)s->offset[1][0]*end_basis[k]+(double)s->offset[1][1]*end_basis[3+k]+(double)s->offset[1][2]*end_basis[6+k]);
        for(k=0;k<3;k++) {
            s->curve[1][k]=(float)((double)s->curve[0][k]+s->offset[0][k]);s->curve[2][k]=(float)((double)s->curve[3][k]+last[k]);
        }
        s->left=(float)((double)s->left-seconds);
    }
}
static void bolt_point(const rf_bolt_strand *s,float at,float out[3]) /* 530060 */
{
    double rest=1.0-(double)at,weight[4];uint32_t i,k;
    weight[0]=rest*rest*rest;weight[1]=rest*rest*at*3.0;weight[2]=rest*at*at*3.0;weight[3]=(double)at*at*at;
    out[0]=out[1]=out[2]=0;for(i=0;i<4;i++)for(k=0;k<3;k++)out[k]=(float)(weight[i]*s->curve[i][k]+out[k]);
}
uint32_t rf_bolt_ribbon(const rf_bolt *b,uint32_t strand,const float eye[3],rf_random_state *random,float pairs[RF_BOLT_PIECES+1][2][3],unsigned char color[4])
{
    const rf_bolt_strand *s;uint32_t i,k,inner=b->pieces-1;float points[RF_BOLT_PIECES][3],width,light,before[3];
    if(strand>=RF_BOLT_STRANDS || !(b->strands[strand].left>0))return 0;
    s=b->strands+strand;
    for(i=0;i<inner;i++) {
        float shake[3];bolt_point(s,(float)(((double)i+1.0)/((double)inner+2.0)),points[i]);
        bolt_direction(random,shake);bolt_scale(shake,b->shake);for(k=0;k<3;k++)points[i][k]=(float)((double)points[i][k]+shake[k]);
    }
    memcpy(points[inner],s->curve[3],12);
    light=(float)bolt_range(random,.1f,1);if((b->flags&RF_BOLT_FADES) && s->left<.1f)light=(float)((double)light*s->left*10.0);
    for(k=0;k<3;k++)color[k]=(unsigned char)(int)ceil((double)b->color[k]*light);color[3]=b->color[3];
    width=(float)(bolt_range(random,.5f,1)*b->width);
    memcpy(pairs[0][0],s->curve[0],12);memcpy(pairs[0][1],s->curve[0],12);memcpy(before,s->curve[0],12);
    for(i=0;i<b->pieces;i++) { /* 48cd00 */
        float along[3],toward[3],side[3],half[2]={(float)((double)width*.5),(float)((double)width*-.5)};const float *p=points[i];
        for(k=0;k<3;k++){along[k]=(float)((double)p[k]-before[k]);toward[k]=(float)((double)eye[k]-p[k]);}
        bolt_unit(along);bolt_unit(toward);
        for(k=0;k<3;k++)side[k]=(float)((double)along[(k+1)%3]*toward[(k+2)%3]-(double)along[(k+2)%3]*toward[(k+1)%3]);
        bolt_unit(side);
        for(k=0;k<3;k++){pairs[i+1][0][k]=(float)((double)p[k]+(float)((double)side[k]*half[0]));pairs[i+1][1][k]=(float)((double)p[k]+(float)((double)side[k]*half[1]));}
        memcpy(before,p,12);
    }
    return b->pieces+1;
}
int rf_rail_trail_start(const float muzzle[3],const float direction[3],float speed,rf_rail_trail *out)
{
    rf_rail_trail t={0};uint32_t k;int status=rf_entity_navigation_basis(direction,(float (*)[3])t.basis);
    if(status)return status;
    for(k=0;k<3;k++){float back=(float)((double)direction[k]*.5);t.tip[k]=muzzle[k];t.base[k]=(float)((double)muzzle[k]-back);}
    t.speed=speed;*out=t;return RF_OK;
}
uint32_t rf_rail_trail_step(rf_rail_trail *t,float seconds,uint32_t flying)
{
    uint32_t k;float by;
    t->age=(float)((double)seconds+t->age);by=(float)((double)t->speed*t->age);
    if(flying)for(k=0;k<3;k++)t->tip[k]=(float)((double)t->tip[k]+(float)((double)t->basis[6+k]*by));
    return t->age<RF_RAIL_TRAIL_SECONDS;
}
void rf_rail_trail_shape(const rf_rail_trail *t,float corners[2][3][3],unsigned char color[4])
{
    uint32_t i,k;float done=(float)((double)t->age*1.25),wide=(float)((double)done*.167f+.333f);
    for(i=0;i<2;i++) {
        memcpy(corners[i][0],t->tip,12);
        for(k=0;k<3;k++){float side=(float)((double)t->basis[i*3+k]*wide);corners[i][1][k]=(float)((double)t->base[k]+side);corners[i][2][k]=(float)((double)t->base[k]-side);}
    }
    color[0]=0x80;color[1]=color[2]=255;color[3]=(unsigned char)(int)((1.0-(double)done)*255.0);
}
