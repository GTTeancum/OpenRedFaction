#include "rf/pieces.h"
#include "rf/effect.h"
#include "rf/geomod.h"
#include <math.h>
#include <string.h>
static double piece_range(rf_random_state *random,float low,float high)
{
    uint32_t draw;rf_random_next(random,&draw);
    return ((double)high-low)*((double)draw/32768.0)+low;
}
static int piece_finite(const float *v,uint32_t count)
{while(count--)if(!isfinite(v[count]))return 0;return 1;}
/* 4faaf0/4fa930, which divide by any length; a zero vector stays zero here. */
static void piece_unit(float v[3])
{
    double length=sqrt((double)v[0]*v[0]+(double)v[1]*v[1]+(double)v[2]*v[2]);uint32_t i;
    if(length>0)for(i=0;i<3;i++)v[i]=(float)(v[i]*(1.0/length));
}
/* 4facb0 */
static void piece_world(const float basis[9],const float local[3],float world[3])
{
    uint32_t k;for(k=0;k<3;k++)world[k]=(float)((double)local[0]*basis[k]+(double)local[1]*basis[3+k]+(double)local[2]*basis[6+k]);
}
/* 4fad60 */
static void piece_axis(rf_random_state *random,float out[3])
{
    double angle;float across;uint32_t draw;
    out[2]=(float)piece_range(random,-1,1);rf_random_next(random,&draw);
    angle=(double)draw/32768.0*(double)6.2831853f;across=(float)sqrt(1.0-(double)out[2]*out[2]);
    out[0]=(float)(cos(angle)*across);out[1]=(float)(sin(angle)*across);
}
static void piece_scale(float v[3],float by){uint32_t k;for(k=0;k<3;k++)v[k]=(float)((double)v[k]*by);}
static void piece_carry(float velocity[3],const float carrier[3])
{
    uint32_t k;for(k=0;k<3;k++)velocity[k]=(float)((double)velocity[k]+(float)((double)carrier[k]*.5));
}
int rf_piece_shell(const float port[3],const float direction[3],float speed,const float eye[9],
    const float carrier[3],uint32_t player,rf_random_state *random,rf_piece_spawn *out)
{
    rf_piece_spawn v={0};rf_random_state next;float cone[3];int status;
    if(!port || !direction || !eye || !carrier || !random || !out || !isfinite(speed) || !piece_finite(port,3) ||
       !piece_finite(direction,3) || !piece_finite(eye,9) || !piece_finite(carrier,3))return RF_RANGE;
    next=*random;status=rf_particle_cone_oriented(direction,.992f,&next,cone);if(status)return status;
    piece_scale(cone,speed);
    piece_world(eye,cone,v.velocity);piece_carry(v.velocity,carrier);
    status=rf_geomod_random_basis(&next,v.basis);if(status)return status;
    piece_axis(&next,v.angular);piece_scale(v.angular,(float)piece_range(&next,150,175));
    memcpy(v.position,port,12);v.mass=.1f;v.radius=-1;v.life_ms=player?1200:800;v.material=2;
    v.flags=RF_PIECE_SCATTER|RF_PIECE_ONE_SOUND;*random=next;*out=v;return RF_OK;
}
int rf_piece_clip(const float port[3],const float eye[9],const float carrier[3],rf_piece_spawn *out)
{
    rf_piece_spawn v={0};
    if(!port || !eye || !carrier || !out || !piece_finite(port,3) || !piece_finite(eye,9) || !piece_finite(carrier,3))return RF_RANGE;
    memcpy(v.velocity,carrier,12);memcpy(v.position,port,12);memcpy(v.basis,eye,36);
    v.mass=.3f;v.radius=-1;v.life_ms=1000;v.material=2;v.flags=RF_PIECE_SCATTER|RF_PIECE_ONE_SOUND;*out=v;return RF_OK;
}
int rf_piece_helmet(const float head[3],const float basis[9],const float shot[3],
    const float carrier[3],rf_random_state *random,rf_piece_spawn *out)
{
    rf_piece_spawn v={0};rf_random_state next;float axis[3];int status;
    if(!head || !basis || !shot || !carrier || !random || !out || !piece_finite(head,3) || !piece_finite(basis,9) ||
       !piece_finite(shot,3) || !piece_finite(carrier,3))return RF_RANGE;
    memcpy(axis,shot,12);axis[1]=(float)((double)axis[1]+1);piece_unit(axis);
    next=*random;status=rf_particle_cone_oriented(axis,.992f,&next,v.velocity);if(status)return status;
    piece_scale(v.velocity,4);piece_carry(v.velocity,carrier);
    piece_axis(&next,v.angular);piece_scale(v.angular,(float)piece_range(&next,10,25));
    memcpy(v.position,head,12);memcpy(v.basis,basis,36);v.mass=.4f;v.radius=-1;v.life_ms=20000;v.material=2;
    v.flags=RF_PIECE_SCATTER|RF_PIECE_ONE_SOUND;*random=next;*out=v;return RF_OK;
}
int rf_piece_wreck(const float position[3],const float basis[9],uint32_t material,uint32_t rings,
    const float centre[3],float part_radius,float speed,float life_ms,uint32_t explodes,
    rf_random_state *random,rf_piece_spawn *out)
{
    rf_piece_spawn v={0};float rate;uint32_t k;
    if(!position || !basis || !centre || !random || !out || !piece_finite(position,3) || !piece_finite(basis,9) ||
       !piece_finite(centre,3) || !isfinite(part_radius) || part_radius<0 || !isfinite(speed) || !(life_ms>=0) || life_ms>1e6f || material>9)return RF_RANGE;
    piece_world(basis,centre,v.velocity);
    for(k=0;k<3;k++)v.position[k]=(float)((double)position[k]+v.velocity[k]);
    piece_unit(v.velocity);piece_scale(v.velocity,speed);
    /* 4134b6: the rate is drawn before the axis, unlike the other three. */
    rate=(float)(piece_range(random,1,4)*speed);piece_axis(random,v.angular);piece_scale(v.angular,rate);
    v.life_ms=(int32_t)ceil(piece_range(random,(float)((double)life_ms*.1f),life_ms));
    memcpy(v.basis,basis,36);v.material=material;
    v.mass=(float)((double)material*part_radius); /* 4135ca multiplies by the material's number, not its density */
    v.radius=(float)((double)part_radius*.75);
    v.flags=RF_PIECE_ONE_SOUND|(rings?RF_PIECE_RINGING:0u)|(explodes?RF_PIECE_KEEP:0u);*out=v;return RF_OK;
}
int rf_piece_body_open(const rf_piece_spawn *spawn,float mesh_radius,const float material[3],rf_physics_body *out)
{
    rf_physics_creation_seed seed={0};
    if(!spawn || !material || !out || !isfinite(mesh_radius) || mesh_radius<0)return RF_RANGE;
    memcpy(&seed.word_14,&spawn->mass,4);memcpy(seed.position,spawn->position,12);memcpy(seed.basis,spawn->basis,36);
    seed.radius=spawn->radius<0?mesh_radius:spawn->radius;
    seed.flags=spawn->flags&RF_PIECE_SCATTER?0x80000111u:0x80000011u;
    return rf_physics_creation_body_open_moving(&seed,spawn->velocity,spawn->angular,material[0],material[1],material[2],4096,out);
}
uint32_t rf_piece_alpha(int32_t left_ms,uint32_t flags)
{
    float left=(float)((double)left_ms*.001f);
    if(left_ms<=0)return 0;
    return !(flags&RF_PIECE_KEEP) && left<1?(uint32_t)((double)left*255):255;
}
float rf_piece_bounce_loudness(float radius)
{
    double v=(double)radius*.05f;return !(v>0)?0:(float)sqrt(v>1?1:v);
}
int32_t rf_piece_bounce_sample(uint32_t count,float loudness)
{
    int32_t pick;if(!count)return -1;
    pick=(int32_t)floor((1.0-loudness)*(double)count);
    return pick<0?0:pick>=(int32_t)count?(int32_t)count-1:pick;
}
