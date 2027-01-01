#ifndef RF_SCENE_VCLIPS_INC
#define RF_SCENE_VCLIPS_INC
/* Any clip of vclip.tbl, played where the game names it. RF.exe 4c16e0:
 *   4c178a  its "$FoleySound", when the caller wants it heard;
 *   4c17bb  its "$VFxFilename", once, turned to the direction given (4fcea0);
 *   4c18bc  its "$VbmFilename" as one particle, 2 x scale wide, for the length
 *           of the animation, unless it lies on the liquid surface (flag 1);
 *   4c1a02  its "$ExplosionName" when flagged code_explode (48e640);
 *   4c1a97  its own particles (rf_vclip_particle).
 * Users so far: splashes (412b60, 427573, 4c4e30, 491a0d, 495880) and the
 * explosions of destroyed props (40ff54). WaterRipple01.vfx stays with the
 * port's own ripple (scene_ripple_start). */
enum {SCENE_CLIPS=24,SCENE_CLIP_VFX_PLAYS=12,SCENE_CLIP_BUDGET=384*1024,SCENE_CLIP_TAG=0x58000000,SCENE_WATER_ACTORS=512};
enum {SCENE_SPLASH_SMALL,SCENE_SPLASH_MEDIUM,SCENE_SPLASH_LARGE,SCENE_SPLASH_HUGE,SCENE_SPLASH_BULLET};
typedef struct scene_clip {
    int32_t index;rf_vclip_definition definition;rf_particle_animation sprite,particle;uint32_t explodes,ripple;
    scene_rocket_visual *vfx;float vfx_frames;
} scene_clip;
static struct {
    scene_clip *items;uint32_t count,bytes;rf_random_state random;
    struct {uint32_t clip,active;float position[3],basis[9],age;} plays[SCENE_CLIP_VFX_PLAYS];
    int32_t splash[5];uint32_t frame;rf_particle_animation bubble,shard,smoke; /* 4c9320, 40ffc0, 4a9ae2 */
} scene_vclips;
/* clips, bytes, skipped parts, plays, sprites, particles, vfx plays, explosions, sounds, last status */
uint32_t rf_scene_vclips[10];
static void scene_vclips_reset(scene_stream *);
static void scene_clip_vfx_close(scene_rocket_visual **visual)
{
    scene_rocket_visual *v=*visual;if(!v)return;
    if(v->materials)rf_vfx_asset_materials_close(&v->materials);
    if(v->geometry)rf_vfx_geometry_asset_close(&v->geometry);
    free(v);*visual=NULL;
}
static void scene_vclips_close(void)
{
    uint32_t i;
    for(i=0;i<scene_vclips.count;i++) {
        rf_particle_animation_close(&scene_vclips.items[i].sprite);rf_particle_animation_close(&scene_vclips.items[i].particle);
        scene_clip_vfx_close(&scene_vclips.items[i].vfx);
    }
    rf_particle_animation_close(&scene_vclips.bubble);rf_particle_animation_close(&scene_vclips.shard);rf_particle_animation_close(&scene_vclips.smoke);free(scene_vclips.items);memset(&scene_vclips,0,sizeof(scene_vclips));memset(scene_vclips.splash,-1,sizeof(scene_vclips.splash));
}
static void scene_clip_image(rf_particle_animation *image,const char *name,rf_vpp *maps,uint32_t map_count)
{
    uint32_t left=SCENE_CLIP_BUDGET-scene_vclips.bytes;int status;
    if(!name[0])return;
    {rf_particle_definition named={0};memcpy(named.bitmap,name,strnlen(name,sizeof(named.bitmap)-1));
     status=rf_particle_animation_open(image,&named,maps,map_count,left);}
    if(status){memset(image,0,sizeof(*image));++rf_scene_vclips[2];rf_scene_vclips[9]=(uint32_t)status;}
    else scene_vclips.bytes+=image->resident_bytes;
}
/* The textures of a VFX join the scene's, as the tracer's do. */
static void scene_clip_vfx_open(const char *name,scene_rocket_visual **visual,float *frames,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    scene_rocket_visual *v;uint32_t i,n=0;rf_material *grown;int ok=1;
    v=calloc(1,sizeof(*v));if(!v)return;
    if(rf_vfx_geometry_asset_open(meshes,name,96*1024,&v->geometry) ||
       rf_vfx_asset_materials_open(v->geometry,maps,map_count,128*1024,&v->materials))ok=0;
    if(ok) {
        n=v->materials->textures.texture_count;
        for(i=0;i<v->geometry->count;i++) {
            const rf_vfx_mesh_timing *timing=&v->geometry->meshes[i]->prefix.timing;
            if(v->geometry->meshes[i]->prefix.faces>128)ok=0;
            if((timing->end-timing->start)*15>*frames)*frames=(timing->end-timing->start)*15;
        }
        for(i=0;i<n;i++)if(v->materials->textures.textures[i].animation.count!=1)ok=0;
        if(!(*frames>0) || materials->count+n>RF_CAMPAIGN_TEXTURE_SLOTS-8u)ok=0;
    }
    grown=ok?realloc(materials->items,(materials->count+n+1u)*sizeof(*grown)):NULL;
    if(!grown){scene_clip_vfx_close(&v);++rf_scene_vclips[2];return;}
    materials->items=grown;v->base=materials->count;
    for(i=0;i<n;i++) {
        rf_image *image=v->materials->textures.textures[i].animation.images;
        grown[materials->count]=(rf_material){*image,RF_OK,v->materials->textures.textures[i].animation.archive_index};
        materials->allocated_bytes+=sizeof(*grown)+image->bytes;memset(image,0,sizeof(*image));++materials->count;++materials->loaded;
    }
    *visual=v;
}
/* The slot of a loaded clip, or -1. */
static int32_t scene_clip_find(int32_t index)
{uint32_t i;for(i=0;index>=0 && i<scene_vclips.count;i++)if(scene_vclips.items[i].index==index)return (int32_t)i;return -1;}
static int32_t scene_clip_open(const char *name,rf_vpp *tables,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    int32_t index=rf_vclip_name_lookup(campaign_clutter_catalogs.names.vclips,name),known=scene_clip_find(index);scene_clip *c;int status;
    if(index<0 || known>=0)return known;
    if(scene_vclips.count==SCENE_CLIPS){++rf_scene_vclips[2];return -1;}
    c=scene_vclips.items+scene_vclips.count;memset(c,0,sizeof(*c));
    status=rf_vclip_definition_load(tables,name,65536,&c->definition);
    if(status){++rf_scene_vclips[2];rf_scene_vclips[9]=(uint32_t)status;return -1;}
    c->index=index;++scene_vclips.count;++rf_scene_vclips[0];
    if(!(c->definition.flags&1u))scene_clip_image(&c->sprite,c->definition.vbm,maps,map_count);
    if(c->definition.has_particle && c->definition.particle_count>0)scene_clip_image(&c->particle,c->definition.particle.bitmap,maps,map_count);
    if(c->definition.vfx[0]) {
        if(scene_piece_same(c->definition.vfx,"WaterRipple01.vfx"))c->ripple=1;
        else scene_clip_vfx_open(c->definition.vfx,&c->vfx,&c->vfx_frames,meshes,maps,map_count,materials);
    }
    rf_scene_vclips[1]=scene_vclips.bytes;return (int32_t)scene_vclips.count-1;
}
/* After the explosions the level's own events name, which have the first claim
 * on their shared memory. */
