#include <float.h>
#include <math.h>
#include "rf/geometry.h"
#include <stdlib.h>
#include <string.h>

static uint32_t u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static float f32(const unsigned char *p)
{
    uint32_t bits = u32(p);
    float value;
    _Static_assert(sizeof(float) == 4, "binary32 required");
    memcpy(&value, &bits, 4);
    return value;
}
static int finite_words(const unsigned char *p, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; ++i)
        if ((u32(p + i * 4) & 0x7f800000u) == 0x7f800000u) return 0;
    return 1;
}
typedef struct cursor { rf_geometry *g; uint32_t at, budget; int error, allow_unowned; } cursor;
static const unsigned char *take(cursor *c, uint64_t n)
{
    const unsigned char *p;
    if (c->error) return NULL;
    if (n > c->g->bytes - c->at) { c->error = RF_FORMAT; return NULL; }
    p = c->g->data + c->at;
    c->at += (uint32_t)n;
    return p;
}
static uint32_t number(cursor *c)
{
    const unsigned char *p = take(c, 4);
    return p ? u32(p) : 0;
}
static void string(cursor *c)
{
    const unsigned char *p = take(c, 2);
    if (p) take(c, p[0] | (uint32_t)p[1] << 8);
}
int rf_geometry_room_ambient(const rf_geometry *g,int32_t room,unsigned char out[4])
{
    cursor c={0};const unsigned char *p,*color;unsigned char value[4]={0};
    if(!g || !out || room< -1)return RF_RANGE;
    if(room==-1){memcpy(out,value,4);return RF_OK;}
    if(!g->data || !g->room_offsets || (uint32_t)room>=g->rooms || g->room_offsets[room]>g->bytes)return RF_RANGE;
    c.g=(rf_geometry *)g;c.at=g->room_offsets[room];p=take(&c,40);if(!p)return c.error;
    string(&c);if(p[32]){take(&c,8);string(&c);take(&c,37);}
    value[0]=p[33];
    if(value[0]){color=take(&c,4);if(color)memcpy(value+1,color,3);}
    if(c.error)return c.error;memcpy(out,value,4);return RF_OK;
}

static uint32_t *index_array(cursor *c, uint32_t count, uint32_t minimum_record_bytes)
{
    uint32_t *array;
    uint64_t bytes = (uint64_t)count * 4;
    if (c->error || !count) return NULL;
    if ((uint64_t)count * minimum_record_bytes > c->g->bytes - c->at) {
        c->error = RF_FORMAT; return NULL;
    }
    if (bytes > c->budget - c->g->allocated_bytes) { c->error = RF_RANGE; return NULL; }
    array = (uint32_t *)malloc((size_t)bytes);
    if (!array) { c->error = RF_RANGE; return NULL; }
    c->g->allocated_bytes += (uint32_t)bytes;
    return array;
}
static int parse(cursor *c)
{
    rf_geometry *g = c->g;
    uint32_t i, j, count;
    const unsigned char *p;
    take(c, 6);
    g->textures = number(c);
    g->texture_offsets = index_array(c, g->textures, 2);
    for (i = 0; i < g->textures && !c->error; ++i) { g->texture_offsets[i] = c->at; string(c); }
    /* Texture movers (face id, u/v pan per second), original GTextureMover. */
    count = number(c); g->scroll_offset = c->at; take(c, (uint64_t)count * 12); g->scrolls = c->error ? 0 : count;
    g->rooms = number(c);
    g->room_offsets = index_array(c, g->rooms, 42);
    for (i = 0; i < g->rooms && !c->error; ++i) {
        g->room_offsets[i] = c->at;
        p = take(c, 40);
        if (!p) break;
        if (!finite_words(p + 4, 6) || !finite_words(p + 36, 1)) { c->error = RF_FORMAT; break; }
        string(c);
        if (p[32]) { take(c, 8); string(c); take(c, 37); }
        if (p[33]) take(c, 4);
    }
    count = number(c);g->room_link_records=count;g->room_links_offset=c->at;
    if ((uint64_t)count * 8 > g->bytes - c->at) c->error = RF_FORMAT;
    for (i = 0; i < count && !c->error; ++i) {
        uint32_t parent,links;
        parent=number(c);links=number(c);p=take(c,(uint64_t)links*4);
        if(parent>=g->rooms)c->error=RF_FORMAT;
        if(p)for(j=0;j<links;j++)if(u32(p+j*4)>=g->rooms) {c->error=RF_FORMAT;break;}
    }
    count = number(c); p=take(c, (uint64_t)count * 32);
    if(p)for(i=0;i<count;i++) {
        const unsigned char *portal=p+i*32;
        if(u32(portal)>=g->rooms || u32(portal+4)>=g->rooms || !finite_words(portal+8,6)) {
            c->error=RF_FORMAT;break;
        }
    }
    g->vertices = number(c); g->vertices_offset = c->at;
    p = take(c, (uint64_t)g->vertices * 12);
    if (p && !finite_words(p, g->vertices * 3)) c->error = RF_FORMAT;
    g->faces = number(c);
    g->face_offsets = index_array(c, g->faces, 92);
    for (i = 0; i < g->faces && !c->error; ++i) {
        uint32_t texture, mapping, room, corners, stride;
        g->face_offsets[i] = c->at;
        p = take(c, 56);
        if (!p) break;
        texture = u32(p + 16); mapping = u32(p + 20); room = u32(p + 48); corners = u32(p + 52);
        stride = mapping == UINT32_MAX ? 12 : 20;
        if (!finite_words(p, 4) || (texture != UINT32_MAX && texture >= g->textures) ||
            (room >= g->rooms && !(c->allow_unowned && room == UINT32_MAX)) || corners < 3 || (uint64_t)g->corners + corners > UINT32_MAX) {
            c->error = RF_FORMAT; break;
        }
        p = take(c, (uint64_t)corners * stride);
        if (!p) break;
        for (j = 0; j < corners; ++j)
            if (u32(p + j * stride) >= g->vertices || !finite_words(p + j * stride + 4, stride / 4 - 1)) {
                c->error = RF_FORMAT; break;
            }
        g->corners += corners;
    }
    g->mappings = number(c); g->mapping_offset = c->at;
    take(c, (uint64_t)g->mappings * 96);
    /* Unknown final word and any following records stay resident, uninterpreted. */
    g->tail_offset = c->at;
    take(c, 4);
    if (!c->error) for (i = 0; i < g->faces; ++i) {
        uint32_t mapping = u32(g->data + g->face_offsets[i] + 20);
        if (mapping != UINT32_MAX && mapping >= g->mappings) return RF_FORMAT;
    }
    return c->error;
}

