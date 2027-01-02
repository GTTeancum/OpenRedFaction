#ifndef RF_VEHICLE_RIGID_H
#define RF_VEHICLE_RIGID_H
#include "rf/vpp.h"
typedef struct rf_vehicle_rigid_state {
    float position[3],orientation[9],velocity[3],momentum[3];
    float inverse_inertia[9],force[3],torque[3]; /* inertia is body-local */
    uint32_t skip_forces;
} rf_vehicle_rigid_state;
typedef struct rf_vehicle_rigid_parameters {
    float mass,maximum_speed,acceleration,maximum_turn,turn_acceleration,gravity;
    float elasticity; /* of the hull in a contact */
} rf_vehicle_rigid_parameters;
/* slow_turn: a Jeep under the player's hands turns only while it rolls. */
typedef struct rf_vehicle_rigid_command {float throttle,turn;uint32_t controlled,slow_turn;} rf_vehicle_rigid_command;
typedef struct rf_vehicle_rigid_support {
    uint32_t grounded;float material,velocity[3],force[3],torque[3];
} rf_vehicle_rigid_support;
typedef struct rf_vehicle_rigid_proposal {
    float position[3],orientation[9],velocity[3],momentum[3],angular_velocity[3];
} rf_vehicle_rigid_proposal;
/* Nearest thing the hull meets on its way: fraction of the way, where, its
 * outward normal and its own velocity there. */
typedef struct rf_vehicle_rigid_hit {
    float fraction,point[3],normal[3],velocity[3];
    float depth; /* how far the hull already stands in it before the step */
} rf_vehicle_rigid_hit;
/* Providers own suspension contacts/material and full host-volume collision.
 * resolve receives an uncommitted proposal and returns its corrected pose,
 * linear velocity and angular momentum. No callback may mutate state. */
typedef struct rf_vehicle_rigid_backend {
    void *context;
    int (*support)(void *,const rf_vehicle_rigid_state *,rf_vehicle_rigid_support *);
    int (*resolve)(void *,const rf_vehicle_rigid_state *,const rf_vehicle_rigid_proposal *,rf_vehicle_rigid_proposal *);
    /* When present it replaces resolve: the whole hull, turning as it moves. */
    int (*sweep)(void *,const rf_vehicle_rigid_state *,const rf_vehicle_rigid_proposal *,rf_vehicle_rigid_hit *,uint32_t *found);
    /* Optional: the hull met something at this speed with no wheel on the ground (49d4b6). */
    void (*crash)(void *,float speed);
} rf_vehicle_rigid_backend;
/* RF.exe 49e180 (steering, torque, rotation) and 49e9f0 (everything that moves
 * the hull): sideways slip fades by half the surface's traction a second; an
 * upright hull is pushed along its nose by acceleration x traction x uprightness,
 * less the class drag (422f09: acceleration over top speed), so it nears its top
 * speed instead of reaching it; a tilted one loses three times its speed a second.
 * Port bounds: dt<=.1. Support forces and impact impulses belong to providers. */
int rf_vehicle_rigid_propose(const rf_vehicle_rigid_state *,const rf_vehicle_rigid_parameters *,
    const rf_vehicle_rigid_command *,const rf_vehicle_rigid_support *,float,rf_vehicle_rigid_proposal *);
/* RF.exe 49d330 for a vehicle: a push along the normal alone, at the point of
 * contact, so it turns the hull too; no friction, no loss of elasticity. Leaves
 * s alone and reports 0 when that point already moves away. */
int rf_vehicle_rigid_contact(rf_vehicle_rigid_state *,const rf_vehicle_rigid_parameters *,const rf_vehicle_rigid_hit *,float *speed);
/* With sweep (487770, 4a01b0, 49fe40): up to five contacts a step, each time
 * stopping five hundredths short, turning by the whole of the remaining time
 * (4a024d) and spending the part of the time that passed. That turn can work a
 * tail into the wall it slides along, a little each step until it is through.
 * Port bounds: a step turns the hull once, and a hull found standing in
 * something is set back out of it, by half a unit a contact at most. An undriven hull in contact
 * loses its spin about its own up, and sleeps once it is slow.
 * Requires support and either of the others; failed queries/resolution preserve the whole state.
 * Successful commit clears force/torque unless skip_forces is set. */
int rf_vehicle_rigid_step(rf_vehicle_rigid_state *,const rf_vehicle_rigid_parameters *,
    const rf_vehicle_rigid_command *,float,const rf_vehicle_rigid_backend *);
/* 422bbb..422c93: the inverse inertia of the machines that drive (class flags
 * 401200, the Jeep, the APC and the Driller), a solid box of this mass from
 * the model's lower corner to its upper one, and their elasticity. */
#define RF_VEHICLE_ELASTICITY .2f
int rf_vehicle_box_inertia(const float minimum[3],const float maximum[3],float mass,float inverse[9]);
#endif
