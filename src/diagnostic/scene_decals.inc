#ifndef RF_SCENE_DECALS_INC
#define RF_SCENE_DECALS_INC
/* Marks on surfaces. RF.exe 4d5440 (limits, creation), 4d52e0 (second room),
 * 4d51e0 (removal), 4d6910 (faces), 4d76c0/4d7880 (faces cut or lost),
 * 4c54b0 (weapon marks), 466c50 (crater burn), 463210/463420 (authored),
 * 560838..5609de and 552d2f..552e57 (drawing). See include/rf/decal.h. */
#include "rf/decal.h"
#define SCENE_DECALS 128u
#define SCENE_DECAL_MARK_VERTICES 48u  /* per weapon mark; authored marks own theirs */
#define SCENE_DECAL_MARK_POLYGONS 12u
#define SCENE_DECAL_WORLD UINT32_MAX
typedef struct scene_decal_vertex {float position[3],uv[2];} scene_decal_vertex;
typedef struct scene_decal_polygon {uint32_t face;uint16_t first,count;float plane[4];} scene_decal_polygon;
typedef struct scene_decal {
    rf_decal shape;uint32_t used,image,rooms[2],mover,signature,fresh,lit,alpha,stamp; /* fresh: placed on a crater's own faces */
    float fade;scene_decal_polygon *polygons;scene_decal_vertex *vertices;uint32_t *colors,polygon_count,vertex_count;
} scene_decal;
typedef struct scene_decal_owner {
    scene_decal slots[SCENE_DECALS];uint8_t order[SCENE_DECALS];uint32_t count,authored,frame; /* order: oldest first */
    rf_geometry_portal *portals;uint32_t portal_count;rf_random_state random;
    rf_image *images;char (*names)[64];uint32_t image_count;
    scene_decal_polygon *mark_polygons;scene_decal_vertex *mark_vertices;
    const rf_geometry *geometry;const rf_lightmaps *lightmaps;
} scene_decal_owner;
static scene_decal_owner *scene_decals;
/* weapons.tbl pictures and sizes: scorch (+484), ricochet (+284), glass (+494) */
typedef struct scene_decal_weapon {char bitmap[3][64];float size[3][3];uint8_t image[3];} scene_decal_weapon;
static scene_decal_weapon scene_decal_weapons[64];
static uint32_t scene_decal_crater_image;
/* live, authored, weapon marks made, crater marks made, rebuilt, removed, polygons drawn, last status */
uint32_t rf_scene_decals[8];
/* "<x, y, z>", or fewer numbers */
static void scene_decal_vector(const char *text,float out[3])
{
    uint32_t i=0;out[0]=out[1]=out[2]=0;
    while(*text && i<3) {
        while(*text && *text!='-' && *text!='.' && !(*text>='0' && *text<='9')){if(*text=='>')return;++text;}
        if(!*text)return;
        out[i++]=scene_tracer_number(text);
        while(*text=='-' || *text=='.' || (*text>='0' && *text<='9'))++text;
    }
}
static void scene_decal_weapons_reset(void){memset(scene_decal_weapons,0,sizeof(scene_decal_weapons));}
static int scene_decal_weapon_line(int32_t weapon,const char *line,const char *value)
{
    static const char *const names[3][2]={{"$Scorch Bitmap:","$Scorch Size:"},{"+Ricochet Bitmap:","+Ricochet Size:"},
        {"$Glass Decal Bitmap:","$Glass Decal Size:"}};
    uint32_t i,n=0;
    for(i=0;i<3;i++) {
        if(!strncmp(line,names[i][0],strlen(names[i][0]))) {
            char *out=scene_decal_weapons[weapon].bitmap[i];if(*value=='"')++value;
            while(value[n] && value[n]!='"' && n<63){out[n]=value[n];++n;}
            out[n]=0;return 1;
        }
        if(!strncmp(line,names[i][1],strlen(names[i][1]))){scene_decal_vector(value,scene_decal_weapons[weapon].size[i]);return 1;}
    }
    return 0;
}
/* Image index + 1; zero for a missing picture, which leaves no mark. */
static uint32_t scene_decal_image(const char *name,rf_vpp *maps,uint32_t map_count)
{
    scene_decal_owner *o=scene_decals;uint32_t i,k;
    if(!name[0])return 0;
    for(i=0;i<o->image_count;i++)if(!strncmp(o->names[i],name,63))return i+1;
    for(k=0;k<map_count;k++) {
        rf_vpp_entry entry;rf_image *images;char (*names)[64];int status;
        if(rf_vpp_find(maps+k,name,&entry)!=RF_OK)continue;
        if(!(o->image_count&7)) {
            images=realloc(o->images,(o->image_count+8)*sizeof(*images));if(!images)return 0;
            o->images=images;names=realloc(o->names,(o->image_count+8)*sizeof(*names));if(!names)return 0;o->names=names;
        }
        memset(o->images+o->image_count,0,sizeof(*o->images));
        status=rf_image_open(o->images+o->image_count,maps+k,&entry,512*1024);rf_scene_decals[7]=(uint32_t)status;
        if(status)return 0;
        memset(o->names[o->image_count],0,64);strncpy(o->names[o->image_count],name,63);
        return ++o->image_count;
    }
    return 0;
}
static void scene_decal_remove(uint32_t slot)
{
    scene_decal_owner *o=scene_decals;scene_decal *d=o->slots+slot;uint32_t i,j;
    if(!d->used)return;
    if(d->shape.flags&RF_DECAL_LEVEL){free(d->polygons);free(d->vertices);free(d->colors);--o->authored;}
    for(i=j=0;i<o->count;i++)if(o->order[i]!=slot)o->order[j++]=o->order[i];
    o->count=j;memset(d,0,sizeof(*d));++rf_scene_decals[5];rf_scene_decals[0]=o->count;rf_scene_decals[1]=o->authored;
}
/* Weapon and crater marks go with a restored game or a new level. */
static void scene_decals_clear(void)
{
    uint32_t i;for(i=0;scene_decals && i<SCENE_DECALS;i++)
        if(scene_decals->slots[i].used && !(scene_decals->slots[i].shape.flags&RF_DECAL_LEVEL))scene_decal_remove(i);
}
static void scene_decals_close(void)
{
    uint32_t i;if(!scene_decals)return;
    for(i=0;i<SCENE_DECALS;i++)scene_decal_remove(i);
    for(i=0;i<scene_decals->image_count;i++)rf_image_close(scene_decals->images+i);
    free(scene_decals->images);free(scene_decals->names);free(scene_decals->portals);
    free(scene_decals->mark_polygons);free(scene_decals->mark_vertices);free(scene_decals);scene_decals=NULL;
}
/* The state of every tree a room's marks can lie on: a crater, a broken pane
 * or a restored wall changes it. */
