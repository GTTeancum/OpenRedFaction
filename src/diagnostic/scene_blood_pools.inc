#ifndef RF_SCENE_BLOOD_POOLS_INCLUDED
#define RF_SCENE_BLOOD_POOLS_INCLUDED
/* Blood that spreads under a body. A round of damage kind 1 or 2 that kills a
 * character of flesh by the head or the chest marks it (4c624d); when its body
 * comes to rest a pool grows from the eyes (.25 wide in 5 s) or the spine (.5
 * in 8 s) onto the floor below (42dc00). Eight pools, the oldest reused; a
 * crater takes the pools within twice its radius (42e560). */
static rf_corpse_surface_pool scene_blood_pools;
static rf_corpse_surface_effect scene_blood_slots[RF_CORPSE_SURFACE_CAPACITY];
static uint32_t scene_blood_image; /* index+1 in the decal pictures */
uint32_t rf_scene_blood_pools[5]; /* fatal marks, pools, drawn, removed, last status */
static void scene_blood_open(rf_vpp *maps,uint32_t map_count)
{
    memset(rf_scene_blood_pools,0,sizeof(rf_scene_blood_pools));scene_blood_image=0;
    (void)rf_corpse_surface_reset(&scene_blood_pools,scene_blood_slots);
    if(scene_decals)scene_blood_image=scene_decal_image("somenewblood_A.tga",maps,map_count);
}
static void scene_blood_tick(void){(void)rf_corpse_surface_tick(&scene_blood_pools,scene_step_seconds);} /* 42e190 */
static void scene_blood_hit(uint32_t slot,int32_t kind,uint32_t region)
{
    campaign_npc_body *o;uint32_t mark=region==2?0x8000000u:region==1?0x10000000u:0;
    if(slot>=campaign_npc_body_count || !mark || (kind!=1 && kind!=2))return;
    o=campaign_npc_bodies+slot;if(o->damage.effects.health>0 || o->collision_material!=3)return;
    o->view.flags_810|=mark;o->damage.effects.flags_810|=mark;++rf_scene_blood_pools[0];
}
static int scene_blood_color(void *context,uint32_t face,const float point[3],uint32_t *color)
{
    /* Floors cut by GeoMod have no saved lightmap: plain, like a face without one. */
    scene_corpse_surface_context *c=context;*color=0xffffffffu;
    if(c->lightmaps.maps && face<c->lightmaps.geometry->faces && rf_geometry_corpse_resident_color(&c->lightmaps,face,point,color))*color=0xffffffffu;
    return RF_OK;
}
static void scene_blood_corpse(uint32_t model,const float position[3],const float basis[9],uint32_t flags)
{
    scene_stream *s=scene_actor_collision_owner;rf_corpse_surface_source source={0};rf_collision_room_location at={0};int status;
    const rf_corpse_surface_effect *first=scene_blood_pools.active;
    if(!(flags&0x18000000u) || !s || !s->collision || !scene_blood_image || !scene_blood_pools.capacity)return;
    status=rf_geometry_collision_world_locate(s->collision,position,&at);
    if(!status && at.room<s->collision->room_count) {
        scene_corpse_surface_context context={(rf_geometry_collision_world *)s->collision,{s->geometry,scene_decals?scene_decals->lightmaps:NULL},RF_OK};
        rf_corpse_surface_backend backend={scene_corpse_surface_metadata,scene_corpse_surface_lookup,
            scene_corpse_surface_place,scene_corpse_surface_query,scene_blood_color,&context};
        source.descriptor=at.room+1;source.model=model;memcpy(source.position,position,12);memcpy(source.basis,basis,36);
        status=rf_corpse_source_effects(&scene_blood_pools,&source,&flags,1,&backend);if(!status)status=context.status;
    }
    rf_scene_blood_pools[4]=(uint32_t)status;rf_scene_blood_pools[1]+=scene_blood_pools.active && (!first || scene_blood_pools.active->previous!=first);
}
static void scene_blood_carve(const float point[3],float radius)
{
    rf_corpse_surface_effect *e=scene_blood_pools.active,*next;uint32_t i,n=0;float limit=4*radius*radius;
    if(!e || !(radius>0))return;
    do{++n;e=e->next;}while(e!=scene_blood_pools.active);
    for(i=0;i<n;i++,e=next) {
        float d=0;uint32_t k;next=e->next;
        for(k=0;k<3;k++)d+=(e->position[k]-point[k])*(e->position[k]-point[k]);
        if(!(d<limit))continue;
        if(e->next==e)scene_blood_pools.active=NULL;
        else {e->previous->next=e->next;e->next->previous=e->previous;if(scene_blood_pools.active==e)scene_blood_pools.active=e->next;}
        if(!scene_blood_pools.free)scene_blood_pools.free=e->next=e->previous=e;
        else {e->next=scene_blood_pools.free;e->previous=scene_blood_pools.free->previous;e->previous->next=e;scene_blood_pools.free->previous=e;}
        ++rf_scene_blood_pools[3];
    }
}
static int scene_blood_draw(scene_stream *s,uint32_t room,rf_scene_particle_sink sink,void *context)
{
    rf_corpse_surface_effect *e=scene_blood_pools.active;rf_particle_vertex_environment env={0};int status;
    if(!e || !scene_decals || !scene_blood_image || scene_blood_image>scene_decals->image_count)return RF_OK;
    env.vertex_color=env.vertex_alpha=1;env.depth_scale=env.reciprocal_scale=s->particle_camera.view.scale[2];env.uv_scale[0]=env.uv_scale[1]=1;
    do {
        if(e->descriptor==room+1) {
            status=rf_corpse_surface_draw(e,&s->particle_camera,&env,scene_decals->images+scene_blood_image-1,RF_PARTICLE_NORMAL_MODE,sink,context);
            if(status)return status;++rf_scene_blood_pools[2];
        }
        e=e->next;
    } while(e!=scene_blood_pools.active);
    return RF_OK;
}
#endif
