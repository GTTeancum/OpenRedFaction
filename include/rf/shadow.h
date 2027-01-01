#ifndef RF_SHADOW_H
#define RF_SHADOW_H
#include <stdint.h>
/* The round shadow under people (4caac0). A light three radii above the body's
 * root throws a picture on what lies below, to two and a half radii under it. */
enum {RF_SHADOW_VERTICES=32};
typedef struct rf_shadow {
    float planes[6][4];                 /* a point over 1e-4 outside one is cut (54a320) */
    float light[3],turn[9],tangent,size; /* +60, +b4, +104, +108 */
    float height,alpha;                 /* light to the lowest plane; +10c */
    float minimum[3],maximum[3];        /* +e4, +f0 */
} rf_shadow;
/* 4cb2d0: full to 7.5 units from the viewer, gone at 13. Zero for none. */
float rf_shadow_fade(float distance);
/* center: the root bone in the world. right: the object's own, as 4caac0 uses
 * it, unturned about the other axes. Zero radius gives RF_RANGE. */
int rf_shadow_build(rf_shadow *shadow,const float center[3],const float right[3],float radius,float alpha);
/* One face of a level or mover, 4ca670: portals, skies and seen-through faces
 * (flags 0x44) and steep ones take none. Returns the number of points, 0 where
 * nothing is left. */
uint32_t rf_shadow_face(const rf_shadow *shadow,float normal_y,uint32_t face_flags,int32_t portal,
    const float (*vertices)[3],uint32_t count,float out[RF_SHADOW_VERTICES][3],float uv[RF_SHADOW_VERTICES][2]);
#endif
