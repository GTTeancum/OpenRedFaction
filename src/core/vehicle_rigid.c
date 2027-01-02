#include "rf/vehicle_rigid.h"
#include "rf/physics.h"
#include <math.h>
#include <string.h>
static float dot(const float *a,const float *b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static int finite_array(const float *v,uint32_t n)
{
    uint32_t i;
    for(i=0;i<n;i++)if(!isfinite(v[i]))return 0;
    return 1;
}
static int basis_valid(const float *m)
{uint32_t i,j;for(i=0;i<3;i++){if(fabsf(dot(m+3*i,m+3*i)-1)>.02f)return 0;for(j=0;j<i;j++)if(fabsf(dot(m+3*i,m+3*j))>.02f)return 0;}return 1;}
static void inertia_apply(const rf_vehicle_rigid_state *s,const float *momentum,float *omega)
{
    float local[3],rotated[3];uint32_t i,j;
    for(i=0;i<3;i++)local[i]=dot(s->orientation+3*i,momentum);
    for(i=0;i<3;i++){rotated[i]=0;for(j=0;j<3;j++)rotated[i]+=s->inverse_inertia[3*i+j]*local[j];}
    for(i=0;i<3;i++){omega[i]=0;for(j=0;j<3;j++)omega[i]+=s->orientation[3*j+i]*rotated[j];}
}
/* 4fbe10: by the whole of the spin about its axis. */
static int hull_turn(const float from[9],const float spin[3],float dt,float to[9])
{
    float length=sqrtf(dot(spin,spin)),axis[3],angle=length*dt,co=cosf(angle),si=sinf(angle),next[9];uint32_t i,j;
    if(!isfinite(length)||!isfinite(angle))return RF_RANGE;
    if(!(length>0) || !(dt>0)){memmove(to,from,36);return RF_OK;}
    for(i=0;i<3;i++)axis[i]=spin[i]/length;
    for(j=0;j<3;j++){const float *v=from+3*j;float a=dot(axis,v);
        for(i=0;i<3;i++)next[j*3+i]=v[i]*co+(axis[(i+1)%3]*v[(i+2)%3]-axis[(i+2)%3]*v[(i+1)%3])*si+axis[i]*a*(1-co);}
    memcpy(to,next,36);return RF_OK;
}
static int proposal_valid(const rf_vehicle_rigid_proposal *p)
{return finite_array(p->position,3)&&finite_array(p->orientation,9)&&finite_array(p->velocity,3)&&finite_array(p->momentum,3)&&finite_array(p->angular_velocity,3)&&basis_valid(p->orientation);}
int rf_vehicle_rigid_propose(const rf_vehicle_rigid_state *s,const rf_vehicle_rigid_parameters *p,
    const rf_vehicle_rigid_command *c,const rf_vehicle_rigid_support *support,float dt,rf_vehicle_rigid_proposal *out)
{
    rf_vehicle_rigid_proposal n;float speed2,alignment,acceleration[3]={0,0,0},omega_up[3],response,inverse_up,target,turn;
    uint32_t i;int status;
    if(!s||!p||!c||!support||!out||!isfinite(dt)||dt<0||dt>.1f)return RF_RANGE;
    if(!finite_array(s->position,3)||!finite_array(s->orientation,9)||!basis_valid(s->orientation)||
       !finite_array(s->velocity,3)||!finite_array(s->momentum,3)||!finite_array(s->inverse_inertia,9)||
       !finite_array(s->force,3)||!finite_array(s->torque,3)||s->skip_forces>1||
       !isfinite(p->mass)||p->mass<=0||!isfinite(p->maximum_speed)||p->maximum_speed<=0||
       !isfinite(p->acceleration)||p->acceleration<0||!isfinite(p->maximum_turn)||p->maximum_turn<=0||
       !isfinite(p->turn_acceleration)||p->turn_acceleration<=0||!isfinite(p->gravity)||p->gravity<0||
       !isfinite(c->throttle)||fabsf(c->throttle)>1||!isfinite(c->turn)||fabsf(c->turn)>1||c->controlled>1||c->slow_turn>1||
       support->grounded>1||!isfinite(support->material)||support->material<0||
       !finite_array(support->velocity,3)||!finite_array(support->force,3)||!finite_array(support->torque,3))return RF_RANGE;
    memset(&n,0,sizeof(n));memcpy(n.velocity,s->velocity,12);memcpy(n.momentum,s->momentum,12);
    if(!s->skip_forces){
        if(c->controlled){
            inertia_apply(s,s->orientation+3,omega_up);inverse_up=dot(omega_up,s->orientation+3);
            if(!isfinite(inverse_up)||inverse_up<=0)return RF_RANGE;
            turn=c->turn;
            if(c->slow_turn){ /*49e1e4..49e248 */
                float roll=fabsf(dot(s->velocity,s->orientation+6));
                if(roll<.5f)turn=0;else if(roll<2)turn*=roll*.5f;
            }
            response=(float)(1-exp(dt/((double)p->maximum_turn/p->turn_acceleration/log(.05))));
            target=turn*p->maximum_turn/inverse_up;
            target=(target-dot(n.momentum,s->orientation+3))*response;
            for(i=0;i<3;i++)n.momentum[i]+=s->orientation[3+i]*target;
        }
        for(i=0;i<3;i++)n.momentum[i]+=(s->torque[i]+support->torque[i])*dt;
        if(support->grounded){
            float throttle=c->controlled?c->throttle:0,up=s->orientation[4],slip=dot(n.velocity,s->orientation),traction=support->material;
            for(i=0;i<3;i++)n.velocity[i]-=s->orientation[i]*slip*(traction*dt*.5f);
            if(up>.85f){
                for(i=0;i<3;i++)acceleration[i]=s->orientation[6+i]*throttle;
                speed2=dot(n.velocity,n.velocity);
                if(speed2>0){
                    alignment=dot(n.velocity,acceleration)/sqrtf(speed2);
                    if(alignment<=0)for(i=0;i<3;i++)n.velocity[i]*=1-(2-alignment)*dt;
                    for(i=0;i<3;i++)acceleration[i]*=p->acceleration*up*traction;
                }
            }else for(i=0;i<3;i++)n.velocity[i]*=1-dt*3;
            for(i=0;i<3;i++)acceleration[i]-=n.velocity[i]*(p->acceleration/p->maximum_speed);
        }
        acceleration[1]-=p->gravity;
        for(i=0;i<3;i++){acceleration[i]=(acceleration[i]+(s->force[i]+support->force[i])/p->mass)*dt;n.velocity[i]+=acceleration[i];}
    }
    for(i=0;i<3;i++)n.position[i]=s->position[i]+(n.velocity[i]+support->velocity[i])*dt-acceleration[i]*(dt*dt*.5f);
    inertia_apply(s,n.momentum,n.angular_velocity);
    status=hull_turn(s->orientation,n.angular_velocity,dt,n.orientation);if(status)return status;
    if(!proposal_valid(&n))return RF_RANGE;
    *out=n;
    return RF_OK;
}
int rf_vehicle_rigid_contact(rf_vehicle_rigid_state *s,const rf_vehicle_rigid_parameters *p,const rf_vehicle_rigid_hit *hit,float *speed)
{
    rf_vehicle_rigid_state n;float omega[3],r[3],lever[3],turned[3],swing[3],vn=0,push,inverse;uint32_t i;
    if(!s||!p||!hit||!speed||!finite_array(hit->point,3)||!finite_array(hit->normal,3)||!finite_array(hit->velocity,3)||
       !isfinite(p->mass)||p->mass<=0||!isfinite(p->elasticity)||p->elasticity<0)return RF_RANGE;
    *speed=0;n=*s;inertia_apply(&n,n.momentum,omega);
    for(i=0;i<3;i++)r[i]=hit->point[i]-n.position[i];
    for(i=0;i<3;i++)vn+=(n.velocity[i]+omega[(i+1)%3]*r[(i+2)%3]-omega[(i+2)%3]*r[(i+1)%3]-hit->velocity[i])*hit->normal[i];
    if(vn>0)return RF_OK;
    for(i=0;i<3;i++)lever[i]=r[(i+1)%3]*hit->normal[(i+2)%3]-r[(i+2)%3]*hit->normal[(i+1)%3];
    inertia_apply(&n,lever,turned);
    for(i=0;i<3;i++)swing[i]=turned[(i+1)%3]*r[(i+2)%3]-turned[(i+2)%3]*r[(i+1)%3];
    inverse=1/p->mass+dot(hit->normal,swing);if(!isfinite(inverse)||inverse<=0)return RF_RANGE;
    push=-(1+p->elasticity)*vn/inverse;
    for(i=0;i<3;i++){n.velocity[i]+=hit->normal[i]*push/p->mass;n.momentum[i]+=lever[i]*push;}
    if(!finite_array(n.velocity,3)||!finite_array(n.momentum,3))return RF_RANGE;
    *s=n;*speed=-vn;return RF_OK;
}
static int rigid_sweep_step(rf_vehicle_rigid_state *s,const rf_vehicle_rigid_parameters *p,
    const rf_vehicle_rigid_command *c,const rf_vehicle_rigid_support *support,float dt,const rf_vehicle_rigid_backend *backend)
{
    rf_vehicle_rigid_state n=*s;rf_vehicle_rigid_support held=*support;rf_vehicle_rigid_proposal next;
    float left=dt,turned=0,worst=0;uint32_t pass=0,i,found;int status;
    do {
        rf_vehicle_rigid_hit hit={0};float way[3],length,part,speed;
        status=rf_vehicle_rigid_propose(&n,p,c,&held,left,&next);if(status)return status;
        /*49e39f: what turns the hull is spent at once, what lifts it is not. */
        if(!n.skip_forces){memset(n.torque,0,12);memset(held.torque,0,12);}
        if(turned>0)memcpy(next.orientation,n.orientation,36);
        turned=dt;
        found=0;status=backend->sweep(backend->context,&n,&next,&hit,&found);if(status)return status;
        for(i=0;i<3;i++)way[i]=next.position[i]-n.position[i];
        memcpy(n.orientation,next.orientation,36);memcpy(n.velocity,next.velocity,12);memcpy(n.momentum,next.momentum,12);
        if(!found||hit.fraction>=1){memcpy(n.position,next.position,12);break;}
        if(!isfinite(hit.fraction)||hit.fraction<0)return RF_RANGE;
        length=sqrtf(dot(way,way));part=length>0?fmaxf(0,(length*hit.fraction-.05f)/length):0;
        for(i=0;i<3;i++)n.position[i]+=way[i]*part;
        if(hit.depth>0)for(i=0;i<3;i++)n.position[i]+=hit.normal[i]*fminf(hit.depth,.5f);
        status=rf_vehicle_rigid_contact(&n,p,&hit,&speed);if(status)return status;
        if(!support->grounded&&speed>worst)worst=speed;
        if(!c->controlled){ /*49fee6..49ffc6 */
            if(dot(n.velocity,n.velocity)<1&&dot(n.momentum,n.momentum)<p->mass*p->mass){memset(n.velocity,0,12);memset(n.momentum,0,12);break;}
            speed=fmaxf(-p->mass,fminf(p->mass,-dot(n.momentum,n.orientation+3)))*dt;
            for(i=0;i<3;i++)n.momentum[i]+=n.orientation[3+i]*speed;
        }
        left-=left*hit.fraction;
    } while(left>0&&++pass<5);
    if(!finite_array(n.position,3)||!finite_array(n.velocity,3)||!finite_array(n.momentum,3)||!basis_valid(n.orientation))return RF_RANGE;
    if(!n.skip_forces){memset(n.force,0,12);memset(n.torque,0,12);}
    *s=n;if(worst>0&&backend->crash)backend->crash(backend->context,worst);
    return RF_OK;
}
int rf_vehicle_rigid_step(rf_vehicle_rigid_state *s,const rf_vehicle_rigid_parameters *p,
    const rf_vehicle_rigid_command *c,float dt,const rf_vehicle_rigid_backend *backend)
{
    rf_vehicle_rigid_support support={0};rf_vehicle_rigid_proposal proposal,resolved;int status;
    if(!s||!backend||!backend->support||(!backend->resolve&&!backend->sweep))return RF_RANGE;
    status=backend->support(backend->context,s,&support);if(status)return status;
    if(backend->sweep)return rigid_sweep_step(s,p,c,&support,dt,backend);
    status=rf_vehicle_rigid_propose(s,p,c,&support,dt,&proposal);if(status)return status;
    resolved=proposal;status=backend->resolve(backend->context,s,&proposal,&resolved);if(status)return status;
    if(!proposal_valid(&resolved))return RF_RANGE;
    memcpy(s->position,resolved.position,12);memcpy(s->orientation,resolved.orientation,36);
    memcpy(s->velocity,resolved.velocity,12);memcpy(s->momentum,resolved.momentum,12);
    if(!s->skip_forces){memset(s->force,0,12);memset(s->torque,0,12);}return RF_OK;
}
int rf_vehicle_box_inertia(const float minimum[3],const float maximum[3],float mass,float inverse[9])
{
    float size[3],tensor[9]={0},value[9],part;uint32_t i;int status;
    if(!minimum||!maximum||!inverse||!finite_array(minimum,3)||!finite_array(maximum,3)||!isfinite(mass)||mass<=0)return RF_RANGE;
    for(i=0;i<3;i++){size[i]=maximum[i]-minimum[i];if(!(size[i]>0))return RF_RANGE;}
    part=mass*.0833333358168602f;
    tensor[0]=(size[1]*size[1]+size[2]*size[2])*part;
    tensor[4]=(size[0]*size[0]+size[2]*size[2])*part;
    tensor[8]=(size[0]*size[0]+size[1]*size[1])*part;
    status=rf_physics_tensor_inverse(tensor,value);if(status)return status;
    if(!finite_array(value,9))return RF_RANGE;
    memcpy(inverse,value,36);return RF_OK;
}
