#include "rf/clutter_checkpoint.h"
/* Prepared rows contain live immunity, after decoding the disk bit4 override. */
#include "rf/prepare_memory.h"
#include "rf/prepare_storage.h"
typedef struct scene_clutter_restore_entry {rf_clutter_checkpoint_record row;uint32_t slot,handle;int32_t deadline;uint32_t gone;} scene_clutter_restore_entry;
typedef struct scene_clutter_restore_stage {uint32_t count;scene_clutter_restore_entry entries[];} scene_clutter_restore_stage;
/* Unknown classes and known non-model classes have no ordinary static body.
 * Preserve their authored absence in identity; a missing model-kind-1 owner
 * remains an error. L1S1 Pole Light 1 is unknown, L17S4 Cutscene09_fx is
 * a known effect-only class. Neither gains invented health or a save row. */
static int scene_clutter_checkpoint_absent(uint32_t slot)
{
    uint32_t j;const rf_level_clutter *r=campaign_clutter_records.items+slot;
    const scene_clutter_damage_binding *b=campaign_clutter_damage_bindings+slot;
    if(!r->class_name||!campaign_clutter_model_slots||campaign_clutter_model_slots[slot]!=UINT32_MAX||
       b->initialized||b->handle||b->break_pending||b->class_index||b->killing_type)return RF_FORMAT;
    for(j=0;j<campaign_clutter_classes.count;j++)
        if(rf_emitter_name_lookup(&campaign_clutter_classes.items[j].name,1,r->class_name)==0)
            return campaign_clutter_classes.items[j].model_kind==1?RF_FORMAT:RF_OK;
    return RF_OK;
}
static int scene_clutter_checkpoint_identity(const unsigned char source[32],unsigned char out[32])
{
    checkpoint_sha hash;uint32_t i,j;
    if(!source||!out||campaign_clutter_authored()>1024||
       (campaign_clutter_authored()&&(!campaign_clutter_bodies||!campaign_clutter_records.items||!campaign_clutter_damage_bindings||!campaign_clutter_damage_profiles)))return RF_RANGE;
    checkpoint_sha_init(&hash);checkpoint_sha_add(&hash,"RFPC static props v1",20);checkpoint_sha_add(&hash,source,32);
    checkpoint_sha_word(&hash,campaign_clutter_authored());
    for(i=0;i<campaign_clutter_authored();i++){
        const rf_level_clutter *r=campaign_clutter_records.items+i;rf_clutter_base_owner *owner=campaign_clutter_bodies[i];
        const scene_clutter_damage_profile *p;scene_clutter_damage_binding *binding=campaign_clutter_damage_bindings+i;
        const rf_clutter_class *cls;
        if(!owner){
            int status=scene_clutter_checkpoint_absent(i);if(status)return status;
            checkpoint_sha_add(&hash,"RFPC absent class v1",20);checkpoint_sha_word(&hash,r->uid);
            checkpoint_sha_add(&hash,r->class_name,(uint32_t)strlen(r->class_name)+1);
            for(j=0;j<3;j++){if(!isfinite(r->position[j]))return RF_FORMAT;checkpoint_sha_float(&hash,r->position[j]);}
            /* Level-file row order (forward, right, up), so existing saves keep their identity. */
            for(j=0;j<9;j++){float cell=r->matrix[(j/3+2)%3][j%3];if(!isfinite(cell))return RF_FORMAT;checkpoint_sha_float(&hash,cell);}
            continue;
        }
        if(!scene_clutter_damage_identity(&campaign_registry,owner)||owner->uid!=r->uid||
           !binding->initialized||binding->handle!=owner->state.handle||binding->class_index!=owner->state.class_index||
           owner->state.class_index<0||(uint32_t)owner->state.class_index>=campaign_clutter_classes.count)return RF_FORMAT;
        cls=campaign_clutter_classes.items+owner->state.class_index;p=campaign_clutter_damage_profiles+owner->state.class_index;
        if(owner->state.definition!=cls||!p->ordinary||!r->class_name||!cls->name||!cls->model)return RF_RANGE;
        /* RFMC supplies admitted group-child motion; RFPC still hashes the
         * immutable authored identity and owns only health/gameplay flags. */
        if((memcmp(owner->state.position,r->position,12)||memcmp(owner->body.state.position,r->position,12)||
            memcmp(owner->matrix,r->matrix,36)) && !campaign_group_control_clutter_pose_valid(i))return RF_RANGE;
        for(j=0;j<3;j++)if(owner->body.state.velocity[j]!=0||!isfinite(r->position[j]))return RF_RANGE;
        checkpoint_sha_word(&hash,r->uid);checkpoint_sha_word(&hash,(uint32_t)owner->state.class_index);
        checkpoint_sha_add(&hash,r->class_name,(uint32_t)strlen(r->class_name)+1);
        checkpoint_sha_add(&hash,cls->name,(uint32_t)strlen(cls->name)+1);checkpoint_sha_add(&hash,cls->model,(uint32_t)strlen(cls->model)+1);
        checkpoint_sha_word(&hash,cls->flags);checkpoint_sha_float(&hash,p->life);
        for(j=0;j<11;j++)checkpoint_sha_float(&hash,p->damage_factors[j]);
        checkpoint_sha_float(&hash,p->break_radius);checkpoint_sha_float(&hash,p->break_damage);
        for(j=0;j<3;j++){checkpoint_sha_float(&hash,r->position[j]);checkpoint_sha_float(&hash,p->break_offset[j]);}
        /* Level-file row order (forward, right, up), so existing saves keep their identity. */
            for(j=0;j<9;j++){float cell=r->matrix[(j/3+2)%3][j%3];if(!isfinite(cell))return RF_FORMAT;checkpoint_sha_float(&hash,cell);}
    }
    checkpoint_sha_end(&hash,out);return RF_OK;
}
static int scene_clutter_checkpoint_compare(const void *a,const void *b)
{uint32_t x=((const rf_clutter_checkpoint_record*)a)->uid,y=((const rf_clutter_checkpoint_record*)b)->uid;return x<y?-1:x>y;}
static int scene_clutter_checkpoint_capture(const unsigned char source[32],int32_t now,void *out,uint32_t capacity,uint32_t *written)
{
    unsigned char identity[32];rf_clutter_checkpoint_record *rows;uint32_t i,used=0,count=campaign_clutter_authored();int status;
    status=scene_clutter_checkpoint_identity(source,identity);if(status)return status;
    rows=count?malloc(count*sizeof(*rows)):NULL;if(count&&!rows)return RF_IO;
    for(i=0;i<count;i++){
        rf_clutter_base_owner *owner=campaign_clutter_bodies[i];int32_t left=-1;
        if(!owner)continue; /* Identity proved intentionally unresolved class. */
        if(campaign_clutter_damage_bindings[i].break_pending){status=RF_RANGE;goto done;}
        if(owner->state.definition->timer>=0){status=rf_timer_remaining(owner->state.definition->timer,now,&left);if(status)goto done;if(left<0)left=0;}
        /* Disk bit4 means immunity differs from the immutable class default.
         * Legacy RFPC1 rows always have zero here, so restore their original
         * class behavior rather than retaining newer resident-world immunity. */
        rows[used++]=(rf_clutter_checkpoint_record){owner->uid,(uint32_t)owner->state.class_index,owner->state.health,
            (owner->state.flags&0x204002u)|(campaign_clutter_damage_bindings[i].replacing?2u:0u)|
            (scene_prop_remains_gone(i)?SCENE_PROP_REMAINS_GONE:0u)|((owner->state.flags^
                (campaign_clutter_damage_profiles[owner->state.class_index].life<0?4u:0u))&4u),
            campaign_clutter_damage_bindings[i].killing_type,left};
    }
    if(used)qsort(rows,used,sizeof(*rows),scene_clutter_checkpoint_compare);
    status=rf_clutter_checkpoint_encode(identity,rows,used,out,capacity,written);
 done:free(rows);return status;
}
/* Caller selects fresh-only for actual restore. Validation-only staging can
 * inspect saves while damaged gameplay is running without mutating that state. */
