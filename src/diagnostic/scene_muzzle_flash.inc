#ifndef RF_SCENE_MUZZLE_FLASH_INC
#define RF_SCENE_MUZZLE_FLASH_INC
/* Muzzle flashes. Reconstructed from RF.exe:
 *   426766..42677b a shot starts the shooter's 50 ms timer (entity+136c) unless
 *          one is already running, so steady fire flickers.
 *   4ab91d..4ab993 -> 4acc80, 4ad6d0: the player's flash is the weapon's "$1st
 *          person muzzle flash bitmap" at the Muzzle_1 tag, radius wide, turned
 *          at random unless the weapon has a fixed flash (info+264 bit 2000);
 *          none under water or with the silencer on (42a680).
 *   4ab82f..4ab8ef the riot stick's taser shows its bitmap all the while.
 *   4885c8..48879a an armed character shows the glare class named by "$3rd
 *          Person Muzzle Flash Glare" at the weapon's muzzle_1 (last hand).
 *   48879f..4888d2 a class with "$Primary Muzzle Glare Name" shows that glare,
 *          unturned, at its own model's muzzle_1.
 *   4888d2..488a9c vehicles show their weapon's glare there as well.
 *   414520 draws one glare: beam and corona (rf_glare_muzzle_prepare).
 * The same timer lights the player's surroundings: scene_moving_lights.inc. */
