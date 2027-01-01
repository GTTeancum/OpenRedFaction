#include "rf/preview.h"
#include "rf/visibility.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef struct point { float x, y, z, u, v, lu, lv, r, g, b; } point;
/* Last world-projection capacity failure: valid, face, fan corner, used,
 * capacity (vertices), geometry face count, writing pass, required vertices. */
uint32_t rf_preview_failure[8];
uint32_t rf_preview_plane_visible(const float plane[4],const float viewer[3])
{
#if defined(_MSC_VER) && defined(_M_IX86)
    unsigned short saved,control,comparison;
    __asm { fnstcw saved }
    control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm {
        fldcw control
        mov ecx,plane
        mov edx,viewer
        fld dword ptr [ecx+8]
        fmul dword ptr [edx+8]
        fld dword ptr [ecx+4]
        fmul dword ptr [edx+4]
        faddp st(1),st(0)
        fld dword ptr [ecx]
        fmul dword ptr [edx]
        faddp st(1),st(0)
        fadd dword ptr [ecx+12]
        fldz
        fxch st(1)
        fcompp
        fnstsw comparison
        fldcw saved
    }
    return (comparison&0x4100u)==0;
#elif defined(__i386__)
    unsigned short saved,control,comparison;
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
    __asm__ volatile("flds 8(%1); fmuls 8(%2); flds 4(%1); fmuls 4(%2); faddp; flds (%1); fmuls (%2); faddp; fadds 12(%1); fldz; fxch; fcompp; fnstsw %0"
        :"=m"(comparison):"r"(plane),"r"(viewer):"st","st(1)");
    __asm__ volatile("fldcw %0"::"m"(saved));return (comparison&0x4100u)==0;
#else
    return (((long double)plane[2]*viewer[2]+(long double)plane[1]*viewer[1])+
        (long double)plane[0]*viewer[0])+plane[3]>0;
#endif
}
/* Keep clipping arithmetic at float precision on both SSE and x87 builds. */
static float interpolate(float a,float b,float t)
{
    volatile float delta=b-a,scaled=t*delta;
    return a+scaled;
}
static float distance(point p, unsigned plane)
{
    volatile float vertical=p.z*0.75f;
    switch (plane) {
    case 0: return p.z - 0.1f;
    case 1: return 1000.0f - p.z;
    case 2: return p.z + p.x;
    case 3: return p.z - p.x;
    case 4: return vertical + p.y;
    default: return vertical - p.y;
    }
}
static unsigned clip(const point *input, unsigned count, point *output, unsigned plane)
{
    unsigned i, used = 0;
    point previous = input[count - 1];
    volatile float before = distance(previous, plane);
    for (i = 0; i < count; ++i) {
        point current = input[i];
        volatile float after = distance(current, plane);
        if ((before >= 0) != (after >= 0)) {
            volatile float span=before-after,t=before/span;
            output[used++] = (point){interpolate(previous.x,current.x,t),interpolate(previous.y,current.y,t),interpolate(previous.z,current.z,t),interpolate(previous.u,current.u,t),interpolate(previous.v,current.v,t),interpolate(previous.lu,current.lu,t),interpolate(previous.lv,current.lv,t),interpolate(previous.r,current.r,t),interpolate(previous.g,current.g,t),interpolate(previous.b,current.b,t)};
            /* Construct the constrained coordinate exactly on its clip plane.
             * Otherwise a right-edge point can round just below640 and floor
             * to639.9375, opening a crack against an adjacent triangle. */
            switch(plane) {
            case 0:output[used-1].z=.1f;break;
            case 1:output[used-1].z=1000.f;break;
            case 2:output[used-1].x=-output[used-1].z;break;
            case 3:output[used-1].x=output[used-1].z;break;
            case 4:output[used-1].y=-output[used-1].z*.75f;break;
            case 5:output[used-1].y=output[used-1].z*.75f;break;
            }
        }
        if (after >= 0) output[used++] = current;
        previous = current; before = after;
    }
    return used;
}
/* Per-generate cache: geometry, camera and mover pose are fixed for its lifetime.
 * Cache rounded positions and clip codes; UVs remain owned by each face corner. */