static uint32_t scene_decal_signature(const rf_geometry_collision_world *w,const uint32_t rooms[2])
{
    uint32_t hash=2166136261u,r,i;
    for(r=0;r<2;r++)if(rooms[r]<w->room_count)for(i=0;i<=w->views[rooms[r]].child_count;i++) {
        const rf_collision_tree *t=&w->rooms[i?w->children[w->views[rooms[r]].first_child+i-1]:rooms[r]].tree;
        hash=(hash^(uint32_t)(uintptr_t)t->nodes)*16777619u;hash=(hash^(uint32_t)(uintptr_t)t->faces)*16777619u;
        hash=(hash^t->face_count)*16777619u;hash=(hash^t->node_count)*16777619u;
    }
    return hash;
}
typedef int (*scene_decal_visit)(void *,const rf_collision_face *,uint32_t face);
/* A room and its detail rooms, by node bounds. */
static int scene_decal_room_faces(const rf_geometry_collision_world *w,uint32_t room,const float low[3],const float high[3],
    scene_decal_visit visit,void *context)
{
    uint32_t i,stack[64];
    for(i=0;i<=w->views[room].child_count;i++) {
        const rf_collision_tree *t=&w->rooms[i?w->children[w->views[room].first_child+i-1]:room].tree;uint32_t depth=0;
        if(t->node_count)stack[depth++]=0;
        while(depth) {
            const rf_collision_node *node=t->nodes+stack[--depth];uint32_t k,f;
            for(k=0;k<3;k++)if(node->minimum[k]>high[k] || node->maximum[k]<low[k])break;
            if(k<3)continue;
            if(node->left!=UINT32_MAX && depth<64)stack[depth++]=node->left;
            if(node->right!=UINT32_MAX && depth<64)stack[depth++]=node->right;
            for(f=node->first_face;f<node->first_face+node->face_count;f++) {
                int status=visit(context,t->faces+f,t->source_indices[f]);if(status)return status;
            }
        }
    }
    return RF_OK;
}
/* 4d5da0/4d6910: both rooms. */
static int scene_decal_faces(const rf_geometry_collision_world *w,const scene_decal *d,scene_decal_visit visit,void *context)
{
    uint32_t r,i;
    if(d->mover!=SCENE_DECAL_WORLD) {
        const rf_geometry_collision_flat *flat=campaign_movers.owned+d->mover;
        for(i=0;i<flat->count;i++){int status=visit(context,flat->faces+i,i);if(status)return status;}
        return RF_OK;
    }
    for(r=0;r<2;r++)if(d->rooms[r]<w->room_count && !(r && d->rooms[1]==d->rooms[0])) {
        int status=scene_decal_room_faces(w,d->rooms[r],d->shape.minimum,d->shape.maximum,visit,context);if(status)return status;
    }
    return RF_OK;
}
typedef struct scene_decal_build {
    scene_decal *d;rf_decal placed; /* as supplied, before 4d5da0 turned it */
    uint32_t near_count,fresh,whole,seen_count,kept_count,kept_only,kept[64];float normals[3],seen[32][3];
} scene_decal_build;
static int scene_decal_near_visit(void *context,const rf_collision_face *f,uint32_t face)
{
    scene_decal_build *b=context;uint32_t i;
    (void)face;
    if(!rf_decal_near(&b->placed,f->plane,f->minimum,f->maximum,f->filter.face_flags,f->filter.property_34,f->vertices,f->count))return RF_OK;
    ++b->near_count;
    for(i=0;i<b->seen_count;i++)if(!memcmp(b->seen[i],f->plane,12))return RF_OK; /* 4d7f70 adds each normal once */
    if(b->seen_count<32)memcpy(b->seen[b->seen_count++],f->plane,12);
    for(i=0;i<3;i++)b->normals[i]+=f->plane[i];
    return RF_OK;
}
/* Cut a polygon at uv[axis]=value; keep the side at or below (sign 1) or above. */
static uint32_t scene_decal_cut(const scene_decal_vertex *in,uint32_t count,uint32_t axis,float value,float sign,scene_decal_vertex *out,uint32_t limit)
{
    uint32_t i,k,n=0;
    for(i=0;i<count;i++) {
        const scene_decal_vertex *a=in+i,*b=in+(i+1)%count;float da=(a->uv[axis]-value)*sign,db=(b->uv[axis]-value)*sign;
        if(da<=0 && n<limit)out[n++]=*a;
        if((da<0 && db>0) || (da>0 && db<0)) {
            float t=da/(da-db);if(n>=limit)break;
            for(k=0;k<3;k++)out[n].position[k]=a->position[k]+(b->position[k]-a->position[k])*t;
            for(k=0;k<2;k++)out[n].uv[k]=a->uv[k]+(b->uv[k]-a->uv[k])*t;
            out[n++].uv[axis]=value;
        }
    }
    return n>=3?n:0;
}
static int scene_decal_add_polygon(scene_decal_build *b,const rf_collision_face *f,uint32_t face,const scene_decal_vertex *v,uint32_t count)
{
    scene_decal *d=b->d;scene_decal_polygon *p;
    if(d->shape.flags&RF_DECAL_LEVEL) {
        void *next=realloc(d->polygons,(d->polygon_count+1)*sizeof(*d->polygons));if(!next)return RF_IO;d->polygons=next;
        next=realloc(d->vertices,(d->vertex_count+count)*sizeof(*d->vertices));if(!next)return RF_IO;d->vertices=next;
        next=realloc(d->colors,(d->vertex_count+count)*sizeof(*d->colors));if(!next)return RF_IO;d->colors=next;
        memset(d->colors+d->vertex_count,255,count*sizeof(*d->colors));
    } else if(d->polygon_count==SCENE_DECAL_MARK_POLYGONS || d->vertex_count+count>SCENE_DECAL_MARK_VERTICES)return RF_OK;
    p=d->polygons+d->polygon_count++;p->face=face;p->first=(uint16_t)d->vertex_count;p->count=(uint16_t)count;memcpy(p->plane,f->plane,16);
    memcpy(d->vertices+d->vertex_count,v,count*sizeof(*v));d->vertex_count+=count;return RF_OK;
}
/* Vertex lighting stands in for the lightmap, so long authored pieces are
 * split until no side passes 1.5 units. */
