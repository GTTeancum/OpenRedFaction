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
} rf_vehicle_rigid_parameters;
/* slow_turn: a Jeep under the player's hands turns only while it rolls. */
typedef struct rf_vehicle_rigid_command {float throttle,turn;uint32_t controlled,slow_turn;} rf_vehicle_rigid_command;
typedef struct rf_vehicle_rigid_support {
    uint32_t grounded;float material,velocity[3],force[3],torque[3];
} rf_vehicle_rigid_support;
typedef struct rf_vehicle_rigid_proposal {
    float position[3],orientation[9],velocity[3],momentum[3],angular_velocity[3];
} rf_vehicle_rigid_proposal;
/* Providers own suspension contacts/material and full host-volume collision.
 * resolve receives an uncommitted proposal and returns its corrected pose,
 * linear velocity and angular momentum. No callback may mutate state. */
typedef struct rf_vehicle_rigid_backend {
    void *context;
    int (*support)(void *,const rf_vehicle_rigid_state *,rf_vehicle_rigid_support *);
    int (*resolve)(void *,const rf_vehicle_rigid_state *,const rf_vehicle_rigid_proposal *,rf_vehicle_rigid_proposal *);
} rf_vehicle_rigid_backend;
/* RF.exe 49e180 (steering, torque, rotation) and 49e9f0 (everything that moves
 * the hull): sideways slip fades by half the surface's traction a second; an
 * upright hull is pushed along its nose by acceleration x traction x uprightness,
 * less the class drag (422f09: acceleration over top speed), so it nears its top
 * speed instead of reaching it; a tilted one loses three times its speed a second.
 * Port bounds: dt<=.1. Support forces and impact impulses belong to providers. */
int rf_vehicle_rigid_propose(const rf_vehicle_rigid_state *,const rf_vehicle_rigid_parameters *,
    const rf_vehicle_rigid_command *,const rf_vehicle_rigid_support *,float,rf_vehicle_rigid_proposal *);
/* Requires both providers; failed queries/resolution preserve the whole state.
 * Successful commit clears force/torque unless skip_forces is set. */
int rf_vehicle_rigid_step(rf_vehicle_rigid_state *,const rf_vehicle_rigid_parameters *,
    const rf_vehicle_rigid_command *,float,const rf_vehicle_rigid_backend *);
#endif
