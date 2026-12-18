/* Include after scene_stream and scene_terrain_authored.inc.
 * Required forward declaration/field in scene.c:
 * typedef struct scene_terrain_publication_owner scene_terrain_publication_owner;
 * scene_terrain_publication_owner *terrain_publication;
 * No source asset pointers escape their level owner. No renderer upload occurs.
 * Caller stages generated atlas/noise and draw subdivision before finish.
 * Close the overlay BEFORE closing this owner (trees borrow these banks).
 */
#include "rf/geomod_publication_binding.h"
#include "rf/collision_composition.h"
#include "rf/geomod_campaign_room.h"
#define SCENE_PUBLICATION_BUDGET (4u*1024u*1024u)
#define SCENE_L1S2_DETAIL_VERTICES 2048u
#define SCENE_L1S2_DETAIL_FACES 256u
typedef struct scene_l1s2_detail_bank {
    rf_geomod_vertex vertices[SCENE_L1S2_DETAIL_VERTICES];
    rf_geomod_face faces[SCENE_L1S2_DETAIL_FACES];
    rf_geomod_publication_origin origins[SCENE_L1S2_DETAIL_FACES];
    rf_collision_face_filter filters[SCENE_L1S2_DETAIL_FACES];
    rf_collision_face bound[SCENE_L1S2_DETAIL_FACES];
    float positions[SCENE_L1S2_DETAIL_VERTICES][3];
    float colors[SCENE_L1S2_DETAIL_VERTICES][3];
    uint32_t ids[SCENE_L1S2_DETAIL_FACES];
    rf_geomod_mesh_view mesh;
} scene_l1s2_detail_bank;
typedef struct scene_l1s2_detail_owner {
    rf_geomod_vertex source_vertices[512];rf_geomod_face source_faces[64];
    rf_geomod_publication_origin source_origins[64];uint32_t replaced[64];
    rf_geomod_mesh_view source;scene_l1s2_detail_bank banks[2];
    rf_collision_composition *composition;rf_geometry_collision_overlay overlay;
    uint32_t active,pending,has_pending,pending_reset,published;
} scene_l1s2_detail_owner;
static void scene_l1s2_detail_close(scene_l1s2_detail_owner **ptr)
{
    if(!ptr || !*ptr)return;
    rf_geometry_collision_overlay_close(&(*ptr)->overlay);
    rf_collision_composition_close(&(*ptr)->composition);free(*ptr);*ptr=NULL;
}
static int scene_l1s2_detail_profile(const scene_stream *s)
{
    return s && s->terrain_source_count==2 && s->terrain_sources &&
        s->terrain_sources[0].authored && s->terrain_sources[1].authored &&
        s->terrain_sources[0].authored->asset_view.source_uid==8123 &&
        s->terrain_sources[1].authored->asset_view.source_uid==8219;
}
static int scene_l1s2_detail_open(scene_stream *s,scene_l1s2_detail_owner **out)
{
    scene_l1s2_detail_owner *d;const rf_collision_tree *base;uint32_t i;int status;
    if(!scene_l1s2_detail_profile(s) || !s->geometry || !s->collision ||
       !s->materials || !actor_follow_world || !actor_follow_world->slots ||
       s->collision->room_count<=121 || !out || *out)return RF_RANGE;
    d=calloc(1,sizeof(*d));if(!d)return RF_IO;
    status=rf_geomod_campaign_room_import(s->geometry,121,d->source_vertices,512,
        d->source_faces,64,d->replaced,&d->source);if(status)goto failed;
    if(d->source.face_count!=30 || d->source.vertex_count!=120){status=RF_FORMAT;goto failed;}
    for(i=0;i<d->source.face_count;i++) {
        rf_geometry_face face;
        status=rf_geometry_get_face(s->geometry,d->replaced[i],&face);if(status)goto failed;
        if(face.flags!=8 || face.source_word!=d->source_faces[i].source_face){status=RF_FORMAT;goto failed;}
        if(face.texture>=s->geometry->textures ||
           actor_follow_world->slots[face.texture]>=s->materials->count){status=RF_FORMAT;goto failed;}
        d->source_faces[i].material=actor_follow_world->slots[face.texture];
        d->source_origins[i]=(rf_geomod_publication_origin){RF_GEOMOD_PUBLICATION_RETAINED,
            9996,face.source_word,d->replaced[i]};
    }
    base=&s->collision->rooms[121].tree;
    if(base->face_count>UINT32_MAX-SCENE_L1S2_DETAIL_FACES){status=RF_RANGE;goto failed;}
    status=rf_collision_composition_open(base,base->source_indices,d->replaced,d->source.face_count,
        base->face_count+SCENE_L1S2_DETAIL_FACES,1024u*1024u,NULL,&d->composition);
    if(status)goto failed;
    status=rf_geometry_collision_overlay_open(&s->terrain_collision.world,121,
        base->face_count+SCENE_L1S2_DETAIL_FACES,128u*1024u,&d->overlay);
    if(status)goto failed;
    *out=d;return RF_OK;
failed:
    scene_l1s2_detail_close(&d);return status;
}
static inline int scene_l1s2_detail_prepare(scene_l1s2_detail_owner *d,
    rf_geomod_publication_work *work,const rf_geometry *geometry,
    const rf_geomod_publication_cut *cuts,uint32_t count,uint32_t serial)
{
    scene_l1s2_detail_bank *b;uint32_t i,j;int status;
    if(!d || !work || !geometry || !cuts || !count || count>RF_GEOMOD_CUT_LIMIT ||
       d->has_pending || serial==UINT32_MAX)return RF_RANGE;
    d->pending=d->active^1u;b=d->banks+d->pending;
    status=rf_geomod_publication_cut_neighbors(&d->source,d->source_origins,9996,cuts,count,
        work,b->vertices,SCENE_L1S2_DETAIL_VERTICES,
        b->faces,SCENE_L1S2_DETAIL_FACES,b->origins,&b->mesh);if(status)return status;
    b->mesh.generation=serial;
    for(i=0;i<b->mesh.face_count;i++) {
        if(b->origins[i].owner!=9996 ||
           b->origins[i].kind!=RF_GEOMOD_PUBLICATION_RETAINED)return RF_FORMAT;
        b->ids[i]=b->origins[i].reference;
        if(b->ids[i]>=geometry->faces)return RF_FORMAT;
        for(j=0;j<d->source.face_count && d->replaced[j]!=b->ids[i];j++);
        if(j==d->source.face_count ||
           b->faces[i].material!=d->source_faces[j].material)return RF_FORMAT;
        /* Preview resolves the inherited lightmap through the compiled face,
         * whereas the cutter's source_face token is the editor face word. */
        b->faces[i].source_face=b->ids[i];
        status=rf_geometry_initial_collision_filter(geometry,b->ids[i],0,b->filters+i);if(status)return status;
    }
    for(i=0;i<b->mesh.vertex_count;i++)
        b->colors[i][0]=b->colors[i][1]=b->colors[i][2]=1.f;
    status=rf_geomod_collision_faces(&b->mesh,b->filters,b->positions,
        SCENE_L1S2_DETAIL_VERTICES,b->bound,SCENE_L1S2_DETAIL_FACES);if(status)return status;
    status=rf_collision_composition_prepare(d->composition,b->bound,b->ids,b->mesh.face_count);
    if(status)return status;
    d->has_pending=1;d->pending_reset=0;return RF_OK;
}
static void scene_l1s2_detail_abort(scene_l1s2_detail_owner *d)
{if(d){rf_collision_composition_abort(d->composition);d->has_pending=d->pending_reset=0;}}
static int scene_l1s2_detail_prepare_reset(scene_l1s2_detail_owner *d)
{
    int status;
    if(!d || d->has_pending)return RF_RANGE;
    status=rf_collision_composition_prepare_reset(d->composition);if(status)return status;
    d->has_pending=d->pending_reset=1;return RF_OK;
}
/* Room 8 is the lower overlay. Its bind changes the room record in place;
 * refresh the borrowed view before the room-121 overlay becomes observable. */
