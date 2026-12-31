#ifndef RF_SCENE_PROP_REMAINS_INC
#define RF_SCENE_PROP_REMAINS_INC
#include "rf/clutter_checkpoint.h"
/* What a destroyed prop leaves in its place. RF.exe 40fe10 lets a prop whose
 * class names a "$Corpse Class Name" stand for 75 ms (4101b1), then makes that
 * class where it stood (4104a0) and only then flags the prop dead (4101f4).
 *
 * The broken versions are extra rows behind the level's own props, so models,
 * skins, collision, damage and drawing treat them as the props they are. Their
 * models and textures are loaded with the level's; what doesn't fit only leaves
 * its prop without a broken version. The object itself is made when needed.
 * Saves hold the level's own rows and one bit for a broken version destroyed
 * as well. */
enum {SCENE_PROP_REMAINS_MAX=384,SCENE_PROP_REMAINS_BYTES=512*1024,SCENE_PROP_REMAINS_GONE=8};
static struct {
    rf_level_clutter *rows;uint32_t *slots,*models;uint32_t authored,count;
} scene_prop_remains;
uint32_t rf_scene_prop_remains[6]; /* rows, without a model, dropped for textures, not made, shown, last uid */
static uint32_t campaign_clutter_authored(void)
{return scene_prop_remains.rows?scene_prop_remains.authored:campaign_clutter_records.count;}
static void scene_prop_remains_close(void)
{free(scene_prop_remains.rows);free(scene_prop_remains.slots);free(scene_prop_remains.models);memset(&scene_prop_remains,0,sizeof(scene_prop_remains));}
static uint32_t scene_prop_class(const char *name)
{
    uint32_t j;
    if(name && *name)for(j=0;j<campaign_clutter_classes.count;j++)
        if(rf_emitter_name_lookup(&campaign_clutter_classes.items[j].name,1,name)==0)return j;
    return UINT32_MAX;
}
static uint32_t scene_prop_uid_used(uint32_t uid)
{uint32_t i;for(i=0;i<campaign_clutter_records.count;i++)if(campaign_clutter_records.items[i].uid==uid)return 1;return 0;}
/* After the level's own rows are read. */
static void scene_prop_remains_open(void)
{
    static const char none[1]="";uint32_t i,n=campaign_clutter_records.count,room=n+SCENE_PROP_REMAINS_MAX,uid=0x7e000000u;
    scene_prop_remains_close();memset(rf_scene_prop_remains,0,sizeof(rf_scene_prop_remains));
    if(!n || n>480)return; /* there are 1,024 objects; ctf06 fills half with lamps */
    for(i=0;i<n;i++) {
        uint32_t j=scene_prop_class(campaign_clutter_records.items[i].class_name);
        if(j!=UINT32_MAX && scene_prop_class(campaign_clutter_classes.items[j].corpse)!=UINT32_MAX)break;
    }
    if(i==n)return;
    scene_prop_remains.rows=calloc(room,sizeof(*scene_prop_remains.rows));scene_prop_remains.slots=malloc(room*sizeof(*scene_prop_remains.slots));
    scene_prop_remains.models=malloc(room*sizeof(*scene_prop_remains.models));
    if(!scene_prop_remains.rows || !scene_prop_remains.slots || !scene_prop_remains.models){scene_prop_remains_close();return;}
    memcpy(scene_prop_remains.rows,campaign_clutter_records.items,n*sizeof(*scene_prop_remains.rows));
    memset(scene_prop_remains.slots,0xff,room*sizeof(*scene_prop_remains.slots));memset(scene_prop_remains.models,0xff,room*sizeof(*scene_prop_remains.models));
    scene_prop_remains.authored=n;
    /* A broken version can have one of its own; a class that names itself ends there. */
    for(i=0;i<n && n<room;i++) {
        uint32_t j=scene_prop_class(scene_prop_remains.rows[i].class_name),k=j==UINT32_MAX?j:scene_prop_class(campaign_clutter_classes.items[j].corpse);
        rf_level_clutter *row=scene_prop_remains.rows+n;
        if(k==UINT32_MAX || k==j || campaign_clutter_classes.items[k].model_kind!=1)continue;
        while(scene_prop_uid_used(uid))++uid;
        memcpy(row->position,scene_prop_remains.rows[i].position,12);memcpy(row->matrix,scene_prop_remains.rows[i].matrix,36);
        row->uid=uid++;row->class_name=campaign_clutter_classes.items[k].name;row->name=row->resource_name=none;row->enabled=1;
        scene_prop_remains.slots[i]=n++;++rf_scene_prop_remains[0];
    }
    campaign_clutter_records.items=scene_prop_remains.rows;campaign_clutter_records.count=scene_prop_remains.count=n;
}
/* Their textures don't fit beside the level's: go without. */
static uint32_t scene_prop_remains_drop(void)
{
    uint32_t i,any=0;
    if(!scene_prop_remains.rows || !campaign_clutter_model_slots)return 0;
    for(i=scene_prop_remains.authored;i<scene_prop_remains.count;i++)if(campaign_clutter_model_slots[i]!=UINT32_MAX) {
        campaign_clutter_model_slots[i]=UINT32_MAX;++rf_scene_prop_remains[2];any=1;
    }
    return any;
}
/* Before the bodies: a row without a body has no model for the scene. */
static void scene_prop_remains_hold(void)
{
    uint32_t i;
    if(scene_prop_remains.rows && campaign_clutter_model_slots)for(i=scene_prop_remains.authored;i<scene_prop_remains.count;i++) {
        scene_prop_remains.models[i]=campaign_clutter_model_slots[i];campaign_clutter_model_slots[i]=UINT32_MAX;
    }
}
/* The row of what this prop leaves behind, if its model is here. */
static uint32_t scene_prop_remains_of(uint32_t slot)
{
    uint32_t n;
    if(!scene_prop_remains.rows || slot>=scene_prop_remains.count || (n=scene_prop_remains.slots[slot])==UINT32_MAX ||
       scene_prop_remains.models[n]==UINT32_MAX)return UINT32_MAX;
    return n;
}
/* The model held for a row that has no object yet. */
static uint32_t scene_prop_remains_model(uint32_t slot)
{return scene_prop_remains.rows && slot<scene_prop_remains.count?scene_prop_remains.models[slot]:UINT32_MAX;}
static int scene_prop_remains_body(uint32_t n)
{
    const rf_level_clutter *record=campaign_clutter_records.items+n;rf_clutter_create_descriptor d={0};uint32_t j=scene_prop_class(record->class_name),model=scene_prop_remains.models[n];
    rf_clutter_class *cls;const rf_entity_material *material;float coefficients[3];rf_clutter_base_owner *owner;int status;
    if(campaign_clutter_bodies[n])return RF_OK;
    if(j==UINT32_MAX || model>=campaign_clutter_model_count || !campaign_surface_palette)return RF_FORMAT;
    cls=campaign_clutter_classes.items+j;if(cls->material>=10)return RF_FORMAT;
    material=campaign_surface_palette->materials+cls->material;
    coefficients[0]=material->elasticity;coefficients[1]=material->friction;coefficients[2]=material->density;
    d.model=cls->model;d.kind=cls->model_kind;d.material=cls->material;d.identifier=-1;d.radius=cls->radius;d.flags=(cls->flags&6)?0x20:0;
    memcpy(d.position,record->position,12);memcpy(d.matrix,record->matrix,36);
    status=rf_clutter_shared_static_base_open(campaign_clutter_shared+model,&d,&campaign_registry,&campaign_clutter_objects,
        &campaign_clutter_uid_cursor,0,0,1,coefficients,4096,campaign_clutter_bodies+n);
    if(status || !(owner=campaign_clutter_bodies[n]))return status?status:RF_RANGE;
    owner->uid=record->uid;owner->state.class_index=(int32_t)j;owner->state.definition=cls;
    if(cls->flags&1u)owner->state.flags|=0x1000u;
    campaign_clutter_model_slots[n]=model;
    status=scene_clutter_damage_bind(&campaign_registry,owner,campaign_clutter_damage_profiles+j,campaign_clutter_damage_bindings+n);
    if(status) {
        (void)rf_clutter_shared_static_base_close(campaign_clutter_shared+model,campaign_clutter_bodies+n,&campaign_registry,&campaign_clutter_objects);
        if(!campaign_clutter_bodies[n])campaign_clutter_model_slots[n]=UINT32_MAX;
    }
    return status;
}
/* 4101ee: where the prop stands now, with the class's whole health. */
static uint32_t scene_prop_remains_show(uint32_t slot)
{
    rf_clutter_base_owner *from=campaign_clutter_bodies[slot],*o;uint32_t n=scene_prop_remains_of(slot);scene_clutter_damage_binding *b;float life;
    if(!from || n==UINT32_MAX)return 0;
    if(scene_prop_remains_body(n)){++rf_scene_prop_remains[3];return 0;}
    o=campaign_clutter_bodies[n];b=campaign_clutter_damage_bindings+n;life=campaign_clutter_damage_profiles[o->state.class_index].life;
    if(scene_clutter_pose_publish(o,from->state.position,from->matrix,from->state.first_word)){o->state.flags|=2u;return 0;}
    o->state.health=life<0?100:life;o->state.flags=(o->state.flags&~(2u|0x4000u|0x200000u))|0x04000000u;
    b->break_pending=b->replacing=0;b->breaking=(rf_prop_break){0,-1};b->killing_type=-1;
    ++rf_scene_prop_remains[4];rf_scene_prop_remains[5]=from->uid;return 1;
}
/* A save says which of the level's props are dead; the rest follows. One that
 * an event removed keeps its health and leaves nothing. */
