/* Light on props and items. Original 48b1d0/48b0e0 give each one a colour
 * per vertex when the level starts (504000): the level's lights around it and
 * the ambient light, doubled, and never under what its material gives off. */
uint32_t rf_scene_prop_lights[4]; /* placements lit, corners, bytes, placements left out */
/* The colours sit beside the GPU's vertices; past this a prop is lit as a
 * whole by scene_model_light instead. */
#define SCENE_PROP_LIGHT_BUDGET (1024u*1024u)
static rf_scene_prop_light_memory prop_light_memory;
void rf_scene_set_prop_light_memory(rf_scene_prop_light_memory memory){prop_light_memory=memory;}
static struct {uint32_t *corners,*first,clutter,count,built;} scene_prop_lights; /* first: clutter, then pickups */
static void *scene_prop_light_allocate(void *old,uint32_t bytes)
{
    if(prop_light_memory)return prop_light_memory(old,bytes);
    if(old)free(old);return bytes?malloc(bytes):NULL;
}
static void scene_prop_lights_close(void)
{
    if(scene_prop_lights.corners)(void)scene_prop_light_allocate(scene_prop_lights.corners,0);
    free(scene_prop_lights.first);memset(&scene_prop_lights,0,sizeof(scene_prop_lights));
}
static uint32_t scene_prop_light_corners(const rf_static_render_resource *r)
{
    uint32_t part,batch,count=0;
    for(part=0;part<r->part_count;part++) {
        uint32_t lod=r->parts[part].first_lod;if(lod>=r->lod_count)return 0;
        for(batch=0;batch<r->lods[lod].geometry.batch_count;batch++)count+=r->lods[lod].geometry.batches[batch].triangles*3;
    }
    return count;
}
/* 5041da..504243: a material under full glow shares the lowest glow of the
 * materials with its picture. */