int rf_geometry_open(rf_geometry *g, const rf_level *level, uint32_t budget)
{
    const rf_level_section *section;
    cursor c;
    int result;
    if (!g) return RF_RANGE;
    memset(g, 0, sizeof(*g));
    if (!level || level->version != 180) return RF_FORMAT;
    section = rf_level_find(level, 0x100);
    if (!section) return RF_NOT_FOUND;
    if (!section->size || section->size > budget) return RF_RANGE;
    g->data = (unsigned char *)malloc(section->size);
    if (!g->data) return RF_RANGE;
    g->allocated_bytes = g->bytes = section->size;
    result = rf_level_read(level, section, 0, g->data, g->bytes);
    if (result == RF_OK) { c.g = g; c.at = 0; c.budget = budget; c.error = RF_OK; c.allow_unowned = 0; result = parse(&c); }
    if (result != RF_OK) rf_geometry_close(g);
    return result;
}
int rf_geometry_portals(const rf_geometry *g,rf_geometry_portal *out,uint32_t capacity,uint32_t *count)
{
    uint32_t at,i,n;
    if(!g || !g->data || !count || (!out && capacity))return RF_RANGE;
    at=g->room_links_offset;
    for(i=0;i<g->room_link_records;i++)at+=8+u32(g->data+at+4)*4;
    n=u32(g->data+at);at+=4;
    if(!out){*count=n;return RF_OK;}
    if(capacity<n)return RF_RANGE;
    for(i=0;i<n;i++)memcpy(out+i,g->data+at+i*32,32);
    *count=n;return RF_OK;
}
void rf_geometry_close(rf_geometry *g)
{
    if (!g) return;
    free(g->texture_offsets); free(g->room_offsets); free(g->face_offsets); free(g->data);
    memset(g, 0, sizeof(*g));
}
void rf_geometry_portal_graph_close(rf_geometry_portal_graph *graph)
{
    if(!graph)return;free(graph->storage);memset(graph,0,sizeof(*graph));
}
int rf_geometry_portal_graph_open(const rf_geometry *g,uint32_t budget,rf_geometry_portal_graph *graph)
{
    rf_geometry_portal_graph value={0};uint32_t i,j,n;uint64_t bytes;int status;
    if(!graph || !g)return RF_RANGE;
    status=rf_geometry_portals(g,NULL,0,&n);if(status)return status;
    bytes=(uint64_t)n*(sizeof(rf_geometry_portal)+8)+((uint64_t)g->rooms+1)*4;
    if(bytes+sizeof(value)>budget)return RF_RANGE;
    value.storage=calloc(1,(size_t)bytes);if(!value.storage)return RF_RANGE;
    value.portals=value.storage;value.offsets=(uint32_t*)(value.portals+n);
    value.links=value.offsets+g->rooms+1;value.rooms=g->rooms;value.count=n;
    value.resident_bytes=(uint32_t)(bytes+sizeof(value));
    status=rf_geometry_portals(g,value.portals,n,&n);if(status)goto failed;
    for(i=0;i<n;i++)for(j=0;j<2;j++)value.offsets[value.portals[i].rooms[j]+1]++;
    for(i=1;i<=value.rooms;i++)value.offsets[i]+=value.offsets[i-1];
    for(i=0;i<n;i++)for(j=0;j<2;j++)value.links[value.offsets[value.portals[i].rooms[j]]++]=i;
    for(i=value.rooms;i>0;i--)value.offsets[i]=value.offsets[i-1];
    value.offsets[0]=0;*graph=value;return RF_OK;
failed:
    rf_geometry_portal_graph_close(&value);return status;
}
void rf_geometry_movers_close(rf_geometry_movers *m)
{
    uint32_t i;
    if(!m)return;
    for(i=0;i<m->count;i++) {
        m->items[i].geometry.data=NULL;
        rf_geometry_close(&m->items[i].geometry);
    }
    free(m->items);free(m->data);memset(m,0,sizeof(*m));
}
int rf_geometry_movers_open(const rf_level *level,uint32_t budget,rf_geometry_movers *result)
{
    rf_geometry_movers m={0};const rf_level_section *section;
    uint32_t count,i,j,at=4;uint64_t bytes;int status;
    if(!result)return RF_RANGE;
    if(!level || level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x2000);if(!section)return RF_NOT_FOUND;
    if(section->size<4)return RF_FORMAT;
    bytes=(uint64_t)sizeof(m)+section->size;
    if(bytes>budget)return RF_RANGE;
    m.data=(unsigned char *)malloc(section->size);if(!m.data)return RF_RANGE;
    m.allocated_bytes=(uint32_t)bytes;
    status=rf_level_read(level,section,0,m.data,section->size);if(status)goto fail;
    count=u32(m.data);
    /* Even an empty geometry needs a header, count fields and trailer. */
    if((uint64_t)count*64>section->size-4) {status=RF_FORMAT;goto fail;}
    bytes=(uint64_t)count*sizeof(*m.items);
    if(bytes>budget-m.allocated_bytes) {status=RF_RANGE;goto fail;}
    if(count) {
        m.items=(rf_geometry_mover *)calloc(count,sizeof(*m.items));
        if(!m.items) {status=RF_RANGE;goto fail;}
    }
    m.allocated_bytes+=(uint32_t)bytes;m.count=count;
    for(i=0;i<count;i++) {
        rf_geometry_mover *item=m.items+i;rf_geometry *g=&item->geometry;
        cursor c;const unsigned char *p;
        item->offset=at;
        if(section->size-at<52) {status=RF_FORMAT;goto fail;}
        p=m.data+at;if(!finite_words(p+4,12)) {status=RF_FORMAT;goto fail;}
        memcpy(&item->uid,p,4);
        for(j=0;j<3;j++)item->position[j]=f32(p+4+j*4);
        for(j=0;j<9;j++)item->orientation[j/3][j%3]=f32(p+16+((j+3)%9)*4);
        at+=52;item->geometry_offset=at;g->data=m.data+at;g->bytes=section->size-at;
        c.g=g;c.at=0;c.budget=budget-m.allocated_bytes;c.error=RF_OK;c.allow_unowned=1;
        status=parse(&c);if(status)goto fail;
        /* 4ed520's pre-v181 legacy array follows its count at tail_offset. */
        take(&c,(uint64_t)u32(g->data+g->tail_offset)*12);
        if(c.error) {status=c.error;goto fail;}
        g->bytes=c.at;at+=c.at;m.allocated_bytes+=g->allocated_bytes;
        /* The full local mesh can be far from its transform origin. Its
         * origin-radius sphere is safe for collision but unnecessarily loose
         * for whole-mesh frustum rejection. Retain the immutable local AABB
         * once; the enclosing record allocation already accounts for it. */
        for(j=0;j<g->vertices;j++) {
            float position[3];uint32_t axis;
            status=rf_geometry_vertex(g,j,position);if(status)goto fail;
            for(axis=0;axis<3;axis++) {
                if(!isfinite(position[axis])){status=RF_FORMAT;goto fail;}
                if(!j || position[axis]<item->minimum[axis])item->minimum[axis]=position[axis];
                if(!j || position[axis]>item->maximum[axis])item->maximum[axis]=position[axis];
            }
        }
        item->bounds_valid=g->vertices!=0;
        if(section->size-at<12) {status=RF_FORMAT;goto fail;}
        for(j=0;j<3;j++)item->trailer[j]=u32(m.data+at+j*4);
        at+=12;item->bytes=at-item->offset;
    }
    if(at!=section->size) {status=RF_FORMAT;goto fail;}
    *result=m;return RF_OK;
fail:
    rf_geometry_movers_close(&m);return status;
}
static const rf_geometry *broken_geometry;static const uint8_t *broken_rooms;
float rf_geometry_room_life(const rf_geometry *g,uint32_t room)
{
    float life;const unsigned char *p;
    if(!g || !g->data || room>=g->rooms || g->room_offsets[room]>g->bytes || g->bytes-g->room_offsets[room]<40)return 0;
    p=g->data+g->room_offsets[room];if(p[34]!=1)return 0;
    life=f32(p+36);return isfinite(life) && life>0?life:0;
}
void rf_geometry_broken_rooms_set(const rf_geometry *geometry,const uint8_t *rooms)
{broken_geometry=rooms?geometry:NULL;broken_rooms=geometry?rooms:NULL;}
/* Terrain views share the level's bytes, so ownership is judged by those. */
int rf_geometry_room_broken(const rf_geometry *g,uint32_t room)
{return broken_rooms && g && broken_geometry && g->data==broken_geometry->data && room<broken_geometry->rooms && broken_rooms[room];}
int rf_geometry_vertex(const rf_geometry *g, uint32_t index, float position[3])
{
    uint32_t i;
    if (!g || !g->data || !position || index >= g->vertices) return RF_RANGE;
    for (i = 0; i < 3; ++i) position[i] = f32(g->data + g->vertices_offset + index * 12 + i * 4);
    return RF_OK;
}
int rf_geometry_corpse_color(void *context,uint32_t face_index,const float point[3],uint32_t *color)
{
    const rf_geometry_lightmap_context *owner=context;rf_geometry_face face;
    rf_lightmap_projection projection;float uv[2];uint32_t image;int status;
    if(!owner || !owner->geometry || !color)return RF_RANGE;
    status=rf_geometry_get_face(owner->geometry,face_index,&face);if(status)return status;
    if(face.lightmap_mapping==UINT32_MAX){*color=0xffffffffu;return RF_OK;}
    if(!owner->maps || (owner->maps->count && !owner->maps->images))return RF_RANGE;
    status=rf_geometry_lightmap(owner->geometry,face.lightmap_mapping,owner->maps->count,&image);if(status)return status;
    status=rf_geometry_lightmap_projection(owner->geometry,face.lightmap_mapping,&projection);if(status)return status;
    status=rf_lightmap_project(&projection,point,uv);if(status)return status;
    return rf_lightmap_sample_1555(owner->maps->images+image,uv,color);
}
int rf_geometry_corpse_resident_color(void *context,uint32_t face_index,const float point[3],uint32_t *color)
{
    const rf_geometry_resident_lightmap_context *owner=context;rf_geometry_face face;
    rf_lightmap_projection projection;float uv[2];uint32_t image;int status;
    if(!owner || !owner->geometry || !color)return RF_RANGE;
    status=rf_geometry_get_face(owner->geometry,face_index,&face);if(status)return status;
    if(face.lightmap_mapping==UINT32_MAX){*color=0xffffffffu;return RF_OK;}
    if(!owner->maps || (owner->maps->count && !owner->maps->images))return RF_RANGE;
    status=rf_geometry_lightmap(owner->geometry,face.lightmap_mapping,owner->maps->count,&image);if(status)return status;
    status=rf_geometry_lightmap_projection(owner->geometry,face.lightmap_mapping,&projection);if(status)return status;
    status=rf_lightmap_project(&projection,point,uv);if(status)return status;
    return rf_lightmap_sample_image_1555(owner->maps->images+image,uv,color);
}
int rf_geometry_get_lightmap_mapping(const rf_geometry *geometry,uint32_t mapping,
    uint32_t image_count,rf_lightmap_mapping *result)
{
    uint64_t offset;
    if(!geometry || !geometry->data || !result || mapping>=geometry->mappings)return RF_RANGE;
    offset=(uint64_t)geometry->mapping_offset+(uint64_t)mapping*96;
    if(offset+96>geometry->bytes)return RF_RANGE;
    return rf_lightmap_mapping_read(geometry->data+(uint32_t)offset,96,image_count,result);
}

int rf_geometry_lightmap_sample_binding(const rf_geometry *geometry,const rf_lightmaps *maps,
    uint32_t index,rf_lightmap_mapping *mapping,rf_lightmap_sample_plane *sample)
{
    rf_lightmap_mapping m;rf_lightmap_sample_plane v;const rf_image *image;int status;
    if(!maps || !maps->count || !maps->images || !mapping || !sample)return RF_RANGE;
    status=rf_geometry_get_lightmap_mapping(geometry,index,maps->count,&m);if(status)return status;
    image=maps->images+m.image;
    if(!image->width || !image->height || image->width>INT32_MAX || image->height>INT32_MAX ||
       (uint64_t)m.x+m.width>image->width || (uint64_t)m.y+m.height>image->height)return RF_RANGE;
    v.image_width=image->width;v.image_height=image->height;v.x=m.x;v.y=m.y;
    memcpy(v.scale,m.scale,8);memcpy(v.offset,m.offset,8);memcpy(v.plane,m.plane,16);
    v.normal_axis=m.normal_axis;v.u_axis=m.u_axis;
    *mapping=m;*sample=v;return RF_OK;
}

int rf_geometry_lightmap_projection(const rf_geometry *geometry,uint32_t mapping,rf_lightmap_projection *projection)
{
    if(!geometry || !geometry->data || mapping>=geometry->mappings || !projection)return RF_RANGE;
    return rf_lightmap_projection_read(geometry->data+geometry->mapping_offset+mapping*96,96,projection);
}
int rf_geometry_lightmap(const rf_geometry *g, uint32_t mapping, uint32_t image_count, uint32_t *image)
{
    uint32_t index;
    if (!g || !g->data || !image || mapping >= g->mappings) return RF_RANGE;
    index = u32(g->data + g->mapping_offset + mapping*96);
    if (index >= image_count) return RF_FORMAT;
    *image = index;
    return RF_OK;
}
int rf_geometry_texture_name(const rf_geometry *g, uint32_t index, char *name, uint32_t capacity)
{
    const unsigned char *p;
    uint32_t length;
    if (!g || !g->data || !name || !capacity || index >= g->textures) return RF_RANGE;
    name[0] = 0;
    p = g->data + g->texture_offsets[index];
    length = p[0] | (uint32_t)p[1] << 8;
    if (length >= capacity) return RF_RANGE;
    if (memchr(p + 2, 0, length)) return RF_FORMAT;
    memcpy(name, p + 2, length); name[length] = 0;
    return RF_OK;
}
int rf_geometry_scroll(const rf_geometry *g, uint32_t index, uint32_t *face_id, float pan[2])
{
    const unsigned char *p;
    if (!g || !g->data || !face_id || !pan || index >= g->scrolls) return RF_RANGE;
    p = g->data + g->scroll_offset + index * 12;
    *face_id = u32(p); pan[0] = f32(p + 4); pan[1] = f32(p + 8);
    if (!isfinite(pan[0]) || !isfinite(pan[1])) return RF_FORMAT;
    return RF_OK;
}
int rf_geometry_get_face(const rf_geometry *g, uint32_t index, rf_geometry_face *face)
{
    const unsigned char *p;
    uint32_t i;
    if (!g || !g->data || !face || index >= g->faces) return RF_RANGE;
    p = g->data + g->face_offsets[index];
    for (i = 0; i < 4; ++i) face->plane[i] = f32(p + i * 4);
    face->texture = u32(p + 16); face->lightmap_mapping = u32(p + 20);
    face->source_word = u32(p + 24);
    face->portal = u32(p + 36); face->flags = u32(p + 40); face->room = u32(p + 48); face->corners = u32(p + 52);
    return RF_OK;
}
int rf_geometry_get_corner(const rf_geometry *g, uint32_t index, uint32_t corner, rf_geometry_corner *result)
{
    const unsigned char *p;
    uint32_t stride;
    if (!g || !g->data || !result || index >= g->faces) return RF_RANGE;
    p = g->data + g->face_offsets[index];
    if (corner >= u32(p + 52)) return RF_RANGE;
    stride = u32(p + 20) == UINT32_MAX ? 12 : 20;
    p += 56 + corner * stride;
    result->vertex = u32(p); result->uv[0] = f32(p + 4); result->uv[1] = f32(p + 8);
    result->lightmap_uv[0] = stride == 20 ? f32(p + 12) : 0;
    result->lightmap_uv[1] = stride == 20 ? f32(p + 16) : 0;
    return RF_OK;
}