typedef struct camera_cache_entry { uint32_t vertex; float position[3]; uint32_t outside; } camera_cache_entry;
#define CAMERA_CACHE_COUNT 64u
static int camera(const rf_geometry *g,const rf_geomod_mesh_view *generated, const rf_level *level, const rf_geometry_corner *corner,
    const float *origin,const float matrix[3][3],camera_cache_entry *cache,point *out,uint32_t *outside)
{
    float p[3], v[3];
    camera_cache_entry *entry=cache+(corner->vertex&(CAMERA_CACHE_COUNT-1));
    unsigned i;
    point result = {0};
    result.u = corner->uv[0]; result.v = corner->uv[1];
    result.lu = corner->lightmap_uv[0]; result.lv = corner->lightmap_uv[1];
    if(entry->vertex==corner->vertex && corner->vertex!=UINT32_MAX) {
        result.x=entry->position[0];result.y=entry->position[1];result.z=entry->position[2];
        *outside=entry->outside;*out=result;return RF_OK;
    }
    if(generated)memcpy(p,generated->vertices[corner->vertex].position,12);
    else if(rf_geometry_vertex(g, corner->vertex, p))return RF_FORMAT;
    if(origin) {
        rf_collision_ray_hit local={0},world;int status;memcpy(local.point,p,12);
        status=rf_collision_contact_world(&local,origin,matrix,&world);if(status)return status;memcpy(p,world.point,12);
    }
    for (i = 0; i < 3; ++i) v[i] = p[i] - level->player_position[i];
    for (i = 0; i < 3; ++i) {
        result.x += v[i] * level->player_orientation[0][i];
        result.y += v[i] * level->player_orientation[1][i];
        result.z += v[i] * level->player_orientation[2][i];
    }
    entry->vertex=corner->vertex;
    entry->position[0]=result.x;entry->position[1]=result.y;entry->position[2]=result.z;
    entry->outside=0;
    for(i=0;i<6;++i)if(distance(result,i)<0)entry->outside|=1u<<i;
    *outside=entry->outside;*out=result;return RF_OK;
}
static void generated_corner(const rf_geometry *g,const rf_geomod_mesh_view *generated,
    uint32_t face,uint32_t corner,rf_geometry_corner *out)
{
    if(generated) {
        uint32_t index=generated->faces[face].first+corner;
        *out=(rf_geometry_corner){0};out->vertex=index;
        memcpy(out->uv,generated->vertices[index].uv,sizeof(out->uv));
    } else rf_geometry_get_corner(g,face,corner,out);
}
static int generate_source(rf_preview_mesh *mesh, const rf_geometry *g, const rf_level *level, uint32_t capacity,
    const float *origin,const float matrix[3][3],uint32_t material_base,const rf_visibility *visibility,
    const rf_geomod_mesh_view *generated,const rf_collision_face *bound,const float (*face_colors)[3],const float (*vertex_colors)[3],const rf_geometry *authored,const rf_preview_surface_lightmap *bindings,
    rf_preview_triangle_sink sink,void *context)
{
    uint32_t f, used = 0;
    camera_cache_entry cache[CAMERA_CACHE_COUNT];
    for(f=0;f<CAMERA_CACHE_COUNT;++f)cache[f].vertex=UINT32_MAX;
    for (f = 0; f < g->faces; ++f) {
        rf_geometry_face face;
        rf_geometry_corner a, b, c;
        point anchor,previous;uint32_t anchor_outside,previous_outside;
        uint32_t corner, lightmap = UINT32_MAX;
        float color;int status,mapped=0;rf_lightmap_projection projection;
        if(generated) {
            face=(rf_geometry_face){0};memcpy(face.plane,bound[f].plane,sizeof(face.plane));
            face.texture=generated->faces[f].material;face.corners=generated->faces[f].count;
            face.room=face.lightmap_mapping=UINT32_MAX;
            if(authored && generated->faces[f].source_face!=UINT32_MAX) {
                rf_geometry_face parent;status=rf_geometry_get_face(authored,generated->faces[f].source_face,&parent);if(status)return status;
                if(!origin && parent.room<authored->rooms && authored->data[authored->room_offsets[parent.room]+28])continue;
                face.lightmap_mapping=parent.lightmap_mapping;
                if(face.lightmap_mapping!=UINT32_MAX) {
                    status=rf_geometry_lightmap_projection(authored,face.lightmap_mapping,&projection);if(status)return status;
                    mapped=1;
                }
            }
            if(generated->faces[f].source_face==UINT32_MAX && bindings && bindings[f].image!=UINT32_MAX) {
                projection=bindings[f].projection;lightmap=bindings[f].image;mapped=2;
            }
        } else rf_geometry_get_face(g, f, &face);
        /* Authored sky uses its own centered pre-world camera; collision and
         * mover geometry retain their original ownership and transforms. */
        if(!generated && !origin && face.room<g->rooms && g->data[g->room_offsets[face.room]+28])continue;
        if(!generated && !origin && rf_geometry_room_broken(g,face.room))continue; /* 4921f0 */
        /* Primary room IDs are file-order visibility indices. Detail rooms are
         * not independently traversed: retain them until parent eligibility is
         * explicitly bound. Unknown-room faces and movers also remain visible. */
        if(visibility && !origin && face.room<g->rooms &&
           !g->data[g->room_offsets[face.room]+34] &&
           !visibility->rooms[face.room].visible)continue;
        /* Authored invisible collision surfaces must never enter draw batches. */
        if (face.portal || (face.flags & 0x2001u) || face.texture == UINT32_MAX) continue;
        if(face.texture>=g->textures)return RF_FORMAT;
        if (mapped!=2 && face.lightmap_mapping != UINT32_MAX && rf_geometry_lightmap(mapped?authored:g, face.lightmap_mapping, UINT32_MAX, &lightmap)) return RF_FORMAT;
        if(face.texture>=UINT32_MAX-material_base)return RF_RANGE;
        /* Static cached-solid branch rejects nonpositive camera/plane distance.
         * Mover-local camera preparation remains separate. */
        if(!origin && !rf_preview_plane_visible(face.plane,level->player_position))continue;
        if(origin && generated) {
            float local_camera[3];uint32_t axis,k;
            for(axis=0;axis<3;axis++) {
                double value=0;for(k=0;k<3;k++)value+=((double)level->player_position[k]-origin[k])*matrix[axis][k];
                local_camera[axis]=(float)value;
            }
            if(!rf_preview_plane_visible(face.plane,local_camera))continue;
        }
        if(origin) {
            rf_collision_ray_hit local={0},world;memcpy(local.normal,face.plane,12);
            status=rf_collision_contact_world(&local,origin,matrix,&world);if(status)return status;memcpy(face.plane,world.normal,12);
        }
        color = 0.25f + 0.6f * fabsf(face.plane[0] * 0.3f + face.plane[1] * 0.8f + face.plane[2] * 0.5f);
        if (color > 1) color = 1;
        generated_corner(g,generated,f,0,&a);
        if(face.corners<3)continue;
        generated_corner(g,generated,f,1,&b);
        if(mapped) {
            status=rf_lightmap_project(&projection,generated->vertices[a.vertex].position,a.lightmap_uv);if(status)return status;
            status=rf_lightmap_project(&projection,generated->vertices[b.vertex].position,b.lightmap_uv);if(status)return status;
        }
        if((status=camera(g,generated,level,&a,origin,matrix,cache,&anchor,&anchor_outside)) ||
           (status=camera(g,generated,level,&b,origin,matrix,cache,&previous,&previous_outside)))return status;
        if(vertex_colors){memcpy(&anchor.r,vertex_colors[a.vertex],12);memcpy(&previous.r,vertex_colors[b.vertex],12);}
        for (corner = 1; corner + 1 < face.corners; ++corner) {
            point buffers[2][12];
            unsigned count = 3, plane, current = 0, i, j, crossing,next_outside;
            /* A polygon fan reuses its anchor and the previous corner. Keep
             * their rounded camera-space values rather than transforming each
             * occurrence again. UVs belong to these same face corners. */
            generated_corner(g,generated,f,corner+1,&c);
            if(mapped){status=rf_lightmap_project(&projection,generated->vertices[c.vertex].position,c.lightmap_uv);if(status)return status;}
            buffers[0][0]=anchor;buffers[0][1]=previous;
            if((status=camera(g,generated,level,&c,origin,matrix,cache,&buffers[0][2],&next_outside)))return status;
            if(vertex_colors)memcpy(&buffers[0][2].r,vertex_colors[c.vertex],12);
            previous=buffers[0][2];
            /* Convex frustum: triangles wholly outside one plane cannot
             * contribute, and wholly inside triangles need no polygon copies.
             * Crossing triangles retain the original six-plane clip order. */
            /* Codes use the same rounded six-plane distances as clipping.
             * Shared vertices retain their classification across adjacent fans. */
            if(anchor_outside&previous_outside&next_outside)count=0;
            crossing=anchor_outside|previous_outside|next_outside;
            previous_outside=next_outside;
            for (plane = 0; crossing && plane < 6 && count; ++plane) {
                count = clip(buffers[current], count, buffers[1-current], plane);
                current = 1-current;
            }
            for (i = 1; i + 1 < count; ++i) {
                unsigned indices[3] = {0, i, i+1};
                rf_preview_vertex triangle[3];
                if (used > capacity || capacity-used < 3) {
                    uint32_t failure[8]={1,f,corner,used,capacity,g->faces,mesh->vertices!=NULL,3};
                    memcpy(rf_preview_failure,failure,sizeof(failure));return RF_RANGE;
                }
                for (j = 0; j < 3; ++j) {
                    point p = buffers[current][indices[j]];
                    if (mesh->vertices || sink) {
                        rf_preview_vertex *out = sink?triangle+j:&mesh->vertices[used];
                        out->position[0] = 320 + p.x / p.z * 320;
                        out->position[1] = 240 - p.y / p.z * 320;
                        /* Shared raster precision: both backends receive the same
                         * 1/16-pixel grid. Bound the clipped result so tiny negative
                         * boundary error cannot snap a shared endpoint to -1/16. */
                        out->position[0] = fminf(640.f,fmaxf(0.f,floorf(out->position[0]*16.0f)/16.0f));
                        out->position[1] = fminf(480.f,fmaxf(0.f,floorf(out->position[1]*16.0f)/16.0f));
                        out->position[2] = (1000.0f / 999.9f) * (1 - 0.1f / p.z) * 16777215;
                        if(vertex_colors)memcpy(out->color,&p.r,12);
                        else if(face_colors)memcpy(out->color,face_colors[f],12);
                        else {out->color[0] = color; out->color[1] = color * 0.85f; out->color[2] = color * 0.65f;}
                        out->texture[0] = p.u / p.z; out->texture[1] = p.v / p.z; out->texture[2] = 1.0f / p.z;
                        out->material = face.texture+material_base;
                        out->lightmap_texture[0] = p.lu / p.z; out->lightmap_texture[1] = p.lv / p.z; out->lightmap_texture[2] = 1.0f / p.z;
                        out->lightmap = !mapped && (face_colors || vertex_colors)?RF_PREVIEW_VERTEX_LIT:lightmap;
                    }
                    ++used;
                }
                if(sink){status=sink(context,triangle);if(status)return status;}
            }
        }
    }
    mesh->count = used;
    return RF_OK;
}
static int generate(rf_preview_mesh *mesh,const rf_geometry *g,const rf_level *level,uint32_t capacity,
    const float *origin,const float matrix[3][3],uint32_t material_base,const rf_visibility *visibility)
{
    return generate_source(mesh,g,level,capacity,origin,matrix,material_base,visibility,NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL);
}
/* Streaming projection borrows already validated scene geometry. No retained
 * mesh, dispatch flags, visibility state, or main camera is changed. */
