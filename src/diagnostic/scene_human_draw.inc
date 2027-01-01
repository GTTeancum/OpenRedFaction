/* Two-player split screen: drawing the human that is not live, in the live
 * human's view (docs/SPLIT-SCREEN-2P.md). Both humans share the first one's
 * skeleton and motions; the second may show another character when that model
 * has the same bones, otherwise it shows the first human's. A dead human is
 * not drawn: humans leave no corpse until they respawn. */
uint32_t rf_scene_human_draw[8]; /* humans loaded, own second model, load status, draws, weapon draws, culled, draw status, second motion bones */
typedef struct scene_human_model {
    rf_entity_render_models owned;const rf_entity_render_model *model;
    rf_model_materials bundle;const rf_model_materials *materials;uint32_t base,textures;
    int32_t hand;
} scene_human_model;
static scene_human_model scene_human_models[2];
static const rf_animation_model_view *scene_human_second_view; /* the second human's pose, published by the driver */
static void scene_human_models_close(void)
{
    uint32_t i;
    for(i=0;i<2;i++){rf_entity_render_models_close(&scene_human_models[i].owned);rf_model_materials_close(&scene_human_models[i].bundle);}
    memset(scene_human_models,0,sizeof(scene_human_models));
}
/* The bots' copy of a model when they use it, else our own. bones receives
 * the skeleton for comparison. */
static int scene_human_model_open(scene_human_model *h,rf_vpp *meshes,const char *name,rf_model_bone *bones,uint32_t *count)
{
    rf_model_file file;rf_model_attachment attachment;uint32_t i;int status;void *payload;
    memset(&file,0,sizeof(file));*count=0;
    status=rf_model_file_open(&file,meshes,name);if(status)return status;
    for(i=0;i<file.section_count;++i)if(file.sections[i].type==0x424f4e45) {
        if(file.sections[i].size>4+256*56)return RF_RANGE;
        payload=malloc(file.sections[i].size);if(!payload)return RF_IO;
        status=rf_vpp_read(meshes,&file.entry,file.sections[i].offset,payload,file.sections[i].size);
        if(!status)status=rf_model_decode_bones(payload,file.sections[i].size,bones,50,count);
        free(payload);if(status)return status;
    }
    if(!*count)return RF_FORMAT;
    for(i=0;i<campaign_skeletons.count && i<campaign_render_models.count;i++)
        if(!strcmp(campaign_skeletons.items[i].model,name))h->model=campaign_render_models.items+i;
    if(!h->model) {
        rf_entity_skeleton skeleton={0};rf_entity_skeletons one={0};
        if(strlen(name)>=sizeof(skeleton.model))return RF_RANGE;
        strcpy(skeleton.model,name);skeleton.bones=bones;skeleton.count=*count;one.items=&skeleton;one.count=1;
        status=rf_entity_render_models_open(&one,meshes,512*1024,&h->owned);if(status)return status;
        h->model=h->owned.items;
    }
    h->hand=-1;
    for(i=0;i<64 && h->hand<0;i++) {
        if(rf_model_file_attachment(&h->model->file,0,i,&attachment))break;
        if(!strcmp(attachment.name,"primary_weapon_1"))h->hand=(int32_t)i;
    }
    return RF_OK;
}
/* Every human character has the same 25-bone tree; only the names' first word
 * differs (park-, engd-, ...), so the rest of the name is compared. */
static uint32_t scene_human_bones_match(const rf_model_bone *a,uint32_t n,const rf_model_bone *b,uint32_t m)
{
    uint32_t i;if(n!=m)return 0;
    for(i=0;i<n;i++) {
        const char *x=strchr(a[i].name,'-'),*y=strchr(b[i].name,'-');
        if(a[i].parent!=b[i].parent || strcmp(x?x:a[i].name,y?y:b[i].name))return 0;
    }
    return 1;
}
/* After the first human's textures joined the scene's: bundle/base name
 * them. The second human's textures are appended here. A second character
 * that cannot be loaded or animated falls back to the first human's. */