enum {SCENE_FLASH_NAMES=16,SCENE_FLASH_SOURCES=32,SCENE_FLASH_CLASSES=192};
typedef struct scene_muzzle_source {
    uint32_t handle,npc,vehicle;int32_t weapon,glare;float left,position[3],forward[3]; /* glare: the class's own */
} scene_muzzle_source;
static struct {
    rf_particle_animation images[SCENE_FLASH_NAMES];char names[SCENE_FLASH_NAMES][32];uint32_t image_count;
    int8_t image[64][2];float radius[64][2];           /* first-person bitmap; the alternate one */
    int8_t weapon_glare[64],class_glare[SCENE_FLASH_CLASSES];uint32_t ready;
} scene_flash;
static scene_muzzle_source scene_flash_sources[SCENE_FLASH_SOURCES];
typedef struct scene_muzzle_player {float left,eye[3],scale;int32_t weapon;uint32_t visible,taser;} scene_muzzle_player;
static scene_muzzle_player scene_flash_player[2];
static rf_random_state scene_flash_random={1};
/* player flashes, others', drawn player quads, drawn glares, images, weapons with a glare, classes with one, last status */
uint32_t rf_scene_muzzle_flash[8];
static uint32_t scene_flash_text(const char *line,const char *key,char *out,uint32_t capacity)
{
    size_t n=strlen(key);uint32_t i=0;if(strncmp(line,key,n))return 0;
    line+=n;while(*line==' ' || *line=='\t')++line;if(*line=='"')++line;
    while(line[i] && line[i]!='"' && i+1<capacity){out[i]=line[i];++i;}
    out[i]=0;return 1;
}
static int8_t scene_flash_glare(const char *name)
{
    uint32_t i;for(i=0;i<campaign_glare_classes.count && i<127;i++)if(!strcmp(campaign_glare_classes.definitions[i].name,name))return (int8_t)i;
    return -1;
}
static int8_t scene_flash_image(const char *name,rf_vpp *maps,uint32_t map_count)
{
    rf_particle_definition sprite={0};uint32_t i;
    for(i=0;i<scene_flash.image_count;i++)if(!strcmp(scene_flash.names[i],name))return (int8_t)i;
    if(!*name || scene_flash.image_count==SCENE_FLASH_NAMES || strlen(name)>=sizeof(scene_flash.names[0]))return -1;
    snprintf(sprite.bitmap,sizeof(sprite.bitmap),"%s",name);
    rf_scene_muzzle_flash[7]=(uint32_t)rf_particle_animation_open(scene_flash.images+i,&sprite,maps,map_count,256u*1024u);
    if(rf_scene_muzzle_flash[7])return -1;
    strcpy(scene_flash.names[i],name);++scene_flash.image_count;return (int8_t)i;
}
static void scene_muzzle_flash_reset(void)
{memset(scene_flash_sources,0,sizeof(scene_flash_sources));memset(scene_flash_player,0,sizeof(scene_flash_player));}
static void scene_muzzle_flash_close(void)
{
    uint32_t i;for(i=0;i<scene_flash.image_count;i++)rf_particle_animation_close(scene_flash.images+i);
    memset(&scene_flash,0,sizeof(scene_flash));scene_muzzle_flash_reset();
}
static int scene_flash_table(rf_vpp *tables,const char *file,uint32_t entities,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp_entry entry;char *text,*line,*next,value[64];int32_t id=-1;int status;
    status=rf_vpp_find(tables,file,&entry);if(status)return status==RF_NOT_FOUND?RF_OK:status;
    if(!entry.size || entry.size>1024u*1024u)return RF_RANGE;
    text=malloc(entry.size+1u);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status){free(text);return status;}
    text[entry.size]=0;
    for(line=text;line && *line;line=next) {
        char *p=line;next=strpbrk(line,"\r\n");if(next){*next++=0;while(*next=='\r' || *next=='\n')++next;}
        while(*p==' ' || *p=='\t')++p;
        if(p[0]=='/' && p[1]=='/')continue;
        if(scene_flash_text(p,"$Name:",value,sizeof(value))) {
            id=-1;
            if(!entities)id=rf_weapon_name_find(&campaign_weapon_supply.names,value);
            else for(uint32_t i=0;i<campaign_seeds.class_count && i<SCENE_FLASH_CLASSES;i++) {
                const char *name;if(!scene_turret_class_name(&campaign_seeds,i,&name) && !strcmp(name,value)){id=(int32_t)i;break;}
            }
            if(!entities && id>=64)id=-1;continue;
        }
        if(id<0)continue;
        if(entities) {
            if(scene_flash_text(p,"$Primary Muzzle Glare Name:",value,sizeof(value))){scene_flash.class_glare[id]=scene_flash_glare(value);rf_scene_muzzle_flash[6]+=scene_flash.class_glare[id]>=0;}
        } else if(scene_flash_text(p,"$3rd Person Muzzle Flash Glare:",value,sizeof(value))){scene_flash.weapon_glare[id]=scene_flash_glare(value);rf_scene_muzzle_flash[5]+=scene_flash.weapon_glare[id]>=0;}
        else if(scene_flash_text(p,"$1st person muzzle flash bitmap:",value,sizeof(value)))scene_flash.image[id][0]=scene_flash_image(value,maps,map_count);
        else if(scene_flash_text(p,"$1st person alt muzzle flash bitmap:",value,sizeof(value)))scene_flash.image[id][1]=scene_flash_image(value,maps,map_count);
        else if(scene_flash_text(p,"$1st person muzzle flash radius:",value,sizeof(value)))scene_flash.radius[id][0]=scene_tracer_number(value);
        else if(scene_flash_text(p,"$1st person alt muzzle flash radius:",value,sizeof(value)))scene_flash.radius[id][1]=scene_tracer_number(value);
    }
    free(text);return RF_OK;
}
static int scene_muzzle_flash_open(const char *tables_path,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp tables={0};int status;
    scene_muzzle_flash_close();memset(rf_scene_muzzle_flash,0,sizeof(rf_scene_muzzle_flash));
    memset(scene_flash.image,-1,sizeof(scene_flash.image));memset(scene_flash.weapon_glare,-1,sizeof(scene_flash.weapon_glare));
    memset(scene_flash.class_glare,-1,sizeof(scene_flash.class_glare));
    if(!tables_path || !campaign_weapon_supply.names.count)return RF_OK;
    status=rf_vpp_open(&tables,tables_path);if(status)return status;
    status=scene_flash_table(&tables,"weapons.tbl",0,maps,map_count);
    if(!status)status=scene_flash_table(&tables,"entity.tbl",1,maps,map_count);
    rf_vpp_close(&tables);if(status){scene_muzzle_flash_close();return status;}
    rf_scene_muzzle_flash[4]=scene_flash.image_count;scene_flash.ready=1;return RF_OK;
}
/* One accepted shot by anyone but the player in person. npc: actor slot whose
 * drawn pose supplies the muzzle, or UINT32_MAX with the muzzle given here. */