void rf_geometry_vertex_faces_close(rf_geometry_vertex_faces *owner)
{
    if(!owner)return;free(owner->offsets);memset(owner,0,sizeof(*owner));
}
int rf_geometry_vertex_faces_open(const rf_geometry *g,const uint32_t *face_ids,uint32_t count,
    uint32_t budget,rf_geometry_vertex_faces *result)
{
    rf_geometry_vertex_faces value={0};uint64_t links=0,bytes;uint32_t pass,i,j,k,v;int status;
    if(!g || !g->data || !result || (count && !face_ids) || (g->faces && !g->face_offsets))return RF_RANGE;
    for(i=0;i<count;i++)if(face_ids[i]>=g->faces || (i && face_ids[i]<=face_ids[i-1]))return RF_RANGE;
    /* Three passes avoid transient per-vertex scratch and reserve only unique links. */
    for(pass=0;pass<3;pass++) {
        for(i=0;i<count;i++) {
            rf_geometry_face face;status=rf_geometry_get_face(g,face_ids[i],&face);if(status)goto failed;
            for(j=0;j<face.corners;j++) {
                rf_geometry_corner corner,prior;status=rf_geometry_get_corner(g,face_ids[i],j,&corner);if(status)goto failed;
                v=corner.vertex;if(v>=g->vertices){status=RF_FORMAT;goto failed;}
                for(k=0;k<j;k++) {
                    status=rf_geometry_get_corner(g,face_ids[i],k,&prior);if(status)goto failed;
                    if(prior.vertex==v)break;
                }
                if(k<j)continue;
                if(pass==0)++links;
                else if(pass==1)++value.offsets[v+1];
                else value.faces[value.offsets[v]++]=face_ids[i];
            }
        }
        if(pass==0) {
            bytes=((uint64_t)g->vertices+1+links)*4;
            if(bytes+sizeof(value)>budget){status=RF_RANGE;goto failed;}
            value.offsets=(uint32_t *)calloc(1,(size_t)bytes);if(!value.offsets){status=RF_RANGE;goto failed;}
            value.faces=value.offsets+g->vertices+1;value.vertices=g->vertices;value.links=(uint32_t)links;
            value.resident_bytes=(uint32_t)(bytes+sizeof(value));
        } else if(pass==1)for(i=1;i<=g->vertices;i++)value.offsets[i]+=value.offsets[i-1];
    }
    for(i=g->vertices;i>0;i--)value.offsets[i]=value.offsets[i-1];value.offsets[0]=0;
    *result=value;return RF_OK;
failed:
    rf_geometry_vertex_faces_close(&value);return status;
}

int rf_geometry_lightmap_vertex(const rf_geometry *g,const rf_geometry_vertex_faces *adjacency,
    uint32_t face_index,uint32_t corner_index,rf_lightmap_normal_face *work,uint32_t capacity,
    rf_lightmap_sample_vertex *result)
{
    rf_geometry_face face;rf_geometry_corner corner;rf_lightmap_normal_face base;
    rf_lightmap_sample_vertex value;uint32_t first,end,i,found=0;int status;
    if(!g || !adjacency || !adjacency->offsets || !adjacency->faces || !result || adjacency->vertices!=g->vertices)return RF_RANGE;
    status=rf_geometry_get_face(g,face_index,&face);if(status)return status;
    if(face.lightmap_mapping==UINT32_MAX)return RF_NOT_FOUND;
    memcpy(base.normal,face.plane,12);base.id=face_index;base.vertex_count=face.corners;
    status=rf_geometry_get_corner(g,face_index,corner_index,&corner);if(status)return status;
    if(corner.vertex>=adjacency->vertices)return RF_RANGE;
    first=adjacency->offsets[corner.vertex];end=adjacency->offsets[corner.vertex+1];
    if(first>end || end>adjacency->links || end-first>capacity || (end>first && !work))return RF_RANGE;
    for(i=first;i<end;i++) {
        rf_lightmap_normal_face *target=work+i-first;uint32_t index=adjacency->faces[i];
        status=rf_geometry_get_face(g,index,&face);if(status)return status;
        memcpy(target->normal,face.plane,12);target->id=index;target->vertex_count=face.corners;
        if(index==face_index)found=1;
    }
    if(!found)return RF_NOT_FOUND;
    memcpy(value.uv,corner.lightmap_uv,8);status=rf_geometry_vertex(g,corner.vertex,value.position);if(status)return status;
    status=rf_lightmap_corner_normal(&base,work,end-first,value.normal);if(status)return status;
    *result=value;return RF_OK;
}

int rf_geometry_lightmap_polygons(const rf_geometry *g,const rf_geometry_vertex_faces *adjacency,
    const uint32_t *face_ids,uint32_t face_count,uint32_t mapping,int32_t room,
    rf_geometry_lightmap_work *work,uint32_t *polygon_count,uint32_t *vertex_count)
{
    uint32_t i,j,pass,np=0,nv=0;int status;
    if(!g || !g->data || !polygon_count || !vertex_count || (face_count && !face_ids) ||
       mapping>=g->mappings || room< -1 || (room>=0 && (uint32_t)room>=g->rooms))return RF_RANGE;
    for(i=0;i<face_count;i++)if(face_ids[i]>=g->faces || (i && face_ids[i]<=face_ids[i-1]))return RF_RANGE;
    for(pass=0;pass<(work?2u:1u);pass++) {
        np=nv=0;
        for(i=0;i<face_count;i++) {
            rf_geometry_face face;uint32_t saved;
            status=rf_geometry_get_face(g,face_ids[i],&face);if(status)return status;
            saved=face.lightmap_mapping&65535u;
            if(saved>=32768 || saved!=mapping || (room>=0 && face.room!=(uint32_t)room))continue;
            if(face.corners>UINT32_MAX-nv || np==UINT32_MAX)return RF_RANGE;
            if(pass) {
                work->polygons[np].vertices=work->vertices+nv;work->polygons[np].count=face.corners;
                for(j=0;j<face.corners;j++) {
                    status=rf_geometry_lightmap_vertex(g,adjacency,face_ids[i],j,work->normals,work->normal_capacity,work->vertices+nv+j);
                    if(status)return status;
                }
            }
            ++np;nv+=face.corners;
        }
        if(work && !pass && (np>work->polygon_capacity || nv>work->vertex_capacity ||
           (np && !work->polygons) || (nv && !work->vertices)))return RF_RANGE;
    }
    *polygon_count=np;*vertex_count=nv;return RF_OK;
}

int rf_geometry_texture_coordinates(const rf_geometry *geometry,uint32_t index,
    const float point[3],rf_geometry_texture_workspace *work,float uv[2],uint32_t *matched)
{
    rf_geometry_face face;rf_geometry_corner corner;uint32_t i;int status;
    if(!work || !work->vertices || !work->coordinates || !point || !uv || !matched)return RF_RANGE;
    status=rf_geometry_get_face(geometry,index,&face);if(status)return status;
    if(face.corners<3 || face.corners>work->capacity || face.corners>65536)return RF_RANGE;
    for(i=0;i<face.corners;++i) {
        status=rf_geometry_get_corner(geometry,index,i,&corner);if(status)return status;
        status=rf_geometry_vertex(geometry,corner.vertex,work->vertices[i]);if(status)return status;
        memcpy(work->coordinates[i],corner.uv,8);
    }
    return rf_collision_texture_coordinates(face.plane,point,work->vertices,work->coordinates,face.corners,uv,matched);
}
int rf_geometry_sample_texture(const rf_geometry *geometry,uint32_t face,const float point[3],
    const rf_image *image,rf_geometry_texture_workspace *work,uint32_t *color)
{
    float uv[2];uint32_t matched;int status;
    if(!image || !color)return RF_RANGE;
    status=rf_geometry_texture_coordinates(geometry,face,point,work,uv,&matched);if(status)return status;
    if(!matched)return RF_NOT_FOUND;
    return rf_image_sample_owned(image,uv[0],uv[1],color);
}

int rf_geometry_collision_face(const rf_geometry *geometry,uint32_t index,
    const rf_collision_face_filter *filter,float (*scratch)[3],uint32_t capacity,
    rf_collision_face *face)
{
    rf_geometry_face source;rf_geometry_corner corner;rf_collision_face value={0};
    uint32_t i,j,accepted;int status;
    if(!filter || !scratch || !face)return RF_RANGE;
    status=rf_collision_face_accept(filter,&accepted);if(status)return status;
    status=rf_geometry_get_face(geometry,index,&source);if(status)return status;
    if(!source.corners || source.corners>capacity || source.corners>65536)return RF_RANGE;
    for(i=0;i<source.corners;i++) {
        status=rf_geometry_get_corner(geometry,index,i,&corner);if(status)return status;
        status=rf_geometry_vertex(geometry,corner.vertex,scratch[i]);if(status)return status;
        for(j=0;j<3;j++) {
            if(!i || scratch[i][j]<value.minimum[j])value.minimum[j]=scratch[i][j];
            if(!i || scratch[i][j]>value.maximum[j])value.maximum[j]=scratch[i][j];
        }
    }
    /* 4dfe20 finalizer at 4e002b: binary32 0x38d1b717 on both sides. */
    for(j=0;j<3;j++) {value.minimum[j]-=0.0001f;value.maximum[j]+=0.0001f;}
    memcpy(value.plane,source.plane,sizeof(value.plane));value.vertices=scratch;
    value.count=source.corners;value.filter=*filter;*face=value;return RF_OK;
}

int rf_geometry_shadow_receiver(const rf_geometry *geometry,uint32_t index,const rf_lightmap_sample_plane *view,
    float (*output)[2],uint32_t capacity,uint32_t *count)
{
    rf_geometry_face face;rf_geometry_corner corner;uint32_t i;float width,height,x,y;int status;
    if(!view || !output || !count || !view->image_width || !view->image_height ||
        view->image_width>INT32_MAX || view->image_height>INT32_MAX || view->x>INT32_MAX || view->y>INT32_MAX)return RF_RANGE;
    status=rf_geometry_get_face(geometry,index,&face);if(status)return status;
    if(face.lightmap_mapping==UINT32_MAX)return RF_NOT_FOUND;
    if(face.corners>capacity)return RF_RANGE;
    width=(float)view->image_width;height=(float)view->image_height;x=(float)view->x;y=(float)view->y;
    for(i=0;i<face.corners;i++) {
        float uv[2];status=rf_geometry_get_corner(geometry,index,i,&corner);if(status)return status;
        uv[0]=(float)((double)width*corner.lightmap_uv[0]-x);uv[1]=(float)((double)height*corner.lightmap_uv[1]-y);
        if(!isfinite(uv[0]) || !isfinite(uv[1]))return RF_RANGE;
        memcpy(output[i],uv,8);
    }
    *count=face.corners;return RF_OK;
}