int rf_preview_visit_geometry(const rf_geometry *g,const rf_level *camera,
    const float *origin,const float matrix[3][3],rf_preview_triangle_sink sink,void *context)
{
    rf_preview_mesh mesh={0};
    if(!g || !camera || !sink || ((origin==NULL)!=(matrix==NULL)))return RF_RANGE;
    return generate_source(&mesh,g,camera,UINT32_MAX,origin,matrix,0,NULL,
        NULL,NULL,NULL,NULL,NULL,NULL,sink,context);
}
int rf_preview_visit_geomod(const rf_geomod_mesh_view *source,const rf_collision_face *bound,
    uint32_t materials,const rf_level *camera,const float (*colors)[3],const rf_geometry *authored,
    const rf_preview_surface_lightmap *bindings,const float *origin,const float matrix[3][3],
    rf_preview_triangle_sink sink,void *context)
{
    rf_geometry metadata={0};rf_preview_mesh mesh={0};
    if(!source || !camera || !sink || (source->face_count && !bound) ||
       ((origin==NULL)!=(matrix==NULL)))return RF_RANGE;
    metadata.faces=source->face_count;metadata.textures=materials;
    return generate_source(&mesh,&metadata,camera,UINT32_MAX,origin,matrix,0,NULL,
        source,bound,NULL,colors,authored,bindings,sink,context);
}
static int geomod_pose_lit(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,
    uint32_t material_count,const rf_level *level,const float (*face_colors)[3],const float (*vertex_colors)[3],const rf_geometry *authored,const rf_preview_surface_lightmap *bindings,const float *origin,const float matrix[3][3])
{
    rf_geometry metadata={0};rf_preview_mesh next={0};uint32_t i,j;int status;
    if(!mesh || !source || !level || (capacity_bytes && !mesh->vertices) ||
       (source->vertex_count && !source->vertices) || (source->face_count && (!source->faces || !bound)))return RF_RANGE;
    if((origin==NULL)!=(matrix==NULL))return RF_RANGE;
    if(origin)for(i=0;i<3;i++) {
        if(!isfinite(origin[i]))return RF_FORMAT;
        for(j=0;j<3;j++)if(!isfinite(matrix[i][j]))return RF_FORMAT;
    }
    for(i=0;i<3;i++) {
        if(!isfinite(level->player_position[i]))return RF_FORMAT;
        for(j=0;j<3;j++)if(!isfinite(level->player_orientation[i][j]))return RF_FORMAT;
    }
    for(i=0;i<source->vertex_count;i++) {
        if(vertex_colors)for(j=0;j<3;j++)if(!isfinite(vertex_colors[i][j]) || vertex_colors[i][j]<0 || vertex_colors[i][j]>1)return RF_FORMAT;
        for(j=0;j<3;j++)if(!isfinite(source->vertices[i].position[j]))return RF_FORMAT;
        for(j=0;j<2;j++)if(!isfinite(source->vertices[i].uv[j]))return RF_FORMAT;
    }
    for(i=0;i<source->face_count;i++) {
        const rf_geomod_face *f=source->faces+i;
        if(face_colors)for(j=0;j<3;j++)if(!isfinite(face_colors[i][j]) || face_colors[i][j]<0 || face_colors[i][j]>1)return RF_FORMAT;
        if(bindings && f->source_face==UINT32_MAX && bindings[i].image!=UINT32_MAX) {
            const rf_lightmap_projection *p=&bindings[i].projection;
            if(bindings[i].image>=RF_PREVIEW_VERTEX_LIT || p->axes[0]>2 || p->axes[1]>2 || p->axes[0]==p->axes[1])return RF_FORMAT;
            for(j=0;j<2;j++)if(!isfinite(p->scale[j]) || !isfinite(p->offset[j]))return RF_FORMAT;
        }
        if(f->count<3 || f->count>64 || f->first>source->vertex_count || f->count>source->vertex_count-f->first ||
           f->material>=material_count || bound[i].count!=f->count)return RF_FORMAT;
        for(j=0;j<4;j++)if(!isfinite(bound[i].plane[j]))return RF_FORMAT;
    }
    metadata.faces=source->face_count;metadata.textures=material_count;
    /* One pass: the writing pass checks capacity before every triangle at
     * the same points as a counting pass and fails with the same status, so
     * the former count-then-write repeated every face's clip, projection and
     * lighting for nothing (~6 ms per frame of carved terrain on hardware).
     * *mesh is still published only on success. */
    next.vertices=mesh->vertices;
    status=generate_source(&next,&metadata,level,capacity_bytes/sizeof(rf_preview_vertex),origin,matrix,0,NULL,source,bound,face_colors,vertex_colors,authored,bindings,NULL,NULL);
    if(status)return status;
    next.bytes=next.count*sizeof(rf_preview_vertex);*mesh=next;return RF_OK;
}
static int geomod_lit(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,
    uint32_t material_count,const rf_level *level,const float (*face_colors)[3],const float (*vertex_colors)[3],
    const rf_geometry *authored,const rf_preview_surface_lightmap *bindings)
{return geomod_pose_lit(mesh,capacity_bytes,source,bound,material_count,level,face_colors,vertex_colors,authored,bindings,NULL,NULL);}
int rf_preview_geomod_pose(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,
    const rf_level *camera,const float origin[3],const float matrix[3][3],const float (*colors)[3])
{
    if(!origin || !matrix)return RF_RANGE;
    return geomod_pose_lit(mesh,capacity_bytes,source,bound,material_count,camera,NULL,colors,NULL,NULL,origin,matrix);
}
int rf_preview_geomod_lit(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,
    const rf_level *level,const float (*face_colors)[3])
{return geomod_lit(mesh,capacity_bytes,source,bound,material_count,level,face_colors,NULL,NULL,NULL);}
int rf_preview_geomod_vertex_lit(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,
    const rf_level *level,const float (*vertex_colors)[3])
{
    if(!vertex_colors)return RF_RANGE;
    return geomod_lit(mesh,capacity_bytes,source,bound,material_count,level,NULL,vertex_colors,NULL,NULL);
}
int rf_preview_geomod_lightmapped(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,
    const rf_level *level,const float (*vertex_colors)[3],const rf_geometry *authored,
    const rf_preview_surface_lightmap *bindings)
{
    if(!bindings)return RF_RANGE;
    return geomod_lit(mesh,capacity_bytes,source,bound,material_count,level,NULL,vertex_colors,authored,bindings);
}
int rf_preview_geomod_world_lit(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,
    const rf_level *level,const float (*vertex_colors)[3],const rf_geometry *authored)
{
    if(!vertex_colors || !authored)return RF_RANGE;
    return geomod_lit(mesh,capacity_bytes,source,bound,material_count,level,NULL,vertex_colors,authored,NULL);
}
int rf_preview_geomod(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geomod_mesh_view *source,const rf_collision_face *bound,uint32_t material_count,const rf_level *level)
{return rf_preview_geomod_lit(mesh,capacity_bytes,source,bound,material_count,level,NULL);}
static int build(rf_preview_mesh *mesh, const rf_geometry *g, const rf_level *level,
    const float *origin,const float matrix[3][3],uint32_t material_base,uint32_t budget)
{
    int result;
    uint32_t count;
    if (!mesh || !g || !g->data || !level) return RF_RANGE;
    memset(mesh, 0, sizeof(*mesh));
    result = generate(mesh, g, level, budget / sizeof(rf_preview_vertex),origin,matrix,material_base,NULL);
    if (result != RF_OK || !mesh->count) return result;
    count = mesh->count;
    mesh->bytes = count * sizeof(rf_preview_vertex);
    mesh->vertices = (rf_preview_vertex *)malloc(mesh->bytes);
    if (!mesh->vertices) { rf_preview_close(mesh); return RF_RANGE; }
    result = generate(mesh, g, level, count,origin,matrix,material_base,NULL);
    if (result != RF_OK) rf_preview_close(mesh);
    return result;
}
int rf_preview_build(rf_preview_mesh *mesh,const rf_geometry *g,const rf_level *level,uint32_t budget)
{
    return build(mesh,g,level,NULL,NULL,0,budget);
}
int rf_preview_build_transformed(rf_preview_mesh *mesh,const rf_geometry *g,const rf_level *level,
    const float origin[3],const float matrix[3][3],uint32_t material_base,uint32_t budget)
{
    rf_collision_ray_hit local={0},world;int status;
    if(!origin || !matrix)return RF_RANGE;
    status=rf_collision_contact_world(&local,origin,matrix,&world);if(status)return status;
    return build(mesh,g,level,origin,matrix,material_base,budget);
}
void rf_preview_close(rf_preview_mesh *mesh)
{
    if (mesh) { free(mesh->vertices); memset(mesh, 0, sizeof(*mesh)); }
}
typedef struct mover_render_context {
    rf_preview_mesh *mesh;const rf_geometry *geometry;const rf_level *level;
    uint32_t capacity,disabled;const float *origin;const float (*matrix)[3];
} mover_render_context;
/* Retained immutable mover AABBs bound every local vertex. Reject only that
 * transformed box entirely outside a generate_source frustum plane. Legacy
 * hand-built records without AABBs retain the wider origin-radius fallback.
 * This is independent of room membership and accepts rotated/scaled poses.
 * A loose rounding guard keeps near-boundary geometry on the original path. */
