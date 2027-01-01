#ifndef RF_SCENE_PIECES_INC
#define RF_SCENE_PIECES_INC
/* Thrown pieces and worn helmets. Reconstructed from RF.exe:
 *   426845 every shot of a weapon with "$Shells Ejected:" throws a casing, or
 *          sets a timer (entity+1374) of "+Primary Pause Time Before Eject:".
 *   42a1d0 casing: only within 64 m; out of the first-person gun's
 *          shell_eject_1 (shell_eject_2 for the Machine Pistol's second
 *          magazine), a class's own shell_eject_1, or the hand. It falls
 *          through everything (body flag 10 is cleared).
 *   425578, 419d18 -> 419df0 a reload drops "$Clips Ejected:" two thirds of
 *          "+Drop Pause Time:" later, .6 below the first-person clip_eject_1.
 *   4238d7, 422209 a character with the level's helmet switch wears its class's
 *          "$Helmet V3D Filename:" at the tag "helmet"; its corpse keeps it.
 *   4c5f3e -> 429d40 a round to the head knocks the helmet off.
 *   410257, 4194c8 -> 4133c0 a destroyed prop, robot or vehicle flies apart into
 *          the parts of its "$Debris Filename:".
 *   412ad0, 412c10, 412d90 life, bounce sound and the fade of the last second.
 * rf/pieces.h fills the requests. Splashes in water are not made here. */