int rf_geometry_shadow_receivers(const rf_geometry *g,const uint32_t *ids,
    uint32_t count,uint32_t mapping,int32_t room,const rf_lightmap_sample_plane *view,
    rf_geometry_shadow_receiver_work *work,uint32_t *polygon_count,uint32_t *vertex_count)
{
    uint32_t np,nv,i,p=0,v=0;int status;
    if(!polygon_count || !vertex_count)return RF_RANGE;
    status=rf_geometry_lightmap_polygons(g,NULL,ids,count,mapping,room,NULL,&np,&nv);
    if(status)return status;
    if(work) {
        if(!view || !view->image_width || !view->image_height || view->image_width>INT32_MAX ||
           view->image_height>INT32_MAX || view->x>INT32_MAX || view->y>INT32_MAX ||
           np>work->polygon_capacity || nv>work->vertex_capacity ||
           (np && !work->polygons) || (nv && !work->vertices))return RF_RANGE;
        for(i=0;i<count;i++) {
            rf_geometry_face face;uint32_t saved,n;
            status=rf_geometry_get_face(g,ids[i],&face);if(status)return status;
            saved=face.lightmap_mapping&65535u;
            if(saved>=32768 || saved!=mapping || (room>=0 && face.room!=(uint32_t)room))continue;
            status=rf_geometry_shadow_receiver(g,ids[i],view,work->vertices+v,work->vertex_capacity-v,&n);
            if(status)return status;
            work->polygons[p].uv=work->vertices+v;work->polygons[p].count=n;
            ++p;v+=n;
        }
    }
    *polygon_count=np;*vertex_count=nv;return RF_OK;
}

int rf_geometry_shadow_face(const rf_geometry *geometry,uint32_t index,float (*scratch)[3],
    uint32_t capacity,rf_lightmap_shadow_face *out)
{
    rf_geometry_face source;rf_collision_face face;rf_collision_face_filter filter={0};
    rf_lightmap_shadow_face value;uint32_t mapping,portal;int status;
    if(!out)return RF_RANGE;
    status=rf_geometry_get_face(geometry,index,&source);if(status)return status;
    status=rf_geometry_collision_face(geometry,index,&filter,scratch,capacity,&face);if(status)return status;
    memcpy(value.plane,face.plane,16);memcpy(value.minimum,face.minimum,12);memcpy(value.maximum,face.maximum,12);
    mapping=source.lightmap_mapping&0xffffu;portal=source.portal&0xffffu;
    value.mapping=mapping>=0x8000u?(int32_t)mapping-65536:(int32_t)mapping;
    value.portal=portal>=0x8000u?(int32_t)portal-65536:(int32_t)portal;
    value.flags=source.flags;value.texture_excluded=0;*out=value;return RF_OK;
}

static int shadow_traverse(const rf_lightmap_shadow_face *cached,const rf_geometry *g,const uint32_t *ids,uint32_t count,
    const rf_image *const *images,uint32_t image_count,const rf_lightmap_shadow_cull *cull,
    const rf_lightmap_shadow_pass *pass,rf_geometry_shadow_work *work,unsigned char *mask,uint32_t bytes,
    unsigned char amount,rf_geometry_shadow_result *out)
{
    rf_geometry_shadow_result result={0};uint32_t i;int status;
    if(!g || !g->data || (count && !ids) || !cull || !pass || !work || !work->face_vertices ||
       !work->pass || !out || !mask || (image_count && !images))return RF_RANGE;
    for(i=0;i<count;i++)if(ids[i]>=g->faces || (i && ids[i]<=ids[i-1]))return RF_RANGE;
    for(i=0;i<count;i++) {
        rf_geometry_face source;rf_lightmap_shadow_face face;const rf_image *image=NULL;
        uint32_t eligible,projected,accepted;
        status=rf_geometry_get_face(g,ids[i],&source);if(status)return status;
        if(source.texture!=UINT32_MAX) {
            if(source.texture>=image_count)return RF_RANGE;
            image=images[source.texture];
        }
        if(cached)face=cached[ids[i]];
        else {status=rf_geometry_shadow_face(g,ids[i],work->face_vertices,work->face_capacity,&face);if(status)return status;}
        ++result.visited;
        status=rf_lightmap_shadow_occluder_image(cull,&face,image,&eligible);if(status)return status;
        if(!eligible)continue;
        ++result.eligible;
        if(cached) {
            uint32_t j;rf_geometry_corner corner;
            if(!source.corners || source.corners>work->face_capacity)return RF_RANGE;
            for(j=0;j<source.corners;j++) {
                status=rf_geometry_get_corner(g,ids[i],j,&corner);if(status)return status;
                status=rf_geometry_vertex(g,corner.vertex,work->face_vertices[j]);if(status)return status;
            }
        }
        status=rf_lightmap_shadow_pass_polygon(pass,work->face_vertices,source.corners,work->pass,
            mask,bytes,amount,&projected,&accepted);if(status)return status;
        result.projected+=projected;result.accepted+=accepted;
    }
    *out=result;return RF_OK;
}

int rf_geometry_shadow_traverse(const rf_geometry *g,const uint32_t *ids,uint32_t count,
    const rf_image *const *images,uint32_t image_count,const rf_lightmap_shadow_cull *cull,
    const rf_lightmap_shadow_pass *pass,rf_geometry_shadow_work *work,unsigned char *mask,uint32_t bytes,
    unsigned char amount,rf_geometry_shadow_result *out)
{return shadow_traverse(NULL,g,ids,count,images,image_count,cull,pass,work,mask,bytes,amount,out);}

void rf_geometry_lightmap_storage_close(rf_geometry_lightmap_storage *owner)
{
    if(!owner)return;free(owner->storage);memset(owner,0,sizeof(*owner));
}
int rf_geometry_lightmap_storage_open(rf_geometry_lightmap_storage *out,uint32_t pixels,
    uint32_t polygons,uint32_t vertices,uint32_t normals,uint32_t budget)
{
    rf_geometry_lightmap_storage value={0};uint64_t bytes;unsigned char *cursor;uint32_t i;
    if(!out || out->storage || !pixels)return RF_RANGE;
    bytes=(uint64_t)pixels*12+(uint64_t)polygons*sizeof(rf_lightmap_sample_polygon)+
        (uint64_t)vertices*sizeof(rf_lightmap_sample_vertex)+(uint64_t)normals*sizeof(rf_lightmap_normal_face);
    if(bytes>SIZE_MAX || bytes+sizeof(value)>budget)return RF_RANGE;
    cursor=calloc(1,(size_t)bytes);if(!cursor)return RF_IO;value.storage=cursor;
    /* Polygons first keeps their native pointer alignment on either target. */
    value.work.polygons=(rf_lightmap_sample_polygon *)cursor;cursor+=(size_t)polygons*sizeof(*value.work.polygons);
    value.work.vertices=(rf_lightmap_sample_vertex *)cursor;cursor+=(size_t)vertices*sizeof(*value.work.vertices);
    value.work.normals=(rf_lightmap_normal_face *)cursor;cursor+=(size_t)normals*sizeof(*value.work.normals);
    for(i=0;i<3;i++){value.channels[i]=(float *)cursor;cursor+=(size_t)pixels*4;}
    value.pixel_capacity=pixels;value.work.polygon_capacity=polygons;
    value.work.vertex_capacity=vertices;value.work.normal_capacity=normals;
    value.resident_bytes=(uint32_t)(bytes+sizeof(value));*out=value;return RF_OK;
}

void rf_geometry_shadow_storage_close(rf_geometry_shadow_storage *owner)
{
    if(!owner)return;free(owner->storage);memset(owner,0,sizeof(*owner));
}
int rf_geometry_shadow_storage_open(rf_geometry_shadow_storage *out,uint32_t polygons,uint32_t receiver_vertices,
    uint32_t face_vertices,uint32_t clip_vertices,uint32_t width,uint32_t height,uint32_t mask_count,uint32_t budget)
{
    rf_geometry_shadow_storage value={0};uint64_t stride,bytes;unsigned char *cursor;
    if(!out || out->storage || !polygons || receiver_vertices<3 || face_vertices<3 ||
       (uint64_t)face_vertices*2>clip_vertices || width<2 || height<2 || !mask_count || mask_count>=64)return RF_RANGE;
    stride=((uint64_t)width*((uint64_t)height+1)+1+3)&~(uint64_t)3;
    if(stride>UINT32_MAX)return RF_RANGE;
    bytes=(uint64_t)polygons*sizeof(rf_lightmap_uv_polygon)+(uint64_t)receiver_vertices*8+
        (uint64_t)face_vertices*12+(uint64_t)clip_vertices*60+stride*mask_count;
    if(stride>UINT32_MAX || bytes>SIZE_MAX || bytes+sizeof(value)>budget)return RF_RANGE;
    cursor=calloc(1,(size_t)bytes);if(!cursor)return RF_RANGE;value.storage=cursor;
    value.receivers.polygons=(rf_lightmap_uv_polygon *)cursor;cursor+=(size_t)polygons*sizeof(rf_lightmap_uv_polygon);
    value.receivers.vertices=(float (*)[2])cursor;cursor+=(size_t)receiver_vertices*8;
    value.receivers.polygon_capacity=polygons;value.receivers.vertex_capacity=receiver_vertices;
    value.work.face_vertices=(float (*)[3])cursor;cursor+=(size_t)face_vertices*12;value.work.face_capacity=face_vertices;
    value.pass.vertices[0]=(float (*)[3])cursor;cursor+=(size_t)clip_vertices*12;
    value.pass.vertices[1]=(float (*)[3])cursor;cursor+=(size_t)clip_vertices*12;
    value.pass.uv=(float (*)[2])cursor;cursor+=(size_t)clip_vertices*8;value.pass.capacity=clip_vertices;
    value.clip.polygons[0]=(float (*)[2])cursor;cursor+=(size_t)clip_vertices*8;
    value.clip.polygons[1]=(float (*)[2])cursor;cursor+=(size_t)clip_vertices*8;
    value.clip.distances=(float *)cursor;cursor+=(size_t)clip_vertices*4;value.clip.capacity=clip_vertices;
    value.intersection=(float (*)[2])cursor;cursor+=(size_t)clip_vertices*8;
    value.masks=cursor;value.mask_count=mask_count;value.mask_stride=(uint32_t)stride;
    memset(cursor,255,(size_t)stride*mask_count);value.resident_bytes=(uint32_t)(bytes+sizeof(value));
    *out=value;out->work.pass=&out->pass;return RF_OK;
}

