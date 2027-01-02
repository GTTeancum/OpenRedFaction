/* First-pass rigid host collision. Uses every authored host sphere; no player
 * proxy, allocation, impulses or speculative exit destinations. Translation
 * is swept at the current basis, then rotation uses the same endpoint-center
 * chord convention as the existing actor/mover relative-sphere queries. */
#ifndef SCENE_VEHICLE_COLLISION_INC
#define SCENE_VEHICLE_COLLISION_INC
#include "rf/vehicle_rigid.h"
#include "rf/geometry.h"
#include "rf/entity.h"
#include <math.h>
#include <string.h>
/* A hard hit on the level (scene_vehicle_ram.inc). The class flags and speed
 * come from the owner; route is 0 until a contact qualifies. */
typedef struct scene_vehicle_ram {
    uint32_t class_flags;float speed;
    uint32_t route;rf_geometry_body_hit hit;
    uint32_t thud;float thud_at[3];int32_t voice; /* 4278e0; the voice as its id plus one, 0 without one */
    float crash; /* 49cd80: the speed the hull itself landed with, 0 without one */
} scene_vehicle_ram;
typedef struct scene_vehicle_collision {
    const rf_geometry_collision_world *world;
    const rf_geometry_collision_movers *movers;
    const rf_collision_body_sphere *spheres;
    uint32_t count,flags;
    float radius;
    /* Optional test/custom provider; NULL selects the live scene gateway. */
    int (*query)(void *,const rf_collision_body_query *,rf_geometry_body_hit *,uint32_t *);
    void *query_context;
    uint32_t crusher; /* Own handle when the class runs people over, else 0. */
    scene_vehicle_ram *ram; /* NULL for a dead vehicle and for query bodies. */
} scene_vehicle_collision;
/* scene_vehicle_crush.inc */
static int scene_vehicle_crush_collect(const scene_vehicle_collision *,const rf_vehicle_rigid_state *,const float next[3]);
/* Last downward world/mover support contact from a real host translation
 * sweep, not an extra support query. Count,frame,solid,room,face,sphere,
 * fraction,normal xyz,point xyz,start xyz,end xyz,hit sphere radius.
 * Shared by host resolvers: bind frame/pose before attributing to a vehicle.
 * Float fields are bitcasts; reset when a new entry owner is opened. */
uint32_t rf_scene_vehicle_ground_probe[20];
static int scene_vehicle_collision_query(const scene_vehicle_collision *c,
    const rf_collision_body_query *q,rf_geometry_body_hit *h,uint32_t *found)
{
    if(c->query)return c->query(c->query_context,q,h,found);
    if(!c->world || !c->movers)return RF_RANGE;
    return campaign_body_query_batch_for(c->world,q,h,found,NULL,c->movers);
}
static int scene_vehicle_collision_valid(const scene_vehicle_collision *c)
{
    uint32_t i,j;
    if(!c || !c->spheres || !c->count || c->count>64 || !isfinite(c->radius) || c->radius<=0)return RF_RANGE;
    for(i=0;i<c->count;++i){
        if(!isfinite(c->spheres[i].radius) || c->spheres[i].radius<=0)return RF_FORMAT;
        for(j=0;j<3;++j)if(!isfinite(c->spheres[i].center[j]))return RF_FORMAT;
    }
    return RF_OK;
}
static void scene_vehicle_collision_body(const scene_vehicle_collision *c,
    const float start[3],const float end[3],const float basis[9],rf_collision_body_query *q)
{
    memset(q,0,sizeof(*q));memcpy(q->start,start,12);memcpy(q->end,end,12);memcpy(q->matrix,basis,36);
    q->radius=c->radius;q->spheres=c->spheres;q->count=c->count;q->flags=c->flags;q->limit=1;
}
/* What a contact does to the level and to the ear, 427550 and 4278e0. */
static int scene_vehicle_collision_touch(const scene_vehicle_collision *c,const rf_vehicle_rigid_state *current,
    const rf_geometry_body_hit *hit,const float normal[3])
{
    uint32_t i;int status;
    if(c->ram && !c->ram->route && hit->solid==UINT32_MAX && hit->room!=UINT32_MAX) {
        rf_entity_contact_surface surface={0};uint32_t route;
        surface.class_flags=c->ram->class_flags;surface.material=hit->contact.material;surface.speed=c->ram->speed;
        memcpy(surface.velocity,current->velocity,12);memcpy(surface.forward,current->orientation+6,12);memcpy(surface.normal,normal,12);
        status=rf_entity_contact_surface_route(&surface,&route);if(status)return status;
        if(route==RF_CONTACT_SURFACE_APC || route==RF_CONTACT_SURFACE_DRILLER){c->ram->route=route;c->ram->hit=*hit;memcpy(c->ram->hit.contact.normal,normal,12);}
    }
    if(c->ram && !c->ram->route && !c->ram->thud) {
        /* 4278e0: the nose meets the level or a mover at over a fifth of
         * its speed (squared). The sound waits for the step to end. */
        float speed=0,nose=0;
        for(i=0;i<3;++i){speed+=current->velocity[i]*current->velocity[i];nose+=current->orientation[6+i]*normal[i];}
        if(speed>c->ram->speed*c->ram->speed*.2f && nose<-.4f){c->ram->thud=1;memcpy(c->ram->thud_at,hit->contact.point,12);}
    }
    return RF_OK;
}
/* 49bb70: every sphere of the hull goes from where the hull stands and faces to
 * where it will stand and face, and the first to meet something counts. */