static int scene_clutter_checkpoint_prepare_storage_accounted(const unsigned char source[32],const void *data,uint32_t bytes,
    int32_t now,uint32_t fresh_only,scene_clutter_restore_stage **out,const rf_prepare_memory *memory,const rf_prepare_storage *storage)
{
    unsigned char identity[32];rf_clutter_checkpoint_record *rows=NULL;scene_clutter_restore_stage *stage=NULL;
    uint32_t count,i,j,resident=0;int status;
    if(!out||*out||fresh_only>1)return RF_RANGE;
    status=scene_clutter_checkpoint_identity(source,identity);if(status)return status;
    status=rf_clutter_checkpoint_preflight(data,bytes,identity,&count);if(status)return status;
    for(i=0;i<campaign_clutter_authored();i++)resident+=campaign_clutter_bodies[i]!=NULL;
    if(count!=resident)return RF_FORMAT;
    if(count){
        {void *allocation=NULL;status=rf_prepare_storage_allocate(storage,memory,&rows,(size_t)count*sizeof(*rows),&allocation);
         if(status)goto fail;rows=allocation;}
    }
    {void *allocation=NULL;status=rf_prepare_storage_allocate(storage,memory,NULL,sizeof(*stage)+(size_t)count*sizeof(*stage->entries),&allocation);
     if(status)goto fail;stage=allocation;}
    status=rf_clutter_checkpoint_decode(data,bytes,identity,rows,count,&count);if(status)goto fail;stage->count=count;
    for(i=0;i<count;i++){
        rf_clutter_base_owner *owner;float initial;int32_t deadline=-1;
        for(j=0;j<campaign_clutter_authored()&&campaign_clutter_records.items[j].uid!=rows[i].uid;j++){}
        if(j==campaign_clutter_authored()||!campaign_clutter_bodies[j]){status=RF_FORMAT;goto fail;}owner=campaign_clutter_bodies[j];
        initial=campaign_clutter_damage_profiles[owner->state.class_index].life;initial=initial<0?100:initial;
        if(rows[i].class_id!=(uint32_t)owner->state.class_index||rows[i].health>initial||
           (fresh_only&&((owner->state.flags&2u)||owner->state.health!=initial||campaign_clutter_damage_bindings[j].break_pending))){status=RF_FORMAT;goto fail;}
        if(rows[i].cooldown_ms>=0){status=rf_timer_set(&deadline,now,rows[i].cooldown_ms);if(status)goto fail;}
        /* Convert the disk override once. Candidate and final publication
         * both borrow this normalized live flag row; neither replays events. */
        {uint32_t gone=rows[i].flags&SCENE_PROP_REMAINS_GONE;rows[i].flags&=~(uint32_t)SCENE_PROP_REMAINS_GONE;
        rows[i].flags^=campaign_clutter_damage_profiles[owner->state.class_index].life<0?4u:0u;
        stage->entries[i]=(scene_clutter_restore_entry){rows[i],j,owner->state.handle,deadline,gone};}
    }
    status=rf_prepare_storage_release(storage,memory,&rows,rows,RF_OK);rows=NULL;if(status)goto fail;
    *out=stage;return RF_OK;
 fail:status=rf_prepare_storage_release(storage,memory,&rows,rows,status);
    (void)rf_prepare_storage_release(storage,NULL,NULL,stage,RF_OK);return status;
}
static int scene_clutter_checkpoint_prepare_accounted(const unsigned char source[32],const void *data,uint32_t bytes,
    int32_t now,uint32_t fresh_only,scene_clutter_restore_stage **out,const rf_prepare_memory *memory)
{return scene_clutter_checkpoint_prepare_storage_accounted(source,data,bytes,now,fresh_only,out,memory,NULL);}
static int scene_clutter_checkpoint_prepare(const unsigned char source[32],const void *data,uint32_t bytes,
    int32_t now,uint32_t fresh_only,scene_clutter_restore_stage **out)
{return scene_clutter_checkpoint_prepare_accounted(source,data,bytes,now,fresh_only,out,NULL);}
static int scene_clutter_checkpoint_targets_valid(const scene_clutter_restore_stage *stage)
{
    uint32_t i;
    if(!stage)return RF_RANGE;
    /* Revalidate every target before the first write; callers keep ownership
     * stable between this check and the assignment-only publication loop. */
    for(i=0;i<stage->count;i++){
        const scene_clutter_restore_entry *e=stage->entries+i;
        if(e->slot>=campaign_clutter_authored()||!campaign_clutter_bodies[e->slot]||
           campaign_clutter_bodies[e->slot]->state.handle!=e->handle||
           !scene_clutter_damage_identity(&campaign_registry,campaign_clutter_bodies[e->slot]))return RF_FORMAT;
    }
    return RF_OK;
}
/* Called only after target validation while scene ownership is held stable. */
static void scene_clutter_checkpoint_assign(const scene_clutter_restore_stage *stage)
{
    uint32_t i;
    for(i=0;i<stage->count;i++){
        const scene_clutter_restore_entry *e=stage->entries+i;rf_clutter_base_owner *owner=campaign_clutter_bodies[e->slot];
        owner->state.health=e->row.health;owner->state.flags=(owner->state.flags&~0x204006u)|e->row.flags;
        owner->state.definition->timer=e->deadline;campaign_clutter_damage_bindings[e->slot].killing_type=e->row.killing_type;
        campaign_clutter_damage_bindings[e->slot].break_pending=campaign_clutter_damage_bindings[e->slot].replacing=0;
        campaign_clutter_damage_bindings[e->slot].breaking=(rf_prop_break){0,-1};
        scene_prop_remains_restore(e->slot,e->gone);
        if(e->row.health!=campaign_clutter_damage_profiles[e->row.class_id].life || (e->row.flags&(2u|0x4000u)))
            printf("CLUTTER_CHECKPOINT_RESTORE uid%u health%.9g flags%u cooldown%d\n",e->row.uid,(double)e->row.health,e->row.flags,e->row.cooldown_ms);
    }
}
static inline int scene_clutter_checkpoint_publish(scene_clutter_restore_stage *stage)
{
    int status=scene_clutter_checkpoint_targets_valid(stage);if(status)return status;
    scene_clutter_checkpoint_assign(stage);return RF_OK;
}