static void scene_muzzle_flash_shot(uint32_t handle,int32_t weapon,int32_t class_index,uint32_t npc,uint32_t vehicle,
    const float position[3],const float forward[3])
{
    scene_muzzle_source *f=NULL;uint32_t i;int32_t own=-1;
    if(!scene_flash.ready)return;
    if(class_index>=0 && class_index<SCENE_FLASH_CLASSES)own=scene_flash.class_glare[class_index];
    if(own<0 && (weapon<0 || weapon>=64 || scene_flash.weapon_glare[weapon]<0))return;
    for(i=0;i<SCENE_FLASH_SOURCES;i++)if(scene_flash_sources[i].left>0 && scene_flash_sources[i].handle==handle)return; /* 426773 */
    for(i=0;i<SCENE_FLASH_SOURCES && !f;i++)if(!(scene_flash_sources[i].left>0))f=scene_flash_sources+i;
    if(!f)return;
    memset(f,0,sizeof(*f));f->handle=handle;f->npc=npc;f->vehicle=vehicle;f->weapon=weapon;f->glare=own;f->left=.05f;
    if(position)memcpy(f->position,position,12);if(forward)memcpy(f->forward,forward,12);
    ++rf_scene_muzzle_flash[1];
}
static uint32_t scene_flash_npc_weapon(uint32_t slot,int32_t weapon,float position[3],float forward[3]);
static void scene_muzzle_flash_npc(uint32_t slot)
{
    float muzzle[3],forward[3];double surface;scene_stream *s=scene_actor_collision_owner;
    if(slot<campaign_npc_body_count && s && s->liquid_rooms && scene_flash_npc_weapon(slot,campaign_npc_bodies[slot].view.weapons[0],muzzle,forward) &&
       scene_water_surface(s,muzzle,&surface) && muzzle[1]<surface)scene_water_muzzle(s,muzzle); /* port: by the barrel, no eye is kept */
    if(slot<campaign_npc_body_count)scene_muzzle_flash_shot(campaign_npc_bodies[slot].registration.handle,campaign_npc_bodies[slot].view.weapons[0],
        (int32_t)campaign_seeds.items[slot].class_index,slot,0,NULL,NULL);
}
/* An armed vehicle's gun, by profile, at its drawn muzzle pose (basis, point). */
static void scene_muzzle_flash_vehicle(uint32_t handle,uint32_t profile,const float pose[12])
{
    uint32_t i;int32_t cls=-1;const char *name;
    if(!scene_flash.ready)return;
    for(i=0;i<campaign_seeds.class_count;i++)if(!scene_turret_class_name(&campaign_seeds,i,&name) && !strcmp(name,scene_vehicle_loadout_class(profile))){cls=(int32_t)i;break;}
    scene_muzzle_flash_shot(handle,rf_weapon_name_find(&campaign_weapon_supply.names,scene_vehicle_loadout_weapon(profile,0)),cls,UINT32_MAX,1,pose+9,pose+6);
}
/* The player's own shot counter moved (called once per view-model step). */
static void scene_muzzle_flash_player(scene_stream *s)
{
    uint32_t human=scene_pass_human();int32_t weapon=campaign_selected_weapon();
    if(rf_scene_player_swim[2] && scene_player_muzzle_slot!=UINT32_MAX) {
        const rf_visibility_view *view=&s->particle_camera.view;const float *eye=scene_player_muzzle_eye;float muzzle[3];uint32_t k;
        for(k=0;k<3;k++)muzzle[k]=view->origin[k]+view->basis[k]*eye[0]+view->basis[3+k]*eye[1]+view->basis[6+k]*eye[2];
        scene_water_muzzle(s,muzzle);
    }
    scene_moving_light_shot(human,weapon,scene_actor_body.state.position,rf_scene_player_swim[2]);
    if(!scene_flash.ready || weapon<0 || weapon>=64 || scene_flash.image[weapon][0]<0)return;
    if(campaign_equipped_slot==2 && !rf_scene_riot[0])return; /* only the taser flashes, by its own rule */
    if(campaign_equipped_slot==16 && s->undercover && s->undercover->mode.attached)return;
    if((rf_scene_player_swim[2] && campaign_equipped_slot!=2) || scene_flash_player[human].left>0)return;
    scene_flash_player[human].left=.05f;scene_flash_player[human].weapon=weapon;++rf_scene_muzzle_flash[0];
}
/* View-model pose of this frame: where the barrel is drawn, and how large one
 * unit there is in the world view (the two views differ in field of view). */
