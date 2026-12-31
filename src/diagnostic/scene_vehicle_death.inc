#ifndef RF_SCENE_VEHICLE_DEATH_INC
#define RF_SCENE_VEHICLE_DEATH_INC
/* The end of a vehicle, RF.exe 418f80: 419420 plays its class's
 * "$Explode Anim" at "$Explode Offset", with the blast 436490 gives every such
 * clip, and throws the parts of its "$Debris Filename" for ten seconds; then
 * the machine itself is deleted, and only a class with a "$Corpse V3D
 * Filename" leaves that model behind (419125). The port kept the whole
 * machine standing instead. Its registration stays, as for the fighters of
 * scene_masako_runtime.inc, for When_Dead and saves. */
enum {SCENE_VEHICLE_DEATHS=8,SCENE_VEHICLE_ENDS=32};
static struct {
    struct {uint32_t cls;int32_t slot;int16_t corpse;float damage;scene_turret_death_profile own;} classes[SCENE_VEHICLE_DEATHS];
    struct {uint32_t cls,material;float position[3],basis[9];} queue[SCENE_VEHICLE_ENDS];
    uint32_t count,queued;
} scene_vehicle_death;
/* classes, vehicles ended, explosions, left a model, blasts, last status */
uint32_t rf_scene_vehicle_death[6];
static uint32_t scene_vehicle_death_class(uint32_t uid)
{
    uint32_t slot,cls,i;
    if(scene_seed_uid_find(uid,&slot)!=1 || (cls=campaign_seeds.items[slot].class_index)>=campaign_seeds.class_count)return UINT32_MAX;
    for(i=0;i<scene_vehicle_death.count;i++)if(scene_vehicle_death.classes[i].cls==cls)return i;
    return UINT32_MAX;
}
static void scene_vehicle_death_add(rf_vpp *tables,const char *text,uint32_t bytes,uint32_t uid,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    uint32_t slot,cls,i=scene_vehicle_death.count;const char *name;rf_vclip_definition clip;int status;
    if(scene_vehicle_death_class(uid)!=UINT32_MAX || i==SCENE_VEHICLE_DEATHS || scene_seed_uid_find(uid,&slot)!=1 ||
       (cls=campaign_seeds.items[slot].class_index)>=campaign_seeds.class_count || scene_turret_class_name(&campaign_seeds,cls,&name))return;
    memset(scene_vehicle_death.classes+i,0,sizeof(scene_vehicle_death.classes[i]));
    scene_vehicle_death.classes[i].cls=cls;scene_vehicle_death.classes[i].slot=-1;
    scene_vehicle_death.classes[i].corpse=scene_piece_model_open(campaign_seeds.classes[cls].corpse.model,meshes,maps,map_count);
    status=scene_turret_death_read(text,bytes,name,&scene_vehicle_death.classes[i].own);
    if(!status && scene_vehicle_death.classes[i].own.clip_name[0]) {
        scene_vehicle_death.classes[i].slot=scene_clip_open(scene_vehicle_death.classes[i].own.clip_name,tables,meshes,maps,map_count,materials);
        status=rf_vclip_definition_load(tables,scene_vehicle_death.classes[i].own.clip_name,65536,&clip);
        if(!status)scene_vehicle_death.classes[i].damage=(float)((double)clip.damage*scene_vehicle_death.classes[i].own.radius); /* 4364da, x 1 */
    }
    if(status)rf_scene_vehicle_death[5]=(uint32_t)status;
    ++scene_vehicle_death.count;++rf_scene_vehicle_death[0];
}
/* Between the clips' table and the merge of the pieces' textures. */
static void scene_vehicle_death_open(const char *tables_path,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    rf_vpp tables={0};rf_vpp_entry entry;char *text=NULL;uint32_t i;
    memset(&scene_vehicle_death,0,sizeof(scene_vehicle_death));memset(rf_scene_vehicle_death,0,sizeof(rf_scene_vehicle_death));
    if((!campaign_passive_vehicle_count && !campaign_authored_vehicle_uid) || !tables_path || rf_vpp_open(&tables,tables_path))return;
    if(!rf_vpp_find(&tables,"entity.tbl",&entry) && entry.size && entry.size<=1024u*1024u && (text=malloc(entry.size))!=NULL &&
       !rf_vpp_read(&tables,&entry,0,text,entry.size)) {
        for(i=0;i<campaign_passive_vehicle_count;i++)scene_vehicle_death_add(&tables,text,entry.size,campaign_passive_vehicles[i].uid,meshes,maps,map_count,materials);
        if(campaign_authored_vehicle_uid)scene_vehicle_death_add(&tables,text,entry.size,(uint32_t)campaign_authored_vehicle_uid,meshes,maps,map_count,materials);
    }
    free(text);rf_vpp_close(&tables);
}
/* 4364de: an explosion shakes the view of a player it is near. */
static void scene_blast_shake(const float origin[3],float damage,uint32_t frame)
{
    double d=0,x=damage;uint32_t k;float strength;
    for(k=0;k<3;k++){double y=(double)origin[k]-scene_actor_body.state.position[k];d+=y*y;}
    d=sqrt(d);if(!(d<1))x/=d;
    if(!(x>25))return;
    strength=(float)(x*.001f);if(strength>.99f)strength=.99f;
    (void)rf_scene_player_feedback(campaign_player_object.handle,strength,sqrtf(strength),(int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD));
}
static uint32_t scene_vehicle_death_leaves(uint32_t c)
{
    int16_t m=c<scene_vehicle_death.count?scene_vehicle_death.classes[c].corpse:-1;
    return m>=0 && scene_pieces.models[m].merged;
}
static void scene_vehicle_death_queue(uint32_t uid,const float position[3],const float basis[9])
{
    uint32_t c=scene_vehicle_death_class(uid),n=scene_vehicle_death.queued;
    if(c==UINT32_MAX || n==SCENE_VEHICLE_ENDS)return;
    scene_vehicle_death.queue[n].cls=c;memcpy(scene_vehicle_death.queue[n].position,position,12);memcpy(scene_vehicle_death.queue[n].basis,basis,36);
    ++scene_vehicle_death.queued;++rf_scene_vehicle_death[1];
}
static int scene_vehicle_death_play(scene_stream *s,uint32_t c,const float position[3],const float basis[9],uint32_t frame)
{
    const scene_turret_death_profile *p=&scene_vehicle_death.classes[c].own;float at[3],damage=scene_vehicle_death.classes[c].damage;uint32_t k;int status;
    if(p->sound[0])combat_sound(p->sound,position);
    if(!p->clip_name[0])return RF_OK; /* 4190f9 */
    for(k=0;k<3;k++)at[k]=position[k]+p->offset[0]*basis[k]+p->offset[1]*basis[3+k]+p->offset[2]*basis[6+k];
    status=scene_clip_play(s,scene_vehicle_death.classes[c].slot,at,NULL,p->radius,1,frame);if(status)return status;
    ++rf_scene_vehicle_death[2];scene_blast_shake(at,damage,frame);
    scene_piece_wreck_class(scene_vehicle_death.classes[c].cls,position,basis,2); /* metal */
    if(!(damage>0) || !isfinite(damage))return RF_OK;
    ++rf_scene_vehicle_death[4];return scene_explosion_blast_source(s,frame,at,damage,p->radius,UINT32_MAX,3);
}
static int scene_vehicle_death_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i,n;int status;scene_driller_runtime *r;
    for(i=0;i<campaign_passive_vehicle_count;i++) {
        scene_passive_vehicle *v=campaign_passive_vehicles+i;uint32_t handled,leaves;
        if(!v->damage.destroyed || (v->damage.object_flags&2u) || scene_vehicle_manned(v->uid) ||
           v->seat_driver!=UINT32_MAX || v->seat_occupants[0]!=-1 || v->seat_occupants[1]!=-1)continue; /* 427380 lets them out first */
        scene_vehicle_death_queue(v->uid,v->pose.position,v->pose.input_matrix);
        leaves=scene_vehicle_death_leaves(scene_vehicle_death_class(v->uid));
        if(v->attached && !leaves){status=campaign_passive_vehicle_detach(NULL,v->handle);if(status)return status;}
        if(!leaves){status=scene_secondary_vehicle_remove(v->handle,&handled);if(status)return status;}else ++rf_scene_vehicle_death[3];
        v->damage.object_flags|=leaves?2u:2u|0x4000u;v->pose.flags|=leaves?2u:2u|0x4000u;
        if(!leaves){memset(v->velocity,0,12);memset(v->pose.velocity,0,12);v->motion_valid=0;}
    }
    r=s->driller_runtime;
    if(r && scene_driller_damage_runtime_valid(&r->damage) && r->damage.damage.destroyed && !r->damage.eject_pending &&
       !r->entry.session.active && !(r->damage.damage.object_flags&2u)) {
        uint32_t leaves=scene_vehicle_death_leaves(scene_vehicle_death_class((uint32_t)campaign_authored_vehicle_uid));
        scene_vehicle_death_queue((uint32_t)campaign_authored_vehicle_uid,r->physics.state.position,r->physics.state.orientation);
        rf_scene_vehicle_death[3]+=leaves;
        r->damage.damage.object_flags|=leaves?2u:2u|0x4000u;r->entry.view.flags_7c=r->damage.damage.object_flags;
    }
    for(n=scene_vehicle_death.queued,i=0;i<n;i++) {
        status=scene_vehicle_death_play(s,scene_vehicle_death.queue[i].cls,scene_vehicle_death.queue[i].position,scene_vehicle_death.queue[i].basis,frame);
        if(status){scene_vehicle_death.queued=0;return status;}
    }
    /* Those its blast ended wait for the next update. */
    memmove(scene_vehicle_death.queue,scene_vehicle_death.queue+n,(scene_vehicle_death.queued-n)*sizeof(scene_vehicle_death.queue[0]));
    scene_vehicle_death.queued-=n;return RF_OK;
}
/* What a destroyed vehicle left, in place of the vehicle. Nonzero when drawn. */
static uint32_t scene_vehicle_death_draw(scene_stream *stream,uint32_t uid,const scene_driller_damage *damage,const float position[3],const float basis[9],int *status)
{
    uint32_t c;*status=RF_OK;
    if(!damage->destroyed || !(damage->object_flags&2u) || !scene_vehicle_death_leaves(c=scene_vehicle_death_class(uid)))return 0;
    *status=scene_piece_draw_model(stream,scene_pieces.models+scene_vehicle_death.classes[c].corpse,UINT32_MAX,position,basis,255);return 1;
}
#endif