static void scene_vclips_explosions_open(rf_vpp *tables,rf_vpp *maps,uint32_t map_count)
{
    uint32_t i;int status;
    for(i=0;i<scene_vclips.count;i++) {
        scene_clip *c=scene_vclips.items+i;
        if(!(c->definition.flags&8u) || !c->definition.explosion[0])continue;
        status=scene_script_explode_effects_open(tables,maps,map_count,(uint32_t)c->index,campaign_clutter_catalogs.names.vclips[c->index]);
        if(status){++rf_scene_vclips[2];rf_scene_vclips[9]=(uint32_t)status;}else c->explodes=1;
    }
}
/* The splashes, and the explosions of this level's props but the two that
 * scene_clutter_break_resources.inc already has. */
static void scene_vclips_open(const char *tables_path,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    static const char *const splashes[5]={"water_splash_small","water_splash_medium","water_splash_large","water_splash_huge","bullet_splash"};
    rf_vpp tables={0};uint32_t i;
    scene_vclips_close();memset(rf_scene_vclips,0,sizeof(rf_scene_vclips));scene_vclips.random.value=1;
    if(!tables_path || rf_vpp_open(&tables,tables_path))return;
    scene_vclips.items=calloc(SCENE_CLIPS,sizeof(*scene_vclips.items));
    if(scene_vclips.items) {
        for(i=0;i<5;i++)scene_vclips.splash[i]=scene_clip_open(splashes[i],&tables,meshes,maps,map_count,materials);
        scene_clip_image(&scene_vclips.bubble,"bubble01_A.tga",maps,map_count);
        for(i=0;campaign_clutter_bodies && i<campaign_clutter_records.count;i++) {
            uint32_t cls;int32_t clip;
            if(!campaign_clutter_bodies[i] && scene_prop_remains_model(i)==UINT32_MAX)continue;
            cls=scene_prop_class(campaign_clutter_records.items[i].class_name);if(cls==UINT32_MAX)continue;
            if((campaign_clutter_classes.items[cls].flags&0x10u) && !scene_vclips.shard.count)scene_clip_image(&scene_vclips.shard,"glasshard_A.tga",maps,map_count);
            clip=campaign_clutter_classes.items[cls].explosion;
            if(clip<0 || clip>=64 || !campaign_clutter_damage_profiles || campaign_clutter_damage_profiles[cls].break_effect || scene_clutter_break_foley_groups[clip])continue;
            (void)scene_clip_open(campaign_clutter_catalogs.names.vclips[clip],&tables,meshes,maps,map_count,materials);
        }
    }
    rf_vpp_close(&tables);
}
static const rf_particle_animation *scene_steam_image(void);
static const rf_particle_animation *scene_vclips_image(uint32_t tag)
{
    const rf_particle_animation *a;
    if(tag==SCENE_CLIPS*2+1)return scene_steam_image();
    if(tag==SCENE_CLIPS*2+2)return scene_vclips.shard.count?&scene_vclips.shard:NULL;
    if(tag==SCENE_CLIPS*2+3)return scene_vclips.smoke.count?&scene_vclips.smoke:NULL;
    if(tag==SCENE_CLIPS*2)return scene_vclips.bubble.count?&scene_vclips.bubble:NULL;
    if((tag>>1)>=scene_vclips.count)return NULL;
    a=tag&1u?&scene_vclips.items[tag>>1].particle:&scene_vclips.items[tag>>1].sprite;return a->count?a:NULL;
}
/* 4c16e0. direction NULL: as authored, a VFX upright, an explosion upwards. */
static int scene_clip_play(scene_stream *s,int32_t slot,const float position[3],const float *direction,float scale,uint32_t sound,uint32_t frame)
{
    static const float upward[3]={0,1,0};scene_clip *c;rf_collision_room_location room;rf_particle_spawn p;uint32_t i,n,id;int status;
    if(slot<0 || (uint32_t)slot>=scene_vclips.count || !(scale>0) || !isfinite(scale) || !s || !s->collision)return RF_OK;
    c=scene_vclips.items+slot;status=rf_geometry_collision_world_locate(s->collision,position,&room);if(status)return status;
    if(room.room==UINT32_MAX)return RF_OK; /* 4c1730 */
    ++rf_scene_vclips[3];
    if(sound && c->definition.has_foley){combat_sound(c->definition.foley,position);++rf_scene_vclips[8];}
    if(c->ripple)scene_ripple_start(s,position,frame,0);
    if(c->vfx)for(i=0;i<SCENE_CLIP_VFX_PLAYS;i++)if(!scene_vclips.plays[i].active) {
        float *b=scene_vclips.plays[i].basis;static const float whole[9]={1,0,0,0,1,0,0,0,1};
        scene_vclips.plays[i].clip=(uint32_t)slot;scene_vclips.plays[i].active=1;scene_vclips.plays[i].age=0;memcpy(scene_vclips.plays[i].position,position,12);
        memcpy(b,whole,36);
        if(direction){float m[3][3];if(!rf_entity_navigation_basis(direction,m))memcpy(b,m,36);}
        ++rf_scene_vclips[6];break;
    }
    if(!s->particles.state)return RF_OK;
    if(c->sprite.count) {
        memset(&p,0,sizeof(p));memcpy(p.position,position,12);p.radius=(float)((double)scale+scale);p.life=c->sprite.rate?(float)c->sprite.count/(float)c->sprite.rate:1;
        p.bitmap=SCENE_CLIP_TAG+(uint32_t)slot*2;p.frame_count=c->sprite.count;p.color=UINT32_MAX;
        p.flags=c->definition.glow?0x202u:0x200u;
        status=rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,room.room+1,0,&scene_vclips.random,&id);
        if(status && status!=RF_NOT_FOUND)return status;
        ++rf_scene_vclips[4];
    }
    if(c->explodes) {
        float axis[3];double length=0;
        memcpy(axis,direction?direction:upward,12);for(i=0;i<3;i++)length+=(double)axis[i]*axis[i];
        if(length>1e-12){for(i=0;i<3;i++)axis[i]=(float)(axis[i]/sqrt(length));}else memcpy(axis,upward,12);
        status=scene_script_explode_effects_start_along(s,position,axis,frame,scale,(uint32_t)c->index);if(status)return status;
        ++rf_scene_vclips[7];
    }
    if(!c->particle.count)return RF_OK;
    for(n=rf_vclip_particle_births(&c->definition,scale),i=0;i<n;i++) {
        status=rf_vclip_particle(&c->definition,position,direction,scale,&scene_vclips.random,&p);if(status)return status==RF_RANGE?RF_OK:status;
        p.bitmap=SCENE_CLIP_TAG+(uint32_t)slot*2+1;p.frame_count=c->particle.count;
        status=rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,room.room+1,0,&scene_vclips.random,&id);
        if(status==RF_NOT_FOUND)break;
        if(status)return status;
        ++rf_scene_vclips[5];
    }
    return RF_OK;
}
static int scene_water_splash(scene_stream *s,uint32_t kind,const float point[3],float scale,uint32_t sound,uint32_t frame)
{
    int32_t slot=kind<5?scene_vclips.splash[kind]:-1;
    if(slot>=0)return scene_clip_play(s,slot,point,NULL,scale,sound,frame);
    if(kind==SCENE_SPLASH_MEDIUM){if(sound)combat_sound("Medium Water Splash",point);scene_ripple_start(s,point,frame,0);}
    return RF_OK;
}
/* 40ff75: a lamp whose glass a shot broke. */
static int scene_prop_glass(scene_stream *s,uint32_t slot)
{
    static const char tag[]="light_prop";const rf_clutter_base_owner *o=campaign_clutter_bodies[slot];
    float base[3],pose[12];int32_t index=-1;uint32_t i,id;int status;rf_particle_spawn p;
    if(!scene_vclips.shard.count || !s->particles.state)return RF_OK;
    memcpy(base,o->state.position,12);
    if(!rf_scene_clutter_tag_find(o->state.handle,(rf_model_name){tag,sizeof(tag)-1},&index) && index>=0 &&
       !rf_scene_clutter_tag_place(o->state.handle,index,pose))memcpy(base,pose+9,12);
    for(i=0;i<16;i++) {
        if(rf_prop_glass_shard(base,o->matrix+3,&scene_vclips.random,&p))return RF_OK;
        p.bitmap=SCENE_CLIP_TAG+SCENE_CLIPS*2+2;
        status=rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,o->state.first_word,0,&scene_vclips.random,&id);
        if(status==RF_NOT_FOUND)return RF_OK;
        if(status)return status;
        ++rf_scene_vclips[5];
    }
    return RF_OK;
}
/* 412b60: a thrown piece. */
static int scene_water_splash_piece(scene_stream *s,const float point[3],float radius,uint32_t frame)
{
    uint32_t kind=radius<.1f?SCENE_SPLASH_SMALL:radius<1.5f?SCENE_SPLASH_MEDIUM:radius<3?SCENE_SPLASH_LARGE:SCENE_SPLASH_HUGE;
    return scene_water_splash(s,kind,point,fmaxf(.5f,radius+radius),1,frame);
}
/* 4c4e30: a round. size: twice its radius, at least .5. */
static int scene_water_splash_round(scene_stream *s,int32_t weapon,const float point[3],float size,uint32_t frame)
{return scene_water_splash(s,weapon>=0 && weapon<64 && scene_tracer_weapons[weapon].bullet?SCENE_SPLASH_BULLET:SCENE_SPLASH_MEDIUM,point,size,1,frame);}
/* The height of the water in the room holding this point; 0 where there is none. */
static uint32_t scene_water_surface(const scene_stream *s,const float point[3],double *surface)
{
    rf_collision_room_location at;
    if(!s->liquid_rooms || rf_geometry_collision_world_locate(s->collision,point,&at) || at.room>=s->swim_room_count)return 0;
    *surface=(double)s->liquid_rooms[at.room].minimum_y+s->liquid_rooms[at.room].depth;return isfinite(*surface)!=0;
}
static int scene_water_bubbles(scene_stream *s,int32_t weapon,const float origin[3],const float from[3],const float to[3])
{
    float way[3],length=0,step=scene_tracer_weapons[weapon].velocity/60;uint32_t k,n,i,steps;rf_collision_room_location at;int status;
    if(!scene_vclips.bubble.count || !s->particles.state)return RF_OK;
    for(k=0;k<3;k++){way[k]=to[k]-from[k];length+=way[k]*way[k];}
    length=sqrtf(length);if(!(length>0) || !isfinite(length))return RF_OK;
    if(!(step>.8f))step=.8f; /* 32 steps then reach past 24.2 m, where none are left */
    steps=length>=32*step?32:(uint32_t)(length/step)+1;
    for(n=0;n<steps;n++) {
        float a[3],b[3],bubbles,low=(float)n*step/length,high=fminf(1,(float)(n+1)*step/length);
        for(k=0;k<3;k++){a[k]=from[k]+way[k]*low;b[k]=from[k]+way[k]*high;}
        bubbles=rf_bullet_bubbles(origin,a,b);if(!(bubbles>=1))continue;
        if(rf_geometry_collision_world_locate(s->collision,a,&at) || at.room==UINT32_MAX)continue;
        for(i=0;i<(uint32_t)bubbles;i++) {
            rf_particle_spawn p;uint32_t id;
            if(rf_bullet_bubble(a,b,bubbles,i,&scene_vclips.random,&p))break;
            p.bitmap=SCENE_CLIP_TAG+SCENE_CLIPS*2;
            status=rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,at.room+1,0,&scene_vclips.random,&id);
            if(status==RF_NOT_FOUND)return RF_OK;
            if(status)return status;
            ++rf_scene_vclips[5];
        }
    }
    return RF_OK;
}
/* 4268b3..426946: a gun fired with the shooter's eyes under water. */
static void scene_water_muzzle(scene_stream *s,const float muzzle[3])
{
    rf_collision_room_location at;double surface;uint32_t i,id;rf_particle_spawn p;
    if(!s || !s->collision || !s->particles.state || !scene_vclips.bubble.count)return;
    if(!scene_water_surface(s,muzzle,&surface) || rf_geometry_collision_world_locate(s->collision,muzzle,&at) || at.room==UINT32_MAX)return;
    for(i=0;i<30;i++) {
        if(rf_muzzle_bubble(muzzle,&scene_vclips.random,&p))return;
        p.bitmap=SCENE_CLIP_TAG+SCENE_CLIPS*2;
        if(rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,at.room+1,0,&scene_vclips.random,&id))return;
        ++rf_scene_vclips[5];
    }
}
/* 4c4b50 and 4c7251 for a round the port resolves along its line: the splash
 * where it enters water and, for bullets, the bubbles behind it from there or
 * from a shooter under water. from..to are fractions of delta. */