int rf_geometry_shadow_storage_begin(rf_geometry_shadow_storage *owner,uint32_t width,uint32_t height,uint32_t count)
{
    uint64_t stride;
    if(!owner || !owner->storage || !owner->masks || width<2 || height<2 || !count || count>=64 || count>owner->mask_count)return RF_RANGE;
    stride=((uint64_t)width*((uint64_t)height+1)+4)&~(uint64_t)3;
    if(stride>owner->mask_stride || (uint64_t)owner->mask_stride*count>SIZE_MAX)return RF_RANGE;
    memset(owner->masks,255,(size_t)owner->mask_stride*count);return RF_OK;
}

static int shadow_source_mask(const rf_lightmap_shadow_face *cached,const rf_geometry_shadow_job *job,const rf_lightmap_shadow_source *source,
    uint32_t local,unsigned char *mask,uint32_t bytes,rf_geometry_shadow_source_result *out)
{
    rf_lightmap_shadow_samples samples;rf_geometry_shadow_source_result result={0};
    uint32_t i,width,height;int status;
    if(!job || !source || !job->mapping || !job->sample || !job->filter || !job->work ||
       !out || !mask || job->face_count>UINT32_MAX/2)return RF_RANGE;
    width=job->mapping->width;height=job->mapping->height;
    if(width<2 || height<2 || (uint64_t)width*((uint64_t)height+1)+1>bytes)return RF_RANGE;
    status=rf_lightmap_shadow_source_samples(source,local,&samples);if(status)return status;
    for(i=0;i<samples.count;i++) {
        rf_lightmap_shadow_cull cull;rf_lightmap_shadow_pass pass;rf_geometry_shadow_result faces;uint32_t facing;
        status=rf_lightmap_shadow_prepare(job->mapping,job->sample,job->mapping_index,samples.center,
            source->radius,samples.origins[i],job->filter,&cull,&pass,&facing);if(status)return status;
        ++result.passes;
        if(!facing) {
            memset(mask,0,(size_t)width*height);result.backfacing=1;*out=result;return RF_OK;
        }
        status=shadow_traverse(cached,job->geometry,job->faces,job->face_count,job->images,
            job->image_count,&cull,&pass,job->work,mask,bytes,(unsigned char)samples.amount,&faces);if(status)return status;
        result.faces.visited+=faces.visited;result.faces.eligible+=faces.eligible;
        result.faces.projected+=faces.projected;result.faces.accepted+=faces.accepted;
    }
    status=rf_lightmap_shadow_border(mask,bytes,width,height,result.faces.projected!=0);if(status)return status;
    *out=result;return RF_OK;
}

int rf_geometry_shadow_source_mask(const rf_geometry_shadow_job *job,const rf_lightmap_shadow_source *source,
    uint32_t local,unsigned char *mask,uint32_t bytes,rf_geometry_shadow_source_result *out)
{return shadow_source_mask(NULL,job,source,local,mask,bytes,out);}

int rf_geometry_shadow_source_mask_cached(const rf_geometry_shadow_job *job,const rf_lightmap_shadow_source *source,
    const rf_lightmap_shadow_face *cached,uint32_t count,uint32_t local,unsigned char *mask,uint32_t bytes,
    rf_geometry_shadow_source_result *out)
{
    if(!job || !job->geometry || !cached || count!=job->geometry->faces)return RF_RANGE;
    return shadow_source_mask(cached,job,source,local,mask,bytes,out);
}

int rf_geometry_initial_collision_filter(const rf_geometry *geometry,uint32_t index,
    uint32_t query_flags,rf_collision_face_filter *filter)
{
    rf_geometry_face face;rf_collision_face_filter value;const unsigned char *room;
    uint32_t portal;int status;
    if(!filter)return RF_RANGE;
    status=rf_geometry_get_face(geometry,index,&face);if(status)return status;
    if(face.room!=UINT32_MAX && face.room>=geometry->rooms)return RF_FORMAT;
    portal=face.portal&0xffffu;
    value.query_flags=query_flags;value.face_flags=face.flags;
    value.property_34=portal>=0x8000u?(int32_t)portal-65536:(int32_t)portal;
    value.owner_present=value.owner_kind=value.owner_state=0;
    if(face.room!=UINT32_MAX) {
        room=geometry->data+geometry->room_offsets[face.room];
        value.owner_present=1;value.owner_kind=room[34];value.owner_state=f32(room+36)>0?0:1;
    }
    *filter=value;return RF_OK;
}
void rf_geometry_collision_flat_close(rf_geometry_collision_flat *flat)
{
    if(flat) {free(flat->faces);free(flat->vertices);memset(flat,0,sizeof(*flat));}
}
int rf_geometry_collision_flat_open(const rf_geometry *g,uint32_t budget,
    rf_geometry_collision_flat *result)
{
    rf_geometry_collision_flat value={0};uint64_t corners=0,bytes;uint32_t i,at=0;
    rf_geometry_face face;int status;
    if(!g || !g->data || !result)return RF_RANGE;
    if(g->rooms)return RF_FORMAT;
    for(i=0;i<g->faces;i++) {
        status=rf_geometry_get_face(g,i,&face);if(status)return status;
        if(face.room!=UINT32_MAX)return RF_FORMAT;
        corners+=face.corners;
    }
    bytes=sizeof(value)+(uint64_t)g->faces*sizeof(*value.faces)+corners*12;
    if(bytes>budget)return RF_RANGE;
    if(g->faces) {
        value.faces=(rf_collision_face *)malloc((size_t)g->faces*sizeof(*value.faces));
        value.vertices=(float(*)[3])malloc((size_t)(corners*12));
        if(!value.faces || !value.vertices) {status=RF_RANGE;goto fail;}
    }
    for(i=0;i<g->faces;i++) {
        rf_collision_face_filter filter;
        status=rf_geometry_get_face(g,i,&face);if(status)goto fail;
        status=rf_geometry_initial_collision_filter(g,i,0,&filter);if(status)goto fail;
        status=rf_geometry_collision_face(g,i,&filter,value.vertices+at,face.corners,value.faces+i);
        if(status)goto fail;
        at+=face.corners;
    }
    value.count=g->faces;value.allocated_bytes=(uint32_t)bytes;*result=value;return RF_OK;
fail:
    rf_geometry_collision_flat_close(&value);return status;
}
int rf_geometry_room_children(const rf_geometry *geometry,uint32_t room,
    uint32_t *indices,uint32_t capacity,uint32_t *count)
{
    uint32_t i,j,total=0,at;const unsigned char *p;
    if(!geometry || !geometry->data || !count || room>=geometry->rooms)return RF_RANGE;
    p=geometry->data+geometry->room_links_offset;
    for(i=0;i<geometry->room_link_records;i++) {
        uint32_t parent=u32(p),n=u32(p+4);p+=8;
        if(parent==room) {if(n>UINT32_MAX-total)return RF_RANGE;total+=n;}
        p+=(size_t)n*4;
    }
    if(total>capacity || (total && !indices))return RF_RANGE;
    p=geometry->data+geometry->room_links_offset;at=0;
    for(i=0;i<geometry->room_link_records;i++) {
        uint32_t parent=u32(p),n=u32(p+4);p+=8;
        if(parent==room)for(j=0;j<n;j++)indices[at++]=u32(p+j*4);
        p+=(size_t)n*4;
    }
    *count=total;return RF_OK;
}
void rf_geometry_collision_movers_close(rf_geometry_collision_movers *m)
{
    uint32_t i;if(!m)return;
    for(i=0;i<m->count;i++)rf_geometry_collision_flat_close(m->owned+i);
    free(m->storage);memset(m,0,sizeof(*m));
}
int rf_geometry_collision_movers_open(const rf_geometry_movers *source,
    const uint32_t *object_ids,uint32_t budget,rf_geometry_collision_movers *result)
{
    rf_geometry_collision_movers value={0};uint64_t base,retained,peak;
    float (*vertices)[3]=NULL;uint32_t i,j;int status;
    if(!source || !result || (source->count && (!source->items || !object_ids)))return RF_RANGE;
    base=(uint64_t)source->count*(sizeof(*value.owned)+sizeof(*value.views)+sizeof(*value.uids)+sizeof(*value.poses));
    retained=peak=base+sizeof(value);if(peak>budget)return RF_RANGE;
    if(source->count) {
        value.storage=calloc(1,(size_t)base);if(!value.storage)return RF_RANGE;
        value.owned=(rf_geometry_collision_flat *)value.storage;
        value.views=(rf_collision_solid_view *)(value.owned+source->count);
        value.uids=(int32_t *)(value.views+source->count);
        value.poses=(rf_group_attached_pose *)(value.uids+source->count);
    }
    value.count=source->count;
    for(i=0;i<source->count;i++) {
        const rf_geometry_mover *m=source->items+i;const rf_geometry *g=&m->geometry;
        rf_collision_solid_view *view=value.views+i;rf_collision_bounds bounds;
        uint64_t scratch=(uint64_t)g->vertices*12;
        if(!g->data || g->rooms || !g->vertices) {status=RF_FORMAT;goto fail;}
        if(retained+scratch>budget) {status=RF_RANGE;goto fail;}
        if(retained+scratch>peak)peak=retained+scratch;
        vertices=(float(*)[3])malloc((size_t)scratch);if(!vertices) {status=RF_RANGE;goto fail;}
        for(j=0;j<g->vertices;j++) {status=rf_geometry_vertex(g,j,vertices[j]);if(status)goto fail;}
        status=rf_collision_vertex_bounds(vertices,g->vertices,&bounds);
        free(vertices);vertices=NULL;if(status)goto fail;
        status=rf_geometry_collision_flat_open(g,(uint32_t)(budget-retained+sizeof(*value.owned)),value.owned+i);
        if(status)goto fail;
        retained+=value.owned[i].allocated_bytes-sizeof(*value.owned);if(retained>peak)peak=retained;
        value.uids[i]=m->uid;view->object_id=object_ids[i];
        memcpy(view->input_origin,m->position,12);memcpy(view->output_origin,m->position,12);
        memcpy(view->input_matrix,m->orientation,36);memcpy(view->output_matrix,m->orientation,36);
        for(j=0;j<3;j++) {view->minimum[j]=m->position[j]-bounds.origin_radius;view->maximum[j]=m->position[j]+bounds.origin_radius;}
        if(!finite_words((const unsigned char *)view->minimum,30)) {status=RF_FORMAT;goto fail;}
        view->flat_faces=value.owned[i].faces;view->flat_count=value.owned[i].count;
        /* 486ee6 base pose + 49f051 physics pose; mover factory passes flags 0. */
        value.poses[i].flags=0x6000000;value.poses[i].radius=bounds.origin_radius;
        memcpy(value.poses[i].base_position,m->position,12);memcpy(value.poses[i].base_matrix,m->orientation,36);
        memcpy(value.poses[i].position,m->position,12);memcpy(value.poses[i].public_position,m->position,12);memcpy(value.poses[i].pending,m->position,12);
        memcpy(value.poses[i].input_matrix,m->orientation,36);memcpy(value.poses[i].output_matrix,m->orientation,36);memcpy(value.poses[i].pending_matrix,m->orientation,36);
        memcpy(value.poses[i].minimum,view->minimum,12);memcpy(value.poses[i].maximum,view->maximum,12);
    }
    value.allocated_bytes=(uint32_t)retained;value.peak_bytes=(uint32_t)peak;*result=value;return RF_OK;
fail:
    free(vertices);rf_geometry_collision_movers_close(&value);return status;
}
int rf_geometry_primary_rooms(const rf_geometry *geometry,uint32_t *indices,
    uint32_t capacity,uint32_t *count)
{
    uint32_t i,total=0,at=0;
    if(!geometry || !geometry->data || !count)return RF_RANGE;
    for(i=0;i<geometry->rooms;i++)if(!geometry->data[geometry->room_offsets[i]+34])total++;
    if(total>capacity || (total && !indices))return RF_RANGE;
    for(i=0;i<geometry->rooms;i++)if(!geometry->data[geometry->room_offsets[i]+34])indices[at++]=i;
    *count=total;return RF_OK;
}
int rf_geometry_collision_movers_sync(rf_geometry_collision_movers *movers)
{
    uint32_t i;
    if(!movers || (movers->count && (!movers->poses || !movers->views)))return RF_RANGE;
    for(i=0;i<movers->count;i++) {
        const rf_group_attached_pose *pose=movers->poses+i;rf_collision_solid_view *view=movers->views+i;
        memcpy(view->minimum,pose->minimum,12);memcpy(view->maximum,pose->maximum,12);
        memcpy(view->input_origin,pose->public_position,12);memcpy(view->output_origin,pose->position,12);
        memcpy(view->input_matrix,pose->input_matrix,36);memcpy(view->output_matrix,pose->output_matrix,36);
    }
    return RF_OK;
}
int rf_geometry_collision_movers_propagate(rf_geometry_collision_movers *movers,
    const rf_group_controller_view *controllers,uint32_t count,float dt,uint32_t force)
{
    uint32_t i;int status;rf_group_attached_pose test;
    if(!movers || (movers->count && (!movers->poses || !movers->views)))return RF_RANGE;
    for(i=0;i<movers->count;i++) {
        test=movers->poses[i];status=rf_group_translation_bind_pose(&test,movers->views[i].object_id,controllers,count,dt,force);if(status)return status;
    }
    for(i=0;i<movers->count;i++) {
        rf_group_attached_pose *pose=movers->poses+i;rf_collision_solid_view *view=movers->views+i;
        status=rf_group_translation_bind_pose(pose,view->object_id,controllers,count,dt,force);if(status)return status;
    }
    return rf_geometry_collision_movers_sync(movers);
}