static void scene_l1s2_detail_sync_base(scene_l1s2_detail_owner *d,
    const rf_geometry_collision_overlay *base)
{
    uint32_t room;
    if(!d || !base || !base->storage || !d->overlay.storage)return;
    room=base->room;
    d->overlay.world.rooms[room]=base->world.rooms[room];
    d->overlay.world.views[room]=base->world.views[room];
    d->overlay.world.views[room].tree=&d->overlay.world.rooms[room].tree;
    d->overlay.world.liquids[room]=base->world.liquids[room];
    memcpy(d->overlay.world.minimum,base->world.minimum,sizeof(base->world.minimum));
    memcpy(d->overlay.world.maximum,base->world.maximum,sizeof(base->world.maximum));
}
/* Only a fully prepared room-121 candidate may enter the second overlay.
 * The caller chooses when to expose overlay.world as the scene collision. */
static inline int scene_l1s2_detail_publish(scene_l1s2_detail_owner *d)
{
    rf_collision_composition_view cv;int status;
    if(!d || !d->has_pending)return RF_RANGE;
    status=rf_collision_composition_pending(d->composition,&cv);if(status)return status;
    campaign_dry_sweep_invalidate();
    status=rf_geometry_collision_overlay_bind(&d->overlay,cv.tree,cv.face_ids,cv.count);
    if(status)return status;
    status=rf_collision_composition_commit(d->composition);if(status)return status;
    if(!d->pending_reset)d->active=d->pending;
    d->published=!d->pending_reset;d->has_pending=d->pending_reset=0;return RF_OK;
}
typedef struct scene_publication_bank {
    rf_geomod_vertex vertices[RF_GEOMOD_PUBLICATION_VERTICES];
    rf_geomod_face faces[RF_GEOMOD_PUBLICATION_FACES];
    rf_geomod_publication_origin origins[RF_GEOMOD_PUBLICATION_FACES];
    rf_geomod_publication_bound_corner corners[RF_GEOMOD_PUBLICATION_VERTICES];
    rf_collision_face_filter filters[RF_GEOMOD_PUBLICATION_FACES];
    rf_collision_face bound[RF_GEOMOD_PUBLICATION_FACES];
    float positions[RF_GEOMOD_PUBLICATION_VERTICES][3];
    rf_preview_surface_lightmap bindings[RF_GEOMOD_PUBLICATION_FACES];
    uint32_t ids[RF_GEOMOD_PUBLICATION_FACES];
    rf_geomod_mesh_view mesh;uint32_t cuts,generated;
} scene_publication_bank;
struct scene_terrain_publication_owner {
    rf_geomod_publication_work work;scene_publication_bank banks[2];
    scene_l1s2_detail_owner *detail;
    rf_geomod_publication_connected_work *connected;
    rf_collision_composition *composition;const rf_collision_tree *base;
    rf_geomod_publication_binding_reference references[256];
    uint32_t replaced_ids[256],reference_count,replaced_count;
    rf_geometry_runtime_surface runtime_surfaces[128];
    rf_geomod_publication_origin runtime_origins[128];
    rf_collision_face_filter runtime_filters[128];
    float runtime_positions[512][3],runtime_uv[512][2];
    uint32_t runtime_count,runtime_vertices;
    uint32_t active,pending,has_pending,resident_bytes,peak_bytes;
};
/* Build a replacement static render view while both collision candidates are
 * still private. The original geometry and its face IDs remain untouched. */