static int scene_decal_split(scene_decal_build *b,const rf_collision_face *f,uint32_t face,const scene_decal_vertex *v,uint32_t count,uint32_t depth)
{
    float low[2],high[2],span[2],scale[2]={b->d->shape.extent[0],b->d->shape.extent[1]};uint32_t i,k,axis;scene_decal_vertex half[32];int status;
    if(b->d->shape.flags&RF_DECAL_TILE_U)scale[0]=scale[1]/b->d->shape.tiling;
    else if(b->d->shape.flags&RF_DECAL_TILE_V)scale[1]=scale[0]/b->d->shape.tiling;
    for(k=0;k<2;k++){low[k]=high[k]=v[0].uv[k];for(i=1;i<count;i++){low[k]=fminf(low[k],v[i].uv[k]);high[k]=fmaxf(high[k],v[i].uv[k]);}span[k]=(high[k]-low[k])*scale[k];}
    axis=span[1]>span[0];
    if(depth>=6 || !(span[axis]>1.5f) || b->d->polygon_count>=256)return scene_decal_add_polygon(b,f,face,v,count);
    i=scene_decal_cut(v,count,axis,(low[axis]+high[axis])*.5f,1,half,32);
    if(i){status=scene_decal_split(b,f,face,half,i,depth+1);if(status)return status;}
    i=scene_decal_cut(v,count,axis,(low[axis]+high[axis])*.5f,-1,half,32);
    return i?scene_decal_split(b,f,face,half,i,depth+1):RF_OK;
}
static int scene_decal_face_visit(void *context,const rf_collision_face *f,uint32_t face)
{
    scene_decal_build *b=context;scene_decal *d=b->d;float points[RF_DECAL_VERTICES][3],uv[RF_DECAL_VERTICES][2];
    scene_decal_vertex v[2][32];uint32_t i,n,at=0,axis;int status;
    if(b->kept_only) { /* 4d76c0: only what is left of the faces it lay on */
        for(i=0;i<b->kept_count && b->kept[i]!=face;i++){}
        if(i==b->kept_count)return RF_OK;
    }
    /* 4d6910: once faces turned the mark, it lies on those alone. */
    if(b->near_count && !rf_decal_near(&b->placed,f->plane,f->minimum,f->maximum,f->filter.face_flags,f->filter.property_34,f->vertices,f->count))return RF_OK;
    n=rf_decal_clip(&d->shape,f->plane,f->minimum,f->maximum,f->filter.face_flags,f->filter.property_34,f->vertices,f->count,points);
    if(!n)return RF_OK;
    if(d->mover==SCENE_DECAL_WORLD && face>=scene_decals->geometry->faces)b->fresh=1;
    if(!(d->shape.flags&RF_DECAL_LEVEL)) {
        rf_decal_uv(&d->shape,(const float (*)[3])points,n,uv);
        for(i=0;i<n;i++){memcpy(v[0][i].position,points[i],12);memcpy(v[0][i].uv,uv[i],8);}
        return scene_decal_add_polygon(b,f,face,v[0],n);
    }
    /* Authored marks cover the whole face with a clamped (or, on one axis,
     * repeating) picture. A clear picture edge adds nothing past the box. */
    n=f->count;rf_decal_uv(&d->shape,f->vertices,n,uv);
    for(i=0;i<n;i++){memcpy(v[0][i].position,f->vertices[i],12);memcpy(v[0][i].uv,uv[i],8);}
    for(axis=0;axis<2;axis++)if(!(b->whole&(1u<<axis)) && !(d->shape.flags&(axis?RF_DECAL_TILE_V:RF_DECAL_TILE_U))) {
        n=scene_decal_cut(v[at],n,axis,1,1,v[at^1],32);at^=1;if(!n)return RF_OK;
        n=scene_decal_cut(v[at],n,axis,0,-1,v[at^1],32);at^=1;if(!n)return RF_OK;
    }
    if(d->shape.flags&(RF_DECAL_TILE_U|RF_DECAL_TILE_V)) {
        float high=0,cell;axis=d->shape.flags&RF_DECAL_TILE_U?0:1;
        for(i=0;i<n;i++)high=fmaxf(high,v[at][i].uv[axis]);
        for(cell=0;cell<high && cell<64;cell++) {
            scene_decal_vertex part[32],piece[32];uint32_t m=scene_decal_cut(v[at],n,axis,cell+1,1,part,32);
            if(m)m=scene_decal_cut(part,m,axis,cell,-1,piece,32);
            if(!m)continue;
            for(i=0;i<m;i++)piece[i].uv[axis]-=cell;
            status=scene_decal_split(b,f,face,piece,m,0);if(status)return status;
        }
        return RF_OK;
    }
    return scene_decal_split(b,f,face,v[at],n,0);
}
/* Bit per axis: the picture's first or last column (row) is not clear. */
static uint32_t scene_decal_solid_edges(const rf_image *image)
{
    uint32_t axis,i,result=0,color;float uv[2];
    for(axis=0;axis<2;axis++)for(i=0;i<64;i++) {
        uv[axis]=i&1?.9999f:.0001f;uv[axis^1]=((float)(i>>1)+.5f)/32.f;
        if(rf_image_sample_owned(image,uv[0],uv[1],&color) || color>>24>8u){result|=1u<<axis;break;}
    }
    return result;
}
/* place: a new mark; otherwise what a changed room leaves of an old one. */
static int scene_decal_fill(scene_stream *s,scene_decal *d,uint32_t place)
{
    scene_decal_build b={0};uint32_t i,j;int status;
    b.d=d;b.kept_only=!place && !d->fresh;
    if(b.kept_only)for(i=0;i<d->polygon_count && b.kept_count<64;i++) {
        for(j=0;j<b.kept_count && b.kept[j]!=d->polygons[i].face;j++){}
        if(j==b.kept_count)b.kept[b.kept_count++]=d->polygons[i].face;
    }
    d->polygon_count=d->vertex_count=d->lit=0;
    if(d->shape.flags&RF_DECAL_LEVEL)b.whole=scene_decal_solid_edges(scene_decals->images+d->image);
    rf_decal_prepare(&d->shape);b.placed=d->shape;
    if(place && !(d->shape.flags&RF_DECAL_ORIENTED)) {
        float turn[3];
        status=scene_decal_faces(s->collision,d,scene_decal_near_visit,&b);if(status)return status;
        status=rf_particle_cone_sample(-1,&scene_decals->random,turn);if(status)return status;
        rf_decal_orient(&d->shape,b.normals,turn);rf_decal_prepare(&d->shape);
    }
    status=scene_decal_faces(s->collision,d,scene_decal_face_visit,&b);
    if(place)d->fresh=b.fresh;
    d->signature=d->mover==SCENE_DECAL_WORLD?scene_decal_signature(s->collision,d->rooms):0;
    return status;
}
/* 4d54e4..4d5739: one room's share. Full: the oldest removable mark goes.
 * Nearly full: the oldest one not yet fading starts to. */