uint32_t rf_preview_mover_bounds[4]; /* calls, rejected, uncertain, retained */
static uint32_t mover_render_outside(const rf_geometry_mover *source,
    const rf_group_attached_pose *pose,const rf_level *level)
{
    double center[3]={0},transform[3][3]={{0}},extent[3]={0},coordinate_scale=1;
    double local_center[3]={0},half[3];uint32_t i,j,k;
    ++rf_preview_mover_bounds[0];
    if(!source || !pose || !level)goto uncertain;
    if(source->bounds_valid)for(i=0;i<3;i++) {
        double low=source->minimum[i],high=source->maximum[i];
        if(!isfinite(low) || !isfinite(high) || low>high)goto uncertain;
        local_center[i]=(low+high)*.5;half[i]=(high-low)*.5;
    } else {
        if(!isfinite(pose->radius) || pose->radius<=0)goto uncertain;
        half[0]=half[1]=half[2]=pose->radius;
    }
    for(i=0;i<3;i++) {
        if(!isfinite(pose->position[i]) || !isfinite(level->player_position[i]))goto uncertain;
        coordinate_scale+=fabs((double)pose->position[i])+fabs((double)level->player_position[i]);
        for(j=0;j<3;j++) {
            if(!isfinite(pose->output_matrix[i*3+j]) || !isfinite(level->player_orientation[i][j]))goto uncertain;
        }
    }
    for(i=0;i<3;i++) {
        for(j=0;j<3;j++) {
            center[i]+=((double)pose->position[j]-level->player_position[j])*level->player_orientation[i][j];
            coordinate_scale+=(fabs((double)pose->position[j])+fabs((double)level->player_position[j]))*
                fabs((double)level->player_orientation[i][j]);
            for(k=0;k<3;k++) {
                double term=(double)pose->output_matrix[j*3+k]*level->player_orientation[i][k];
                transform[i][j]+=term;
                coordinate_scale+=fabs(term)*(fabs(local_center[j])+half[j]);
            }
            center[i]+=transform[i][j]*local_center[j];
            extent[i]+=fabs(transform[i][j])*half[j];
        }
        if(!isfinite(center[i]) || !isfinite(extent[i]))goto uncertain;
    }
    /* Independent axis intervals are intentionally looser than an OBB/frustum
     * test. They encompass every rounded vertex without requiring a square
     * root, normalized basis, extra allocation or per-face inspection. */
    for(i=0;i<6;i++) {
        double distance,reach,guard;
        if(i==0){distance=center[2]-.1;reach=extent[2];}
        else if(i==1){distance=1000-center[2];reach=extent[2];}
        else if(i<4){distance=center[2]+(i==2?center[0]:-center[0]);reach=extent[2]+extent[0];}
        else {distance=.75*center[2]+(i==4?center[1]:-center[1]);reach=.75*extent[2]+extent[1];}
        guard=.001*(coordinate_scale+fabs(distance)+reach);
        if(isfinite(guard) && distance+reach < -guard){++rf_preview_mover_bounds[1];return 1;}
    }
    ++rf_preview_mover_bounds[3];return 0;
uncertain:
    ++rf_preview_mover_bounds[2];return 0;
}
/* Preview geometry has explicit vertex colors; no retained white render state. */
static int mover_render_white(void *context){(void)context;return RF_OK;}
static int mover_render_kind(void *context,uint32_t model,uint32_t *kind)
{(void)context;(void)model;(void)kind;return RF_RANGE;}
static int mover_render_prepare(void *context,uint32_t model)
{(void)context;(void)model;return RF_RANGE;}
static int mover_render_family(void *context,uint32_t kind)
{
    mover_render_context *c=context;if(kind!=9)return RF_RANGE;
    if((uint8_t)c->disabled || !c->geometry)return RF_OK;
    return generate(c->mesh,c->geometry,c->level,c->capacity,c->origin,c->matrix,0,NULL);
}
/* Last world build: mover groups, groups culled outside view, emitted vertices,
 * world/static groups generated. Diagnostic only; overwritten every build. */
