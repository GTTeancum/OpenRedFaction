#ifndef RF_PIECES_H
#define RF_PIECES_H
#include "rf/physics.h"
/* Thrown pieces: spent casings, dropped clips, helmets shot off and the
 * wreckage of destroyed props, robots and vehicles. They are one object type
 * in RF.exe (412e70 creates, 412ad0 steps); these functions fill its request.
 * Basis rows are right, up, forward. Errors preserve outputs and the RNG. */
enum {
    RF_PIECE_KEEP=1,       /* carries an explosion: no fade */
    RF_PIECE_RINGING=2,    /* 4688d0: its material has a debris sound */
    RF_PIECE_SCATTER=4,    /* contacts push within a cone of the normal (body flag 100) */
    RF_PIECE_ONE_SOUND=8   /* only the first contact is heard */
};
typedef struct rf_piece_spawn {
    float position[3],basis[9],velocity[3],angular[3];
    float mass,radius;          /* mass 0: from the material's density; radius<0: the mesh's own */
    int32_t life_ms;uint32_t material,flags;
} rf_piece_spawn;
/* 42a1d0: a casing leaves the ejection port within acos(.992) of the weapon's
 * base direction, in the shooter's eye basis, with half the shooter's speed. */
int rf_piece_shell(const float port[3],const float direction[3],float speed,const float eye[9],
    const float carrier[3],uint32_t player,rf_random_state *random,rf_piece_spawn *out);
/* 419df0: a clip just falls, keeping its owner's velocity. (The original also
 * works out a direction from the ejection tag, then overwrites it unused.) */
int rf_piece_clip(const float port[3],const float eye[9],const float carrier[3],rf_piece_spawn *out);
/* 429d40: a helmet flies on with the shot that hit it, and a little up. */
int rf_piece_helmet(const float head[3],const float basis[9],const float shot[3],
    const float carrier[3],rf_random_state *random,rf_piece_spawn *out);
/* 4133c0: one submesh of a wreck, flying away from the owner's centre. */
int rf_piece_wreck(const float position[3],const float basis[9],uint32_t material,uint32_t rings,
    const float centre[3],float part_radius,float speed,float life_ms,uint32_t explodes,
    rf_random_state *random,rf_piece_spawn *out);
/* 412e70/49ec90: the body behind a request, on one sphere at its centre. */
int rf_piece_body_open(const rf_piece_spawn *spawn,float mesh_radius,const float material[3],rf_physics_body *out);
/* 412d90: opacity with left_ms to go; pieces fade over their last second. */
uint32_t rf_piece_alpha(int32_t left_ms,uint32_t flags);
/* 412c10: loudness of a bounce and 468910: which of count samples (loudest
 * first) that picks; -1 when the pair of materials has none. */
float rf_piece_bounce_loudness(float radius);
int32_t rf_piece_bounce_sample(uint32_t count,float loudness);
#endif
