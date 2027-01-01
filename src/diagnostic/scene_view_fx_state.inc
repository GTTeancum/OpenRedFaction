#ifndef RF_SCENE_VIEW_FX_STATE_INC
#define RF_SCENE_VIEW_FX_STATE_INC
#include "rf/decal.h"
/* What the player's own weapon shows beside itself, and the marks of hits on
 * the riot shield. Drawing and timing are in scene_view_fx.inc. */
enum {SCENE_SHIELD_MARKS=25,SCENE_SHIELD_MARK_TRIANGLES=12};
typedef struct scene_shield_mark {uint32_t count;struct {float position[3],uv[2];} vertices[SCENE_SHIELD_MARK_TRIANGLES][3];} scene_shield_mark;
typedef struct scene_view_fx_player {
    float shot_age,glow_age,spark_age,spark_wait,shatter_age;
    uint32_t spark_armed,spark_on,shatter,tags,frame,mark_count;int32_t weapon;
    float eye[2][3],scale;scene_shield_mark *marks;
} scene_view_fx_player;
static scene_view_fx_player scene_view_fx_players[2];
static rf_random_state scene_view_fx_random={1};
/* glow, smoke puffs, sparks started, pilot flames, blast frames, shield marks, shatters, last status */
uint32_t rf_scene_view_fx[8];
static uint32_t scene_pass_human(void);
static void scene_view_motion_hit(void);
static int scene_player_shield_bones(const rf_player_weapon *,uint8_t[50]);
static int scene_player_shield_triangle(const rf_player_weapon *,const rf_model_draw_batch *,const rf_model_triangle *,
    const uint8_t[50],rf_collision_model_triangle *,uint32_t *);
static void scene_view_fx_reset_player(scene_view_fx_player *p)
{scene_shield_mark *marks=p->marks;memset(p,0,sizeof(*p));p->marks=marks;p->weapon=-1;p->shot_age=1000;}
/* 4a70e0: with a new shield. */
static void scene_view_fx_marks_clear(void){scene_view_fx_players[scene_pass_human()].mark_count=0;}
/* 410330: the shield's pieces fly for the length of their effect; until then
 * neither it nor another weapon is in hand. */
static void scene_view_fx_shatter(void)
{scene_view_fx_player *p=scene_view_fx_players+scene_pass_human();p->shatter=1;p->shatter_age=0;p->mark_count=0;++rf_scene_view_fx[6];}
static uint32_t scene_view_fx_shattering(void){return scene_view_fx_players[scene_pass_human()].shatter;}
/* 4a7110: a hit the shield held. The picture, .11 to .16 wide and turned at
 * random, lies on the faces around the point for as long as the shield is
 * owned; no more than 25. Point and normal are in the view model's own space;
 * the mark is kept in the shield bone's. */
static int scene_view_fx_shield_mark(const rf_player_weapon *w,const float point[3],const float normal[3])
{
    scene_view_fx_player *p=scene_view_fx_players+scene_pass_human();scene_shield_mark *m;rf_decal d={0};
    uint8_t selected[50];uint32_t i,j,k,b,t,draw;int32_t bone=-1;float half,turn,right[3],up[3],c,n;const float *pose;int status;
    if(!w || p->mark_count==SCENE_SHIELD_MARKS)return RF_OK;
    if(!p->marks && !(p->marks=calloc(SCENE_SHIELD_MARKS,sizeof(*p->marks))))return RF_OK;
    status=scene_player_shield_bones(w,selected);if(status)return status;
    for(i=0;i<w->bone_count;i++)if(!strcmp(w->bones[i].name,"fk-shield"))bone=(int32_t)i;
    pose=w->pose[bone];m=p->marks+p->mark_count;m->count=0;
    rf_random_next(&scene_view_fx_random,&draw);half=.055f+(float)draw/32767.f*.025f;
    rf_random_next(&scene_view_fx_random,&draw);turn=(float)draw/32767.f*359.f*.017453f;
    for(k=0;k<3;k++){d.position[k]=point[k];d.basis[6+k]=-normal[k];}
    rf_decal_basis(d.basis+6,d.basis);c=cosf(turn);n=sinf(turn);
    for(k=0;k<3;k++){right[k]=d.basis[k]*c+d.basis[3+k]*n;up[k]=d.basis[3+k]*c-d.basis[k]*n;}
    memcpy(d.basis,right,12);memcpy(d.basis+3,up,12);
    d.extent[0]=d.extent[1]=half+half;d.extent[2]=4;d.tiling=1;d.flags=RF_DECAL_WEAPON|RF_DECAL_ORIENTED;rf_decal_prepare(&d);
    for(b=0;b<w->geometry.batch_count;b++) {
        const rf_model_draw_batch *batch=w->geometry.batches+b;
        if(batch->material==UINT32_MAX)continue;
        for(t=0;t<batch->triangles;t++) {
            rf_collision_model_triangle tri;uint32_t eligible,count;float low[3],high[3],out[RF_DECAL_VERTICES][3],uv[RF_DECAL_VERTICES][2];
            status=scene_player_shield_triangle(w,batch,w->geometry.triangles+batch->first_triangle+t,selected,&tri,&eligible);if(status)return status;
            if(!eligible)continue;
            for(k=0;k<3;k++){low[k]=fminf(tri.vertices[0][k],fminf(tri.vertices[1][k],tri.vertices[2][k]));high[k]=fmaxf(tri.vertices[0][k],fmaxf(tri.vertices[1][k],tri.vertices[2][k]));}
            count=rf_decal_clip(&d,tri.plane,low,high,0,-1,(const float (*)[3])tri.vertices,3,out);if(count<3)continue;
            rf_decal_uv(&d,(const float (*)[3])out,count,uv);
            for(i=2;i<count && m->count<SCENE_SHIELD_MARK_TRIANGLES;i++) {
                const uint32_t corner[3]={0,i-1,i};
                for(j=0;j<3;j++) {
                    const float *v=out[corner[j]];float *o=m->vertices[m->count][j].position;
                    for(k=0;k<3;k++)o[k]=(v[0]-pose[9])*pose[k*3]+(v[1]-pose[10])*pose[k*3+1]+(v[2]-pose[11])*pose[k*3+2];
                    memcpy(m->vertices[m->count][j].uv,uv[corner[j]],8);
                }
                ++m->count;
            }
        }
    }
    if(m->count){++p->mark_count;++rf_scene_view_fx[5];}
    return RF_OK;
}
#endif