static void scene_decal_make_room(uint32_t room,uint32_t mover,uint32_t flags,uint32_t full,uint32_t nearly)
{
    scene_decal_owner *o=scene_decals;uint32_t pass,i,n;
    for(pass=0;pass<2;pass++) {
        uint32_t first=SCENE_DECALS;
        for(i=n=0;i<o->count;i++) {
            scene_decal *d=o->slots+o->order[i];
            if(room!=UINT32_MAX && d->rooms[0]!=room && d->rooms[1]!=room)continue;
            if(mover!=SCENE_DECAL_WORLD && d->mover!=mover)continue;
            if(flags && !(d->shape.flags&flags))continue;
            ++n;
            if(first==SCENE_DECALS && !(d->shape.flags&RF_DECAL_PERMANENT) && !(pass && d->shape.flags&RF_DECAL_FADING))first=o->order[i];
        }
        if(n<(pass?nearly:full) || first==SCENE_DECALS)continue;
        if(pass)o->slots[first].shape.flags|=RF_DECAL_FADING;else scene_decal_remove(first);
    }
}
/* 4d5440 with 4d52e0's choice of a second room through a portal. */
static int scene_decal_create(scene_stream *s,const rf_decal *shape,uint32_t image,uint32_t alpha,uint32_t mover,uint32_t room,uint32_t *result)
{
    scene_decal_owner *o=scene_decals;scene_decal *d;uint32_t i,k,slot,rooms[2]={UINT32_MAX,UINT32_MAX},fading=0;int status;
    if(result)*result=SCENE_DECALS;
    if(mover==SCENE_DECAL_WORLD) {
        rf_collision_room_location at={0};float radius,low[3],high[3];
        if(room!=UINT32_MAX)at.room=room;
        else {status=rf_geometry_collision_world_locate(s->collision,shape->position,&at);if(status)return status;}
        if(at.room>=s->collision->room_count)return RF_OK;
        rooms[0]=at.room;
        radius=fmaxf(fmaxf(shape->extent[0],shape->extent[1]),shape->extent[2])*.8660254f;
        for(k=0;k<3;k++){low[k]=shape->position[k]-radius;high[k]=shape->position[k]+radius;}
        for(i=0;i<o->portal_count && rooms[1]==UINT32_MAX;i++) {
            const rf_geometry_portal *p=o->portals+i;
            for(k=0;k<3;k++)if(low[k]>p->maximum[k] || high[k]<p->minimum[k])break;
            if(k<3)continue;
            if(p->rooms[0]==rooms[0])rooms[1]=p->rooms[1];else if(p->rooms[1]==rooms[0])rooms[1]=p->rooms[0];
        }
    }
    if(o->count==SCENE_DECALS)for(i=0;i<o->count;i++)if(!(o->slots[o->order[i]].shape.flags&RF_DECAL_PERMANENT)){scene_decal_remove(o->order[i]);break;}
    for(i=0;i<o->count;i++)fading+=(o->slots[o->order[i]].shape.flags&RF_DECAL_FADING)!=0;
    if(o->count-fading>=96)for(i=0;i<o->count;i++) {
        scene_decal *old=o->slots+o->order[i];
        if(!(old->shape.flags&(RF_DECAL_PERMANENT|RF_DECAL_FADING))){old->shape.flags|=RF_DECAL_FADING;break;}
    }
    if(mover!=SCENE_DECAL_WORLD)scene_decal_make_room(UINT32_MAX,mover,0,48,40);
    else for(k=0;k<2;k++)if(rooms[k]!=UINT32_MAX)scene_decal_make_room(rooms[k],SCENE_DECAL_WORLD,0,48,40);
    if(shape->flags&RF_DECAL_WEAPON)scene_decal_make_room(UINT32_MAX,SCENE_DECAL_WORLD,RF_DECAL_WEAPON,16,14);
    if(shape->flags&RF_DECAL_CRATER)scene_decal_make_room(UINT32_MAX,SCENE_DECAL_WORLD,RF_DECAL_CRATER,32,30);
    for(slot=0;slot<SCENE_DECALS && o->slots[slot].used;slot++){}
    if(slot==SCENE_DECALS)return RF_OK;
    d=o->slots+slot;memset(d,0,sizeof(*d));d->shape=*shape;d->image=image;d->alpha=alpha;d->mover=mover;d->rooms[0]=rooms[0];d->rooms[1]=rooms[1];
    if(!(shape->flags&RF_DECAL_LEVEL)) {
        d->polygons=o->mark_polygons+slot*SCENE_DECAL_MARK_POLYGONS;d->vertices=o->mark_vertices+slot*SCENE_DECAL_MARK_VERTICES;
    } else ++o->authored;
    d->used=1;o->order[o->count++]=(uint8_t)slot;
    status=scene_decal_fill(s,d,1);
    if(status || !d->polygon_count){scene_decal_remove(slot);return status;}
    rf_scene_decals[0]=o->count;rf_scene_decals[1]=o->authored;if(result)*result=slot;
    return RF_OK;
}
/* 4fcfa0 is rf_decal_basis. */
static void scene_decal_error(int status){if(status)rf_scene_decals[7]=(uint32_t)status;}
/* 4c54b0. kind 0 scorch or bullet hole, 1 ricochet streak along the shot,
 * 2 glass. object is the mover's creation index, or SCENE_DECAL_WORLD. */
