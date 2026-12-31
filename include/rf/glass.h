#ifndef RF_GLASS_H
#define RF_GLASS_H
#include "rf/random.h"
/* Breakable detail rooms (RF.exe 490bb0..4949cd): a detail room whose serialized
 * life is positive is one pane. Weapon contacts (4c4ec0) and blasts (491f50)
 * take life; an empty pane leaves the world and its first face becomes a grid
 * of loose quads. No world, sound or render ownership here. */
enum {RF_GLASS_SHARDS=384,RF_GLASS_GRID=16}; /* 492e30 pool limit, 7824d0 side limit */
typedef struct rf_glass_point {float position[3],uv[2];} rf_glass_point;
typedef struct rf_glass_grid {
    rf_glass_point points[RF_GLASS_GRID][RF_GLASS_GRID]; /* [side0][side1] */
    float basis[9];uint32_t count[2]; /* points along each side, 2..16 */
} rf_glass_grid;
typedef struct rf_glass_shard {
    float position[3],basis[9],velocity[3],axis[3],spin,radius; /* +8,+14,+40,+4c,+58,+5c */
    float corners[4][3],uv[4][2]; /* +74, in basis space */
    int32_t bounces;              /* +60; zero or less has settled */
    float hang;                   /* +6c as seconds left; motionless until it runs out */
    uint32_t room,rest;           /* +68 room index, +64 supporting pane; UINT32_MAX none */
    uint32_t touched;             /* +c4 bit4: already cut a player */
} rf_glass_shard;
/* 4c4fb0..4c500b: damage is descriptor +108, or 1000 for the grenade and for
 * descriptors with flags_268 bit 40; remote charges (flags_264 bit 40) take none.
 * Sticky weapons (bit 1000000) never treat a pane as breakable. Returns whether
 * the pane has just broken (life at or below zero). */
int rf_glass_shot(float *life,float damage,uint32_t flags_264,uint32_t flags_268,uint32_t grenade,uint32_t *broken);
/* 492002..4920b4: panes whose bounds meet the blast bounds lose
 * damage*(radius-distance)/radius from their centre and break below zero. */
int rf_glass_blast(float *life,const float minimum[3],const float maximum[3],
    const float center[3],float radius,float damage,uint32_t *broken);
/* 492530 point grid. corners/uv are the pane's four corners in face-loop order.
 * Four points per metre plus two, at most sixteen a side; interior points move by
 * up to .45 of the spacing. Consumes the original's random draws in order. The
 * original's separate non-rectangular builder (4930b0) is not followed: such a
 * pane uses the same grid stretched between its own corners. */
int rf_glass_grid_open(const float corners[4][3],const float uv[4][2],const float normal[3],
    rf_random_state *random,rf_glass_grid *grid);
/* 492b64..492dc6 one cell: centre, basis-space corners, radius, spin and bounces. */
int rf_glass_shard_open(const rf_glass_grid *grid,uint32_t i,uint32_t j,rf_random_state *random,rf_glass_shard *shard);
/* 4929ee..492a3e: a piece lying on a pane that breaks spins and bounces anew. */
int rf_glass_shard_respin(rf_glass_shard *shard,rf_random_state *random);
/* 492fd0 with a shot direction, 4920f0(...,0) without: pieces within half a
 * metre of a shot leave at once, farther ones hang 100..500 ms plus 200 ms a
 * metre and then drop. */
int rf_glass_shard_launch(rf_glass_shard *shard,const float point[3],const float *direction,rf_random_state *random);
/* 491f78..491fb5: a blast throws existing pieces within its radius again. */
int rf_glass_shard_blast(rf_glass_shard *shard,const float center[3],float radius,rf_random_state *random,uint32_t *thrown);
/* 491540..4917bc contact response. Floors (normal y at least .7) use up a bounce;
 * the last one lays the piece flat .002 above the surface. */
int rf_glass_shard_contact(rf_glass_shard *shard,const float point[3],const float normal[3],
    float dt,float gravity,rf_random_state *random,uint32_t *settled);
/* 49116b..4911b7 gravity and spin after movement. */
int rf_glass_shard_turn(rf_glass_shard *shard,float dt,float gravity);
#endif