uint32_t rf_preview_world_stats[4];
/* Platform mover backend (Xbox GPU retention). Unregistered on PC. */
static rf_preview_mover_backend mover_backend;
static uint32_t mover_backend_set;
uint32_t rf_preview_retained_mover_stats[4];
int rf_preview_set_mover_backend(const rf_preview_mover_backend *backend)
{
    if(!backend){memset(&mover_backend,0,sizeof(mover_backend));mover_backend_set=0;return RF_OK;}
    if(!backend->begin || !backend->submit || !backend->finish || !backend->clear)return RF_RANGE;
    mover_backend=*backend;mover_backend_set=1;return RF_OK;
}
void rf_preview_clear_retained_movers(void)
{if(mover_backend_set)mover_backend.clear(mover_backend.context);}
/* The render path's former rf_collision_contact_world call with a zero local
 * contact only validated the pose: it fails RF_FORMAT for any non-finite
 * origin or axis and has no other effect. Keep that exact outcome inline. */
static int mover_pose_finite(const float *origin,const float (*matrix)[3])
{
    uint32_t i,j;
    if(!origin || !matrix)return RF_RANGE;
    for(i=0;i<3;i++) {
        if(!isfinite(origin[i]))return RF_FORMAT;
        for(j=0;j<3;j++)if(!isfinite(matrix[i][j]))return RF_FORMAT;
    }
    return RF_OK;
}
static int world_mesh(rf_preview_mesh *mesh,const rf_geometry *world,
    const rf_geometry_movers *movers,const rf_group_attached_pose *poses,
    const rf_geometry_materials *materials,const rf_level *level,uint32_t budget,int reuse,rf_preview_vertex *scratch,rf_group_attached_pose *render_poses,uint32_t disabled,const rf_visibility *visibility)
{
    rf_preview_mesh next={0};uint32_t pass,i,j,total=0,capacity=budget/sizeof(rf_preview_vertex);int status;
    uint32_t offer,begun=0,retained=0;
    memset(rf_preview_failure,0,sizeof(rf_preview_failure));
    if(!mesh || (!reuse && (mesh->vertices || mesh->bytes)) ||
        (reuse && ((budget && !mesh->vertices) || mesh->bytes>budget ||
            (uint64_t)mesh->count*sizeof(rf_preview_vertex)!=mesh->bytes)) ||
        !world || !world->data || !movers ||
        (movers->count && !movers->items) || movers->count==UINT32_MAX || !materials ||
        materials->count!=movers->count+1 || !materials->offsets || materials->offsets[0] || !level)return RF_RANGE;
    for(i=0;i<materials->count;++i) {
        const rf_geometry *g=i?&movers->items[i-1].geometry:world;
        if(!g->data || materials->offsets[i+1]<materials->offsets[i] ||
            materials->offsets[i+1]-materials->offsets[i]!=g->textures ||
            (g->textures && !materials->slots))return RF_RANGE;
        for(j=materials->offsets[i];j<materials->offsets[i+1];++j)
            if(materials->slots[j]>=materials->textures.count)return RF_RANGE;
    }
    if(visibility && (visibility->count!=world->rooms || !visibility->rooms))return RF_RANGE;
    next.vertices=scratch;
    memset(rf_preview_world_stats,0,sizeof(rf_preview_world_stats));rf_preview_world_stats[0]=movers->count;
    /* Retained movers exist only for the live type9 dispatch path. */
    offer=mover_backend_set && render_poses && (disabled&RF_PREVIEW_WORLD_RETAINED_MOVERS) && !(uint8_t)disabled;
    if(offer)memset(rf_preview_retained_mover_stats,0,sizeof(rf_preview_retained_mover_stats));
    for(pass=scratch?1:0;pass<2;++pass) {
        uint32_t at=0;
        if(offer) {
            begun=1;status=mover_backend.begin(mover_backend.context,movers,materials);
            if(status==RF_OK)retained=1;
            else if(status==RF_NOT_FOUND){retained=0;if(pass)++rf_preview_retained_mover_stats[3];}
            else goto fail;
        }
        for(i=0;i<materials->count;++i) {
            if(!i && (disabled&0x100u))continue; /* Static world is retained by the GPU backend. */
            const rf_geometry *g=i?&movers->items[i-1].geometry:world;
            const float *origin=i?(poses?poses[i-1].position:movers->items[i-1].position):NULL;
            const float (*matrix)[3]=i?(poses?(const float (*)[3])poses[i-1].output_matrix:(const float (*)[3])movers->items[i-1].orientation):NULL;
            rf_preview_mesh part={0};
            if(origin){status=mover_pose_finite(origin,matrix);if(status)goto fail;}
            if(pass && next.vertices)part.vertices=next.vertices+at;
            if(i && render_poses) {
                uint32_t flags=render_poses[i-1].flags;
                mover_render_context context={&part,g,level,capacity-at,disabled,origin,matrix};
                /* Dispatch returns before any family work for flag2, and the
                 * family emits nothing for low-byte suppression or a culled
                 * box; flags are local copies. Decide those cheaply first so
                 * hidden, suppressed and culled movers do no further work. */
                if(flags&2u)status=RF_OK;
                else if((uint8_t)disabled)status=RF_OK;
                else if(mover_render_outside(movers->items+i-1,render_poses+i-1,level))
                    {status=RF_OK;if(pass)++rf_preview_world_stats[1];}
                else {
                    status=RF_NOT_FOUND;
                    if(retained) {
                        if(pass)++rf_preview_retained_mover_stats[0];
                        status=mover_backend.submit(mover_backend.context,i-1,origin,matrix);
                        if(status==RF_OK){if(pass)++rf_preview_retained_mover_stats[1];}
                        else if(status!=RF_NOT_FOUND)goto fail;
                        else if(pass)++rf_preview_retained_mover_stats[2];
                    }
                    if(status==RF_NOT_FOUND) {
                        rf_object_render_backend backend={mover_render_white,mover_render_kind,mover_render_prepare,mover_render_family,&context};
                        /* Local flags: sizing and failed emission must not publish markers. */
                        status=rf_object_render_dispatch(&flags,9,0,&backend);
                    }
                }
            } else status=generate(&part,g,level,capacity-at,origin,matrix,0,i?NULL:visibility);
            if(status)goto fail;
            if(pass)for(j=0;j<part.count;++j) {
                if(part.vertices[j].material>=g->textures){status=RF_FORMAT;goto fail;}
                part.vertices[j].material=materials->slots[materials->offsets[i]+part.vertices[j].material];
            }
            at+=part.count;if(pass && !i)++rf_preview_world_stats[3];
        }
        if(pass)rf_preview_world_stats[2]=at;
        if(!pass) {
            total=at;capacity=total;next.count=total;next.bytes=total*sizeof(rf_preview_vertex);
            if(reuse)next.vertices=mesh->vertices;
            else if(next.bytes) {next.vertices=malloc(next.bytes);if(!next.vertices){status=RF_RANGE;goto fail;}}
        } else if(scratch){next.count=at;next.bytes=at*sizeof(rf_preview_vertex);}
        else if(at!=total){status=RF_FORMAT;goto fail;}
    }
    if(scratch) {if(next.bytes)memcpy(mesh->vertices,scratch,next.bytes);next.vertices=mesh->vertices;}
    *mesh=next;
    if(begun)mover_backend.finish(mover_backend.context,RF_OK);
    /* Successful transaction publishes the exact outer488b20 marker even when
     * the family draw was suppressed. Hidden objects preserve their flags. */
    if(render_poses)for(i=0;i<movers->count;++i)if(!(render_poses[i].flags&2))render_poses[i].flags|=0x10;
    return RF_OK;
fail:
    if(begun)mover_backend.finish(mover_backend.context,status);
    if(!reuse)rf_preview_close(&next);return status;
}
int rf_preview_build_world(rf_preview_mesh *mesh,const rf_geometry *world,
    const rf_geometry_movers *movers,const rf_group_attached_pose *poses,
    const rf_geometry_materials *materials,const rf_level *level,uint32_t budget)
{
    int status=world_mesh(mesh,world,movers,poses,materials,level,budget,0,NULL,NULL,0,NULL);
    /* L20S3 (Finale) static geometry is one invisible box: six faces, all
     * flags 0x2100, texture mtl_invisible02, no movers. Zero triangles is a
     * valid authored world, but world_mesh only allocates for nonzero bytes,
     * and the scene loader treats a NULL world buffer as "not built" (RF_RANGE
     * before campaign setup). Publish a one-vertex owned buffer with count and
     * bytes still zero; rf_preview_close releases it as usual. */
    if(status==RF_OK && !mesh->vertices) {
        if(mesh->count || mesh->bytes)return RF_FORMAT;
        mesh->vertices=calloc(1,sizeof(rf_preview_vertex));
        if(!mesh->vertices)return RF_RANGE;
    }
    return status;
}
int rf_preview_update_world(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    const rf_geometry *world,const rf_geometry_movers *movers,
    const rf_group_attached_pose *poses,const rf_geometry_materials *materials,
    const rf_level *level)
{
    return world_mesh(mesh,world,movers,poses,materials,level,capacity_bytes,1,NULL,NULL,0,NULL);
}
int rf_preview_update_world_staged(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    rf_preview_vertex *scratch,uint32_t scratch_bytes,const rf_geometry *world,
    const rf_geometry_movers *movers,const rf_group_attached_pose *poses,
    const rf_geometry_materials *materials,const rf_level *level)
{
    uintptr_t source=(uintptr_t)scratch,destination;
    if(!mesh || !scratch || scratch_bytes<capacity_bytes)return RF_RANGE;
    destination=(uintptr_t)mesh->vertices;
    if(source>UINTPTR_MAX-scratch_bytes || destination>UINTPTR_MAX-capacity_bytes ||
       (source<destination+capacity_bytes && destination<source+scratch_bytes))return RF_RANGE;
    return world_mesh(mesh,world,movers,poses,materials,level,capacity_bytes,1,scratch,NULL,0,NULL);
}

