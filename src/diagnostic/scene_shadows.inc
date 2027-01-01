#ifndef RF_SCENE_SHADOWS_INC
#define RF_SCENE_SHADOWS_INC
/* The round shadow under people and their bodies. Include after
 * scene_decals.inc, whose pictures it shares.
 *   4cb4d0 the visible rooms in order, eight shadows a view.
 *   4cb370 living humans but the viewer, then the bodies of humans (+29c 0x80).
 *   4cb2d0 gone at 13 units from the eye.
 *   4caac0 the room's own floors, those of its movers, where the shadow does
 *          not fade with distance (4cb6c6), and those behind its portals. */
#include "rf/shadow.h"
#define SCENE_SHADOWS 8u
static struct {
    uint32_t image; /* index+1 in the decal pictures */
    struct {uint32_t handle;float position[3],basis[9];} bodies[RF_CORPSE_CAPACITY]; /* +2dc: where death found it */
} scene_shadows;
uint32_t rf_scene_shadows[3]; /* shadows drawn, faces, last status */
static void scene_shadows_open(rf_vpp *maps,uint32_t map_count)
{
    memset(&scene_shadows,0,sizeof(scene_shadows));memset(rf_scene_shadows,0,sizeof(rf_scene_shadows));
    if(scene_decals)scene_shadows.image=scene_decal_image("shadow01.tga",maps,map_count);
}
typedef struct scene_shadow_draw {
    scene_stream *s;const rf_shadow *shadow;const rf_image *image;rf_scene_particle_sink sink;void *context;uint32_t mover;
} scene_shadow_draw;
static int scene_shadow_face(void *context,const rf_collision_face *f,uint32_t face)
{
    scene_shadow_draw *d=context;float moved[RF_SHADOW_VERTICES][3],out[RF_SHADOW_VERTICES][3],uv[RF_SHADOW_VERTICES][2];
    const float (*points)[3]=f->vertices;rf_particle_vertex_environment e={0};uint32_t i,j,k,n;int status;
    (void)face;
    if(f->count>=RF_SHADOW_VERTICES)return RF_OK;
    if(d->mover!=UINT32_MAX) {
        const float (*m)[3]=campaign_movers.views[d->mover].output_matrix,*origin=campaign_movers.views[d->mover].output_origin;
        for(i=0;i<f->count;i++)for(k=0;k<3;k++)
            moved[i][k]=origin[k]+m[0][k]*f->vertices[i][0]+m[1][k]*f->vertices[i][1]+m[2][k]*f->vertices[i][2];
        points=(const float (*)[3])moved;
    }
    n=rf_shadow_face(d->shadow,f->plane[1],f->filter.face_flags,f->filter.property_34,points,f->count,out,uv);if(n<3)return RF_OK;
    e.rgba=0xffffffu|(uint32_t)(d->shadow->alpha*255.f)<<24;e.vertex_color=e.vertex_alpha=1;
    e.depth_scale=e.reciprocal_scale=d->s->particle_camera.view.scale[2];e.uv_scale[0]=e.uv_scale[1]=1;
    for(j=2;j<n;j++) {
        rf_particle_billboard_vertex q[4];rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
        static const uint32_t corner[4]={0,1,2,2};
        for(i=0;i<4;i++){k=corner[i]?j-2+corner[i]:0;memcpy(q[i].position,out[k],12);memcpy(q[i].uv,uv[k],8);}
        status=rf_particle_world_quad(&d->s->particle_camera,q,&polygon);if(status)return status;if(polygon.count<3)continue;
        for(i=0;i<polygon.count;i++) {
            polygon.vertices[i].reciprocal_z*=1.02f; /* 4ca5d9 */
            status=rf_particle_vertex_encode(&e,polygon.vertices+i,vertices+i);if(status)return status;
        }
        status=d->sink(d->context,vertices,polygon.count,d->image,RF_PARTICLE_NORMAL_MODE);if(status)return status;
    }
    ++rf_scene_shadows[1];return RF_OK;
}
static uint32_t scene_shadow_meets(const float low[3],const float high[3],const rf_shadow *s)
{
    uint32_t k;for(k=0;k<3;k++)if(low[k]>s->maximum[k] || high[k]<s->minimum[k])return 0;return 1;
}
static int scene_shadow_cast(scene_stream *s,uint32_t room,const float center[3],const float right[3],float radius,float alpha,
    rf_scene_particle_sink sink,void *context)
{
    const rf_geometry_collision_world *w=s->collision;const rf_geometry_portal_graph *graph=&s->visibility.graph;
    rf_shadow shadow;scene_shadow_draw d={s,&shadow,scene_decals->images+scene_shadows.image-1,sink,context,UINT32_MAX};uint32_t i,f;int status;
    if(rf_shadow_build(&shadow,center,right,radius,alpha))return RF_OK;
    ++rf_scene_shadows[0];
    status=scene_decal_room_faces(w,room,shadow.minimum,shadow.maximum,scene_shadow_face,&d);if(status)return status;
    shadow.alpha=1;
    for(i=0;i<campaign_movers.count;i++) {
        const rf_geometry_collision_flat *flat=campaign_movers.owned+i;const float *origin=campaign_movers.views[i].output_origin;float away=0,reach=0;
        for(f=0;f<flat->count;f++){uint32_t k;float low=0,high=0;for(k=0;k<3;k++){low+=flat->faces[f].minimum[k]*flat->faces[f].minimum[k];high+=flat->faces[f].maximum[k]*flat->faces[f].maximum[k];}reach=fmaxf(reach,fmaxf(low,high));}
        for(f=0;f<3;f++)away+=(origin[f]-center[f])*(origin[f]-center[f]);
        if(sqrtf(away)>sqrtf(reach)+radius*4)continue; /* port: no room is kept for a mover */
        d.mover=i;for(f=0;f<flat->count;f++){status=scene_shadow_face(&d,flat->faces+f,f);if(status)return status;}
    }
    d.mover=UINT32_MAX;shadow.alpha=alpha;
    if(room<graph->rooms)for(i=graph->offsets[room];i<graph->offsets[room+1];i++) {
        const rf_geometry_portal *p=graph->portals+graph->links[i];uint32_t other=p->rooms[0]==room?p->rooms[1]:p->rooms[0];
        if(other>=w->room_count || !scene_shadow_meets(p->minimum,p->maximum,&shadow))continue;
        status=scene_decal_room_faces(w,other,shadow.minimum,shadow.maximum,scene_shadow_face,&d);if(status)return status;
    }
    return RF_OK;
}
/* 48ac70, as 4cab4d asks for it: the first bone without a parent. */
static uint32_t scene_shadow_center(uint32_t slot,const float position[3],const float basis[9],float center[3])
{
    rf_entity_pose *pose;float root[3]={0};uint32_t i,k;
    if(campaign_model_pose(slot,&pose) || !pose || pose->skeleton>=campaign_skeletons.count)return 0;
    for(i=0;i<pose->bone_count;i++)if(campaign_skeletons.items[pose->skeleton].bones[i].parent<0){memcpy(root,pose->matrices[i]+9,12);break;}
    for(k=0;k<3;k++)center[k]=position[k]+root[0]*basis[k]+root[1]*basis[3+k]+root[2]*basis[6+k];
    return isfinite(center[0]) && isfinite(center[1]) && isfinite(center[2]);
}
static float scene_shadow_alpha(const scene_stream *s,const float position[3])
{
    const float *eye=s->particle_camera.projection.origin;double a=(double)eye[0]-position[0],b=(double)eye[1]-position[1],c=(double)eye[2]-position[2];
    return rf_shadow_fade((float)sqrt(a*a+b*b+c*c));
}
static int scene_shadows_draw(scene_stream *s,rf_scene_particle_sink sink,void *context)
{
    uint32_t order,i,drawn=0;int status;
    if(!scene_decals || !scene_shadows.image || scene_shadows.image>scene_decals->image_count || !sink || !s->collision)return RF_OK;
    for(i=0;i<RF_CORPSE_CAPACITY;i++) {
        const rf_corpse *corpse=&campaign_live_corpses.slots[i].corpse;uint32_t slot=corpse->update.model-1;
        if(!(campaign_live_corpses.pool.active_mask&(1u<<i))){scene_shadows.bodies[i].handle=0;continue;}
        if(slot>=campaign_model_owner_count || scene_shadows.bodies[i].handle==slot+1)continue;
        scene_shadows.bodies[i].handle=slot+1;memcpy(scene_shadows.bodies[i].position,campaign_model_owners[slot].position,12);
        memcpy(scene_shadows.bodies[i].basis,campaign_model_owners[slot].basis,36);
    }
    for(order=0;order<s->visibility.state.visible_count && drawn<SCENE_SHADOWS;order++) {
        uint32_t room=s->visibility.state.order[order];float center[3],alpha;
        if(room>=s->collision->room_count)continue;
        for(i=0;i<campaign_npc_body_count && i<campaign_seeds.records.count && drawn<SCENE_SHADOWS;i++) {
            const campaign_npc_body *body=campaign_npc_bodies+i;const campaign_model_owner *owner=campaign_model_owners+i;uint32_t cls=campaign_seeds.items[i].class_index;
            if(i>=campaign_model_owner_count || owner->room!=room || owner->owned || !body->registration.view || (body->object_flags&(2u|0x4000u)))continue;
            if(cls>=campaign_seeds.class_count || !(campaign_seeds.classes[cls].physics.flags&0x20000u))continue;
            if(body->persistence_registered && rf_scene_defeated_actors.items[body->persistence_slot].retired)continue;
            alpha=scene_shadow_alpha(s,owner->position);if(!(alpha>0) || !scene_shadow_center(i,owner->position,owner->basis,center))continue;
            ++drawn;status=scene_shadow_cast(s,room,center,owner->basis,body->model_radius_78,alpha,sink,context);if(status)return status;
        }
        for(i=0;i<RF_CORPSE_CAPACITY && drawn<SCENE_SHADOWS;i++)if(campaign_live_corpses.pool.active_mask&(1u<<i)) {
            const rf_corpse *corpse=&campaign_live_corpses.slots[i].corpse;uint32_t slot=corpse->update.model-1,flags=corpse->update.fade.flags_29c;
            if(!(flags&0x80u) || (flags&0x10u) || slot>=campaign_model_owner_count || slot>=campaign_npc_body_count || campaign_model_owners[slot].room!=room)continue;
            alpha=scene_shadow_alpha(s,campaign_model_owners[slot].position);
            if(!(alpha>0) || !scene_shadow_center(slot,scene_shadows.bodies[i].position,scene_shadows.bodies[i].basis,center))continue;
            ++drawn;status=scene_shadow_cast(s,room,center,scene_shadows.bodies[i].basis,campaign_npc_bodies[slot].model_radius_78,alpha,sink,context);if(status)return status;
        }
    }
    return RF_OK;
}
#endif
