#ifndef RF_BOLT_H
#define RF_BOLT_H
#include <stdint.h>
#include "rf/random.h"
/* Electric arcs (48d100, 48ce10, 48d300, 48d4b0, 557d40). An emitter keeps up
 * to four strands, each a curve to its target whose two inner points swing
 * about; every frame the points between shake, and so does the brightness. */
#define RF_BOLT_STRANDS 4u
#define RF_BOLT_PIECES 64u
enum {RF_BOLT_AT_ONCE=1,RF_BOLT_FADES=2,RF_BOLT_GLOWS=4,RF_BOLT_STEADY_START=8,RF_BOLT_STEADY_END=16};
struct rf_level_bolt;
typedef struct rf_bolt_strand {float left,curve[4][3],offset[2][3],velocity[2][3];} rf_bolt_strand; /* seconds left */
typedef struct rf_bolt {
    float position[3],control[2][3],reach[2],width,wait[2],life[2],shake;
    uint32_t pieces,flags,enabled;int32_t due;unsigned char color[4];
    rf_bolt_strand strands[RF_BOLT_STRANDS];
} rf_bolt;
/* 460160 with 48d100. */
int rf_bolt_open(const struct rf_level_bolt *record,int32_t now,rf_random_state *random,rf_bolt *out);
/* 48d750 and 48d770: on starts a strand at the next tick, off ends them all. */
void rf_bolt_enable(rf_bolt *bolt,uint32_t on,int32_t now);
void rf_bolt_tick(rf_bolt *bolt,int32_t now,float seconds,const float end[3],const float end_basis[9],rf_random_state *random);
/* One strand as a ribbon that faces the eye: pairs[0] are both its start, and
 * each later one is the two sides at the next point. Returns their number, or
 * 0 for a strand that is not there. color is r,g,b,a. */
uint32_t rf_bolt_ribbon(const rf_bolt *bolt,uint32_t strand,const float eye[3],rf_random_state *random,
    float pairs[RF_BOLT_PIECES+1][2][3],unsigned char color[4]);
/* The Rail Driver's trail (4c2570, 4c2430, 4c2650): two long crossed triangles
 * from the barrel to a tip that runs off while the slug flies, for .8 s. */
#define RF_RAIL_TRAIL_SECONDS .8f
typedef struct rf_rail_trail {float tip[3],base[3],basis[9],speed,age;} rf_rail_trail;
int rf_rail_trail_start(const float muzzle[3],const float direction[3],float speed,rf_rail_trail *out);
/* One frame; the original adds speed times age, whatever the frame's length. 0 when it is over. */
uint32_t rf_rail_trail_step(rf_rail_trail *trail,float seconds,uint32_t flying);
/* Two triangles with their tip first, at (.5,1); then (1,0) and (0,0). color is r,g,b,a. */
void rf_rail_trail_shape(const rf_rail_trail *trail,float corners[2][3][3],unsigned char color[4]);
#endif