static int scene_l1s2_detail_render_offsets(scene_stream *s,
    const scene_terrain_publication_owner *p,uint32_t remove_detail,
    uint32_t **out,uint32_t *count)
{
    uint32_t *offsets,i,j,n=0;
    if(!s || !p || !p->detail || !s->geometry || !s->terrain_face_offsets ||
       s->terrain_geometry.face_offsets!=s->terrain_face_offsets || !out || !count ||
       s->geometry->faces>UINT32_MAX/sizeof(*offsets))return RF_NOT_FOUND;
    offsets=malloc(s->geometry->faces*sizeof(*offsets));if(!offsets)return RF_IO;
    for(i=0;i<s->geometry->faces;i++) {
        for(j=0;j<p->replaced_count && p->replaced_ids[j]!=i;j++);
        if(j<p->replaced_count)continue;
        if(remove_detail) {
            for(j=0;j<p->detail->source.face_count && p->detail->replaced[j]!=i;j++);
            if(j<p->detail->source.face_count)continue;
        }
        offsets[n++]=s->geometry->face_offsets[i];
    }
    *out=offsets;*count=n;return RF_OK;
}
static uint32_t scene_publication_owned_bytes(const scene_terrain_publication_owner *p)
{return (uint32_t)sizeof(*p)+(p->connected?(uint32_t)sizeof(*p->connected):0)+
    (p->detail?(uint32_t)sizeof(*p->detail)+p->detail->overlay.resident_bytes:0);}
/* Connected edits reserve old/clone cores and independently bounded debris
 * registries; the triple profile also retains its unchanged third owner.
 * Keep a finite subsystem cap inside stock64MiB; native
 * headroom validation is separate from this worst-case reservation. */
static uint32_t scene_destruction_budget(const scene_stream *s)
{return s && s->terrain_publication && (s->terrain_publication->connected ||
    (s->terrain_source_count==2 && s->terrain_sources &&
     s->terrain_sources[0].authored && s->terrain_sources[1].authored &&
     s->terrain_sources[0].authored->asset_view.source_uid==8123 &&
     s->terrain_sources[1].authored->asset_view.source_uid==8219))?
    (s->terrain_source_count==3?17u:16u)*1024u*1024u:SCENE_DESTRUCTION_BUDGET;}