static uint8_t scene_prop_light_glow(const rf_static_render_resource *r,uint32_t material)
{
    float glow,other;uint32_t i;
    if(material>=r->material_count || !r->materials)return 0;
    memcpy(&glow,r->materials[material]+32,4);
    for(i=0;i<r->material_count;i++) {
        if(!(glow<1))break;
        if(memcmp(r->materials[i],r->materials[material],32))continue;
        memcpy(&other,r->materials[i]+32,4);if(other<glow)glow=other;
    }
    return (uint8_t)(int32_t)(255.f*(glow>0?glow<1?glow:1:0));
}
static int scene_prop_light_fill(const scene_stream *s,const rf_static_render_resource *r,const float position[3],const float basis[9],uint32_t *out)
{
    uint32_t ids[64],count,part,batch,i,j,k,status;rf_vfx_light_source lights[64];float ambient[3];static uint32_t shade[4096];
    for(k=0;k<3;k++){ambient[k]=s->light_directional==1?1.f:s->light_ambient[k];ambient[k]=ambient[k]<0?0:ambient[k]>1?1:ambient[k];}
    for(part=0;part<r->part_count;part++) {
        const rf_model_part_metadata *p=r->parts+part;const rf_model_geometry *g=&r->lods[p->first_lod].geometry;float center[3];
        for(k=0;k<3;k++)center[k]=position[k]+p->offset[0]*basis[k]+p->offset[1]*basis[3+k]+p->offset[2]*basis[6+k];
        count=0;
        if(s->lights && s->lights->count) {
            status=rf_vfx_lights_sphere(s->lights->pool.sources,s->lights->count,center,p->radius,0,1,ids,64,&count);
            if(status)return (int)status;
        }
        for(i=0;i<count;i++){status=rf_vfx_light_transform(&s->lights->pool.sources[ids[i]].source,position,basis,lights+i);if(status)return (int)status;}
        for(batch=0;batch<g->batch_count;batch++) {
            const rf_model_draw_batch *b=g->batches+batch;uint8_t glow=scene_prop_light_glow(r,b->material);
            if(b->vertices>4096)return RF_RANGE;
            for(i=0;i<b->vertices;i++) {
                const rf_model_vertex *v=g->vertices+b->first_vertex+i;uint8_t rgb[3];
                status=rf_vfx_lighting(v->position,v->normal,ambient,.25f,lights,count,rgb);if(status)return (int)status; /* 5a38e0 */
                for(k=0;k<3;k++)if(rgb[k]<glow)rgb[k]=glow;
                shade[i]=0xff000000u|(uint32_t)rgb[0]<<16|(uint32_t)rgb[1]<<8|rgb[2];
            }
            for(i=0;i<b->triangles;i++)for(j=0;j<3;j++) {
                uint32_t index=g->triangles[b->first_triangle+i].indices[j];
                if(index>=b->vertices)return RF_FORMAT;*out++=shade[index];
            }
        }
    }
    return RF_OK;
}
static const rf_static_render_resource *scene_prop_light_placed(const scene_stream *s,uint32_t i,const float **position,const float **basis)
{
    if(i<campaign_clutter_records.count) {
        uint32_t model=campaign_clutter_model_slots[i];const rf_clutter_base_owner *owner=campaign_clutter_bodies[i];
        if(model>=campaign_clutter_model_count || !owner || (owner->state.flags&2))return NULL;
        *position=owner->state.position;*basis=owner->matrix;return &campaign_clutter_models[model].resource;
    }
    i-=campaign_clutter_records.count;
    {
        const rf_level_item *item=s->pickups.items+i;int kind=pickup_class(item->class_name);uint32_t model;
        *position=item->position;*basis=(const float *)item->orientation;
        if(kind>0)return s->pickup_resources?&s->pickup_resources[kind-1].model:NULL;
        model=!kind && campaign_pistol_id>=0 && campaign_pistol_id<64?campaign_weapon_models.weapons[campaign_pistol_id].model:0;
        return model && model<=campaign_weapon_models.count?&campaign_weapon_models.items[model-1].render:NULL;
    }
}
static void scene_prop_lights_build(const scene_stream *s)
{
    uint32_t i,total=0,count=campaign_clutter_records.count+s->pickups.count,at=0;const float *position,*basis;const rf_static_render_resource *r;
    scene_prop_lights_close();scene_prop_lights.built=1;memset(rf_scene_prop_lights,0,sizeof(rf_scene_prop_lights));
    if(!count || !campaign_clutter_bodies || !campaign_clutter_model_slots)return;
    scene_prop_lights.first=malloc(count*sizeof(uint32_t));if(!scene_prop_lights.first)return;
    memset(scene_prop_lights.first,0xff,count*sizeof(uint32_t));
    for(i=0;i<count;i++)if((r=scene_prop_light_placed(s,i,&position,&basis))!=NULL) {
        uint32_t corners=scene_prop_light_corners(r);
        if(corners && corners<=SCENE_PROP_LIGHT_BUDGET/4-total){scene_prop_lights.first[i]=total;total+=corners;}else ++rf_scene_prop_lights[3];
    }
    if(!total)return;
    scene_prop_lights.corners=scene_prop_light_allocate(NULL,total*4);
    if(!scene_prop_lights.corners)return;
    scene_prop_lights.clutter=campaign_clutter_records.count;scene_prop_lights.count=count;
    for(i=0;i<count;i++)if(scene_prop_lights.first[i]!=UINT32_MAX && (r=scene_prop_light_placed(s,i,&position,&basis))!=NULL) {
        at=scene_prop_lights.first[i];
        if(scene_prop_light_fill(s,r,position,basis,scene_prop_lights.corners+at)){scene_prop_lights.first[i]=UINT32_MAX;++rf_scene_prop_lights[3];continue;}
        ++rf_scene_prop_lights[0];rf_scene_prop_lights[1]+=scene_prop_light_corners(r);
    }
    rf_scene_prop_lights[2]=total*4;
}
/* The corners of a placement's first batch, or NULL. */
static const uint32_t *scene_prop_light_clutter(uint32_t placement)
{
    return scene_prop_lights.corners && placement<scene_prop_lights.clutter && scene_prop_lights.first[placement]!=UINT32_MAX?
        scene_prop_lights.corners+scene_prop_lights.first[placement]:NULL;
}
static const uint32_t *scene_prop_light_pickup(uint32_t item)
{
    return scene_prop_lights.corners && item<scene_prop_lights.count-scene_prop_lights.clutter &&
        scene_prop_lights.first[scene_prop_lights.clutter+item]!=UINT32_MAX?
        scene_prop_lights.corners+scene_prop_lights.first[scene_prop_lights.clutter+item]:NULL;
}
/* The same colours by vertex, for batches the GPU copy cannot take. */
static const uint8_t (*scene_prop_light_vertices(const rf_model_geometry *g,uint32_t batch,const uint32_t *corners))[3]
{
    static uint8_t colors[4096][3];const rf_model_draw_batch *b=g->batches+batch;uint32_t i,j;
    if(!corners || b->vertices>4096)return NULL;
    memset(colors,255,b->vertices*3);
    for(i=0;i<b->triangles;i++)for(j=0;j<3;j++) {
        uint32_t index=g->triangles[b->first_triangle+i].indices[j],color=corners[i*3+j];if(index>=b->vertices)return NULL;
        colors[index][0]=(uint8_t)(color>>16);colors[index][1]=(uint8_t)(color>>8);colors[index][2]=(uint8_t)color;
    }
    return (const uint8_t (*)[3])colors;
}