static void scene_decal_weapon_mark(scene_stream *s,int32_t weapon,const float direction[3],const float point[3],
    const float normal[3],uint32_t object,uint32_t kind)
{
    const scene_decal_weapon *w;rf_decal shape={0};uint32_t k,slot,image;int status;
    if(!scene_decals || !s || !s->collision || weapon<0 || weapon>=64)return;
    w=scene_decal_weapons+weapon;image=w->image[kind];if(!image)return;
    memcpy(shape.extent,w->size[kind],12);shape.tiling=1;
    for(k=0;k<3;k++)shape.position[k]=point[k]+(float)((double)normal[k]*.001);
    if(object<campaign_movers.count) {
        /* 4d6b50 in the mover's own space, then the same mark, turned the
         * same way, on level faces beside it. */
        const float (*m)[3]=campaign_movers.views[object].input_matrix;const float *origin=campaign_movers.views[object].input_origin;
        rf_decal local=shape;float offset[3],facing[3];uint32_t j;
        for(k=0;k<3;k++)offset[k]=shape.position[k]-origin[k];
        for(k=0;k<3;k++){local.position[k]=facing[k]=0;for(j=0;j<3;j++){local.position[k]+=m[k][j]*offset[j];facing[k]+=m[k][j]*normal[j];}}
        local.flags=RF_DECAL_SPIN;rf_decal_basis(facing,local.basis);
        status=scene_decal_create(s,&local,image-1,255,object,UINT32_MAX,&slot);
        scene_decal_error(status);if(status || slot==SCENE_DECALS)return;
        ++rf_scene_decals[2];memcpy(shape.basis,scene_decals->slots[slot].shape.basis,36);shape.flags=RF_DECAL_WEAPON|RF_DECAL_ORIENTED;
    } else if(kind==1) {
        float back[3],side[3],length=0; /* 4fd0a0: up runs across the shot */
        side[0]=direction[1]*normal[2]-direction[2]*normal[1];side[1]=direction[2]*normal[0]-direction[0]*normal[2];side[2]=direction[0]*normal[1]-direction[1]*normal[0];
        for(k=0;k<3;k++){back[k]=-normal[k];length+=side[k]*side[k];}
        shape.flags=RF_DECAL_WEAPON|RF_DECAL_ORIENTED;
        if(length>1e-12f) {
            length=1/sqrtf(length);for(k=0;k<3;k++)shape.basis[3+k]=side[k]*length;
            memcpy(shape.basis+6,back,12);
            for(k=0;k<3;k++)shape.basis[k]=shape.basis[3+(k+1)%3]*back[(k+2)%3]-shape.basis[3+(k+2)%3]*back[(k+1)%3];
        } else rf_decal_basis(back,shape.basis);
    } else {
        shape.flags=RF_DECAL_WEAPON|RF_DECAL_SPIN;rf_decal_basis(normal,shape.basis);
    }
    status=scene_decal_create(s,&shape,image-1,255,SCENE_DECAL_WORLD,UINT32_MAX,&slot);scene_decal_error(status);
    if(!status && slot!=SCENE_DECALS && object==SCENE_DECAL_WORLD)++rf_scene_decals[2];
}
static uint32_t scene_decal_ready(int32_t weapon)
{return scene_decals && weapon>=0 && weapon<64 && scene_decal_weapons[weapon].image[0];}
/* 4c5820 on a pane that holds; weapons with flag 0x10 mark its back as well. */
static void scene_decal_glass(scene_stream *s,int32_t weapon,const float direction[3],const float point[3],const float normal[3],uint32_t flags_264)
{
    float back[3]={-normal[0],-normal[1],-normal[2]};
    scene_decal_weapon_mark(s,weapon,direction,point,normal,SCENE_DECAL_WORLD,2);
    if(flags_264&0x10u)scene_decal_weapon_mark(s,weapon,direction,point,back,SCENE_DECAL_WORLD,2);
}
static void scene_decal_contact(scene_stream *s,int32_t weapon,const rf_weapon_flight_contact *contact)
{
    static const float none[3];
    if(contact->object!=UINT32_MAX && contact->object>=campaign_movers.count)return; /* people, vehicles, props */
    scene_decal_weapon_mark(s,weapon,none,contact->hit.point,contact->hit.normal,contact->object,0);
}
/* 4c53b9: where no crater opened, the weapon's own scorch. */
static void scene_decal_blast(scene_stream *s,int32_t weapon,const rf_weapon_flight_contact *contact)
{if(!scene_explosion_carved)scene_decal_contact(s,weapon,contact);}
static void scene_decals_lightmaps(const rf_lightmaps *maps){if(scene_decals)scene_decals->lightmaps=maps;}
/* 466c7e..466d34: the burn round a crater, laid before the cut. */
static uint32_t scene_decal_crater(scene_stream *s,const float point[3],const float normal[3],float radius)
{
    rf_decal shape={0};uint32_t slot=SCENE_DECALS;int status;
    if(!scene_decals || !scene_decal_crater_image || !(radius>0))return SCENE_DECALS;
    if(normal[0]==0 && normal[1]==0 && normal[2]==0)return SCENE_DECALS;
    memcpy(shape.position,point,12);shape.extent[0]=shape.extent[1]=shape.extent[2]=2*radius+.5f;shape.tiling=1;shape.flags=RF_DECAL_CRATER;
    rf_decal_basis(normal,shape.basis);
    status=scene_decal_create(s,&shape,scene_decal_crater_image-1,255,SCENE_DECAL_WORLD,UINT32_MAX,&slot);
    scene_decal_error(status);if(slot!=SCENE_DECALS)++rf_scene_decals[3];
    return slot;
}
/* The cut was refused (radius 0) or applied smaller. The next tick keeps what
 * is left of the marked faces (4d76c0). */
