#ifndef RF_DECAL_H
#define RF_DECAL_H
#include "rf/level.h"
#include "rf/vpp.h"
#include <stdint.h>
/* Surface marks: bullet holes, scorch marks, glass marks, crater burns and
 * the decals authored in level section 0x1000. RF.exe 4d5440 (create),
 * 4d5da0 (orientation from nearby faces), 4d6240 (one face), 4d67d0 (tiled
 * texture coordinates), 463210 (level records). */
#define RF_DECAL_PERMANENT 1u     /* never removed for room */
#define RF_DECAL_ORIENTED 2u      /* keep the supplied orientation */
#define RF_DECAL_SPIN 4u          /* random turn about the surface normal */
#define RF_DECAL_LEVEL 8u         /* authored: lit by the face's lightmap */
#define RF_DECAL_SELF_LIT 0x20u
#define RF_DECAL_TILE_U 0x40u
#define RF_DECAL_TILE_V 0x80u
#define RF_DECAL_WEAPON 0x100u
#define RF_DECAL_CRATER 0x200u
#define RF_DECAL_FADING 0x40000000u
#define RF_DECAL_VERTICES 25u
typedef struct rf_decal {
    float position[3],basis[9],extent[3],tiling; /* basis rows: right, up, into the surface */
    uint32_t flags;
    float planes[6][4],minimum[3],maximum[3];
} rf_decal;
/* 4d5993..4d5b23 and 4d5d10: box planes (up, down, into, out, right, left)
 * and bounds, from position, basis and extent. */
void rf_decal_prepare(rf_decal *decal);
void rf_decal_basis(const float forward[3],float basis[9]); /* 4fcfa0 */
/* 4d60d0: whether a face takes part in 4d5da0's orientation. */
int rf_decal_near(const rf_decal *decal,const float plane[4],const float minimum[3],const float maximum[3],
    uint32_t face_flags,int32_t portal,const float (*vertices)[3],uint32_t count);
/* 4d5fe2..4d60b5: basis from the summed normals of the near faces. turn is a
 * random direction, read only with RF_DECAL_SPIN. A zero sum keeps the basis. */
void rf_decal_orient(rf_decal *decal,const float normals[3],const float turn[3]);
/* 4d6240: the part of one face inside the box, 0 when the face is refused. */
uint32_t rf_decal_clip(const rf_decal *decal,const float plane[4],const float minimum[3],const float maximum[3],
    uint32_t face_flags,int32_t portal,const float (*vertices)[3],uint32_t count,float out[RF_DECAL_VERTICES][3]);
/* Texture coordinates of points on an accepted face. Weapon marks clamp to
 * the picture; authored ones run on past it and tile on their flagged axis. */
void rf_decal_uv(const rf_decal *decal,const float (*points)[3],uint32_t count,float (*uv)[2]);
/* 463210: one authored record; flags hold the original's bits. */
typedef struct rf_level_decal {
    uint32_t uid,alpha,flags;float position[3],basis[9],extent[3],tiling;char bitmap[256];
} rf_level_decal;
typedef rf_level_group_reader rf_level_decal_reader;
int rf_level_decals_begin(const rf_level *level,rf_level_decal_reader *reader); /* RF_NOT_FOUND without the section */
int rf_level_decal_next(rf_level_decal_reader *reader,rf_level_decal *decal);   /* RF_NOT_FOUND after the last */
#endif
