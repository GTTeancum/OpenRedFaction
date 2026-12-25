#ifndef RF_SCENE_HELD_PROPS_INCLUDED
#define RF_SCENE_HELD_PROPS_INCLUDED
/* 464010 (4104a0 -> entity 145c/1460): a character may be placed holding a
 * clutter object in the left (0) or right (1) hand; 420f90 poses it from the
 * hand tag every frame, hiding follows the holder (48a570/48a660), and
 * Drop_Weapon (4b9c20) deletes it. The authored props are indestructible and
 * collide with nothing, so the port keeps only their picture. The nurses'
 * Syringe has its own owner (scene_medic_syringe_owner.inc). */
#define SCENE_HELD_PROPS 2
typedef struct scene_held_prop {
    campaign_clutter_model model;rf_model_materials materials;
    uint32_t ready,actor,handle,dropped,base,textures;int32_t tag;
} scene_held_prop;
static scene_held_prop scene_held_props[SCENE_HELD_PROPS];
uint32_t rf_scene_held_props[4]; /* open, pictures drawn, dropped, skipped at load */
static void scene_held_props_close(void)
{
    uint32_t i;
    for(i=0;i<SCENE_HELD_PROPS;i++){
        rf_model_materials_close(&scene_held_props[i].materials);
        rf_static_render_resource_close(&scene_held_props[i].model.resource);
    }
    memset(scene_held_props,0,sizeof(scene_held_props));
}
/* A missing model or a full table only leaves that hand empty. */
static void scene_held_prop_open(uint32_t actor,uint32_t hand,const char *name,
    rf_vpp *models,rf_vpp *maps,uint32_t map_count)
{
    const uint32_t budget=128*1024;scene_held_prop *p=NULL;rf_model_file *file;uint32_t i,c;int status;
    if(!name[0]||!rf_emitter_name_lookup(&name,1,"none")||!rf_emitter_name_lookup(&name,1,"syringe"))return;
    for(c=0;c<campaign_clutter_classes.count;c++)
        if(!rf_emitter_name_lookup(&campaign_clutter_classes.items[c].name,1,name))break;
    for(i=0;i<SCENE_HELD_PROPS&&!p;i++)if(!scene_held_props[i].ready)p=scene_held_props+i;
    if(!p||c==campaign_clutter_classes.count||campaign_clutter_classes.items[c].model_kind!=1||
       !(file=malloc(sizeof(*file)))){++rf_scene_held_props[3];return;}
    status=rf_model_compiled_filename(campaign_clutter_classes.items[c].model,p->model.name,".v3m");
    if(!status)status=rf_model_file_open(file,models,p->model.name);
    if(!status)status=rf_static_render_resource_open(file,budget,&p->model.resource);
    if(!status)status=rf_model_materials_open(&p->materials,file,maps,map_count,budget);
    if(!status)status=rf_scene_corpse_file_tag(actor+1,hand?"hand_right":"hand_left",0,&p->tag);
    free(file);
    if(status){
        rf_model_materials_close(&p->materials);rf_static_render_resource_close(&p->model.resource);
        memset(p,0,sizeof(*p));++rf_scene_held_props[3];return;
    }
    p->actor=actor;p->handle=campaign_npc_bodies[actor].registration.handle;p->ready=1;++rf_scene_held_props[0];
}
static void scene_held_props_open(rf_vpp *models,rf_vpp *maps,uint32_t map_count)
{
    uint32_t i;char hands[2][RF_LEVEL_NAME_CAPACITY];
    scene_held_props_close();memset(rf_scene_held_props,0,sizeof(rf_scene_held_props));
    for(i=0;i<campaign_npc_body_count&&i<campaign_seeds.records.count;i++){
        if(!campaign_npc_bodies[i].registration.view||rf_level_entity_hands_read(campaign_seeds.records.items+i,hands))continue;
        scene_held_prop_open(i,0,hands[0],models,maps,map_count);
        scene_held_prop_open(i,1,hands[1],models,maps,map_count);
    }
}
static void scene_held_props_drop(uint32_t handle)
{
    uint32_t i;
    for(i=0;i<SCENE_HELD_PROPS;i++)if(scene_held_props[i].ready&&scene_held_props[i].handle==handle&&!scene_held_props[i].dropped){
        scene_held_props[i].dropped=1;++rf_scene_held_props[2];}
}
#endif