uint32_t rf_scene_terrain_publication[8]; /* activefaces,vertices,cuts,generation,resident,peak,pending,status */
static void scene_terrain_publication_close(scene_terrain_publication_owner **ptr)
{
    scene_terrain_publication_owner *p;if(!ptr || !*ptr)return;p=*ptr;
    scene_l1s2_detail_close(&p->detail);
    rf_collision_composition_close(&p->composition);free(p->connected);free(p);*ptr=NULL;
}
static int scene_runtime_material_rows(scene_stream *s,const rf_geometry_runtime_surface **rows,uint32_t *count) {
    if(!rows || !count)return RF_RANGE;
    *rows=s && s->terrain_publication?s->terrain_publication->runtime_surfaces:NULL;
    *count=s && s->terrain_publication?s->terrain_publication->runtime_count:0;return RF_OK;
}
static int scene_publication_runtime_import(scene_terrain_publication_owner *p,const rf_geometry *geometry,
    const rf_geomod_authored_post_view *a) {
    uint32_t i,j,k;int status;
    for(i=0;i<a->neighbors.face_count;i++)if(a->neighbor_origins[i].reference==UINT32_MAX) {
        const rf_geomod_publication_origin *o=a->neighbor_origins+i;
        const rf_geomod_face *f=a->neighbors.faces+i;rf_geomod_face local=*f;
        rf_geomod_mesh_view mesh={a->neighbors.vertices+f->first,&local,f->count,1,0};
        rf_collision_face collision;rf_geometry_runtime_surface *r;uint32_t id;
        if(!a->neighbor_filters || o->source_face>=UINT32_MAX-geometry->faces)return RF_FORMAT;
        id=geometry->faces+o->source_face;
        for(j=0;j<p->runtime_count;j++)if(p->runtime_surfaces[j].id==id)break;
        if(j<p->runtime_count) {
            r=p->runtime_surfaces+j;
            if(p->runtime_origins[j].owner!=o->owner || r->texture!=f->material || r->count!=f->count ||
                memcmp(p->runtime_filters+j,a->neighbor_filters+i,sizeof(*p->runtime_filters)))return RF_FORMAT;
            for(k=0;k<f->count;k++)if(memcmp(r->vertices[k],mesh.vertices[k].position,12) || memcmp(r->uv[k],mesh.vertices[k].uv,8))return RF_FORMAT;
            continue;
        }
        if(p->runtime_count==128 || f->count>512-p->runtime_vertices)return RF_RANGE;
        local.first=0;
        status=rf_geomod_collision_faces(&mesh,a->neighbor_filters+i,p->runtime_positions+p->runtime_vertices,
            512-p->runtime_vertices,&collision,1);if(status)return status;
        r=p->runtime_surfaces+p->runtime_count;r->id=id;r->texture=f->material;r->count=f->count;
        memcpy(r->plane,collision.plane,16);r->vertices=p->runtime_positions+p->runtime_vertices;r->uv=p->runtime_uv+p->runtime_vertices;
        for(k=0;k<f->count;k++)memcpy(p->runtime_uv[p->runtime_vertices+k],mesh.vertices[k].uv,8);
        p->runtime_origins[p->runtime_count]=*o;p->runtime_filters[p->runtime_count]=a->neighbor_filters[i];
        p->runtime_count++;p->runtime_vertices+=f->count;
    }
    return RF_OK;
}
static inline int scene_terrain_publication_open(scene_stream *s)
{
    scene_terrain_publication_owner *p;rf_collision_composition_view cv,detail_cv={0};
    uint32_t room,capacity,i,j,k,n;int status;
    if(!s || !s->geometry || !s->terrain_authored || !s->collision || s->terrain_publication || s->terrain_collision.storage)return RF_RANGE;
    room=s->terrain_authored->asset_view.room;if(room>=s->collision->room_count)return RF_FORMAT;
    p=calloc(1,sizeof(*p));if(!p)return RF_IO;
    p->base=&s->collision->rooms[room].tree;capacity=p->base->face_count+RF_GEOMOD_PUBLICATION_FACES;
    if(capacity<p->base->face_count || sizeof(*p)>=SCENE_PUBLICATION_BUDGET){status=RF_RANGE;goto failed;}
    n=s->terrain_source_count?s->terrain_source_count:1;
    if(n>4 || (s->terrain_source_count && !s->terrain_sources)){status=RF_RANGE;goto failed;}
    for(i=0;i<n;i++) {
        scene_terrain_authored_assets *a=s->terrain_source_count?s->terrain_sources[i].authored:s->terrain_authored;
        if(!a || a->asset_view.room!=room){status=RF_FORMAT;goto failed;}
        if(n>1 && (rf_geomod_authored_beam_roof(a->asset_view.source_uid)!=0) && !p->connected) {
            if((uint64_t)sizeof(*p)+sizeof(*p->connected)>=SCENE_PUBLICATION_BUDGET){status=RF_RANGE;goto failed;}
            p->connected=calloc(1,sizeof(*p->connected));if(!p->connected){status=RF_IO;goto failed;}
        }
        status=scene_publication_runtime_import(p,s->geometry,&a->asset_view);if(status)goto failed;
        if(a->asset_view.replaced_count>256-p->replaced_count){status=RF_RANGE;goto failed;}
        for(j=0;j<a->asset_view.replaced_count;j++)p->replaced_ids[p->replaced_count++]=a->asset_view.replaced_ids[j];
        for(j=0;j<a->reference_count;j++) {
            const rf_geomod_publication_binding_reference *r=a->references+j;
            for(k=0;k<p->reference_count;k++)if(p->references[k].reference==r->reference)break;
            if(k<p->reference_count) {
                if(memcmp(p->references+k,r,sizeof(*r))){status=RF_FORMAT;goto failed;}
            } else {
                if(p->reference_count==256){status=RF_RANGE;goto failed;}
                p->references[p->reference_count++]=*r;
            }
        }
    }
    status=rf_collision_composition_open(p->base,p->base->source_indices,
        p->replaced_ids,p->replaced_count,
        capacity,SCENE_PUBLICATION_BUDGET-scene_publication_owned_bytes(p),NULL,&p->composition);if(status)goto failed;
    status=rf_geometry_collision_overlay_open(s->collision,room,capacity,128*1024,&s->terrain_collision);if(status)goto failed;
    if(scene_l1s2_detail_profile(s)) {
        status=scene_l1s2_detail_open(s,&p->detail);if(status)goto failed_overlay;
        status=rf_collision_composition_get(p->detail->composition,&detail_cv);if(status)goto failed_overlay;
    }
    status=rf_collision_composition_get(p->composition,&cv);if(status)goto failed_overlay;
    p->resident_bytes=scene_publication_owned_bytes(p)+cv.resident_bytes+detail_cv.resident_bytes+s->terrain_collision.resident_bytes;
    p->peak_bytes=scene_publication_owned_bytes(p)+cv.peak_bytes+detail_cv.peak_bytes+s->terrain_collision.resident_bytes;
    if(p->peak_bytes>SCENE_PUBLICATION_BUDGET){status=RF_RANGE;goto failed_overlay;}
    s->terrain_publication=p;memset(rf_scene_terrain_publication,0,sizeof(rf_scene_terrain_publication));return RF_OK;
failed_overlay:rf_geometry_collision_overlay_close(&s->terrain_collision);
failed:scene_terrain_publication_close(&p);return status;
}
static inline void scene_terrain_publication_abort(scene_stream *s)
{
    if(s && s->terrain_publication){
        rf_collision_composition_abort(s->terrain_publication->composition);
        scene_l1s2_detail_abort(s->terrain_publication->detail);
        s->terrain_publication->has_pending=0;
    }
}
/* Synchronous private preparation. candidate/cutters may be borrowed from a
 * history-check visitor; no input pointer escapes this call. Inactive banks and
 * pending composition change, but active scene/core/overlay and telemetry do not.
 * Abort before leaving a validation visitor. saved_serial is the scene revision,
 * not the independently replayed core generation. Caller validates save identity. */
/* Shared by live publication and private checkpoint reconstruction. Check every
 * owner's prepared cutters, including non-selected members of a collection. */
/* Temporary L1S2 route: the recorded second Driller cutter is bounded to the
 * two imported cavity owners and clipped room-121 detail. Other contacts keep
 * the ordinary authored obstacle guard until a general scope test exists. */