static void scene_decal_crater_end(uint32_t slot,float radius)
{
    scene_decal *d;if(!scene_decals || slot>=SCENE_DECALS)return;
    d=scene_decals->slots+slot;if(!d->used || !(d->shape.flags&RF_DECAL_CRATER))return;
    if(!(radius>0)){scene_decal_remove(slot);--rf_scene_decals[3];return;}
    scene_blood_carve(d->shape.position,radius);
    d->shape.extent[0]=d->shape.extent[1]=d->shape.extent[2]=2*radius+.5f;d->signature^=1u;
}
/* 463420: the record's own room, else the first corner of its box in one. */
static int scene_decal_authored_room(scene_stream *s,const rf_level_decal *r,uint32_t *room)
{
    /* row, sign and share of the extent, added in turn */
    static const int8_t steps[8][2]={{0,0},{0,1},{1,-1},{0,-1},{2,1},{1,1},{0,1},{1,-1}};
    float p[3];uint32_t i,k;rf_collision_room_location at={0};int status;
    status=rf_geometry_collision_world_locate(s->collision,r->position,&at);if(status)return status;
    *room=at.room;if(at.room<s->collision->room_count)return RF_OK;
    for(k=0;k<3;k++)p[k]=r->position[k]-r->basis[k]*r->extent[0]*.5f+r->basis[3+k]*r->extent[1]*.5f-r->basis[6+k]*r->extent[2]*.5f;
    for(i=0;i<8;i++) {
        for(k=0;k<3;k++)p[k]+=(float)steps[i][1]*r->basis[steps[i][0]*3+k]*r->extent[steps[i][0]];
        status=rf_geometry_collision_world_locate(s->collision,p,&at);if(status)return status;
        *room=at.room;if(at.room<s->collision->room_count)return RF_OK;
    }
    return RF_OK; /* outside every room */
}
static int scene_decals_open(scene_stream *s,const rf_geometry *geometry,const rf_level *level,rf_vpp *maps,uint32_t map_count)
{
    scene_decal_owner *o;rf_level_decal_reader reader;uint32_t i,k;int status;
    scene_decals_close();memset(rf_scene_decals,0,sizeof(rf_scene_decals));
    if(!geometry || !s->collision)return RF_OK;
    o=calloc(1,sizeof(*o));if(!o)return RF_IO;scene_decals=o;
    o->geometry=geometry;o->random.value=1;
    status=rf_geometry_portals(geometry,NULL,0,&o->portal_count);if(status)goto done;
    if(o->portal_count) {
        o->portals=malloc(o->portal_count*sizeof(*o->portals));if(!o->portals){status=RF_IO;goto done;}
        status=rf_geometry_portals(geometry,o->portals,o->portal_count,&o->portal_count);if(status)goto done;
    }
    o->mark_polygons=malloc(SCENE_DECALS*SCENE_DECAL_MARK_POLYGONS*sizeof(*o->mark_polygons));
    o->mark_vertices=malloc(SCENE_DECALS*SCENE_DECAL_MARK_VERTICES*sizeof(*o->mark_vertices));
    if(!o->mark_polygons || !o->mark_vertices){status=RF_IO;goto done;}
    for(i=0;i<64;i++)for(k=0;k<3;k++) {
        uint32_t image=scene_decal_image(scene_decal_weapons[i].bitmap[k],maps,map_count);
        scene_decal_weapons[i].image[k]=(uint8_t)(image<256?image:0);
    }
    scene_decal_crater_image=scene_decal_image("blastmark02.tga",maps,map_count);
    status=rf_level_decals_begin(level,&reader);
    if(status){if(status==RF_NOT_FOUND)status=RF_OK;goto done;}
    while(reader.index<reader.count) {
        rf_level_decal *record=malloc(sizeof(*record));rf_decal shape={0};uint32_t image,room=UINT32_MAX;
        if(!record){status=RF_IO;goto done;}
        status=rf_level_decal_next(&reader,record);
        if(!status) {
            memcpy(shape.position,record->position,12);memcpy(shape.basis,record->basis,36);memcpy(shape.extent,record->extent,12);
            shape.tiling=record->tiling;shape.flags=record->flags;
            image=scene_decal_image(record->bitmap,maps,map_count);
            status=scene_decal_authored_room(s,record,&room);
            /* 4633c3: a record outside every room is left out, as is a missing picture here. */
            if(!status && image && room<s->collision->room_count && shape.extent[0]>0 && shape.extent[1]>0)
                status=scene_decal_create(s,&shape,image-1,record->alpha,SCENE_DECAL_WORLD,room,NULL);
        }
        free(record);if(status)goto done;
    }
done:
    if(status){scene_decals_close();rf_scene_decals[7]=(uint32_t)status;}
    return status==RF_IO?status:RF_OK; /* a malformed record costs the marks, not the level */
}
/* 4d51e0. A fading mark loses 255 alpha a second but its picture does not
 * dim: 560994 draws weapon marks with the texture's alpha alone. */