static int preview_model_emit(const rf_model_geometry *geometry,uint32_t batch,
    rf_model_render_buffers *buffers,uint16_t *indices,rf_model_clip_pool *pool,
    const rf_model_projection *view,const rf_model_clip_planes *planes,
    const rf_model_clip_projection *projection,const rf_model_render_output *attributes,
    rf_preview_mesh *mesh,uint32_t capacity_bytes,uint32_t *emitted,
    const float (*face_planes)[4],const uint8_t (*colors)[3],rf_preview_triangle_sink sink,void *context)
{
    const rf_model_draw_batch *draw;rf_model_triangle_output output;uint32_t n,start;int status;
    if(!geometry || !geometry->batches || batch>=geometry->batch_count || !buffers ||
       !indices || !pool || !view || !planes || !projection || !attributes || !emitted)return RF_RANGE;
    if(mesh && (!mesh->vertices || mesh->bytes!=(uint64_t)mesh->count*sizeof(rf_preview_vertex) ||
        mesh->bytes>capacity_bytes))return RF_RANGE;
    draw=geometry->batches+batch;
    if(draw->vertices>4096)return RF_RANGE;
    output.vertices=buffers->vertices;output.indices=indices;output.vertex_count=draw->vertices;
    output.vertex_capacity=4096;output.index_count=0;output.index_capacity=24576;
    if(planes->near_depth>0) {
        status=rf_model_geometry_clip_near(geometry,batch,buffers,planes->near_depth);if(status)return status;
    }
    if(face_planes)
        status=rf_model_geometry_emit_static_batch(geometry,batch,buffers,view,planes,projection,attributes,0,pool,&output,face_planes,colors);
    else
        status=rf_model_geometry_emit_batch(geometry,batch,buffers,view,planes,projection,attributes,0,pool,&output);
    if(status)return status;
    if(output.index_count%3)return RF_FORMAT;
    for(n=0;n<output.index_count;++n)if(indices[n]>=output.vertex_count)return RF_FORMAT;
    if(mesh || sink) {
        rf_preview_vertex triangle[3];
        if(mesh && output.index_count>capacity_bytes/sizeof(rf_preview_vertex)-mesh->count)return RF_RANGE;
        start=mesh?mesh->count:0;
        for(n=0;n<output.index_count;++n) {
            const uint8_t *v=buffers->vertices[indices[n]];float xy[2],q,uv[2];uint32_t c;
            rf_preview_vertex *p=sink?triangle+n%3:mesh->vertices+start+n;
            memcpy(xy,v,8);memcpy(&q,v+12,4);memcpy(uv,v+24,8);
            if(!isfinite(xy[0]) || !isfinite(xy[1]) || !isfinite(q) || q<=0)return RF_FORMAT;
            p->position[0]=floorf(xy[0]*16)/16;p->position[1]=floorf(xy[1]*16)/16;
            p->position[2]=(1000.0f/999.9f)*(1-.1f*q)*16777215;
            /* The record holds blue, green, red (52e3ba). Glow batches are unlit. */
            for(c=0;c<3;c++)p->color[c]=draw->render_mode==RF_MODEL_RENDER_GLOW?1:(float)v[18-c]/255.f;
            p->texture[0]=uv[0]*q;p->texture[1]=uv[1]*q;p->texture[2]=q;p->material=draw->material;
            p->lightmap_texture[0]=p->lightmap_texture[1]=0;p->lightmap_texture[2]=q;
            /* Glow batches add their unlit texture over what is behind them. */
            p->lightmap=draw->render_mode==RF_MODEL_RENDER_GLOW?RF_PREVIEW_ADDITIVE_FADE_TAG|255u:RF_PREVIEW_VERTEX_LIT;
            if(sink && n%3==2){status=sink(context,triangle);if(status)return status;}
        }
        if(mesh){mesh->count+=output.index_count;mesh->bytes=mesh->count*sizeof(rf_preview_vertex);}
    }
    *emitted=output.index_count;return RF_OK;
}