static int scene_l1s2_second_contact(const rf_geomod_publication_cut *cut)
{
    const float expected[2][3]={{121.10767f,-2.40545f,-19.96276f},
        {126.90575f,.70207f,-13.50584f}};
    float lo[3],hi[3];uint32_t i,k;
    if(!cut || !cut->mesh.vertices || !cut->mesh.vertex_count)return RF_FORMAT;
    memcpy(lo,cut->mesh.vertices[0].position,12);memcpy(hi,lo,12);
    for(i=0;i<cut->mesh.vertex_count;i++)for(k=0;k<3;k++) {
        float value=cut->mesh.vertices[i].position[k];if(!isfinite(value))return RF_FORMAT;
        if(value<lo[k])lo[k]=value;if(value>hi[k])hi[k]=value;
    }
    for(k=0;k<3;k++)if(fabsf(lo[k]-expected[0][k])>.01f ||
        fabsf(hi[k]-expected[1][k])>.01f)return RF_NOT_FOUND;
    return RF_OK;
}
static int scene_authored_cuts_admit(const scene_terrain_authored_assets *a,
    const rf_geomod_publication_cut *cuts,uint32_t count,uint32_t covered) {
    uint32_t i;int status;
    if(a->asset_view.source_uid==66 || a->asset_view.source_uid==148 || a->asset_view.source_uid==8123 || a->asset_view.source_uid==8219 || a->asset_view.detail_guard_count)for(i=0;i<count;i++) {
        const rf_geomod_mesh_view *cut=&cuts[i].mesh;float lo[3],hi[3];uint32_t vertex,axis,reference;
        if(i==covered)continue; /* Candidate detail/paired source is staged. */
        if(!cut->vertex_count || !cut->vertices)return RF_FORMAT;
        memcpy(lo,cut->vertices[0].position,12);memcpy(hi,lo,12);
        for(vertex=1;vertex<cut->vertex_count;vertex++)for(axis=0;axis<3;axis++) {
            float value=cut->vertices[vertex].position[axis];if(value<lo[axis])lo[axis]=value;if(value>hi[axis])hi[axis]=value;
        }
        status=a->asset_view.detail_guard_count?rf_geomod_authored_post_admit(a->asset,lo,hi):
            rf_geomod_authored_cavity_admit(a->asset,lo,hi,&reference);
        if(status) {
            rf_scene_crash_terrain_admission[0]=a->asset_view.source_uid;
            rf_scene_crash_terrain_admission[1]=i;
            rf_scene_crash_terrain_admission[2]=(uint32_t)status;
            rf_scene_crash_terrain_admission[3]=a->asset_view.detail_guard_count;
            memcpy(rf_scene_crash_terrain_admission+4,lo,sizeof(lo));
            memcpy(rf_scene_crash_terrain_admission+7,hi,sizeof(hi));
            if(rf_scene_combat_trace)
                printf("GEOMOD_ADMISSION_REJECT owner%u cut%u status%d\n",
                    a->asset_view.source_uid,i,status);
            return status;
        }
    }
    return RF_OK;
}
static int scene_terrain_publication_prepare_from(scene_stream *s,
    const rf_geomod_terrain_view *candidate,const rf_geomod_publication_cut *cuts,
    uint32_t count,uint32_t saved_serial)
{
    scene_terrain_publication_owner *p;scene_publication_bank *b;scene_terrain_authored_assets *a;
    rf_geomod_terrain_view terrain;rf_geomod_publication_job job={0};
    uint32_t i,j,pending,paired_second=0;int status;
    if(!s || !(p=s->terrain_publication) || !(a=s->terrain_authored) || p->has_pending ||
       !candidate || count!=candidate->cuts || count>RF_GEOMOD_CUT_LIMIT ||
       (count && !cuts) || count>saved_serial || saved_serial==UINT32_MAX)return RF_RANGE;
    terrain=*candidate;
    p->pending=p->active^1u;b=p->banks+p->pending;b->cuts=terrain.cuts;b->generated=0;
    b->mesh=(rf_geomod_mesh_view){b->vertices,b->faces,0,0,saved_serial};
    if(!terrain.cuts && s->terrain_source_count<=1){status=rf_collision_composition_prepare_reset(p->composition);if(status)return status;p->has_pending=1;return RF_OK;}
    job.terrain=terrain.mesh;job.windows=a->windows;job.neighbors=a->neighbors;
    job.window_origins=a->asset_view.window_origins;job.neighbor_origins=a->asset_view.neighbor_origins;
    job.crater_origin=(rf_geomod_publication_origin){RF_GEOMOD_PUBLICATION_CRATER,a->asset_view.source_uid,UINT32_MAX,s->terrain_fallback};
    job.source_planes=a->asset_view.source_planes;job.source_plane_count=a->source.face_count;
    job.solids=a->asset_view.solids;job.solid_count=a->asset_view.solid_count;job.cuts=cuts;job.cut_count=terrain.cuts;
    job.neighbor_voids=a->asset_view.neighbor_voids;job.neighbor_void_count=a->asset_view.neighbor_void_count;
    if(p->detail && scene_l1s2_detail_profile(s) && a->asset_view.source_uid==8123 &&
       saved_serial==2 && terrain.cuts==2) {
        status=scene_l1s2_second_contact(cuts+1);
        if(!status) {
            status=scene_l1s2_detail_prepare(p->detail,&p->work,s->geometry,
                cuts+1,1,saved_serial);if(status)return status;
            paired_second=1;
        } else if(status!=RF_NOT_FOUND)return status;
    }
    status=scene_authored_cuts_admit(a,cuts,count,paired_second?1u:UINT32_MAX);if(status)return status;
    uint32_t prep_mark=scene_prepare_clock(),prep_now;rf_scene_terrain_prepare_times[5]=count;
#define PREP_MARK(i) (prep_now=scene_prepare_clock(),rf_scene_terrain_prepare_times[i]=prep_now-prep_mark,prep_mark=prep_now)
    if(s->terrain_source_count>1) {
        rf_geomod_publication_job jobs[4];rf_geomod_publication_cut other_cuts[4][RF_GEOMOD_CUT_LIMIT];
        uint32_t source,cut,total=0,selected=0;
        if(s->terrain_source_count>4 || !s->terrain_sources)return RF_RANGE;
        for(source=0;source<s->terrain_source_count;source++) {
            scene_terrain_source_owner *owner=s->terrain_sources+source;
            scene_terrain_authored_assets *asset=owner->authored;rf_geomod_terrain_view view;
            if(!asset || !owner->terrain)return RF_RANGE;
            if(asset==a){jobs[source]=job;selected++;}
            else {
                status=rf_geomod_terrain_get(owner->terrain,&view);if(status)return status;
                if(view.cuts>RF_GEOMOD_CUT_LIMIT || view.cuts>saved_serial)return RF_RANGE;
                memset(jobs+source,0,sizeof(*jobs));jobs[source].terrain=view.mesh;
                jobs[source].windows=asset->windows;jobs[source].neighbors=asset->neighbors;
                jobs[source].window_origins=asset->asset_view.window_origins;jobs[source].neighbor_origins=asset->asset_view.neighbor_origins;
                jobs[source].source_planes=asset->asset_view.source_planes;jobs[source].source_plane_count=asset->source.face_count;
                jobs[source].solids=asset->asset_view.solids;jobs[source].solid_count=asset->asset_view.solid_count;
                jobs[source].neighbor_voids=asset->asset_view.neighbor_voids;jobs[source].neighbor_void_count=asset->asset_view.neighbor_void_count;
                jobs[source].crater_origin=(rf_geomod_publication_origin){RF_GEOMOD_PUBLICATION_CRATER,
                    asset->asset_view.source_uid,UINT32_MAX,asset->asset_view.replaced_ids[0]};
                jobs[source].cuts=other_cuts[source];jobs[source].cut_count=view.cuts;
                for(cut=0;cut<view.cuts;cut++) {
                    rf_geomod_publication_cut *c=other_cuts[source]+cut;
                    status=rf_geomod_terrain_cutter_get(owner->terrain,cut,&c->mesh,c->kernel,&c->star);if(status)return status;
                }
            }
            if(paired_second && source==1 &&
               (jobs[source].cut_count!=1 || scene_l1s2_second_contact(jobs[source].cuts)))return RF_NOT_FOUND;
            status=scene_authored_cuts_admit(asset,jobs[source].cuts,jobs[source].cut_count,
                paired_second?(source==0?1u:0u):UINT32_MAX);if(status)return status;
            total+=jobs[source].cut_count;
        }
        /* One room edit may cut several sources. Each source history is
         * bounded by the revision; their sum need not be. */
        if(selected!=1)return RF_FORMAT;
        if(p->detail && p->detail->published && !paired_second) {
            status=scene_l1s2_detail_prepare_reset(p->detail);if(status)return status;
        }
        b->cuts=total;
        if(!total) {
            status=rf_collision_composition_prepare_reset(p->composition);if(status)return status;
            p->has_pending=1;return RF_OK;
        }
        if(s->terrain_source_count==2 && jobs[0].crater_origin.owner==8123 && jobs[1].crater_origin.owner==8219)
            status=rf_geomod_publication_build_cavity_groups(jobs,2,saved_serial,&p->work,
                b->vertices,RF_GEOMOD_PUBLICATION_VERTICES,b->faces,RF_GEOMOD_PUBLICATION_FACES,b->origins,&b->mesh);
        else if(p->connected)status=rf_geomod_publication_build_connected(jobs,s->terrain_source_count,saved_serial,p->connected,
            b->vertices,RF_GEOMOD_PUBLICATION_VERTICES,b->faces,RF_GEOMOD_PUBLICATION_FACES,b->origins,&b->mesh);
        else status=rf_geomod_publication_build_groups(jobs,s->terrain_source_count,saved_serial,&p->work,
            b->vertices,RF_GEOMOD_PUBLICATION_VERTICES,b->faces,RF_GEOMOD_PUBLICATION_FACES,b->origins,&b->mesh);
    } else if(a->asset_view.source_uid==66 || a->asset_view.source_uid==148 || a->asset_view.source_uid==8123)status=rf_geomod_publication_build_cavity(&job,&p->work,b->vertices,RF_GEOMOD_PUBLICATION_VERTICES,
        b->faces,RF_GEOMOD_PUBLICATION_FACES,b->origins,&b->mesh);
    else status=rf_geomod_publication_build(&job,&p->work,b->vertices,RF_GEOMOD_PUBLICATION_VERTICES,
        b->faces,RF_GEOMOD_PUBLICATION_FACES,b->origins,&b->mesh);
    if(status){if(rf_scene_combat_trace)printf("GEOMOD_PUBLICATION_REJECT build %d\n",status);return status;}
    PREP_MARK(0);
    b->mesh.generation=saved_serial;
    status=rf_geomod_publication_bind(&b->mesh,b->origins,p->references,p->reference_count,
        p->runtime_count?RF_GEOMOD_BINDING_DEFER_AUTHORED:RF_GEOMOD_BINDING_DEFER_GENERATED,b->corners,RF_GEOMOD_PUBLICATION_VERTICES,sizeof(b->corners),&pending);if(status){if(rf_scene_combat_trace)printf("GEOMOD_PUBLICATION_REJECT bind %d\n",status);return status;}
    b->generated=pending;
    for(i=0;i<b->mesh.face_count;i++) {
        const rf_geomod_publication_origin *o=b->origins+i;const rf_geomod_publication_binding_reference *r=NULL;
        b->ids[i]=o->reference;b->bindings[i].image=UINT32_MAX;
        if(o->reference==UINT32_MAX) {
            if(o->kind!=RF_GEOMOD_PUBLICATION_NEIGHBOR)return RF_FORMAT;
            for(j=0;j<p->runtime_count;j++)if(p->runtime_origins[j].owner==o->owner && p->runtime_origins[j].source_face==o->source_face)break;
            if(j==p->runtime_count)return RF_NOT_FOUND;
            b->ids[i]=p->runtime_surfaces[j].id;b->filters[i]=p->runtime_filters[j];b->filters[i].query_flags=0;
            b->faces[i].source_face=UINT32_MAX; /* New lighting, authored base material/UV retained. */
            if(b->faces[i].material>=s->materials->count)return RF_FORMAT;
            continue;
        }
        for(j=0;j<p->base->face_count;j++)if(p->base->source_indices[j]==o->reference)break;
        if(j==p->base->face_count)return RF_NOT_FOUND;
        b->filters[i]=p->base->faces[j].filter;b->filters[i].query_flags=0;
        if(o->kind==RF_GEOMOD_PUBLICATION_CRATER) {
            b->faces[i].source_face=UINT32_MAX;b->filters[i].face_flags=256;
        } else {
            for(j=0;j<p->reference_count;j++)if(p->references[j].reference==o->reference){r=p->references+j;break;}
            if(!r)return RF_NOT_FOUND;
            b->faces[i].source_face=o->reference; /* existing draw/lighting expects compiled IDs */
            b->bindings[i].image=r->image;b->bindings[i].projection=r->projection;
            if(r->image!=UINT32_MAX && r->image>=s->light_rgb.count)return RF_FORMAT;
        }
        if(b->faces[i].material>=s->materials->count)return RF_FORMAT;
    }
    PREP_MARK(1);
    status=rf_geomod_collision_faces(&b->mesh,b->filters,b->positions,RF_GEOMOD_PUBLICATION_VERTICES,
        b->bound,RF_GEOMOD_PUBLICATION_FACES);PREP_MARK(2);if(status){if(rf_scene_combat_trace)printf("GEOMOD_PUBLICATION_REJECT faces %d\n",status);return status;}
    status=rf_collision_composition_prepare(p->composition,b->bound,b->ids,b->mesh.face_count);if(status){if(rf_scene_combat_trace)printf("GEOMOD_PUBLICATION_REJECT composition %d\n",status);return status;}
    PREP_MARK(3);rf_scene_terrain_prepare_times[6]=b->mesh.face_count;
#undef PREP_MARK
    p->has_pending=1;return RF_OK;
}
/* Existing ordinary-edit entry point: same active-core history and telemetry. */
static int scene_terrain_publication_prepare(scene_stream *s)
{
    rf_geomod_terrain_view terrain;rf_geomod_publication_cut cuts[RF_GEOMOD_CUT_LIMIT];
    uint32_t i;int status;
    if(!s || !s->terrain_publication || !s->terrain_authored || s->terrain_publication->has_pending)return RF_RANGE;
    status=rf_geomod_terrain_get(s->terrain,&terrain);if(status)return status;
    if(terrain.cuts>RF_GEOMOD_CUT_LIMIT)return RF_RANGE;
    for(i=0;i<terrain.cuts;i++) {
        status=rf_geomod_terrain_cutter_get(s->terrain,i,&cuts[i].mesh,cuts[i].kernel,&cuts[i].star);
        if(status)return status;
    }
    /* Different sources can share a local core generation. Lighting/draw caches
     * must observe the aggregate room revision after every committed edit. */
    status=scene_terrain_publication_prepare_from(s,&terrain,cuts,terrain.cuts,
        s->terrain_source_count>1?s->terrain_publication_serial:terrain.mesh.generation);
    if(!status && terrain.cuts)rf_scene_terrain_publication[6]=1;
    return status;
}
/* Pending candidate is mutable only for caller-owned lighting staging.
 * Do not mutate mesh topology/positions after prepare: pending tree borrows it.
 * Copied source bindings must be restored if legacy lighting zeros them. */