static int scene_decals_tick(scene_stream *s)
{
    uint32_t i;
    if(!scene_decals || !s->collision)return RF_OK;
    ++scene_decals->frame;
    for(i=0;i<SCENE_DECALS;i++) {
        scene_decal *d=scene_decals->slots+i;if(!d->used)continue;
        if(d->shape.flags&RF_DECAL_FADING) {
            d->fade+=scene_step_seconds*255.f;if(d->fade>=(float)d->alpha){scene_decal_remove(i);continue;}
        }
        if(d->mover==SCENE_DECAL_WORLD && d->signature!=scene_decal_signature(s->collision,d->rooms)) {
            int status=scene_decal_fill(s,d,0);if(status)return status;
            ++rf_scene_decals[4];if(!d->polygon_count)scene_decal_remove(i);
        }
    }
    return RF_OK;
}
static int scene_decal_triangle(scene_stream *s,rf_scene_particle_sink sink,void *context,const rf_image *image,
    const scene_decal_vertex v[3],const uint32_t colors[3],uint32_t alpha)
{
    rf_particle_billboard_vertex q[4];rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
    rf_particle_vertex_environment e={0};float du[2],dv[2],determinant,z=s->particle_camera.view.scale[2];uint32_t i,k,pass,passes=1;int status;
    for(i=0;i<4;i++){const scene_decal_vertex *p=v+(i<3?i:2);memcpy(q[i].position,p->position,12);memcpy(q[i].uv,p->uv,8);}
    status=rf_particle_world_quad(&s->particle_camera,q,&polygon);if(status || polygon.count<3)return status;
    /* 5477ff..54783a: depth is taken .025 nearer, past 20 times that distance. */
    for(k=0;k<polygon.count;k++) {
        float depth=polygon.vertices[k].camera[2],bias=.025f*z;
        if(depth>bias*20.f)polygon.vertices[k].reciprocal_z=1.f/(depth-bias);
    }
    for(k=0;k<2;k++){du[k]=v[1].uv[k]-v[0].uv[k];dv[k]=v[2].uv[k]-v[0].uv[k];}
    determinant=du[0]*dv[1]-du[1]*dv[0];
    if(colors)for(i=0;i<3;i++)for(k=0;k<3;k++)if(((colors[i]>>(k*8))&255u)>127u)passes=2;
    e.vertex_color=e.vertex_alpha=1;e.depth_scale=e.reciprocal_scale=z;e.uv_scale[0]=e.uv_scale[1]=1;
    /* The lightmap doubles the picture (54f7fb), which a vertex color cannot
     * pass 1 to do; what is over is added by a second, additive pass. */
    for(pass=0;pass<passes;pass++) {
        for(k=0;k<polygon.count;k++) {
            e.rgba=0xffffffu|alpha<<24;
            if(colors) {
                float a=polygon.vertices[k].uv[0]-v[0].uv[0],b=polygon.vertices[k].uv[1]-v[0].uv[1],t1=0,t2=0;uint32_t c;
                if(determinant!=0){t1=(a*dv[1]-b*dv[0])/determinant;t2=(b*du[0]-a*du[1])/determinant;}
                e.rgba=alpha<<24;
                for(c=0;c<3;c++) {
                    float value=(float)((colors[0]>>(c*8))&255u)*(1-t1-t2)+(float)((colors[1]>>(c*8))&255u)*t1+(float)((colors[2]>>(c*8))&255u)*t2;
                    value=value*2.f-(pass?255.f:0);value=value<0?0:value>255?255:value;e.rgba|=(uint32_t)value<<(c*8);
                }
            }
            status=rf_particle_vertex_encode(&e,polygon.vertices+k,vertices+k);if(status)return status;
        }
        status=sink(context,vertices,polygon.count,image,pass?RF_PARTICLE_GLOW_MODE:RF_PARTICLE_NORMAL_MODE);if(status)return status;
    }
    ++rf_scene_decals[6];return RF_OK;
}
static int scene_decal_draw(scene_stream *s,scene_decal *d,uint32_t index,rf_scene_particle_sink sink,void *context)
{
    const rf_image *image=scene_decals->images+d->image;const float *eye=s->particle_camera.projection.origin;
    uint32_t lit=(d->shape.flags&(RF_DECAL_LEVEL|RF_DECAL_SELF_LIT))==RF_DECAL_LEVEL,i,j,k,alpha=lit?d->alpha:255u;int status;
    /* Authored light follows the live lightmaps, a share of the marks a frame. */
    if(lit && d->colors && scene_decals->lightmaps && !(d->lit && (scene_decals->frame+index)&7u)) {
        rf_geometry_resident_lightmap_context maps={scene_decals->geometry,scene_decals->lightmaps};
        for(i=0;i<d->polygon_count;i++)for(j=0;j<d->polygons[i].count;j++)
            if(d->polygons[i].face<scene_decals->geometry->faces)
                (void)rf_geometry_corpse_resident_color(&maps,d->polygons[i].face,d->vertices[d->polygons[i].first+j].position,d->colors+d->polygons[i].first+j);
        d->lit=1;
    }
    for(i=0;i<d->polygon_count;i++) {
        const scene_decal_polygon *p=d->polygons+i;const scene_decal_vertex *v=d->vertices+p->first;scene_decal_vertex t[3];uint32_t c[3];float plane[4];
        memcpy(plane,p->plane,16);
        if(d->mover!=SCENE_DECAL_WORLD) {
            const float (*m)[3]=campaign_movers.views[d->mover].output_matrix;const float *origin=campaign_movers.views[d->mover].output_origin;
            for(k=0;k<3;k++)plane[k]=m[0][k]*p->plane[0]+m[1][k]*p->plane[1]+m[2][k]*p->plane[2];
            plane[3]=p->plane[3]-(plane[0]*origin[0]+plane[1]*origin[1]+plane[2]*origin[2]);
        }
        if(!(plane[0]*eye[0]+plane[1]*eye[1]+plane[2]*eye[2]+plane[3]>0))continue;
        for(j=2;j<p->count;j++) {
            t[0]=v[0];t[1]=v[j-1];t[2]=v[j];
            if(d->mover!=SCENE_DECAL_WORLD) {
                const float (*m)[3]=campaign_movers.views[d->mover].output_matrix;const float *origin=campaign_movers.views[d->mover].output_origin;uint32_t n;
                for(n=0;n<3;n++){float q[3];memcpy(q,t[n].position,12);for(k=0;k<3;k++)t[n].position[k]=origin[k]+m[0][k]*q[0]+m[1][k]*q[1]+m[2][k]*q[2];}
            }
            if(lit && d->colors){c[0]=d->colors[p->first];c[1]=d->colors[p->first+j-1];c[2]=d->colors[p->first+j];}
            status=scene_decal_triangle(s,sink,context,image,t,lit && d->colors?c:NULL,alpha);if(status)return status;
        }
    }
    return RF_OK;
}
/* room: a visible room; UINT32_MAX draws the marks on movers. */
static int scene_decals_draw(scene_stream *s,uint32_t room,uint32_t stamp,rf_scene_particle_sink sink,void *context)
{
    uint32_t i;int status;
    if(!scene_decals || !sink || !s->collision)return RF_OK;
    for(i=0;i<scene_decals->count;i++) {
        scene_decal *d=scene_decals->slots+scene_decals->order[i];
        if(room==UINT32_MAX?d->mover==SCENE_DECAL_WORLD || d->mover>=campaign_movers.count:
            d->mover!=SCENE_DECAL_WORLD || (d->rooms[0]!=room && d->rooms[1]!=room) || d->stamp==stamp)continue;
        d->stamp=stamp;status=scene_decal_draw(s,d,i,sink,context);if(status)return status;
    }
    return RF_OK;
}
#endif