static int scene_vehicle_collision_sweep(const scene_vehicle_collision *c,const rf_vehicle_rigid_state *current,
    const rf_vehicle_rigid_proposal *next,rf_vehicle_rigid_hit *out,uint32_t *found)
{
    rf_geometry_body_hit best={0};float limit=1,n2=0,deepest=0;uint32_t i,j,k,any=0;int status;
    if(!current || !next || !out || !found)return RF_RANGE;
    *found=0;status=scene_vehicle_collision_valid(c);if(status)return status;
    status=scene_vehicle_crush_collect(c,current,next->position);if(status)return status;
    if(!memcmp(current->orientation,next->orientation,36) && !memcmp(current->position,next->position,12))return RF_OK;
    for(j=0;j<c->count;++j) {
        rf_collision_body_sphere sphere={{0,0,0},0};rf_collision_body_query q={0};rf_geometry_body_hit h={0};uint32_t hit=0;
        sphere.radius=c->spheres[j].radius;q.spheres=&sphere;q.count=1;q.radius=sphere.radius;q.flags=c->flags;q.limit=limit;
        for(i=0;i<3;++i){q.matrix[i][i]=1;q.start[i]=current->position[i];q.end[i]=next->position[i];
            for(k=0;k<3;++k){q.start[i]+=c->spheres[j].center[k]*current->orientation[k*3+i];
                q.end[i]+=c->spheres[j].center[k]*next->orientation[k*3+i];}}
        status=scene_vehicle_collision_query(c,&q,&h,&hit);if(status)return status;
        if(!hit)continue;
        /* A sphere that starts in a face meets it at its own center's foot,
         * less than a radius away. Of several such the deepest counts. */
        if(h.contact.fraction<=0) {
            float away=0,depth;
            for(i=0;i<3;++i)away+=(q.start[i]-h.contact.point[i])*(q.start[i]-h.contact.point[i]);
            depth=fmaxf(0,sphere.radius-sqrtf(away));
            if(!any || limit>0 || depth>deepest){best=h;best.sphere=j;limit=0;deepest=depth;any=1;}
        } else if(!any || h.contact.fraction<limit){best=h;best.sphere=j;limit=h.contact.fraction;any=1;}
    }
    if(!any)return RF_OK;
    if(!isfinite(best.contact.fraction) || best.contact.fraction<0 || best.contact.fraction>1)return RF_FORMAT;
    for(i=0;i<3;++i)n2+=best.contact.normal[i]*best.contact.normal[i];
    if(!isfinite(n2) || n2<1e-12f)return RF_FORMAT;
    out->fraction=best.contact.fraction;memcpy(out->point,best.contact.point,12);memcpy(out->velocity,best.contact.velocity,12);
    for(i=0;i<3;++i)out->normal[i]=best.contact.normal[i]/sqrtf(n2);
    out->depth=deepest;
    *found=1;return scene_vehicle_collision_touch(c,current,&best,out->normal);
}
/* 49db7d..49dceb, a submarine or a fighter meeting something: it is pushed off
 * by a tenth more than the speed its point of contact came with, its own
 * turning included, and keeps half its spin. 49ddef: a hard knock hurts it. */