static int scene_water_shot(scene_stream *s,int32_t weapon,const float start[3],const float delta[3],float from,float to,uint32_t through)
{
    float a[3],b[3],way[3];double surface=0;uint32_t k,n,wet,liquid=0,matched=0;rf_geometry_world_sweep_hit hit;int status;
    if(!s || !s->collision || !s->liquid_rooms || !scene_vclips.count || weapon<0 || weapon>=64 || !(to>from))return RF_OK;
    for(k=0;k<3;k++){a[k]=start[k]+delta[k]*from;b[k]=start[k]+delta[k]*to;}
    wet=scene_water_surface(s,a,&surface) && a[1]<=surface;
    for(n=0;!wet && n<8;n++) {
        double length=0;float step;
        for(k=0;k<3;k++){way[k]=b[k]-a[k];length+=(double)way[k]*way[k];}
        length=sqrt(length);if(!(length>.001))return RF_OK;
        status=rf_geometry_collision_world_sweep_liquid(s->collision,0x1004u,a,way,0,1,&hit,&matched,&liquid);if(status)return status;
        if(!matched)return RF_OK;
        if(liquid) {
            memcpy(a,hit.hit.point,12);status=scene_water_splash_round(s,weapon,a,.5f,scene_vclips.frame);if(status)return status;
            if(!scene_water_surface(s,a,&surface))surface=a[1];
            wet=1;break;
        }
        if(!through && scene_glass_find(hit.room)==UINT32_MAX)return RF_OK;
        step=(float)(hit.hit.fraction+.1/length);if(step>=1)return RF_OK;
        for(k=0;k<3;k++)a[k]+=way[k]*step;
    }
    if(!wet || !scene_tracer_weapons[weapon].bullet)return RF_OK;
    if(b[1]>surface && b[1]>a[1]) { /* up and out of the water */
        float part=(float)((surface-a[1])/(b[1]-a[1]));part=part<0?0:part>1?1:part;for(k=0;k<3;k++)b[k]=a[k]+(b[k]-a[k])*part;
    }
    return scene_water_bubbles(s,weapon,scene_shot_origin?scene_shot_origin:start,a,b);
}
/* 427550: a character, once each 2 s, where its body meets the surface from above. */
static struct {float foot,wait;uint32_t known;} scene_water_actors[SCENE_WATER_ACTORS+4];
static int scene_water_actor(scene_stream *s,uint32_t slot,const float position[3],float radius,float foot,uint32_t frame)
{
    double surface;float before=scene_water_actors[slot].foot,point[3];uint32_t known=scene_water_actors[slot].known;
    scene_water_actors[slot].foot=foot;scene_water_actors[slot].known=1;
    if(scene_water_actors[slot].wait>0)scene_water_actors[slot].wait-=scene_step_seconds;
    if(!known || !(foot<before) || before-foot>5 || scene_water_actors[slot].wait>0 || !scene_water_surface(s,position,&surface))return RF_OK;
    if(!(before>surface && foot<=surface))return RF_OK;
    scene_water_actors[slot].wait=2;memcpy(point,position,12);point[1]=(float)surface;
    return scene_water_splash(s,radius>=2.5f?SCENE_SPLASH_HUGE:SCENE_SPLASH_LARGE,point,radius,1,frame);
}
static float scene_water_foot(const rf_physics_body *body)
{
    float foot=body->state.position[1];uint32_t i;
    for(i=0;i<body->spheres.count;i++){float y=body->state.position[1]+body->spheres.items[i].center[1]-body->spheres.items[i].radius;if(y<foot)foot=y;}
    return foot;
}
static int scene_water_actors_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i,human=scene_pass_human();int status;
    if(!scene_vclips.count || !s->liquid_rooms)return RF_OK;
    if(human<4) {
        if(scene_actor_body.allocated_bytes && !scene_driller_active(s) && campaign_player_view.linked_handle==-1) {
            status=scene_water_actor(s,SCENE_WATER_ACTORS+human,scene_actor_body.state.position,scene_actor_body.state.bounds.radius,scene_water_foot(&scene_actor_body),frame);
            if(status)return status;
        } else scene_water_actors[SCENE_WATER_ACTORS+human].known=0;
    }
    if(!scene_follow_primary)return RF_OK;
    for(i=0;i<campaign_npc_body_count && i<SCENE_WATER_ACTORS;i++) {
        const campaign_npc_body *o=campaign_npc_bodies+i;
        if(!o->registration.view || !o->body.allocated_bytes || (o->object_flags&(2u|0x4000u)) || o->view.linked_handle!=-1){scene_water_actors[i].known=0;continue;}
        status=scene_water_actor(s,i,o->body.state.position,o->body.state.bounds.radius,scene_water_foot(&o->body),frame);if(status)return status;
    }
    return RF_OK;
}
/* 48db80, called at 4c50d3: a round that goes through a face marked as a pipe
 * (flag 0x800) leaves the "pipesteam" emitter and the "steam" sound there. Four
 * leaks at most, the oldest gives way (48dbb3). They stay until the level ends. */