static int scene_human_models_open(rf_vpp *meshes,const char *tables_path,const char *first_model,
    const rf_model_materials *bundle,uint32_t base,uint32_t textures,rf_materials *materials,
    rf_vpp *maps,uint32_t map_count,uint32_t budget)
{
    rf_model_bone *bones;uint32_t counts[2]={0};scene_human_model *second=scene_human_models+1;int status;
    const char *class_name=rf_scene_mp_second_class,*skin=strcmp(rf_scene_mp_second_skin,"default")?rf_scene_mp_second_skin:"";
    scene_human_models_close();memset(rf_scene_human_draw,0,sizeof(rf_scene_human_draw));
    bones=calloc(100,sizeof(*bones));if(!bones)return RF_IO;
    status=scene_human_model_open(scene_human_models,meshes,first_model,bones,counts);
    if(status){free(bones);return status;}
    scene_human_models[0].materials=bundle;scene_human_models[0].base=base;scene_human_models[0].textures=textures;
    rf_scene_human_draw[0]=1;
    if(class_name[0] && (strcmp(class_name,rf_scene_mp_player_class) || strcmp(rf_scene_mp_second_skin,rf_scene_mp_player_skin))) {
        rf_entity_skeletal_assets *assets=malloc(sizeof(*assets));const char **names=malloc(64*sizeof(*names));rf_material *combined;uint32_t i;
        status=assets && names?rf_entity_skeletal_assets_load(tables_path,class_name,skin,meshes,512*1024,assets):RF_IO;
        if(!status)status=scene_human_model_open(second,meshes,assets->mesh.name,bones+50,counts+1);
        if(!status && !scene_human_bones_match(bones,counts[0],bones+50,counts[1]))status=RF_FORMAT;
        if(!status) {
            for(i=0;i<assets->assets.texture_count;++i)names[i]=assets->assets.textures[i];
            status=rf_model_materials_open_skin(&second->bundle,&second->model->file,names,assets->assets.texture_count,maps,map_count,
                budget>materials->allocated_bytes?budget-materials->allocated_bytes:0);
        }
        if(!status && (uint64_t)materials->count+second->bundle.textures.count>RF_CAMPAIGN_TEXTURE_SLOTS)status=RF_RANGE;
        if(!status) {
            rf_materials *own=&second->bundle.textures;
            combined=realloc(materials->items,(materials->count+own->count)*sizeof(*combined));
            if(!combined)status=RF_IO;
            else {
                materials->items=combined;memcpy(combined+materials->count,own->items,own->count*sizeof(*combined));
                second->base=materials->count;second->textures=own->count;second->materials=&second->bundle;
                materials->count+=own->count;materials->loaded+=own->loaded;materials->missing+=own->missing;
                materials->allocated_bytes+=own->allocated_bytes;
                free(own->items);memset(own,0,sizeof(*own)); /* pixels now the scene's */
            }
        }
        rf_scene_human_draw[2]=(uint32_t)status;rf_scene_human_draw[1]=!status;rf_scene_human_draw[7]=counts[1];
        free(assets);free(names);
    } else status=RF_NOT_FOUND;
    free(bones);
    if(status) {
        rf_entity_render_models_close(&second->owned);rf_model_materials_close(&second->bundle);
        *second=scene_human_models[0];memset(&second->owned,0,sizeof(second->owned));memset(&second->bundle,0,sizeof(second->bundle));
    }
    rf_scene_human_draw[0]=2;return RF_OK;
}
typedef struct scene_human_hand_context {const scene_human_model *human;const float (*matrices)[12];uint32_t transforms;} scene_human_hand_context;
static int scene_human_hand_transform(void *context,uint32_t model,int32_t tag,const float basis[9],const float position[3],float out_basis[9],float out_position[3])
{
    scene_human_hand_context *c=context;float local[12],posed[12],placed[12];int status;
    if(c->transforms++==0) {
        rf_model_attachment attachment;
        status=rf_model_file_attachment(&c->human->model->file,0,(uint32_t)tag,&attachment);if(status)return status;
        if(attachment.parent<0 || (uint32_t)attachment.parent>=c->human->model->bone_count)return RF_RANGE;
        status=rf_model_attachment_transform(attachment.rotation,attachment.position,local);
        if(!status)status=rf_model_compose_transform(local,c->matrices[attachment.parent],posed);
        if(!status)status=rf_model_place_tag(posed,basis,position,placed);
    } else {
        if(!model || model>campaign_weapon_models.count)return RF_RANGE;
        status=rf_static_model_tag_place(&campaign_weapon_models.items[model-1].tags,tag,basis,position,placed);
    }
    if(!status){memcpy(out_basis,placed,36);memcpy(out_position,placed+9,12);}
    return status;
}
static int32_t scene_human_parked_weapon(void)
{
    uint32_t slot=*(const uint32_t *)scene_player_other(&campaign_equipped_slot);
    const __typeof__(campaign_machine_mode) *machine=scene_player_other(&campaign_machine_mode);
    if(*(const uint32_t *)scene_player_other(&campaign_explicit_unarmed) ||
       (((const __typeof__(campaign_player_view) *)scene_player_other(&campaign_player_view))->flags_810&0x800u))return -1;
    return slot==13 && machine->special?campaign_machine_special_id:campaign_slot_weapon(slot);
}
static int scene_human_draw(scene_stream *stream)
{
    scene_human_ref other;const scene_human_model *h;const rf_animation_model_view *pose;const rf_physics_body *body;
    scene_weapon_context c={0};rf_model_projection view;float prepared[50][12];uint16_t generations[50];
    uint32_t lod,batch,k;int32_t weapon;int status;
    if(!scene_human_other(&other) || !stream->npc_memory)return RF_OK;
    h=scene_human_models+other.index;pose=other.index?scene_human_second_view:campaign_player_model;body=scene_human_other_body();
    if(!h->model || !h->materials || !pose || !pose->matrices || !pose->playback || pose->bone_count!=h->model->bone_count)return RF_OK;
    if(scene_view_sphere_outside(stream,other.position,SCENE_ACTOR_CULL_RADIUS)){++rf_scene_human_draw[5];return RF_OK;}
    c.stream=stream;
    c.buffers.cache=stream->npc_memory;c.buffers.clip=(float(*)[3])((uint8_t*)stream->npc_memory+4096*32);
    c.buffers.second=(float(*)[3])((uint8_t*)stream->npc_memory+4096*44);
    c.buffers.vertices=(uint8_t(*)[40])((uint8_t*)stream->npc_memory+4096*56);c.buffers.capacity=4096;
    c.attributes=(rf_model_render_output){1,{255,255,255},255,1,1};
    c.planes.near_depth=.1f;c.planes.far_depth=1000;c.projection.scale[0]=320;c.projection.scale[1]=240;c.projection.clamp=1;
    memset(prepared,0,sizeof(prepared));memset(generations,0,sizeof(generations));
    status=rf_model_prepare_skinning((const float (*)[12])h->model->stored,pose->matrices,pose->bone_count,
        (uint16_t)pose->playback->generation,prepared,generations,50);if(status)return status;
    status=rf_model_local_view(&stream->npc_view,body->state.position,body->state.orientation,&view);if(status)return status;
    c.light_color=scene_player_light(stream,rf_scene_player_context[0]&1u?0:1,&body->state);c.facing=body->state.orientation;
    scene_model_light(stream,c.light_color,c.facing,c.facing,body->state.position,0,&c.lights);
    for(lod=0;lod<h->model->file.lod_count;++lod) {
        const rf_model_geometry *geometry=h->model->lods+lod;uint32_t previous;
        for(previous=0;previous<lod;++previous)if(h->model->file.lods[previous].section_index==h->model->file.lods[lod].section_index)break;
        if(previous<lod)continue;
        for(batch=0;batch<geometry->batch_count;++batch) {
            uint32_t start=stream->mesh->count,emitted,slot,material=geometry->batches[batch].material;
            if(material==UINT32_MAX)continue;if(material>=h->materials->count)return RF_FORMAT;
            memcpy(&slot,h->materials->items[material].record.bytes+0x10,4);if(slot>=h->textures)return RF_FORMAT;
            status=scene_model_retain(stream,geometry,batch,(const float (*)[12])prepared,pose->bone_count,&view,h->base+slot,&c.lights);
            if(status==RF_OK)continue;
            if(status!=RF_NOT_FOUND)return status;
            status=scene_model_scratch_prepare(&c.buffers,geometry->batches[batch].vertices);if(status)return status;
            status=rf_model_geometry_render_batch(geometry,batch,(const float (*)[12])prepared,pose->bone_count,&view,&c.lights,&c.attributes,&c.buffers);if(status)return status;
            status=rf_preview_model_emit(geometry,batch,&c.buffers,stream->npc_indices,stream->npc_pool,&view,&c.planes,&c.projection,
                &c.attributes,stream->mesh,stream->capacity,&emitted);if(status)return status;
            for(k=start;k<stream->mesh->count;++k)stream->mesh->vertices[k].material=h->base+slot;
        }
    }
    ++rf_scene_human_draw[3];
    weapon=scene_human_parked_weapon();
    if(weapon>=0 && weapon<64 && h->hand>=0) {
        rf_weapon_hand_source source={0};rf_weapon_hand_ops ops={campaign_weapon_tag,scene_human_hand_transform};
        scene_human_hand_context hand={h,pose->matrices,0};rf_weapon_hand_placement placed;uint32_t state[20]={0};
        uint32_t model=rf_weapon_world_model_token(campaign_weapon_models.weapons,weapon);
        if(!model)return RF_OK; /* no world model loaded for it */
        source.actor_model=1;source.weapon=weapon;source.hand_count=1;source.hands[0]=h->hand;
        memcpy(source.position,body->state.position,12);memcpy(source.basis,body->state.orientation,36);
        status=rf_weapon_place_in_hand(&source,0,campaign_weapon_models.weapons,&ops,&hand,&placed);
        if(status==RF_NOT_FOUND)return RF_OK;if(status)return status;
        state[0]=0x80;status=scene_weapon_submit(&c,model,&placed,state);if(status)return status;
        ++rf_scene_human_draw[4];
    }
    return RF_OK;
}