static void scene_vehicle_collision_knock(const scene_vehicle_collision *c,const float position[3],
    const float point[3],const float normal[3],const float other[3],rf_vehicle_rigid_proposal *value)
{
    const float *w=value->angular_velocity;float r[3],speed=0;uint32_t i;
    for(i=0;i<3;++i)r[i]=point[i]-position[i];
    for(i=0;i<3;++i)speed+=(other[i]-value->velocity[i]-(w[(i+1)%3]*r[(i+2)%3]-w[(i+2)%3]*r[(i+1)%3]))*normal[i];
    if(!(speed>0))return;
    for(i=0;i<3;++i)value->velocity[i]+=normal[i]*speed*1.1f;
    if(c->count>1)for(i=0;i<3;++i){value->momentum[i]*=.5f;value->angular_velocity[i]*=.5f;}
    if(c->ram && speed>c->ram->crash)c->ram->crash=speed;
}
static int scene_vehicle_collision_resolve(void *context,const rf_vehicle_rigid_state *current,
    const rf_vehicle_rigid_proposal *proposed,rf_vehicle_rigid_proposal *resolved)
{
    const scene_vehicle_collision *c=context;rf_vehicle_rigid_proposal value;
    float at[3],remaining[3];uint32_t pass,i,j,found;int status;
    if(!current || !proposed || !resolved)return RF_RANGE;
    status=scene_vehicle_collision_valid(c);if(status)return status;
    status=scene_vehicle_crush_collect(c,current,proposed->position);if(status)return status;
    value=*proposed;memcpy(at,current->position,12);
    for(i=0;i<3;++i){remaining[i]=proposed->position[i]-at[i];if(!isfinite(remaining[i]))return RF_FORMAT;}
    /* At most three contacts; never publish unswept remaining displacement. */
    for(pass=0;pass<3;++pass){
        rf_collision_body_query q;rf_geometry_body_hit hit={0};float end[3],length=0,normal[3],n2=0,dot=0,f;
        for(i=0;i<3;++i){end[i]=at[i]+remaining[i];length+=remaining[i]*remaining[i];}
        if(length<1e-12f)break;
        scene_vehicle_collision_body(c,at,end,current->orientation,&q);
        status=scene_vehicle_collision_query(c,&q,&hit,&found);if(status)return status;
        if(!found){memcpy(at,end,12);break;}
        if(remaining[1]<0 && hit.contact.normal[1]>=.5f &&
           hit.contact.fraction>=0 && hit.contact.fraction<=1 &&
           (hit.solid!=UINT32_MAX||hit.room!=UINT32_MAX)){
            uint32_t *p=rf_scene_vehicle_ground_probe;++p[0];p[1]=UINT32_MAX;
#ifdef RF_IMAGE_XBOX_NATIVE
            p[1]=rf_scene_profile_stage[0];
#endif
            p[2]=hit.solid;p[3]=hit.room;p[4]=hit.face;p[5]=hit.sphere;
            memcpy(p+6,&hit.contact.fraction,4);memcpy(p+7,hit.contact.normal,12);
            memcpy(p+10,hit.contact.point,12);memcpy(p+13,at,12);memcpy(p+16,end,12);
            p[19]=0;if(hit.sphere<c->count)memcpy(p+19,&c->spheres[hit.sphere].radius,4);
        }
        /* A resting suspension sphere can report the floor at fraction zero
         * on every nearly horizontal sweep. Requery five millimetres above
         * that floor before accepting tangential travel; a wall or step still
         * blocks the raised sweep, and the committed body stays at its true Y. */
        if(hit.contact.fraction==0 && hit.contact.normal[1]>.7f && fabsf(remaining[1])<.005f){
            rf_collision_body_query raised=q;rf_geometry_body_hit raised_hit={0};uint32_t raised_found=0;
            raised.start[1]+=.005f;raised.end[1]+=.005f;
            status=scene_vehicle_collision_query(c,&raised,&raised_hit,&raised_found);if(status)return status;
            if(!raised_found){memcpy(at,end,12);break;}
            hit=raised_hit;found=raised_found;
        }
        f=hit.contact.fraction;
        if(!isfinite(f) || f<0 || f>1)return RF_FORMAT;
        for(i=0;i<3;++i)n2+=hit.contact.normal[i]*hit.contact.normal[i];
        if(!isfinite(n2) || n2<1e-12f)return RF_FORMAT;
        for(i=0;i<3;++i)normal[i]=hit.contact.normal[i]/sqrtf(n2);
        status=scene_vehicle_collision_touch(c,current,&hit,normal);if(status)return status;
        /* One millimetre separation, explicit first-pass contact policy. */
        f=fmaxf(0,f-.001f/sqrtf(length));
        for(i=0;i<3;++i){at[i]+=remaining[i]*f;remaining[i]*=1-f;dot+=remaining[i]*normal[i];}
        for(i=0;i<3;++i)if(dot<0)remaining[i]-=dot*normal[i];
        scene_vehicle_collision_knock(c,at,hit.contact.point,normal,hit.contact.velocity,&value);
        if(dot>=0)break; /* Malformed/tangent response must not let the host tunnel. */
    }
    memcpy(value.position,at,12);
    if(memcmp(current->orientation,proposed->orientation,36)){
        /* Rotation is checked independently at the corrected position. Keep
         * the complete old basis if any authored sphere's center path blocks. */
        float eased=0;
        for(j=0;j<c->count;++j){
            rf_collision_body_sphere sphere={{0,0,0},0};rf_collision_body_query q={0};rf_geometry_body_hit h={0};float length=0;
            sphere.radius=c->spheres[j].radius;q.spheres=&sphere;q.count=1;q.radius=sphere.radius;q.flags=c->flags;q.limit=1;
            for(i=0;i<3;++i){uint32_t k;q.matrix[i][i]=1;q.start[i]=q.end[i]=at[i];
                for(k=0;k<3;++k){q.start[i]+=c->spheres[j].center[k]*current->orientation[k*3+i];
                    q.end[i]+=c->spheres[j].center[k]*proposed->orientation[k*3+i];}
                length+=(q.end[i]-q.start[i])*(q.end[i]-q.start[i]);}
            if(length<1e-12f)continue;
            status=scene_vehicle_collision_query(c,&q,&h,&found);if(status)return status;
            /* A wheel sphere resting on the floor touches it on every turn, so
             * a floor contact only blocks when the same path is still blocked
             * just above it. A wheel pressed further in needs the second,
             * larger margin and eases the hull up a quarter centimetre, so
             * the next sweep can lift out of the floor again. */
            if(found&&h.contact.normal[1]>.7f){
                q.start[1]+=.0025f;q.end[1]+=.0025f;memset(&h,0,sizeof(h));found=0;
                status=scene_vehicle_collision_query(c,&q,&h,&found);if(status)return status;
                if(found&&h.contact.normal[1]>.7f){
                    q.start[1]+=.0175f;q.end[1]+=.0175f;memset(&h,0,sizeof(h));found=0;
                    status=scene_vehicle_collision_query(c,&q,&h,&found);if(status)return status;
                    if(!found)eased=.0025f;
                }
            }
            if(found){
                memcpy(value.orientation,current->orientation,36);eased=0;
                scene_vehicle_collision_knock(c,at,h.contact.point,h.contact.normal,h.contact.velocity,&value);break;
            }
        }
        value.position[1]+=eased;
    }
    *resolved=value;return RF_OK;
}
/* Caller supplies a known clear seed and a candidate based on actual vehicle
 * exit metadata. This only validates a complete body path through world/movers;
 * callers must additionally check host/actor overlap and floor support. It is
 * intentionally not a complete exit authorization or an overlap solver. */
static int scene_vehicle_collision_exit_path(const scene_vehicle_collision *player,
    const float seed[3],const float candidate[3],const float basis[9],uint32_t *clear)
{
    rf_collision_body_query q;rf_geometry_body_hit h={0};uint32_t found;int status;
    if(!seed || !candidate || !basis || !clear)return RF_RANGE;
    status=scene_vehicle_collision_valid(player);if(status)return status;
    if(!memcmp(seed,candidate,12)){*clear=0;return RF_OK;}
    scene_vehicle_collision_body(player,seed,candidate,basis,&q);
    status=scene_vehicle_collision_query(player,&q,&h,&found);if(status)return status;
    *clear=!found;return RF_OK;
}
#endif