static struct {rf_particle_definition definition;rf_particle_animation image;struct {uint32_t slot,live;} leaks[4];uint32_t next,ready;} scene_steam;
static void scene_steam_open(const rf_geometry *geometry,rf_vpp *tables,rf_vpp *maps,uint32_t map_count)
{
    rf_geometry_face face;uint32_t i;
    for(i=0;geometry && i<geometry->faces;i++)if(!rf_geometry_get_face(geometry,i,&face) && (face.flags&0x800u))break;
    if(!geometry || i==geometry->faces || rf_emitter_definition_load(tables,"pipesteam",65536,&scene_steam.definition))return;
    if(rf_particle_animation_open(&scene_steam.image,&scene_steam.definition,maps,map_count,64*1024)){memset(&scene_steam.image,0,sizeof(scene_steam.image));return;}
    scene_steam.ready=1;
}
static void scene_steam_leak(scene_stream *s,const float point[3],const float way[3],const float normal[3])
{
    const rf_particle_definition *p=&scene_steam.definition;rf_particle_emitter_template t={0};rf_collision_room_location room;uint32_t n=scene_steam.next,k,slot;
    if(!scene_steam.ready || !s->particles.state || rf_geometry_collision_world_locate(s->collision,point,&room))return;
    if(scene_steam.leaks[n].live){(void)rf_emitter_pool_release(&s->particles.state->emitters,scene_steam.leaks[n].slot);scene_steam.leaks[n].live=0;}
    memcpy(t.position,point,12);for(k=0;k<3;k++)t.direction[k]=(normal[k]-way[k])*.5f;
    t.direction_random=p->direction_random;t.min_velocity=p->min_velocity;t.max_velocity=p->max_velocity;
    t.spawn_radius=p->spawn_radius;t.min_spawn_delay=p->min_spawn_delay;t.max_spawn_delay=p->max_spawn_delay;
    t.flags=p->flags.emitter;t.min_life=p->min_life;t.max_life=p->max_life;t.min_radius=p->min_radius;t.max_radius=p->max_radius;
    t.growth=p->growth;t.acceleration=p->acceleration;t.gravity_scale=p->gravity_scale;t.cycle=p->cycle;
    t.bitmap=SCENE_CLIP_TAG+SCENE_CLIPS*2+1;t.frame_count=scene_steam.image.count;
    memcpy(&t.color,p->color,4);memcpy(&t.color_destination,p->color_destination,4);
    t.particle_flags=p->flags.particle;t.secondary=p->flags.secondary;t.age_to_finish_vbm=p->age_to_finish_vbm;
    if(rf_emitter_pool_create(&s->particles.state->emitters,&t,-1,room.room==UINT32_MAX?0:room.room+1,1,
        (int32_t)(((uint64_t)scene_vclips.frame*1000/60)%RF_TIMER_PERIOD),NULL,&s->particles.state->random,&slot))return;
    scene_steam.leaks[n].slot=slot;scene_steam.leaks[n].live=1;scene_steam.next=(n+1)%4;combat_sound("steam",point);
}
static int scene_steam_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i;int status;
    for(i=0;i<4;i++)if(scene_steam.leaks[i].live) {
        uint32_t slot=scene_steam.leaks[i].slot;rf_particle_emitter_update_result result;
        status=rf_particle_emitter_update(&s->particles.state->particles,&s->particles.state->slots[slot].runtime,slot+1,1,scene_step_seconds,
            (int32_t)(((uint64_t)frame*1000/60)%RF_TIMER_PERIOD),NULL,0,&s->particles.state->random,&result);
        if(status)return status;
    }
    return RF_OK;
}
static void scene_vclips_reset(scene_stream *s)
{
    uint32_t i;for(i=0;s && s->particles.state && i<4;i++)if(scene_steam.leaks[i].live)(void)rf_emitter_pool_release(&s->particles.state->emitters,scene_steam.leaks[i].slot);
    memset(scene_steam.leaks,0,sizeof(scene_steam.leaks));memset(scene_vclips.plays,0,sizeof(scene_vclips.plays));memset(scene_water_actors,0,sizeof(scene_water_actors));
}
static void scene_vclips_tick(uint32_t frame)
{
    uint32_t i;scene_vclips.frame=frame;
    for(i=0;i<SCENE_CLIP_VFX_PLAYS;i++)if(scene_vclips.plays[i].active) {
        scene_vclips.plays[i].age+=scene_step_seconds;
        if(scene_vclips.plays[i].clip>=scene_vclips.count || scene_vclips.plays[i].age*15>=scene_vclips.items[scene_vclips.plays[i].clip].vfx_frames)scene_vclips.plays[i].active=0;
    }
}
static int scene_vclips_draw(scene_stream *s)
{
    uint32_t i;int status;
    for(i=0;i<SCENE_CLIP_VFX_PLAYS;i++)if(scene_vclips.plays[i].active && scene_vclips.plays[i].clip<scene_vclips.count) {
        const scene_clip *c=scene_vclips.items+scene_vclips.plays[i].clip;if(!c->vfx)continue;
        status=scene_vfx_emit(s,c->vfx,scene_vclips.plays[i].position,scene_vclips.plays[i].basis,scene_vclips.plays[i].age*15);if(status)return status;
    }
    return RF_OK;
}
static const rf_particle_animation *scene_steam_image(void){return scene_steam.image.count?&scene_steam.image:NULL;}
static void scene_steam_close(void){rf_particle_animation_close(&scene_steam.image);memset(&scene_steam,0,sizeof(scene_steam));}
#endif
