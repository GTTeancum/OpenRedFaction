#ifndef RF_SCENE_DRILLER_PHYSICS_INCLUDED
#define RF_SCENE_DRILLER_PHYSICS_INCLUDED
#include "rf/prepare_memory.h"
#include "rf/vehicle_rigid.h"
#include "rf/vehicle_suspension.h"
#include "rf/collision.h"
#include <math.h>
/* Include after scene_driller_resources.inc. Retains no model/archive pointer.
 * Sphere centers remain authored body-local (no invented center-of-mass shift).
 * A class without a mass weighs what its spheres do. 422bbb..422c93: the
 * machines that drive turn like a solid box around their model, and give back
 * a fifth of a knock whatever their own material says. */
typedef struct scene_driller_physics {
    rf_vehicle_rigid_state state;rf_vehicle_rigid_parameters parameters;
    rf_physics_sphere spheres[8];rf_collision_body_sphere collision[8];
    rf_vehicle_spring springs[RF_VEHICLE_SUSPENSION_CAPACITY];
    uint32_t sphere_count,spring_count,body_flags;float radius;
} scene_driller_physics;
static int scene_vehicle_model_inertia(const rf_static_render_resource *render,float mass,float inverse[9])
{
    float low[3],high[3];uint32_t i,j;
    if(!render->parts||!render->part_count)return RF_FORMAT;
    memcpy(low,render->parts[0].minimum,12);memcpy(high,render->parts[0].maximum,12);
    for(i=1;i<render->part_count;i++)for(j=0;j<3;j++){
        if(render->parts[i].minimum[j]<low[j])low[j]=render->parts[i].minimum[j];
        if(render->parts[i].maximum[j]>high[j])high[j]=render->parts[i].maximum[j];
    }
    return rf_vehicle_box_inertia(low,high,mass,inverse);
}
static int scene_driller_physics_initialize_accounted(const scene_driller_resources *resource,
    const float position[3],const float basis[9],float gravity,scene_driller_physics *out,const rf_prepare_memory *memory)
{
    scene_driller_physics value={0};rf_entity_class_sphere resolved[8]={0};
    rf_physics_mass_tensor initial={0},generated;rf_entity_physics_config config;
    rf_physics_body body={0};rf_vehicle_rigid_command command={0};
    rf_vehicle_rigid_support support={0};rf_vehicle_rigid_proposal probe;
    uint32_t i;int status;
    if(!resource||!position||!basis||!out||!resource->render.spheres||!resource->render.sphere_count||
       resource->render.sphere_count>8||!isfinite(gravity)||gravity<0)return RF_RANGE;
    if(resource->physics.authored.use_kind!=1||resource->physics.authored.movement_index!=5)return RF_FORMAT;
    value.sphere_count=resource->render.sphere_count;
    for(i=0;i<value.sphere_count;i++){
        const rf_model_collision_sphere *sphere=resource->render.spheres+i;
        float posed[4];
        if(!memchr(sphere->name,0,sizeof(sphere->name))||strlen(sphere->name)>=sizeof(resolved[i].name)||sphere->parent!=-1)return RF_FORMAT;
        status=rf_model_collision_sphere_pose(sphere,NULL,0,posed);if(status)return status;
        strcpy(resolved[i].name,sphere->name);memcpy(resolved[i].center,posed,12);
        if(resource->physics.authored.flags&0x24000)resolved[i].center[0]=resolved[i].center[2]=0;
        resolved[i].radius=posed[3];resolved[i].selected_scalar=1;resolved[i].parameter_10=-1;resolved[i].model_index=(int32_t)i;
    }
    status=rf_entity_sphere_overrides(resolved,value.sphere_count,resource->physics.spheres.items,resource->physics.spheres.count,0);if(status)return status;
    for(i=0;i<value.sphere_count;i++){
        rf_physics_sphere *sphere=value.spheres+i;float radius;
        memcpy(sphere->center,resolved[i].center,12);sphere->radius=resolved[i].radius;
        sphere->parameter_10=resolved[i].parameter_10;sphere->opaque_14=resolved[i].opaque_14;
        memcpy(value.collision[i].center,sphere->center,12);value.collision[i].radius=sphere->radius;
        radius=sqrtf(sphere->center[0]*sphere->center[0]+sphere->center[1]*sphere->center[1]+sphere->center[2]*sphere->center[2])+sphere->radius;
        if(!isfinite(radius))return RF_RANGE;
        if(radius>value.radius)value.radius=radius;
        if(sphere->parameter_10>0){
            rf_vehicle_spring *spring;
            if(value.spring_count>=RF_VEHICLE_SUSPENSION_CAPACITY)return RF_RANGE;
            spring=value.springs+value.spring_count++;memcpy(spring->center,sphere->center,12);
            spring->radius=sphere->radius;spring->constant=sphere->parameter_10;memcpy(&spring->length,&sphere->opaque_14,4);
            if(!isfinite(spring->length)||spring->length<0)return RF_FORMAT;
        }
    }
    if(value.spring_count!=6)return RF_FORMAT;
    status=rf_physics_spheres_accumulate(value.spheres,value.sphere_count,resource->physics.material.density,&initial,&generated);if(status)return status;
    if(!isfinite(generated.mass)||generated.mass<=0)return RF_FORMAT;
    config=resource->physics;
    if(!isfinite(config.authored.mass))return RF_FORMAT;
    if(config.authored.mass<=0)config.authored.mass=generated.mass;
    status=scene_vehicle_model_inertia(&resource->render,config.authored.mass,value.state.inverse_inertia);if(status)return status;
    status=rf_entity_body_open_accounted(&config,value.spheres,value.sphere_count,position,basis,0,4096,&body,memory);if(status)return status;
    value.body_flags=body.state.flags;value.parameters.elasticity=RF_VEHICLE_ELASTICITY;rf_physics_body_close(&body);
    memcpy(value.state.position,position,12);memcpy(value.state.orientation,basis,36);
    value.parameters.mass=config.authored.mass;value.parameters.gravity=gravity;
    value.parameters.maximum_speed=resource->movement.speed;value.parameters.acceleration=resource->movement.acceleration;
    value.parameters.maximum_turn=resource->rotation.maximum_velocity;value.parameters.turn_acceleration=resource->rotation.acceleration;
    status=rf_vehicle_rigid_propose(&value.state,&value.parameters,&command,&support,0,&probe);if(status)return status;
    *out=value;return RF_OK;
}
static inline int scene_driller_physics_initialize(const scene_driller_resources *resource,
    const float position[3],const float basis[9],float gravity,scene_driller_physics *out)
{return scene_driller_physics_initialize_accounted(resource,position,basis,gravity,out,NULL);}
#endif