void rf_geometry_collision_room_close(rf_geometry_collision_room *room)
{
    if(room) {rf_collision_tree_close(&room->tree);free(room->vertices);memset(room,0,sizeof(*room));}
}
/* list: this room's face indices in increasing order (NULL: scan all
 * faces). The world open buckets faces by room once; scanning every face
 * for every room cost rooms x faces reads (~5.6 s on a 424-room level). */
/* Load-time profile, set by the platform: ms in face scans, buffer
 * allocation, collision face build, tree build; rooms opened. */
uint32_t (*rf_geometry_profile_clock)(void);
uint32_t rf_geometry_world_open_ms[5];
#define GEOMETRY_LAP(n) do{if(rf_geometry_profile_clock){uint32_t now_=rf_geometry_profile_clock();rf_geometry_world_open_ms[n]+=now_-lap_;lap_=now_;}}while(0)
static int collision_room_open(const rf_geometry *geometry,uint32_t room,const uint32_t *list,uint32_t listed,
    uint32_t budget,rf_geometry_collision_room *result)
{
    rf_geometry_collision_room value={0};rf_collision_face *faces=NULL;
    uint32_t *indices=NULL,count=0,i,at=0,vertex=0,n,scan;uint64_t corners=0,base,temporary;
    rf_geometry_face face;int status;uint32_t lap_=rf_geometry_profile_clock?rf_geometry_profile_clock():0;
    if(!geometry || !geometry->data || !result || room>=geometry->rooms)return RF_RANGE;
    ++rf_geometry_world_open_ms[4];
    scan=list?listed:geometry->faces;
    for(n=0;n<scan;n++) {
        i=list?list[n]:n;
        status=rf_geometry_get_face(geometry,i,&face);if(status)return status;
        if(face.room==room) {count++;corners+=face.corners;}
    }
    GEOMETRY_LAP(0);
    base=sizeof(value)+corners*12;temporary=(uint64_t)count*(sizeof(*faces)+sizeof(*indices));
    if(base+temporary>budget)return RF_RANGE;
    value.room=room;
    for(i=0;i<3;i++) {
        value.minimum[i]=f32(geometry->data+geometry->room_offsets[room]+4+i*4);
        value.maximum[i]=f32(geometry->data+geometry->room_offsets[room]+16+i*4);
    }
    if(count) {
        value.vertices=(float(*)[3])malloc((size_t)(corners*12));
        faces=(rf_collision_face*)malloc((size_t)temporary);
        if(!value.vertices || !faces) {status=RF_IO;goto done;}
        indices=(uint32_t*)(faces+count);
    }
    GEOMETRY_LAP(1);
    for(n=0;n<scan;n++) {
        rf_collision_face_filter filter;
        i=list?list[n]:n;
        status=rf_geometry_get_face(geometry,i,&face);if(status)goto done;
        if(face.room!=room)continue;
        status=rf_geometry_initial_collision_filter(geometry,i,0,&filter);if(status)goto done;
        status=rf_geometry_collision_face(geometry,i,&filter,value.vertices+vertex,face.corners,faces+at);if(status)goto done;
        {uint32_t j;for(j=0;j<3;j++) {
            if(faces[at].minimum[j]<value.minimum[j])value.minimum[j]=faces[at].minimum[j];
            if(faces[at].maximum[j]>value.maximum[j])value.maximum[j]=faces[at].maximum[j];
        }}
        indices[at++]=i;vertex+=face.corners;
    }
    GEOMETRY_LAP(2);
    status=rf_collision_tree_open(faces,count,(uint32_t)(budget-base-temporary+sizeof(value.tree)),&value.tree);
    GEOMETRY_LAP(3);
    if(status)goto done;
    for(i=0;i<count;i++)value.tree.source_indices[i]=indices[value.tree.source_indices[i]];
    value.allocated_bytes=(uint32_t)(base+value.tree.allocated_bytes-sizeof(value.tree));
    value.peak_bytes=(uint32_t)(base+temporary+value.tree.peak_bytes-sizeof(value.tree));
 done:
    free(faces);
    if(status) {rf_geometry_collision_room_close(&value);return status;}
    *result=value;return RF_OK;
}
int rf_geometry_collision_room_open(const rf_geometry *geometry,uint32_t room,
    uint32_t budget,rf_geometry_collision_room *result)
{return collision_room_open(geometry,room,NULL,0,budget,result);}
void rf_geometry_collision_overlay_close(rf_geometry_collision_overlay *overlay)
{if(overlay){free(overlay->storage);memset(overlay,0,sizeof(*overlay));}}
int rf_geometry_collision_overlay_open(const rf_geometry_collision_world *base,
    uint32_t room,uint32_t capacity,uint32_t budget,rf_geometry_collision_overlay *out)
{
    rf_geometry_collision_overlay value={0};unsigned char *p;uint32_t i;
    uint64_t bytes;
    if(!base || !out || out->storage || !base->rooms || !base->views || room>=base->room_count || !capacity)return RF_RANGE;
    bytes=sizeof(value)+(uint64_t)base->room_count*(sizeof(*base->rooms)+sizeof(*base->views)+sizeof(*base->liquids))+(uint64_t)capacity*4;
    if(bytes>budget)return RF_RANGE;
    value.storage=malloc((size_t)bytes-sizeof(value));if(!value.storage)return RF_IO;
    value.world=*base;value.room=room;value.index_capacity=capacity;value.resident_bytes=(uint32_t)bytes;
    p=value.storage;value.world.rooms=(rf_geometry_collision_room *)p;p+=(size_t)base->room_count*sizeof(*base->rooms);
    value.world.views=(rf_collision_room_view *)p;p+=(size_t)base->room_count*sizeof(*base->views);
    value.world.liquids=(rf_collision_room_liquid_view *)p;p+=(size_t)base->room_count*sizeof(*base->liquids);
    value.source_indices=(uint32_t *)p;
    memcpy(value.world.rooms,base->rooms,base->room_count*sizeof(*base->rooms));
    memcpy(value.world.views,base->views,base->room_count*sizeof(*base->views));
    if(base->liquids)memcpy(value.world.liquids,base->liquids,base->room_count*sizeof(*base->liquids));
    else for(i=0;i<base->room_count;i++) {
        memset(value.world.liquids+i,0,sizeof(*value.world.liquids));
        value.world.liquids[i].faces=base->rooms[i].tree.faces;value.world.liquids[i].face_count=base->rooms[i].tree.face_count;
    }
    for(i=0;i<base->room_count;i++)value.world.views[i].tree=&value.world.rooms[i].tree;
    *out=value;return RF_OK;
}
int rf_geometry_collision_overlay_validate(const rf_geometry_collision_overlay *o,
    const rf_collision_tree *tree,const uint32_t *face_ids,uint32_t count)
{
    uint32_t i,j;
    if(!o || !o->storage || !tree || tree->face_count!=count || count>o->index_capacity ||
       (count && (!face_ids || !tree->source_indices || !tree->faces)) ||
       (tree->node_count && !tree->nodes) || face_ids==o->source_indices || tree->source_indices==o->source_indices)return RF_RANGE;
    for(i=0;i<count;i++)if(tree->source_indices[i]>=count || face_ids[tree->source_indices[i]]==UINT32_MAX)return RF_FORMAT;
    if(tree->node_count)for(j=0;j<3;j++)if(!isfinite(tree->nodes[0].minimum[j]) ||
        !isfinite(tree->nodes[0].maximum[j]) || tree->nodes[0].minimum[j]>tree->nodes[0].maximum[j])return RF_FORMAT;
    return RF_OK;
}
int rf_geometry_collision_overlay_bind(rf_geometry_collision_overlay *o,
    const rf_collision_tree *tree,const uint32_t *face_ids,uint32_t count)
{
    rf_geometry_collision_room *room;uint32_t i,j;int status;
    status=rf_geometry_collision_overlay_validate(o,tree,face_ids,count);if(status)return status;
    for(i=0;i<count;i++)o->source_indices[i]=face_ids[tree->source_indices[i]];
    room=o->world.rooms+o->room;room->tree=*tree;room->tree.source_indices=o->source_indices;
    o->world.liquids[o->room].faces=tree->faces;o->world.liquids[o->room].face_count=tree->face_count;
    if(tree->node_count)for(j=0;j<3;j++) {
        room->minimum[j]=o->world.views[o->room].minimum[j]=tree->nodes[0].minimum[j];
        room->maximum[j]=o->world.views[o->room].maximum[j]=tree->nodes[0].maximum[j];
        /* Global bounds stay conservative across smaller edits/resets. */
        if(room->minimum[j]<o->world.minimum[j])o->world.minimum[j]=room->minimum[j];
        if(room->maximum[j]>o->world.maximum[j])o->world.maximum[j]=room->maximum[j];
    }
    return RF_OK;
}
void rf_geometry_collision_world_close(rf_geometry_collision_world *world)
{
    uint32_t i;if(!world)return;
    for(i=0;i<world->room_count;i++)rf_geometry_collision_room_close(world->rooms+i);
    free(world->storage);memset(world,0,sizeof(*world));
}
int rf_geometry_collision_world_open(const rf_geometry *geometry,uint32_t budget,
    rf_geometry_collision_world *world)
{
    rf_geometry_collision_world value={0};uint64_t links=0,bytes,retained,peak;
    const unsigned char *p;uint32_t i,at=0,*bucket_start=NULL,*bucket_list=NULL;int status;
    if(!geometry || !geometry->data || !world)return RF_RANGE;
    p=geometry->data+geometry->room_links_offset;
    for(i=0;i<geometry->room_link_records;i++) {uint32_t n=u32(p+4);links+=n;p+=8+(size_t)n*4;}
    bytes=sizeof(value)+(uint64_t)geometry->rooms*(sizeof(*value.rooms)+sizeof(*value.views)+sizeof(*value.liquids)+5)+links*4;
    if(bytes>budget || links>UINT32_MAX)return RF_RANGE;
    if(bytes>sizeof(value)) {
        value.storage=malloc((size_t)(bytes-sizeof(value)));if(!value.storage)return RF_IO;
        memset(value.storage,0,(size_t)(bytes-sizeof(value)));
        value.rooms=(rf_geometry_collision_room*)value.storage;value.views=(rf_collision_room_view*)(value.rooms+geometry->rooms);
        value.liquids=(rf_collision_room_liquid_view *)(value.views+geometry->rooms);
        value.primary=(uint32_t*)(value.liquids+geometry->rooms);value.children=value.primary+geometry->rooms;
        value.contains_liquid=(uint8_t *)(value.children+links);
    }
    value.room_count=geometry->rooms;value.child_count=(uint32_t)links;retained=peak=bytes;
    for(i=0;i<geometry->vertices;++i) {
        float vertex[3];uint32_t axis;
        status=rf_geometry_vertex(geometry,i,vertex);if(status)goto fail;
        for(axis=0;axis<3;++axis) {
            if(!i || vertex[axis]<value.minimum[axis])value.minimum[axis]=vertex[axis];
            if(!i || vertex[axis]>value.maximum[axis])value.maximum[axis]=vertex[axis];
        }
    }
    if(geometry->vertices)for(i=0;i<3;++i) {value.minimum[i]-=.0001f;value.maximum[i]+=.0001f;}
    status=rf_geometry_primary_rooms(geometry,value.primary,geometry->rooms,&value.primary_count);if(status)goto fail;
    /* Bucket face indices by room once (counting sort keeps face order).
     * Any face read failure falls back to the per-room scan, which reports
     * the same error at the same point. */
    {
        rf_geometry_face face;uint32_t f;
        bucket_start=(uint32_t *)calloc((size_t)geometry->rooms+1,sizeof(uint32_t));
        bucket_list=geometry->faces?(uint32_t *)malloc((size_t)geometry->faces*sizeof(uint32_t)):NULL;
        if(bucket_start && (bucket_list || !geometry->faces)) {
            for(f=0;f<geometry->faces;f++) {
                if(rf_geometry_get_face(geometry,f,&face)){free(bucket_list);bucket_list=NULL;break;}
                if(face.room<geometry->rooms)bucket_start[face.room+1]++;
            }
            if(bucket_list || !geometry->faces) {
                uint32_t *cursor;
                for(f=0;f<geometry->rooms;f++)bucket_start[f+1]+=bucket_start[f];
                cursor=(uint32_t *)malloc(((size_t)geometry->rooms+1)*sizeof(uint32_t));
                if(cursor) {
                    memcpy(cursor,bucket_start,((size_t)geometry->rooms+1)*sizeof(uint32_t));
                    for(f=0;f<geometry->faces;f++){rf_geometry_get_face(geometry,f,&face);if(face.room<geometry->rooms)bucket_list[cursor[face.room]++]=f;}
                    free(cursor);
                } else {free(bucket_list);bucket_list=NULL;}
            }
        }
        if(!bucket_list && geometry->faces){free(bucket_start);bucket_start=NULL;}
        if(bucket_start){bytes=retained+((uint64_t)geometry->rooms+1+geometry->faces)*4;if(bytes>peak)peak=bytes;}
    }
    for(i=0;i<geometry->rooms;i++) {
        rf_geometry_collision_room *room=value.rooms+i;rf_collision_room_view *view=value.views+i;
        status=bucket_start?collision_room_open(geometry,i,bucket_list?bucket_list+bucket_start[i]:NULL,bucket_start[i+1]-bucket_start[i],
                (uint32_t)(budget-retained+sizeof(*room)),room):
            rf_geometry_collision_room_open(geometry,i,(uint32_t)(budget-retained+sizeof(*room)),room);if(status)goto fail;
        bytes=retained+room->peak_bytes-sizeof(*room);if(bytes>peak)peak=bytes;
        retained+=room->allocated_bytes-sizeof(*room);
        memcpy(view->minimum,room->minimum,24);view->tree=&room->tree;
        view->skip=geometry->data[geometry->room_offsets[i]+28];view->first_child=at;
        value.contains_liquid[i]=geometry->data[geometry->room_offsets[i]+32];
        value.liquids[i].faces=room->tree.faces;value.liquids[i].face_count=room->tree.face_count;
        value.liquids[i].contains_liquid=value.contains_liquid[i];
        status=rf_geometry_room_children(geometry,i,value.children+at,value.child_count-at,&view->child_count);if(status)goto fail;
        at+=view->child_count;
    }
    free(bucket_start);free(bucket_list);
    value.allocated_bytes=(uint32_t)retained;value.peak_bytes=(uint32_t)peak;*world=value;return RF_OK;
 fail:
    free(bucket_start);free(bucket_list);
    rf_geometry_collision_world_close(&value);return status;
}
int rf_geometry_collision_world_locate(const rf_geometry_collision_world *world,
    const float position[3],rf_collision_room_location *result)
{
    rf_collision_room_location value;int status;
    if(!world || !result)return RF_RANGE;
    status=rf_collision_locate_room(world->views,world->room_count,world->primary,world->primary_count,
        world->minimum,world->maximum,position,&value);if(status)return status;
    if(value.room!=UINT32_MAX) {
        const rf_collision_tree *tree;
        if(value.room>=world->room_count || !world->rooms)return RF_FORMAT;
        tree=&world->rooms[value.room].tree;
        if(value.face>=tree->face_count || !tree->source_indices)return RF_FORMAT;
        value.face=tree->source_indices[value.face];
    }
    *result=value;return RF_OK;
}