static inline int scene_terrain_publication_candidate(scene_stream *s,rf_geomod_terrain_view *out,
    const rf_geomod_publication_origin **origins,rf_preview_surface_lightmap **bindings)
{
    scene_terrain_publication_owner *p;scene_publication_bank *b;rf_collision_composition_view cv;int status;
    if(!s || !(p=s->terrain_publication) || !p->has_pending || !out)return RF_RANGE;
    status=rf_collision_composition_pending(p->composition,&cv);if(status)return status;b=p->banks+p->pending;
    *out=(rf_geomod_terrain_view){b->mesh,b->bound,cv.tree,b->cuts,scene_publication_owned_bytes(p)+cv.resident_bytes,
        scene_publication_owned_bytes(p)+cv.peak_bytes};if(origins)*origins=b->origins;if(bindings)*bindings=b->bindings;return RF_OK;
}
/* complete supplies one final binding per candidate face. Images must already
 * be uploaded/retained by a STAGED owner; image_count is that owner's valid ID
 * extent, not a promise that unuploaded IDs will be filled later. Source binding
 * words must stay exact. This function performs no light baking/upload itself. */
static int scene_terrain_publication_finish(scene_stream *s,const rf_preview_surface_lightmap *complete,
    uint32_t count,uint32_t image_count)
{
    scene_terrain_publication_owner *p;scene_publication_bank *b;rf_collision_composition_view cv,detail_cv={0};
    uint32_t i,j,next_faces=0,*next_offsets=NULL;int status;
    if(!s || !(p=s->terrain_publication) || !p->has_pending)return RF_RANGE;b=p->banks+p->pending;
    if(count!=b->mesh.face_count || (count && !complete))return RF_RANGE;
    for(i=0;i<count;i++) {
        const rf_preview_surface_lightmap *lm=complete+i;
        if(b->corners[b->faces[i].first].status!=RF_GEOMOD_BINDING_GENERATED_PENDING) {
            if(memcmp(lm,b->bindings+i,sizeof(*lm)))return RF_FORMAT;
        } else if(lm->image==UINT32_MAX)return RF_NOT_FOUND;
        if(lm->image!=UINT32_MAX) {
            if(lm->image>=image_count)return RF_RANGE;
            if(lm->projection.axes[0]==lm->projection.axes[1])return RF_FORMAT;
            for(j=0;j<2;j++)if(lm->projection.axes[j]>2 || !isfinite(lm->projection.scale[j]) || !isfinite(lm->projection.offset[j]))return RF_FORMAT;
        }
    }
    status=rf_collision_composition_pending(p->composition,&cv);if(status)return status;
    if(p->detail) {
        status=p->detail->has_pending?
            rf_collision_composition_pending(p->detail->composition,&detail_cv):
            rf_collision_composition_get(p->detail->composition,&detail_cv);
        if(status)return status;
    }
    if((uint64_t)scene_publication_owned_bytes(p)+cv.peak_bytes+detail_cv.peak_bytes+
       s->terrain_collision.resident_bytes+
       (p->detail && p->detail->has_pending?(uint64_t)s->geometry->faces*sizeof(uint32_t):0)>SCENE_PUBLICATION_BUDGET)return RF_RANGE;
    status=rf_geometry_collision_overlay_validate(&s->terrain_collision,
        cv.tree,cv.face_ids,cv.count);if(status)return status;
    if(p->detail && p->detail->has_pending) {
        status=rf_geometry_collision_overlay_validate(&p->detail->overlay,
            detail_cv.tree,detail_cv.face_ids,detail_cv.count);if(status)return status;
        status=scene_l1s2_detail_render_offsets(s,p,!p->detail->pending_reset,
            &next_offsets,&next_faces);
        if(status)return status;
    }
    /* Bind first; commit releases the old tree only after overlay replacement.
     * Drop validation before any in-place bind, even if later rollback occurs. */
    campaign_dry_sweep_invalidate();
    status=rf_geometry_collision_overlay_bind(&s->terrain_collision,cv.tree,cv.face_ids,cv.count);
    if(status){free(next_offsets);return status;}
    scene_l1s2_detail_sync_base(p->detail,&s->terrain_collision);
    if(next_offsets) {
        status=rf_geometry_collision_overlay_bind(&p->detail->overlay,
            detail_cv.tree,detail_cv.face_ids,detail_cv.count);
        if(status) {
            rf_collision_composition_view old;
            if(!rf_collision_composition_get(p->composition,&old))
                rf_geometry_collision_overlay_bind(&s->terrain_collision,old.tree,old.face_ids,old.count);
            scene_l1s2_detail_sync_base(p->detail,&s->terrain_collision);
            free(next_offsets);return status;
        }
    }
    status=rf_collision_composition_commit(p->composition);if(status)return status; /* no allocation */
    if(next_offsets) {
        status=rf_collision_composition_commit(p->detail->composition);if(status)return status;
        if(!p->detail->pending_reset)p->detail->active=p->detail->pending;
        p->detail->published=!p->detail->pending_reset;
        p->detail->has_pending=p->detail->pending_reset=0;
        free(s->terrain_face_offsets);s->terrain_face_offsets=next_offsets;
        s->terrain_geometry.face_offsets=next_offsets;s->terrain_geometry.faces=next_faces;
        s->collision=p->detail->published?&p->detail->overlay.world:&s->terrain_collision.world;
        campaign_trigger_collision=s->collision;
        scene_driller_runtime_rebind_collision(s);
    }
    if(count && complete!=b->bindings)memcpy(b->bindings,complete,count*sizeof(*complete));
    p->active=p->pending;p->has_pending=0;
    p->resident_bytes=scene_publication_owned_bytes(p)+cv.resident_bytes+detail_cv.resident_bytes+s->terrain_collision.resident_bytes;
    p->peak_bytes=scene_publication_owned_bytes(p)+cv.peak_bytes+detail_cv.peak_bytes+s->terrain_collision.resident_bytes;
    rf_scene_terrain_publication[0]=b->mesh.face_count;rf_scene_terrain_publication[1]=b->mesh.vertex_count;
    rf_scene_terrain_publication[2]=b->cuts;rf_scene_terrain_publication[3]=b->mesh.generation;
    rf_scene_terrain_publication[4]=p->resident_bytes;rf_scene_terrain_publication[5]=p->peak_bytes;
    rf_scene_terrain_publication[6]=0;rf_scene_terrain_publication[7]=0;return RF_OK;
}
static inline int scene_terrain_publication_view(scene_stream *s,rf_geomod_terrain_view *out)
{
    scene_terrain_publication_owner *p;scene_publication_bank *b;rf_collision_composition_view cv;int status;
    if(!s || !(p=s->terrain_publication) || !out)return RF_RANGE;
    status=rf_collision_composition_get(p->composition,&cv);if(status)return status;b=p->banks+p->active;
    *out=(rf_geomod_terrain_view){b->mesh,b->bound,cv.tree,b->cuts,p->resident_bytes,p->peak_bytes};return RF_OK;
}
/* Only a no-generated-map candidate can use the convenience bind. A crater
 * returns NOT_FOUND while keeping a pending candidate for explicit staging. */
static inline int scene_terrain_publication_bind(scene_stream *s)
{
    scene_terrain_publication_owner *p;scene_publication_bank *b;int status=scene_terrain_publication_prepare(s);
    if(status)return status;p=s->terrain_publication;b=p->banks+p->pending;
    if(b->generated)return RF_NOT_FOUND;
    return scene_terrain_publication_finish(s,b->bindings,b->mesh.face_count,s->light_rgb.count);
}
