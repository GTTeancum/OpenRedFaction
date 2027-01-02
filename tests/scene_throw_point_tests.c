/* Release point of thrown weapons, RF.exe 4a1f50. */
#include "rf/vpp.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rf/collision.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line%d %s\n",__LINE__,#x);return 1;}}while(0)
typedef struct scene_stream {void *collision;} scene_stream;
typedef struct {struct {rf_collision_ray_hit hit;} x;rf_collision_ray_hit hit;} rf_weapon_flight_contact;
typedef struct {uint32_t allocated_bytes;float at;} rf_physics_body;
typedef struct {struct {const void *view;} registration;uint32_t object_flags;rf_physics_body body;} campaign_npc_body;
static struct {uint32_t handle;} campaign_player_object={7};
static campaign_npc_body npcs[3],*campaign_npc_bodies=npcs;
static uint32_t campaign_npc_body_count=3;
static int campaign_movers;
static float prop_at=2,vehicle_at=2,wall_at=2;static uint32_t wall_flags,calls;
static int campaign_clutter_firearm_select(const float *s,const float *d,float limit,uint32_t *slot,float *f)
{(void)s;(void)d;*slot=UINT32_MAX;*f=limit;if(prop_at<limit){*slot=3;*f=prop_at;}return RF_OK;}
static int combat_body(const float *s,const float *d,const rf_physics_body *b,float limit,float *f)
{(void)s;(void)d;if(!(b->at<=limit))return 0;*f=b->at;return 1;}
static int scene_driller_firearm_select(uint32_t source,const float *s,const float *d,float limit,rf_weapon_flight_contact *c,uint32_t *hit)
{(void)s;(void)d;if(source!=7)return RF_RANGE;*hit=vehicle_at<limit;c->hit.fraction=vehicle_at;return RF_OK;}
static int rf_geometry_collision_ray(const void *w,const int *m,const float *start,const float *end,uint32_t flags,rf_collision_solid_hit *h,uint32_t *hit)
{(void)w;(void)m;++calls;wall_flags=flags;if(fabsf(end[2]-start[2]-2)>1e-6f)return RF_RANGE;*hit=wall_at<=1;if(h)h->hit.fraction=wall_at;return RF_OK;}
#include "../src/diagnostic/scene_throw_point.inc"
int main(void)
{
    scene_stream s={0};const float eye[3]={4,5,6},ahead[3]={0,0,1};float out[3];uint32_t i,near_wall;
    for(i=0;i<3;i++){npcs[i].registration.view=&s;npcs[i].body.allocated_bytes=1;npcs[i].body.at=2;}
    /* Nothing there: one unit ahead of the eye. */
    CHECK(!scene_throw_point(&s,eye,ahead,out) && out[0]==4 && out[1]==5 && out[2]==7 && !wall_flags);
    /* A wall half a unit away (a quarter of the reach): nine tenths of that. */
    wall_at=.25f;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-6.45f)<1e-5f);
    /* Just inside the reach it is released further out than in the open. */
    wall_at=1;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-7.8f)<1e-5f);
    /* A person nearer than the wall; hidden or removed ones do not count. */
    npcs[1].body.at=.5f;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-6.9f)<1e-5f);
    npcs[2].body.at=.1f;npcs[2].object_flags=2;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-6.9f)<1e-5f);
    vehicle_at=.3f;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-6.54f)<1e-5f);
    /* The prop list is asked first and settles it, unless a wall is nearer. */
    prop_at=.8f;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-7.44f)<1e-5f);
    wall_at=.4f;CHECK(!scene_throw_point(&s,eye,ahead,out) && fabsf(out[2]-6.72f)<1e-5f);
    CHECK(!scene_throw_wall_near(&s,eye,ahead,&near_wall) && near_wall && wall_flags==1);
    wall_at=2;CHECK(!scene_throw_wall_near(&s,eye,ahead,&near_wall) && !near_wall);
    puts("SCENE_THROW_POINT PASS");return 0;
}