int rf_geometry_collision_world_track(const rf_geometry_collision_world *world,
    uint32_t previous_room,const float previous_position[3],const float position[3],
    uint32_t flags,uint32_t *room)
{
    rf_collision_room_location location;rf_collision_crossing crossing;int status;
    (void)flags;
    if(!world || !room || !previous_position || !position)return RF_RANGE;
    if(!finite_words((const unsigned char *)previous_position,3) ||
       !finite_words((const unsigned char *)position,3))return RF_FORMAT;
    if(previous_room!=UINT32_MAX) {
        if(previous_room>=world->room_count)return RF_RANGE;
        /* For finite binary32 coordinates, original x87 squared distance is
         * positive exactly when any coordinate differs. Comparing coordinates
         * avoids underflow on PC SSE for the smallest nonzero displacement. */
        if(previous_position[0]==position[0] && previous_position[1]==position[1] &&
           previous_position[2]==position[2]) {*room=previous_room;return RF_OK;}
        status=rf_collision_cross_rooms(world->views,world->room_count,world->primary,
            world->primary_count,UINT32_MAX,previous_position,position,&crossing);
        if(status)return status;
        if(crossing.room==UINT32_MAX) {*room=previous_room;return RF_OK;}
    }
    status=rf_geometry_collision_world_locate(world,position,&location);if(status)return status;
    *room=location.room;return RF_OK;
}

int rf_geometry_collision_world_track_emitter(void *context,uint32_t previous_room,
    const float previous_position[3],const float position[3],uint32_t flags,uint32_t *room)
{
    uint32_t result;int status;
    if(!room)return RF_RANGE;
    status=rf_geometry_collision_world_track((const rf_geometry_collision_world *)context,
        previous_room?previous_room-1:UINT32_MAX,previous_position,position,flags,&result);
    if(status)return status;
    *room=result==UINT32_MAX?0:result+1;return RF_OK;
}

int rf_geometry_corpse_surface(void *context,uint32_t descriptor,const float point[3],
    rf_corpse_surface_hit *hit,uint32_t *matched)
{
    const rf_geometry_collision_world *world=context;const rf_collision_tree *tree;
    const float delta[3]={0,-1,0};rf_collision_tree_hit found;rf_corpse_surface_hit value;
    uint32_t accepted;int status;
    if(!world || !descriptor || descriptor>world->room_count || !world->rooms || !hit || !matched)return RF_RANGE;
    tree=&world->rooms[descriptor-1].tree;
    if(tree->face_count && !tree->source_indices)return RF_RANGE;
    status=rf_collision_thin_tree(tree->nodes,tree->node_count,tree->faces,tree->face_count,
        4,point,delta,FLT_MAX,tree->stack,tree->node_capacity,&found,&accepted);if(status)return status;
    if(accepted) {
        if(found.face_index>=tree->face_count)return RF_RANGE;
        memcpy(value.point,found.hit.point,12);memcpy(value.normal,found.hit.normal,12);
        value.face=tree->source_indices[found.face_index];*hit=value;
    }
    *matched=accepted;return RF_OK;
}

int rf_geometry_collision_world_ray(const rf_geometry_collision_world *world,
    uint32_t flags,const float start[3],const float delta[3],float limit,
    rf_geometry_world_hit *result,uint32_t *matched)
{
    rf_collision_room_hit hit;uint32_t found;int status;
    if(!world || !result || !matched)return RF_RANGE;
    status=rf_collision_thin_rooms(world->views,world->room_count,world->primary,world->primary_count,
        world->children,world->child_count,flags,start,delta,limit,&hit,&found);if(status)return status;
    if(found) {
        rf_geometry_world_hit value;value.hit=hit.tree.hit;value.room=hit.room;value.hits=hit.tree.hits;
        value.face=world->rooms[hit.room].tree.source_indices[hit.tree.face_index];*result=value;
    }
    *matched=found;return RF_OK;
}