static void scene_muzzle_flash_pose(uint32_t visible)
{
    uint32_t human=scene_pass_human();
    scene_flash_player[human].visible=visible && scene_player_muzzle_slot!=UINT32_MAX;
    scene_flash_player[human].taser=campaign_equipped_slot==2 && rf_scene_riot[0];
    memcpy(scene_flash_player[human].eye,scene_player_muzzle_eye,12);scene_flash_player[human].scale=scene_player_muzzle_scale;
}
static void scene_muzzle_flash_tick(void)
{
    uint32_t i;const float dt=scene_step_seconds;
    for(i=0;i<SCENE_FLASH_SOURCES;i++)if(scene_flash_sources[i].left>0 && !((scene_flash_sources[i].left-=dt)>.0005f))scene_flash_sources[i].left=0;
    for(i=0;i<2;i++)if(scene_flash_player[i].left>0 && !((scene_flash_player[i].left-=dt)>.0005f))scene_flash_player[i].left=0;
}
static int scene_flash_picture(scene_corona_context *c,const rf_particle_animation *a,uint32_t frame,const float position[3],float angle,float size,uint32_t rgba)
{
    rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
    rf_particle_vertex_environment e={0};rf_particle_render_environment re={1,1,0,2};rf_particle_render_states states={0};
    uint32_t i;int status;
    if(!(size>0))return RF_OK;if(frame>=a->count)return RF_RANGE;
    /* 555510 takes the full width, 555ac0 the half. */
    status=rf_particle_world_billboard(&c->stream->particle_camera,position,angle,size*.5f,1,1,&polygon);if(status || !polygon.count)return status;
    status=rf_particle_render_decode(RF_PARTICLE_GLOW_MODE,&re,&states);if(status)return status;
    e.rgba=rgba;e.vertex_color=states.vertex_color;e.vertex_alpha=states.vertex_alpha;
    e.depth_scale=e.reciprocal_scale=c->stream->particle_camera.view.scale[2];e.uv_scale[0]=e.uv_scale[1]=1;
    for(i=0;i<polygon.count;i++){status=rf_particle_vertex_encode(&e,polygon.vertices+i,vertices+i);if(status)return status;}
    ++rf_scene_muzzle_flash[2];return c->sink(c->context,vertices,polygon.count,a->images+frame,RF_PARTICLE_GLOW_MODE);
}
static int scene_flash_quad(scene_corona_context *c,int32_t image,const float position[3],float angle,float size)
{
    const rf_particle_animation *a;int32_t frame=0;int status;
    if(image<0)return RF_OK;a=scene_flash.images+image;
    if(a->count>1){status=rf_bitmap_animation_frame((uint32_t)((uint64_t)c->stream->particle_frame*1000/60),0,a->rate,a->count,1,&frame);if(status)return status;}
    return frame<0?RF_RANGE:scene_flash_picture(c,a,(uint32_t)frame,position,angle,size,0xffffffffu);
}
static float scene_flash_turn(uint32_t fixed)
{
    uint32_t draw;if(fixed)return 0;
    rf_random_next(&scene_flash_random,&draw);return (float)draw/32767.f*6.28318548f;
}
static uint32_t scene_flash_fixed(int32_t weapon)
{
    int32_t reset=weapon>=0 && weapon<64?rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]):-1;
    return reset>=0 && reset<64 && (campaign_weapon_reset.definitions[reset].flags_264&0x2000u);
}
static int scene_flash_glare_draw(scene_corona_context *c,int32_t cls,const float position[3],const float forward[3],uint32_t turn)
{
    rf_glare_muzzle m;const rf_glare_definition *d;const uint32_t *bitmaps;const rf_visibility_view *view=&c->stream->particle_camera.view;int status;
    if(cls<0 || (uint32_t)cls>=campaign_glare_classes.count || (uint32_t)cls>=campaign_glare_materials.count)return RF_OK;
    d=campaign_glare_classes.definitions+cls;bitmaps=campaign_glare_materials.bindings[cls];
    status=rf_glare_muzzle_prepare(d,position,forward,view->origin,view->basis+6,90,&m);
    if(status)return status==RF_NOT_FOUND?RF_OK:status;
    if(bitmaps[1]!=UINT32_MAX) {
        scene_corona_color(c,255,255,255,m.beam_alpha);status=scene_corona_texture(c,bitmaps[1],-1);
        if(!status)status=scene_volume_beam(c,m.end,position,d->height,RF_PARTICLE_GLOW_MODE);if(status)return status;
    }
    if(bitmaps[0]!=UINT32_MAX && m.radius>0) {
        scene_corona_color(c,255,255,255,m.corona_alpha);status=scene_corona_texture(c,bitmaps[0],-1);
        if(!status)status=scene_corona_billboard(c,position,scene_flash_turn(!turn),m.radius,RF_PARTICLE_GLOW_MODE);if(status)return status;
    }
    ++rf_scene_muzzle_flash[3];return RF_OK;
}
/* The drawn weapon's muzzle_1 in the last hand: position and its own forward. */
static uint32_t scene_flash_npc_weapon(uint32_t slot,int32_t weapon,float position[3],float forward[3])
{
    campaign_npc_body *owner=campaign_npc_bodies+slot;campaign_weapon_pose_context context={0};float hand_basis[9],hand[3],basis[9];
    uint32_t model;int32_t tag,at;
    if(!owner->weapon_hand_count || slot>=campaign_model_owner_count || weapon<0)return 0;
    at=owner->weapon_hands[owner->weapon_hand_count-1];
    if(rf_weapon_world_tag(campaign_weapon_models.weapons,weapon,1,campaign_weapon_tag,&context,&tag) || tag<0)return 0;
    model=rf_weapon_world_model_token(campaign_weapon_models.weapons,weapon);if(!model)return 0;
    if(campaign_weapon_transform(&context,slot+1,at,campaign_model_owners[slot].basis,campaign_model_owners[slot].position,hand_basis,hand) ||
       campaign_weapon_transform(&context,model,tag,hand_basis,hand,basis,position))return 0;
    memcpy(forward,basis+6,12);return 1;
}
static uint32_t scene_flash_npc_class(uint32_t slot,float position[3],float forward[3])
{
    campaign_weapon_pose_context context={0};float basis[9];int32_t tag=-1;
    if(slot>=campaign_model_owner_count || rf_scene_corpse_file_tag(slot+1,"muzzle_1",0,&tag) || tag<0)return 0;
    if(campaign_weapon_transform(&context,slot+1,tag,campaign_model_owners[slot].basis,campaign_model_owners[slot].position,basis,position))return 0;
    memcpy(forward,basis+6,12);return 1;
}
static int scene_muzzle_flash_draw(scene_corona_context *c)
{
    const rf_visibility_view *view=&c->stream->particle_camera.view;uint32_t i,k,human=scene_pass_human();int status;
    if(!scene_flash.ready || !c->sink)return RF_OK;
    for(i=0;i<SCENE_FLASH_SOURCES;i++)if(scene_flash_sources[i].left>0) {
        const scene_muzzle_source *f=scene_flash_sources+i;float position[3],forward[3];int32_t weapon=f->weapon>=0?scene_flash.weapon_glare[f->weapon]:-1;
        if(f->npc!=UINT32_MAX) {
            const campaign_npc_body *owner;
            if(f->npc>=campaign_npc_body_count)continue;owner=campaign_npc_bodies+f->npc;
            if(owner->registration.handle!=f->handle || (owner->object_flags&(2u|0x4000u)))continue;
            if(weapon>=0 && scene_flash_npc_weapon(f->npc,f->weapon,position,forward)){status=scene_flash_glare_draw(c,weapon,position,forward,!scene_flash_fixed(f->weapon));if(status)return status;}
            if(f->glare>=0 && scene_flash_npc_class(f->npc,position,forward)){status=scene_flash_glare_draw(c,f->glare,position,forward,0);if(status)return status;}
            continue;
        }
        if(f->vehicle && c->stream->driller_runtime && f->handle==c->stream->driller_runtime->entry.host.handle && scene_cockpit_gun_flash(c->stream,position)) {
            if(f->weapon<0 || f->weapon>=64)continue; /* 4a8580: 515b40 takes half the width */
            status=scene_flash_quad(c,scene_flash.image[f->weapon][0],position,scene_flash_turn(0),scene_flash.radius[f->weapon][0]*2);if(status)return status;
            continue;
        }
        if(f->glare>=0){status=scene_flash_glare_draw(c,f->glare,f->position,f->forward,0);if(status)return status;}
        if(f->vehicle && weapon>=0){status=scene_flash_glare_draw(c,weapon,f->position,f->forward,1);if(status)return status;}
    }
    if(scene_flash_player[human].visible && (scene_flash_player[human].left>0 || scene_flash_player[human].taser)) {
        float point[3],scale=scene_flash_player[human].scale;const float *eye=scene_flash_player[human].eye;int32_t weapon=scene_flash_player[human].weapon;
        for(k=0;k<3;k++)point[k]=view->origin[k]+view->basis[k]*eye[0]+view->basis[3+k]*eye[1]+view->basis[6+k]*eye[2];
        if(scene_flash_player[human].taser) {
            weapon=campaign_riot_id;if(weapon<0 || weapon>=64)return RF_OK;
            if(scene_flash_player[human].left>0){status=scene_flash_quad(c,scene_flash.image[weapon][1],point,0,scene_flash.radius[weapon][1]*scale);if(status)return status;} /* 4ab86a */
            return scene_flash_quad(c,scene_flash.image[weapon][0],point,0,scene_flash.radius[weapon][0]*scale*(rf_scene_player_swim[2]?1.5f:1.f));
        }
        if(weapon==campaign_riot_id)return RF_OK;
        return scene_flash_quad(c,scene_flash.image[weapon][0],point,scene_flash_turn(scene_flash_fixed(weapon)),scene_flash.radius[weapon][0]*scale);
    }
    return RF_OK;
}
#endif