enum {SCENE_PIECE_MODELS=72,SCENE_PIECE_POOL=64,SCENE_PIECE_TEXTURES=16,SCENE_PIECE_BUDGET=1024*1024,SCENE_PIECE_TABLE=192};
typedef struct scene_piece_model {
    char name[64];scene_driller_resources *resource;uint16_t slots[SCENE_PIECE_TEXTURES];uint32_t merged;
} scene_piece_model;
typedef struct scene_piece {
    uint32_t active,model,part,falls_free,bounces,flags;float left_ms;int32_t set,voice;uint32_t material;
    rf_physics_body body;uint32_t object_flags;float position[3],basis[9],radius;
} scene_piece;
typedef struct scene_piece_weapon {
    int16_t shell,clip,shell_set,clip_set;float base[3],speed,pause,drop;
} scene_piece_weapon;
static struct {
    scene_piece_model models[SCENE_PIECE_MODELS];uint32_t model_count,bytes,ready;
    scene_piece_weapon weapons[64];
    struct {int16_t helmet,wreck,wreck_set;} classes[SCENE_PIECE_TABLE];
    int16_t *clutter;int16_t *clutter_set;float *clutter_speed;uint32_t clutter_count;
    scene_piece pool[SCENE_PIECE_POOL];
    uint8_t *worn;int16_t *helmet_tag;uint32_t actors;
    rf_random_state random;int32_t helmet_set;
} scene_pieces;
/* Casings and clips still to come: shooter handle (0: this pass's player). */
static struct {uint32_t handle,slot,clip;int32_t weapon;float left;} scene_piece_due[32];
/* First-person ejection points of the last drawn pose, in the eye frame. */
static struct {float point[3][3];uint32_t valid[3];} scene_piece_ports[2];
static uint32_t scene_piece_reload[2];
/* models, skipped models, bytes, casings, clips, helmets off, wreck parts, bounce sounds, helmets worn, drawn, recycled, last status */
uint32_t rf_scene_pieces[12];
static void scene_pieces_reset(void)
{
    uint32_t i;for(i=0;i<SCENE_PIECE_POOL;i++)if(scene_pieces.pool[i].active)rf_physics_body_close(&scene_pieces.pool[i].body);
    memset(scene_pieces.pool,0,sizeof(scene_pieces.pool));memset(scene_piece_due,0,sizeof(scene_piece_due));
    memset(scene_piece_ports,0,sizeof(scene_piece_ports));memset(scene_piece_reload,0,sizeof(scene_piece_reload));
}
static void scene_pieces_close(void)
{
    uint32_t i;scene_pieces_reset();
    for(i=0;i<scene_pieces.model_count;i++)scene_driller_resources_close(&scene_pieces.models[i].resource);
    free(scene_pieces.clutter);free(scene_pieces.clutter_set);free(scene_pieces.clutter_speed);
    free(scene_pieces.worn);free(scene_pieces.helmet_tag);memset(&scene_pieces,0,sizeof(scene_pieces));
}
/* ---- loading ---- */
static int16_t scene_piece_model_open(const char *name,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count)
{
    scene_piece_model *m;scene_driller_resources *r=NULL;rf_model_file *file=NULL;uint32_t i,left;int status;
    if(!name || !name[0] || scene_piece_same(name,"none") || strlen(name)>=sizeof(m->name))return -1;
    for(i=0;i<scene_pieces.model_count;i++)if(scene_piece_same(name,scene_pieces.models[i].name))
        return scene_pieces.models[i].resource?(int16_t)i:-1;
    if(scene_pieces.model_count==SCENE_PIECE_MODELS){++rf_scene_pieces[1];return -1;}
    m=scene_pieces.models+scene_pieces.model_count++;strcpy(m->name,name);left=SCENE_PIECE_BUDGET-scene_pieces.bytes;
    r=calloc(1,sizeof(*r));file=malloc(sizeof(*file));status=r && file?RF_OK:RF_IO;
    if(!status)status=rf_model_compiled_filename(name,r->model,".v3m");
    if(!status)status=rf_model_file_open(file,meshes,r->model);
    if(!status)status=rf_static_render_resource_open(file,left,&r->render);
    if(!status)status=rf_model_materials_open(&r->materials,file,maps,map_count,left-r->render.allocated_bytes);
    if(!status && r->materials.textures.count>SCENE_PIECE_TEXTURES)status=RF_RANGE;
    free(file);
    if(status){scene_driller_resources_close(&r);++rf_scene_pieces[1];rf_scene_pieces[11]=(uint32_t)status;return -1;}
    scene_pieces.bytes+=r->render.allocated_bytes+r->materials.resident_bytes;m->resource=r;
    ++rf_scene_pieces[0];rf_scene_pieces[2]=scene_pieces.bytes;return (int16_t)(m-scene_pieces.models);
}
static void scene_piece_vector(const char *s,float out[3])
{
    uint32_t k;for(k=0;k<3;k++){while(*s && *s!='-' && *s!='.' && !(*s>='0' && *s<='9'))++s;out[k]=scene_piece_number(s);
        while(*s=='-' || *s=='.' || (*s>='0' && *s<='9'))++s;}
}
static uint32_t scene_piece_key(const char *line,const char *key,const char **value)
{
    uint32_t n=(uint32_t)strlen(key),i;
    for(i=0;i<n;i++){int a=line[i],b=key[i];if((a>='A' && a<='Z'?a+32:a)!=(b>='A' && b<='Z'?b+32:b))return 0;}
    *value=line+n;return 1;
}
/* kind 0 weapons.tbl, 1 entity.tbl. Only what this level can show is loaded. */
static int scene_piece_table(rf_vpp *tables,uint32_t kind,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp_entry entry;char *text,*line,*next,name[64];const char *value;int32_t id=-1;uint32_t part=0,i;int status;
    status=rf_vpp_find(tables,kind?"entity.tbl":"weapons.tbl",&entry);if(status)return status==RF_NOT_FOUND?RF_OK:status;
    if(!entry.size || entry.size>1024u*1024u)return RF_RANGE;
    text=malloc(entry.size+1u);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status){free(text);return status;}
    text[entry.size]=0;
    for(line=text;line && *line;line=next) {
        char *p=line;next=strpbrk(line,"\r\n");if(next){*next++=0;while(*next=='\r' || *next=='\n')++next;}
        while(*p==' ' || *p=='\t')++p;
        if(p[0]=='/' && p[1]=='/')continue;
        if(scene_flash_text(p,"$Name:",name,sizeof(name))) {
            id=-1;part=0;
            if(!kind)id=rf_weapon_name_find(&campaign_weapon_supply.names,name);
            else for(i=0;i<campaign_seeds.class_count && i<SCENE_PIECE_TABLE;i++) {
                const char *own;if(!scene_turret_class_name(&campaign_seeds,i,&own) && scene_piece_same(own,name)){id=(int32_t)i;break;}
            }
            if(!kind && id>=64)id=-1;continue;
        }
        if(id<0)continue;
        if(kind) {
            if(scene_flash_text(p,"$Debris Filename:",name,sizeof(name)))scene_pieces.classes[id].wreck=scene_piece_model_open(name,meshes,maps,map_count);
            else if(scene_flash_text(p,"$Helmet V3D Filename:",name,sizeof(name)))scene_pieces.classes[id].helmet=scene_piece_model_open(name,meshes,maps,map_count);
            continue;
        }
        {
            scene_piece_weapon *w=scene_pieces.weapons+id;
            if(scene_piece_key(p,"$Shells Ejected:",&value))part=1;
            else if(scene_piece_key(p,"$Clips Ejected:",&value))part=2;
            else if(p[0]=='$')part=0;
            if(!part)continue;
            if(p[0]=='$'){while(*p && *p!=':')++p;if(*p)++p;while(*p==' ' || *p=='\t')++p;if(!*p)continue;}
            if(scene_flash_text(p,"+V3D:",name,sizeof(name))){int16_t m=scene_piece_model_open(name,meshes,maps,map_count);if(part==1)w->shell=m;else w->clip=m;}
            else if(scene_flash_text(p,"+Custom Sound Set:",name,sizeof(name))){int16_t set=(int16_t)scene_piece_set_find(name);if(part==1)w->shell_set=set;else w->clip_set=set;}
            else if(scene_piece_key(p,"+Base Dir:",&value)) {
                double length;scene_piece_vector(value,w->base);length=sqrt((double)w->base[0]*w->base[0]+(double)w->base[1]*w->base[1]+(double)w->base[2]*w->base[2]);
                if(length>0)for(i=0;i<3;i++)w->base[i]=(float)(w->base[i]/length);
            } else if(scene_piece_key(p,"+Eject Velocity:",&value)){while(*value==' ' || *value=='\t')++value;w->speed=scene_piece_number(value);}
            else if(scene_piece_key(p,"+Primary Pause Time Before Eject:",&value)){while(*value==' ' || *value=='\t')++value;w->pause=scene_piece_number(value);}
            else if(scene_piece_key(p,"+Drop Pause Time:",&value)){while(*value==' ' || *value=='\t')++value;w->drop=scene_piece_number(value);}
        }
    }
    free(text);return RF_OK;
}
static int scene_piece_clutter(rf_vpp *tables,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp_entry entry;char *text;uint32_t i,n=campaign_clutter_classes.count;int status;
    if(!n || !campaign_clutter_bodies)return RF_OK;
    scene_pieces.clutter=malloc(n*sizeof(int16_t));scene_pieces.clutter_set=malloc(n*sizeof(int16_t));scene_pieces.clutter_speed=calloc(n,sizeof(float));
    if(!scene_pieces.clutter || !scene_pieces.clutter_set || !scene_pieces.clutter_speed)return RF_IO;
    for(i=0;i<n;i++)scene_pieces.clutter[i]=-2,scene_pieces.clutter_set[i]=-1;
    scene_pieces.clutter_count=n;
    status=rf_vpp_find(tables,"clutter.tbl",&entry);if(status)return status==RF_NOT_FOUND?RF_OK:status;
    if(!entry.size || entry.size>512u*1024u)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    for(i=0;!status && i<campaign_clutter_records.count;i++) {
        const rf_clutter_base_owner *o=campaign_clutter_bodies[i];rf_clutter_gameplay_definition d;uint32_t cls;
        if(!o || o->state.class_index<0 || (cls=(uint32_t)o->state.class_index)>=n || scene_pieces.clutter[cls]!=-2)continue;
        scene_pieces.clutter[cls]=-1;
        if(rf_clutter_gameplay_read(text,entry.size,campaign_clutter_classes.items[cls].name,&d))continue;
        /* 410197: a class with a corpse is replaced by it; 40fef2: an explosion
         * that brings particles of its own throws no wreckage. */
        if(!(d.present&RF_CLUTTER_GAMEPLAY_DEBRIS_MODEL) || (d.corpse[0] && !scene_piece_same(d.corpse,"none")))continue;
        if(d.explosion[0]) {
            rf_vclip_definition clip;if(!rf_vclip_definition_load(tables,d.explosion,65536,&clip) && clip.particle_count>0)continue;
        }
        scene_pieces.clutter[cls]=scene_piece_model_open(d.debris_model,meshes,maps,map_count);
        scene_pieces.clutter_set[cls]=(int16_t)scene_piece_set_find(d.debris_sound);
        scene_pieces.clutter_speed[cls]=d.present&RF_CLUTTER_GAMEPLAY_DEBRIS_VELOCITY?d.debris_velocity:0;
    }
    free(text);return status;
}
static void scene_pieces_wear(void)
{
    uint32_t i;
    scene_pieces.worn=calloc(campaign_npc_body_count+1u,1);scene_pieces.helmet_tag=malloc((campaign_npc_body_count+1u)*sizeof(int16_t));
    if(!scene_pieces.worn || !scene_pieces.helmet_tag)return;
    scene_pieces.actors=campaign_npc_body_count;
    for(i=0;i<campaign_npc_body_count && i<campaign_seeds.records.count;i++) {
        uint32_t cls=campaign_seeds.items[i].class_index,switches=0;int32_t tag=-1;
        scene_pieces.helmet_tag[i]=-1;
        if(cls>=SCENE_PIECE_TABLE || scene_pieces.classes[cls].helmet<0 || rf_scene_mp[0] ||
           rf_level_entity_switches_read(campaign_seeds.records.items+i,&switches) || !(switches&RF_ENTITY_SWITCH_HELMET) ||
           rf_scene_corpse_file_tag(i+1,"helmet",0,&tag) || tag<0)continue;
        scene_pieces.helmet_tag[i]=(int16_t)tag;scene_pieces.worn[i]=1;++rf_scene_pieces[8];
    }
}
/* Every failure here only leaves pieces out: they are never worth a level. */
static void scene_pieces_open(const char *tables_path,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp tables={0};uint32_t i;int status;
    scene_pieces_close();memset(rf_scene_pieces,0,sizeof(rf_scene_pieces));
    for(i=0;i<64;i++){scene_pieces.weapons[i].shell=scene_pieces.weapons[i].clip=scene_pieces.weapons[i].shell_set=scene_pieces.weapons[i].clip_set=-1;}
    for(i=0;i<SCENE_PIECE_TABLE;i++)scene_pieces.classes[i].helmet=scene_pieces.classes[i].wreck=scene_pieces.classes[i].wreck_set=-1;
    scene_pieces.random.value=1;scene_pieces.helmet_set=scene_piece_set_find("helmet clatter"); /* 41d9e1 */
    if(!tables_path || !campaign_weapon_supply.names.count || rf_vpp_open(&tables,tables_path))return;
    status=scene_piece_table(&tables,0,meshes,maps,map_count);
    if(!status)status=scene_piece_table(&tables,1,meshes,maps,map_count);
    if(!status)status=scene_piece_clutter(&tables,meshes,maps,map_count);
    rf_vpp_close(&tables);if(status)rf_scene_pieces[11]=(uint32_t)status;
    scene_pieces_wear();scene_pieces.ready=1;
}
/* Textures join the scene's; equal pictures of two pieces are kept once. */
static void scene_pieces_merge(rf_materials *scene)
{
    uint32_t i,t,first=scene->count,j;
    for(i=0;i<scene_pieces.model_count;i++) {
        scene_piece_model *m=scene_pieces.models+i;rf_materials *own;rf_material *grown;
        if(!m->resource)continue;
        own=&m->resource->materials.textures;grown=realloc(scene->items,(scene->count+own->count+1u)*sizeof(*grown));
        if(!grown)return;
        scene->items=grown;
        for(t=0;t<own->count;t++) {
            rf_material *item=own->items+t;
            for(j=first;j<scene->count;j++)if(item->image.rgba && scene->items[j].image.rgba && scene->items[j].image.width==item->image.width &&
                scene->items[j].image.height==item->image.height && scene->items[j].image.bytes==item->image.bytes &&
                !memcmp(scene->items[j].image.rgba,item->image.rgba,item->image.bytes))break;
            if(j<scene->count){m->slots[t]=(uint16_t)j;rf_image_close(&item->image);continue;}
            if(scene->count>=RF_CAMPAIGN_TEXTURE_SLOTS-8u){m->slots[t]=UINT16_MAX;continue;}
            m->slots[t]=(uint16_t)scene->count;scene->items[scene->count++]=*item;++scene->loaded;
            scene->allocated_bytes+=sizeof(*item)+item->image.bytes;memset(&item->image,0,sizeof(item->image));
        }
        for(t=0;t<own->count && m->slots[t]!=UINT16_MAX;t++){}
        m->merged=t==own->count;
    }
}
/* ---- throwing ---- */
static void scene_piece_throw(int16_t model,uint32_t part,const rf_piece_spawn *spawn,int32_t set,uint32_t falls_free)
{
    scene_piece *piece=NULL;const scene_piece_model *m;const rf_entity_material *row;float coefficients[3],radius;uint32_t i;int status;
    if(model<0 || (uint32_t)model>=scene_pieces.model_count || !campaign_surface_palette || spawn->material>=campaign_surface_palette->count)return;
    m=scene_pieces.models+model;if(!m->merged || part>=m->resource->render.part_count)return;
    for(i=0;i<SCENE_PIECE_POOL && !piece;i++)if(!scene_pieces.pool[i].active)piece=scene_pieces.pool+i;
    if(!piece) { /* port limit: the piece nearest its end makes room */
        piece=scene_pieces.pool;for(i=1;i<SCENE_PIECE_POOL;i++)if(scene_pieces.pool[i].left_ms<piece->left_ms)piece=scene_pieces.pool+i;
        ++rf_scene_pieces[10];
    }
    if(piece->active)rf_physics_body_close(&piece->body);
    memset(piece,0,sizeof(*piece));
    row=campaign_surface_palette->materials+spawn->material;
    coefficients[0]=row->elasticity;coefficients[1]=row->friction;coefficients[2]=row->density;
    radius=m->resource->render.sphere_count==1?m->resource->render.spheres[0].radius:m->resource->render.parts[part].radius;
    status=rf_piece_body_open(spawn,radius,coefficients,&piece->body);
    if(status){rf_scene_pieces[11]=(uint32_t)status;memset(piece,0,sizeof(*piece));return;}
    piece->radius=spawn->radius<0?radius:spawn->radius;piece->model=(uint32_t)model;piece->part=part;piece->falls_free=falls_free;
    piece->flags=spawn->flags;piece->left_ms=(float)spawn->life_ms;piece->set=set;piece->voice=-1;piece->material=spawn->material;
    memcpy(piece->position,spawn->position,12);memcpy(piece->basis,spawn->basis,36);piece->active=1;
}
static uint32_t scene_piece_near(const float position[3]) /* 42a250, 419e67 */
{
    double d=0;uint32_t k;for(k=0;k<3;k++)d+=((double)position[k]-campaign_listener_position[k])*((double)position[k]-campaign_listener_position[k]);
    return d<=64.0*64.0;
}
static void scene_piece_wreck(int16_t model,const float position[3],const float basis[9],uint32_t material,float speed,float life,int32_t set)
{
    const rf_static_render_resource *r;uint32_t i;rf_piece_spawn spawn;
    if(!scene_pieces.ready || model<0 || (uint32_t)model>=scene_pieces.model_count || !scene_pieces.models[model].resource)return;
    r=&scene_pieces.models[model].resource->render;
    for(i=0;i<r->part_count;i++)
        if(!rf_piece_wreck(position,basis,material,0,r->parts[i].offset,r->parts[i].radius,speed,life,0,&scene_pieces.random,&spawn)) {
            scene_piece_throw(model,i,&spawn,set,0);++rf_scene_pieces[6];
        }
}
static void scene_piece_wreck_clutter(const rf_clutter_base_owner *o)
{
    uint32_t cls=o->state.class_index<0?UINT32_MAX:(uint32_t)o->state.class_index,material;
    if(!scene_pieces.ready || cls>=scene_pieces.clutter_count)return;
    material=(uint32_t)campaign_clutter_classes.items[cls].material;
    scene_piece_wreck(scene_pieces.clutter[cls],o->state.position,o->matrix,material,scene_pieces.clutter_speed[cls],4000,scene_pieces.clutter_set[cls]);
}
static void scene_piece_wreck_class(uint32_t cls,const float position[3],const float basis[9],uint32_t material)
{if(scene_pieces.ready && cls<SCENE_PIECE_TABLE)scene_piece_wreck(scene_pieces.classes[cls].wreck,position,basis,material,8,10000,-1);}
/* The ejection tags of this frame's first-person pose. */
static void scene_piece_view_ports(const scene_stream *s,const rf_player_weapon *w,const rf_model_projection *view)
{
    uint32_t i,human=scene_pass_human();float scale;
    for(i=0;i<3;i++)scene_piece_ports[human].valid[i]=w && w->has_eject_tag[i] &&
        scene_player_tag_eye(s,w,view,w->eject_tag+i,scene_piece_ports[human].point[i],&scale);
}
/* The ejection tag of the drawn first-person weapon, in world space. */
static uint32_t scene_piece_view_port(const scene_stream *s,uint32_t which,float out[3])
{
    const rf_visibility_view *v=&s->particle_camera.view;const float *e;uint32_t k,human=scene_pass_human();
    if(which==2 && !scene_piece_ports[human].valid[2])which=0;
    if(!scene_piece_ports[human].valid[which])return 0;
    e=scene_piece_ports[human].point[which];
    for(k=0;k<3;k++)out[k]=v->origin[k]+v->basis[k]*e[0]+v->basis[3+k]*e[1]+v->basis[6+k]*e[2];
    return 1;
}
static uint32_t scene_piece_npc_port(uint32_t slot,uint32_t clip,float out[3],float basis[9])
{
    campaign_npc_body *o=campaign_npc_bodies+slot;campaign_weapon_pose_context context={0};int32_t tag=-1;
    if(slot>=campaign_model_owner_count)return 0;
    if((clip || rf_scene_corpse_file_tag(slot+1,"shell_eject_1",0,&tag) || tag<0) && !o->weapon_hand_count)return 0;
    if(clip || tag<0)tag=o->weapon_hands[0];
    return !campaign_weapon_transform(&context,slot+1,tag,campaign_model_owners[slot].basis,campaign_model_owners[slot].position,basis,out);
}
static void scene_piece_eject(const scene_stream *s,uint32_t slot,int32_t weapon,uint32_t clip)
{
    const scene_piece_weapon *w;float port[3],eye[9],tag[9];const float *carrier;rf_piece_spawn spawn;uint32_t k;int status;
    if(!scene_pieces.ready || weapon<0 || weapon>=64)return;
    w=scene_pieces.weapons+weapon;if((clip?w->clip:w->shell)<0 || (!clip && !(w->speed>0)))return;
    if(slot==UINT32_MAX) {
        memcpy(eye,s->particle_camera.view.basis,36);
        carrier=scene_actor_body.state.velocity;
        if(!scene_piece_view_port(s,clip?2:weapon==rf_weapon_name_find(&campaign_weapon_supply.names,"Machine Pistol Special"),port))return;
        if(clip)for(k=0;k<3;k++)port[k]-=.6f*eye[3+k];
    } else {
        if(slot>=campaign_npc_body_count || !campaign_npc_bodies[slot].registration.view || !scene_piece_npc_port(slot,clip,port,tag))return;
        memcpy(eye,campaign_model_owners[slot].basis,36);carrier=campaign_npc_bodies[slot].body.state.velocity;
    }
    if(!scene_piece_near(port))return;
    status=clip?rf_piece_clip(port,eye,carrier,&spawn):rf_piece_shell(port,w->base,w->speed,eye,carrier,slot==UINT32_MAX,&scene_pieces.random,&spawn);
    if(status)return;
    scene_piece_throw(clip?w->clip:w->shell,0,&spawn,clip?w->clip_set:w->shell_set,!clip);++rf_scene_pieces[clip?4:3];
}
static void scene_piece_later(uint32_t handle,uint32_t slot,int32_t weapon,uint32_t clip,float seconds)
{
    uint32_t i,free_at=UINT32_MAX;
    for(i=0;i<32;i++)if(!(scene_piece_due[i].left>0)){if(free_at==UINT32_MAX)free_at=i;}
        else if(scene_piece_due[i].handle==handle && scene_piece_due[i].clip==clip){free_at=i;break;} /* one timer each */
    if(free_at==UINT32_MAX)return;
    scene_piece_due[free_at].handle=handle;scene_piece_due[free_at].slot=slot;scene_piece_due[free_at].weapon=weapon;
    scene_piece_due[free_at].clip=clip;scene_piece_due[free_at].left=seconds;
}
/* One accepted shot, and the start of a reload. slot UINT32_MAX: the player. */
static void scene_piece_shot(const scene_stream *s,uint32_t slot,int32_t weapon,uint32_t alternate)
{
    if(!scene_pieces.ready || weapon<0 || weapon>=64 || scene_pieces.weapons[weapon].shell<0)return;
    if(scene_pieces.weapons[weapon].pause>0 && !alternate)
        scene_piece_later(slot==UINT32_MAX?UINT32_MAX:campaign_npc_bodies[slot].registration.handle,slot,weapon,0,scene_pieces.weapons[weapon].pause);
    else scene_piece_eject(s,slot,weapon,0);
}
static void scene_piece_reloading(uint32_t slot,int32_t weapon)
{
    if(!scene_pieces.ready || weapon<0 || weapon>=64 || scene_pieces.weapons[weapon].clip<0)return;
    scene_piece_later(slot==UINT32_MAX?UINT32_MAX:campaign_npc_bodies[slot].registration.handle,slot,weapon,1,scene_pieces.weapons[weapon].drop*.6666f+.001f);
}
static void scene_piece_player_step(const scene_stream *s,uint32_t shot,uint32_t reload_left,uint32_t alternate)
{
    uint32_t human=scene_pass_human();int32_t weapon=campaign_selected_weapon();
    if(shot)scene_piece_shot(s,UINT32_MAX,weapon,alternate);
    if(reload_left>scene_piece_reload[human])scene_piece_reloading(UINT32_MAX,weapon);
    scene_piece_reload[human]=reload_left;
}
/* 4c5f04..4c5f3e: a round (its velocity) met this character's head. */
static void scene_piece_helmet_hit(uint32_t slot,const float shot[3])
{
    float transform[12];uint32_t room,flags,cls;rf_piece_spawn spawn;
    if(!scene_pieces.ready || !scene_pieces.worn || slot>=scene_pieces.actors || slot>=campaign_npc_body_count || !scene_pieces.worn[slot])return;
    cls=campaign_seeds.items[slot].class_index;
    if(scene_medic_syringe_parent_pose(campaign_npc_bodies+slot,scene_pieces.helmet_tag[slot],transform,&room,&flags))return;
    if(rf_piece_helmet(transform+9,transform,shot,campaign_npc_bodies[slot].body.state.velocity,&scene_pieces.random,&spawn))return;
    scene_pieces.worn[slot]=0;++rf_scene_pieces[5];scene_piece_throw(scene_pieces.classes[cls].helmet,0,&spawn,scene_pieces.helmet_set,0);
}
/* ---- moving ---- */
typedef struct scene_piece_query {scene_stream *stream;const scene_piece *piece;uint32_t material,hits;} scene_piece_query;
static int scene_piece_sweep(const rf_physics_body_state *body,rf_physics_solid_hit *out,uint32_t *matched,void *context)
{
    scene_piece_query *q=context;rf_geometry_world_sweep_hit world;float delta[3];uint32_t i,found,solid=UINT32_MAX,face=0,texture,material=0,k;int status;
    *matched=0;if(q->piece->falls_free)return RF_OK;
    for(k=0;k<3;k++)delta[k]=body->next_position[k]-body->position[k];
    status=rf_geometry_collision_world_sweep(q->stream->collision,0x404u|(q->piece->radius<.05f?0x100u:0),body->position,delta,q->piece->radius,1,&world,matched);
    if(status)return status;
    if(*matched){out->fraction=world.hit.fraction;memcpy(out->point,world.hit.point,12);memcpy(out->normal,world.hit.normal,12);face=world.face;}
    for(i=0;i<campaign_movers.count;i++) {
        const rf_collision_solid_view *view=campaign_movers.views+i;rf_collision_sweep_room_hit local;rf_collision_ray_hit moved;
        if(scene_mover_sweep_misses(i,body->position,delta,q->piece->radius))continue;
        status=rf_collision_solid_preferred(view,NULL,0x400u,body->position,delta,q->piece->radius,*matched?out->fraction:1,&local,&found);if(status)return status;
        if(!found || (*matched && local.tree.hit.fraction>=out->fraction))continue;
        status=rf_collision_contact_world(&local.tree.hit,view->output_origin,view->output_matrix,&moved);if(status)return status;
        out->fraction=moved.fraction;memcpy(out->point,moved.point,12);memcpy(out->normal,moved.normal,12);solid=i;face=local.tree.face_index;*matched=1;
    }
    if(!*matched)return RF_OK;
    if(out->fraction>=1){*matched=0;return RF_OK;}
    if(scene_detached_contact_material(NULL,solid,face,&texture,&material) || material>=campaign_surface_palette->count)material=0;
    out->elasticity=campaign_surface_palette->materials[material].elasticity;out->friction=campaign_surface_palette->materials[material].friction;
    q->material=material;++q->hits;return RF_OK;
}
static void scene_piece_sound(scene_piece *p,uint32_t contact) /* 412c6a..412d7c */
{
    campaign_pain_audio_context audio={&combat_sound_random,0,rf_scene_weapon_audio,1};int32_t sample=-1;uint32_t low,high,row=contact<10?contact:0;
    if((p->flags&RF_PIECE_ONE_SOUND) && p->bounces)return;
    ++p->bounces;
    if(p->voice>=0 && campaign_pain_audio_playing(NULL,p->voice))return;
    if(p->set>=0 && (uint32_t)p->set<scene_piece_audio.set_count) {
        const scene_piece_sound_set *set=scene_piece_audio.sets+p->set;uint32_t draw=0,count;
        if(set->all)row=0;
        count=set->count[row];if(count>1){rf_random_next(&combat_sound_random,&draw);draw%=count;}
        if(count)sample=set->samples[row][draw];
    }
    if(sample<0) {
        float loud=rf_piece_bounce_loudness(p->radius);uint32_t turn;
        for(turn=0;turn<2 && sample<0;turn++) {
            uint32_t other=turn?1u:p->material;int32_t pick;
            low=other<row?other:row;high=other<row?row:other;if(turn){low=1<row?1:row;high=1<row?row:1;}
            if(high>9)continue;
            pick=rf_piece_bounce_sample(scene_piece_audio.count[low][high],loud);
            if(pick>=0)sample=scene_piece_audio.hits[scene_piece_audio.first[low][high]+pick];
        }
    }
    if(sample<0){++rf_scene_piece_audio[3];return;}
    p->voice=campaign_pain_audio_play_voice(&audio,p->position,sample);
    if(audio.status)++rf_scene_piece_audio[4];else{++rf_scene_piece_audio[2];++rf_scene_pieces[7];}
}
static int scene_pieces_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i;int status;
    if(!scene_pieces.ready || !s->collision || !campaign_surface_palette)return RF_OK;
    for(i=0;i<32;i++)if(scene_piece_due[i].left>0 && (scene_piece_due[i].left-=scene_step_seconds)<=0) {
        uint32_t slot=scene_piece_due[i].slot;scene_piece_due[i].left=0;
        if(slot!=UINT32_MAX && (slot>=campaign_npc_body_count || campaign_npc_bodies[slot].registration.handle!=scene_piece_due[i].handle || campaign_npc_bodies[slot].damage.effects.health<=0))continue;
        if(slot==UINT32_MAX && campaign_player_damage.state.effects.health<=0)continue;
        scene_piece_eject(s,slot,scene_piece_due[i].weapon,scene_piece_due[i].clip);
    }
    for(i=0;i<SCENE_PIECE_POOL;i++)if(scene_pieces.pool[i].active) {
        scene_piece *p=scene_pieces.pool+i;scene_piece_query query={s,p,0,0};rf_physics_solid_step_report report;float before[3];double surface;
        p->left_ms-=scene_step_seconds*1000.0f;
        if(p->left_ms<=0){rf_physics_body_close(&p->body);p->active=0;continue;}
        memcpy(before,p->position,12);
        status=rf_physics_piece_step(&p->body.state,scene_step_seconds,scene_gravity.acceleration,&p->object_flags,p->position,p->basis,
            scene_piece_sweep,&query,&scene_pieces.random,&report);
        if(status){rf_scene_pieces[11]=(uint32_t)status;rf_physics_body_close(&p->body);p->active=0;continue;}
        if(query.hits)scene_piece_sound(p,query.material);
        if(p->position[1]<before[1] && s->liquid_rooms && scene_water_surface(s,p->position,&surface) && before[1]>surface && p->position[1]<=surface) {
            float point[3]={p->position[0],(float)surface,p->position[2]}; /* 412b40 */
            status=scene_water_splash_piece(s,point,p->radius,frame);if(status)return status;
        }
    }
    return RF_OK;
}
/* ---- drawing ---- */
static int scene_piece_draw_model(scene_stream *stream,const scene_piece_model *m,uint32_t only,
    const float position[3],const float basis[9],uint32_t alpha)
{
    const rf_static_render_resource *resource=&m->resource->render;rf_model_render_buffers buffers={0};rf_model_lighting lights={0};rf_model_projection view;
    rf_model_render_output attributes={1,{255,255,255},255,1,1};rf_model_clip_planes planes={0};rf_model_clip_projection projection={0};
    uint32_t part,batch,k;float origin[3];int status;
    buffers.cache=stream->npc_memory;buffers.clip=(float(*)[3])((uint8_t*)stream->npc_memory+4096*32);
    buffers.vertices=(uint8_t(*)[40])((uint8_t*)stream->npc_memory+4096*56);buffers.capacity=4096;
    planes.near_depth=.1f;planes.far_depth=1000;projection.scale[0]=320;projection.scale[1]=240;projection.clamp=1;
    memcpy(origin,position,12);
    if(only!=UINT32_MAX)for(k=0;k<3;k++) /* 516edb: one part alone turns about its own origin */
        origin[k]-=resource->parts[only].offset[0]*basis[k]+resource->parts[only].offset[1]*basis[3+k]+resource->parts[only].offset[2]*basis[6+k];
    status=rf_model_local_view(&stream->npc_view,origin,basis,&view);if(status)return status;
    scene_model_light(stream,0,NULL,basis,origin,0,&lights);
    for(part=only==UINT32_MAX?0:only;part<(only==UINT32_MAX?resource->part_count:only+1);part++) {
        uint32_t li=resource->parts[part].first_lod;const rf_static_render_lod *lod;const rf_model_geometry *g;
        if(li>=resource->lod_count)return RF_FORMAT;lod=resource->lods+li;g=&lod->geometry;
        for(batch=0;batch<g->batch_count;batch++) {
            const rf_model_draw_batch *draw=g->batches+batch;uint32_t slot,start=stream->mesh->count,emitted;
            if(draw->material==UINT32_MAX)continue;
            if(draw->material>=m->resource->materials.count)return RF_FORMAT;
            memcpy(&slot,m->resource->materials.items[draw->material].record.bytes+0x10,4);
            if(slot>=SCENE_PIECE_TEXTURES)return RF_FORMAT;slot=m->slots[slot];
            status=alpha<255?RF_NOT_FOUND:scene_model_retain(stream,g,batch,NULL,0,&view,slot,&lights);
            if(status==RF_OK){++rf_scene_pieces[9];continue;}if(status!=RF_NOT_FOUND)return status;
            status=scene_model_scratch_prepare(&buffers,draw->vertices);if(status)return status;
            status=rf_model_geometry_render_static_batch(g,batch,&view,&lights,&attributes,NULL,&buffers);if(status)return status;
            status=rf_preview_static_model_emit(g,batch,&buffers,stream->npc_indices,stream->npc_pool,&view,
                &planes,&projection,&attributes,stream->mesh,stream->capacity,&emitted,lod->planes+draw->first_triangle,NULL);
            if(status==RF_RANGE)return RF_OK; /* a full mesh leaves pieces out */
            if(status)return status;
            for(k=start;k<stream->mesh->count;k++){stream->mesh->vertices[k].material=slot;if(alpha<255)stream->mesh->vertices[k].lightmap=RF_PREVIEW_FADE_TAG|alpha;}
            if(emitted)++rf_scene_pieces[9];
        }
    }
    return RF_OK;
}
static int scene_pieces_draw(scene_stream *stream)
{
    uint32_t i,rejected;int status;
    if(!scene_pieces.ready || !stream->npc_memory)return RF_OK;
    for(i=0;i<SCENE_PIECE_POOL;i++) {
        const scene_piece *p=scene_pieces.pool+i;uint32_t alpha;
        if(!p->active || (alpha=rf_piece_alpha((int32_t)p->left_ms,p->flags))==0)continue;
        if(!rf_visibility_sphere_reject(&stream->particle_camera.frustum,p->position,scene_pieces.models[p->model].resource->render.parts[p->part].radius+.1f,&rejected) && rejected)continue;
        status=scene_piece_draw_model(stream,scene_pieces.models+p->model,p->part,p->position,p->basis,alpha);if(status)return status;
    }
    for(i=0;scene_pieces.worn && i<scene_pieces.actors && i<campaign_npc_body_count;i++) {
        campaign_npc_body *owner=campaign_npc_bodies+i;rf_entity_pose *pose=NULL;const scene_piece_model *m;float transform[12];uint32_t room,flags;
        if(!scene_pieces.worn[i] || (owner->object_flags&(2u|0x4000u)))continue;
        m=scene_pieces.models+scene_pieces.classes[campaign_seeds.items[i].class_index].helmet;if(!m->merged)continue;
        status=campaign_model_pose(i,&pose);if(status || !pose)continue;
        status=campaign_model_pose_ready(i,pose);if(status)return status;
        if(scene_medic_syringe_parent_pose(owner,scene_pieces.helmet_tag[i],transform,&room,&flags) || (flags&0x4000u))continue;
        if(room && room-1<stream->visibility.state.count && !stream->visibility.state.rooms[room-1].visible)continue;
        if(!rf_visibility_sphere_reject(&stream->particle_camera.frustum,transform+9,1,&rejected) && rejected)continue;
        status=scene_piece_draw_model(stream,m,UINT32_MAX,transform+9,transform,255);if(status)return status;
    }
    return RF_OK;
}
#endif