int rf_preview_model_emit(const rf_model_geometry *geometry,uint32_t batch,
    rf_model_render_buffers *buffers,uint16_t *indices,rf_model_clip_pool *pool,
    const rf_model_projection *view,const rf_model_clip_planes *planes,
    const rf_model_clip_projection *projection,const rf_model_render_output *attributes,
    rf_preview_mesh *mesh,uint32_t capacity_bytes,uint32_t *emitted)
{
    return preview_model_emit(geometry,batch,buffers,indices,pool,view,planes,projection,
        attributes,mesh,capacity_bytes,emitted,NULL,NULL,NULL,NULL);
}

int rf_preview_static_model_emit(const rf_model_geometry *geometry,uint32_t batch,
    rf_model_render_buffers *buffers,uint16_t *indices,rf_model_clip_pool *pool,
    const rf_model_projection *view,const rf_model_clip_planes *planes,
    const rf_model_clip_projection *projection,const rf_model_render_output *attributes,
    rf_preview_mesh *mesh,uint32_t capacity_bytes,uint32_t *emitted,
    const float (*face_planes)[4],const uint8_t (*colors)[3])
{
    if(!face_planes)return RF_RANGE;
    return preview_model_emit(geometry,batch,buffers,indices,pool,view,planes,projection,
        attributes,mesh,capacity_bytes,emitted,face_planes,colors,NULL,NULL);
}