static void scene_prop_remains_restore(uint32_t slot,uint32_t gone)
{
    uint32_t n=slot;
    while((n=scene_prop_remains_of(n))!=UINT32_MAX)if(campaign_clutter_bodies[n]) {
        campaign_clutter_bodies[n]->state.flags|=2u;campaign_clutter_bodies[n]->state.health=0;
        campaign_clutter_damage_bindings[n].break_pending=campaign_clutter_damage_bindings[n].replacing=0;
    }
    if(!(campaign_clutter_bodies[slot]->state.flags&2u) || campaign_clutter_bodies[slot]->state.health>0 || !scene_prop_remains_show(slot) || !gone)return;
    n=scene_prop_remains.slots[slot];campaign_clutter_bodies[n]->state.flags|=2u;campaign_clutter_bodies[n]->state.health=0;
    (void)scene_prop_remains_show(n);
}
static uint32_t scene_prop_remains_gone(uint32_t slot)
{
    uint32_t n=scene_prop_remains_of(slot);const rf_clutter_base_owner *from=campaign_clutter_bodies[slot],*o;
    return n!=UINT32_MAX && from && (from->state.flags&2u) && !(from->state.health>0) && (o=campaign_clutter_bodies[n])!=NULL && (o->state.flags&2u);
}
#endif