int rf_geometry_collision_world_sweep_flags(const rf_geometry_collision_world *world,
    uint32_t flags,const float start[3],const float delta[3],float radius,float limit,
    rf_geometry_world_sweep_hit *result,uint32_t *matched,uint32_t *face_flags)
{
    rf_collision_sweep_room_hit hit;uint32_t found;int status;
    if(!world || !result || !matched)return RF_RANGE;
    status=rf_collision_sweep_rooms(world->views,world->room_count,world->primary,world->primary_count,
        world->children,world->child_count,flags,start,delta,radius,limit,&hit,&found);if(status)return status;
    if(found) {
        rf_geometry_world_sweep_hit value;value.hit=hit.tree.hit;value.room=hit.room;value.hits=hit.tree.hits;value.edge=hit.tree.edge;
        value.face=world->rooms[hit.room].tree.source_indices[hit.tree.face_index];
        if(face_flags)*face_flags=world->rooms[hit.room].tree.faces[hit.tree.face_index].filter.face_flags;*result=value;
    }
    *matched=found;return RF_OK;
}

int rf_geometry_collision_world_sweep(const rf_geometry_collision_world *world,
    uint32_t flags,const float start[3],const float delta[3],float radius,float limit,
    rf_geometry_world_sweep_hit *result,uint32_t *matched)
{
    return rf_geometry_collision_world_sweep_flags(world,flags,start,delta,radius,limit,result,matched,NULL);
}

int rf_geometry_collision_world_sweep_liquid(const rf_geometry_collision_world *world,
    uint32_t flags,const float start[3],const float delta[3],float radius,float limit,
    rf_geometry_world_sweep_hit *result,uint32_t *matched,uint32_t *is_liquid)
{
    rf_collision_sweep_liquid_room_hit hit;uint32_t found;int status;
    if(!world || !result || !matched || !is_liquid)return RF_RANGE;
    status=rf_collision_sweep_rooms_liquid(world->views,world->room_count,world->primary,world->primary_count,
        world->children,world->child_count,flags,start,delta,radius,limit,world->liquids,NULL,&hit,&found);
    if(status)return status;
    if(found) {
        rf_geometry_world_sweep_hit value;value.hit=hit.room.tree.hit;value.room=hit.room.room;
        value.hits=hit.room.tree.hits;value.edge=hit.room.tree.edge;
        value.face=world->rooms[value.room].tree.source_indices[hit.room.tree.face_index];
        *result=value;*is_liquid=hit.is_liquid;
    }
    *matched=found;return RF_OK;
}

typedef struct geometry_body_context {
    rf_collision_sweep_batch batch,*validation;
    const rf_geometry_collision_world *world;const rf_geometry_collision_movers *movers;
    rf_geometry_body_metadata metadata;void *context;rf_geometry_body_hit value;
    const rf_collision_indexed_texture_backend *room_textures,*mover_textures;
} geometry_body_context;
static int geometry_body_query(void *context,const rf_collision_body_request *request,
    rf_collision_body_candidate *candidate,uint32_t *matched)
{
    geometry_body_context *c=context;rf_collision_sweep_tree_hit hit;
    const rf_collision_face *face;uint32_t found,source,room=UINT32_MAX;int status;
    if(request->solid==UINT32_MAX) {
        rf_collision_sweep_liquid_room_hit world_hit;const rf_collision_tree *tree;
        /* Original499ed0 preserves body+124 bit1000. Use the owned liquid
         * pass rather than rejecting a dry standing query with that bit set. */
        if(request->flags&0x1000u)status=rf_collision_sweep_rooms_liquid(c->world->views,c->world->room_count,
            c->world->primary,c->world->primary_count,c->world->children,c->world->child_count,
            request->flags,request->start,request->delta,request->radius,request->limit,
            c->world->liquids,c->room_textures,&world_hit,&found);
        else if(c->room_textures)status=rf_collision_sweep_rooms_textured(c->world->views,c->world->room_count,
            c->world->primary,c->world->primary_count,c->world->children,c->world->child_count,
            request->flags,request->start,request->delta,request->radius,request->limit,c->room_textures,&world_hit.room,&found);
        else status=rf_collision_sweep_rooms_batch(c->world->views,c->world->room_count,
            c->world->primary,c->world->primary_count,c->world->children,c->world->child_count,
            request->flags,request->start,request->delta,request->radius,request->limit,c->validation,&world_hit.room,&found);
        if(status)return status;if(!found){*matched=0;return RF_OK;}
        room=world_hit.room.room;if(room>=c->world->room_count)return RF_FORMAT;
        tree=&c->world->rooms[room].tree;hit=world_hit.room.tree;
        if(hit.face_index>=tree->face_count || !tree->source_indices || !tree->faces)return RF_FORMAT;
        source=tree->source_indices[hit.face_index];face=tree->faces+hit.face_index;
    } else {
        const rf_geometry_collision_flat *flat;
        if(request->solid>=c->movers->count)return RF_RANGE;
        flat=c->movers->owned+request->solid;
        if(c->mover_textures)status=rf_collision_flat_faces_textured(flat->faces,flat->count,request->flags,request->start,
            request->delta,NULL,NULL,request->radius,request->limit,c->mover_textures+request->solid,&hit,&found);
        else status=rf_collision_flat_faces(flat->faces,flat->count,request->flags,request->start,
            request->delta,NULL,NULL,request->radius,request->limit,&hit,&found);
        if(status)return status;if(!found){*matched=0;return RF_OK;}
        if(hit.face_index>=flat->count)return RF_FORMAT;
        source=hit.face_index;face=flat->faces+source;
    }
    status=c->metadata(c->context,request->solid,source,&candidate->texture,&candidate->material);
    if(status)return status;
    candidate->hit=hit.hit;candidate->face_flags=face->filter.face_flags;candidate->face_token=source;
    c->value.solid=request->solid;c->value.sphere=request->sphere;c->value.room=room;
    c->value.face=source;c->value.hits=hit.hits;c->value.edge=hit.edge;*matched=1;return RF_OK;
}
static int geometry_collision_body_sweep(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const rf_collision_body_query *body,
    rf_collision_body_mover *scratch,uint32_t capacity,rf_geometry_body_metadata metadata,
    void *context,const rf_collision_indexed_texture_backend *rooms,
    const rf_collision_indexed_texture_backend *moving,rf_geometry_body_hit *result,uint32_t *matched,rf_collision_sweep_batch *batch)
{
    geometry_body_context c;uint32_t i,found;int status;
    if(!world || !movers || !body || !metadata || !result || !matched ||
       capacity<movers->count || (movers->count && (!scratch || !movers->poses || !movers->views || !movers->owned)) ||
       (world->room_count && !world->rooms))return RF_RANGE;
    for(i=0;i<movers->count;i++) {
        const rf_group_attached_pose *pose=movers->poses+i;rf_collision_body_mover *m=scratch+i;
        memcpy(m->minimum,pose->minimum,12);memcpy(m->maximum,pose->maximum,12);
        memcpy(m->origin,pose->position,12);memcpy(m->matrix,pose->input_matrix,36);
        memcpy(m->velocity,pose->velocity,12);m->flags=pose->flags;m->object_id=movers->views[i].object_id;
    }
    /* An external immutable-world batch need not zero an unused local copy
     * (about3 KiB) on every body query. The contact accumulator remains fresh. */
    if(!batch)memset(&c.batch,0,sizeof(c.batch));
    memset(&c.value,0,sizeof(c.value));
    c.validation=batch?batch:&c.batch;c.world=world;c.movers=movers;c.metadata=metadata;c.context=context;c.room_textures=rooms;c.mover_textures=moving;
    status=rf_collision_body_sweep(body,scratch,movers->count,geometry_body_query,&c,&c.value.contact,&found);
    if(status)return status;if(found)*result=c.value;*matched=found;return RF_OK;
}
int rf_geometry_collision_body_sweep_textured(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const rf_collision_body_query *body,
    rf_collision_body_mover *scratch,uint32_t capacity,rf_geometry_body_metadata metadata,
    void *context,const rf_collision_indexed_texture_backend *rooms,
    const rf_collision_indexed_texture_backend *moving,rf_geometry_body_hit *result,uint32_t *matched)
{
    return geometry_collision_body_sweep(world,movers,body,scratch,capacity,metadata,context,
        rooms,moving,result,matched,NULL);
}
int rf_geometry_collision_body_sweep_batch(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const rf_collision_body_query *body,
    rf_collision_body_mover *scratch,uint32_t capacity,rf_geometry_body_metadata metadata,
    void *context,rf_collision_sweep_batch *batch,rf_geometry_body_hit *result,uint32_t *matched)
{
    if(!batch)return RF_RANGE;
    return geometry_collision_body_sweep(world,movers,body,scratch,capacity,metadata,context,
        NULL,NULL,result,matched,batch);
}
int rf_geometry_collision_body_sweep(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const rf_collision_body_query *body,
    rf_collision_body_mover *scratch,uint32_t capacity,rf_geometry_body_metadata metadata,
    void *context,rf_geometry_body_hit *result,uint32_t *matched)
{
    return rf_geometry_collision_body_sweep_textured(world,movers,body,scratch,capacity,metadata,
        context,NULL,NULL,result,matched);
}
int rf_geometry_collision_ray(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const float start[3],const float end[3],
    uint32_t flags,rf_collision_solid_hit *result,uint32_t *matched)
{
    rf_collision_solid_view stationary={0};rf_collision_solid_hit value;uint32_t hit;int status;
    if(!world || !movers || !matched)return RF_RANGE;
    stationary.rooms=world->views;stationary.room_count=world->room_count;
    stationary.primary=world->primary;stationary.primary_count=world->primary_count;
    stationary.children=world->children;stationary.child_count=world->child_count;
    status=rf_collision_ray_solids(movers->views,movers->count,&stationary,start,end,flags,result?&value:NULL,&hit);
    if(status)return status;
    if(hit && result) {
        if(value.solid_index==UINT32_MAX) {
            const rf_collision_tree *tree;
            if(value.room>=world->room_count)return RF_FORMAT;
            tree=&world->rooms[value.room].tree;
            if(value.face_index>=tree->face_count)return RF_FORMAT;
            value.face_index=tree->source_indices[value.face_index];
        }
        *result=value;
    }
    *matched=hit;return RF_OK;
}

typedef struct death_geometry_context {
    const rf_geometry_collision_world *world;
    const rf_geometry_collision_movers *movers;
    int status;
} death_geometry_context;
static uint32_t death_geometry_ray(void *context,const float start[3],const float end[3])
{
    death_geometry_context *c=context;uint32_t matched=0;
    if(c->status)return 1;
    c->status=rf_geometry_collision_ray(c->world,c->movers,start,end,1,NULL,&matched);
    return c->status?1:matched;
}
int rf_geometry_death_clearance(const rf_geometry_collision_world *world,
    const rf_geometry_collision_movers *movers,const rf_entity_death_clearance_state *state,
    uint32_t direction,const rf_entity_death_obstacle *actors,uint32_t count,uint32_t *allowed)
{
    death_geometry_context context={world,movers,RF_OK};uint32_t value;
    if(!world || !movers || !state || (!actors && count) || !allowed)return RF_RANGE;
    value=rf_entity_death_clearance(state,direction,actors,count,death_geometry_ray,&context);
    if(context.status)return context.status;
    *allowed=value;return RF_OK;
}