int rf_preview_update_world_dispatch(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    rf_preview_vertex *scratch,uint32_t scratch_bytes,const rf_geometry *world,
    const rf_geometry_movers *movers,rf_group_attached_pose *poses,
    const rf_geometry_materials *materials,const rf_level *level,uint32_t disabled)
{
    return rf_preview_update_world_visible(mesh,capacity_bytes,scratch,scratch_bytes,
        world,movers,poses,materials,level,disabled,NULL);
}
int rf_preview_update_world_visible(rf_preview_mesh *mesh,uint32_t capacity_bytes,
    rf_preview_vertex *scratch,uint32_t scratch_bytes,const rf_geometry *world,
    const rf_geometry_movers *movers,rf_group_attached_pose *poses,
    const rf_geometry_materials *materials,const rf_level *level,uint32_t disabled,
    const rf_visibility *visibility)
{
    uintptr_t source=(uintptr_t)scratch,destination;
    if(!mesh || !movers || (movers->count && !poses))return RF_RANGE;
    if(scratch) {
        destination=(uintptr_t)mesh->vertices;
        if(scratch_bytes<capacity_bytes || source>UINTPTR_MAX-scratch_bytes || destination>UINTPTR_MAX-capacity_bytes ||
            (source<destination+capacity_bytes && destination<source+scratch_bytes))return RF_RANGE;
    }
    return world_mesh(mesh,world,movers,poses,materials,level,capacity_bytes,1,scratch,poses,disabled,visibility);
}

int rf_preview_visit_model(const rf_model_geometry *geometry,uint32_t batch,
    rf_model_render_buffers *buffers,uint16_t *indices,rf_model_clip_pool *pool,
    const rf_model_projection *view,const rf_model_clip_planes *planes,
    const rf_model_clip_projection *projection,const rf_model_render_output *attributes,
    const float (*face_planes)[4],rf_preview_triangle_sink sink,void *context)
{
    uint32_t emitted;
    if(!sink)return RF_RANGE;
    return preview_model_emit(geometry,batch,buffers,indices,pool,view,planes,projection,
        attributes,NULL,0,&emitted,face_planes,NULL,sink,context);
}
