#ifndef RF_SCENE_SWITCH_LIGHTS_INC
#define RF_SCENE_SWITCH_LIGHTS_INC
/* Level lights that events turn on and off: Switch through 4bc340 (45d5e0 by
 * authored UID, 45fb90) and Set_Light_State (4bc2d0), which only turns on.
 * A moving-class light has the faces it reaches lit anew (4d92f0), the others
 * only what stands in them. Include after scene_switch_ambient.inc. */
uint32_t rf_scene_switch_lights[3]; /* lookups, switched, rooms lit anew */
static rf_level_owned_lights *scene_switch_lights(void)
{return scene_actor_collision_owner?scene_actor_collision_owner->lights:NULL;}
static int scene_switch_light_lookup(uint32_t uid,rf_switch_target *target)
{
    const rf_level_owned_lights *owner=scene_switch_lights();uint32_t i;
    if(!owner || uid==UINT32_MAX)return RF_NOT_FOUND;
    for(i=0;i<owner->count;i++)if(owner->items[i].uid==uid) {
        memset(target,0,sizeof(*target));target->token=i;++rf_scene_switch_lights[0];return RF_OK;}
    return RF_NOT_FOUND;
}
static int scene_switch_light_set(uint32_t index,uint32_t enabled)
{
    scene_stream *s=scene_actor_collision_owner;rf_level_owned_lights *owner=scene_switch_lights();
    const rf_level_light_runtime *item;rf_light_visibility_volume volume;int status;
    if(!owner || index>=owner->count)return RF_RANGE;item=owner->items+index;
    status=rf_vfx_light_pool_enable(&owner->pool,item->id,(unsigned char)(enabled!=0));if(status)return status;
    ++rf_scene_switch_lights[1];
    if(!owner->pool.sources[item->id].light_class || !s->collision || !s->light_storage || !s->light_scratch.rooms)return RF_OK;
    status=rf_visibility_light_source_volume(&owner->pool.sources[item->id].source,item->activation.definition.outer_angle,&volume);
    if(!status)status=rf_visibility_light_world(&volume,s->collision,s->light_storage,1,0,&s->light_scratch);
    if(!status)++rf_scene_switch_lights[2];
    return status;
}
/* A loaded game: every light is where its last switch had left it. */
static int scene_switch_lights_restore(void)
{
    uint32_t i,j;
    for(i=0;i<campaign_events.count;i++) {
        const rf_runtime_event *e=campaign_events.items+i;rf_switch_target target;
        if(e->state.type!=32 || !e->switch_state || !e->authored || e->switch_state->disabled>1)continue;
        for(j=0;j<e->authored->record.link_count;j++)if(!scene_switch_light_lookup(e->authored->links[j],&target)) {
            int status=scene_switch_light_set(target.token,e->switch_state->disabled==0);if(status)return status;}
    }
    return RF_OK;
}
uint32_t rf_scene_event_actions[4]; /* lights, movers, holstered, missing targets */
static void scene_player_holster_set(uint32_t holstered);
/* Modify_Rotating_Mover, 46b380: the times of its first key. */
static int scene_event_mover_speed(uint32_t handle,const rf_level_event *record)
{
    static const char increase[]="increase";rf_group_registered_controller *controller=rf_object_registry_lookup(&campaign_registry,handle);
    rf_level_group_key *key;float part=(float)(record->values[0]*.01f);uint32_t k,faster;
    if(!controller || controller->object_kind!=8 || !controller->runtime || !controller->runtime->source || !controller->runtime->source->record.key_count)return RF_NOT_FOUND;
    for(k=0;increase[k] && (record->texts[0][k]|32)==increase[k];k++){}
    faster=!increase[k] && !record->texts[0][k];key=controller->runtime->source->keys;
    for(k=1;k<3;k++)key->timing[k]=faster?(float)(key->timing[k]-(double)part*key->timing[k]):(float)((part+1.0)*key->timing[k]);
    return RF_OK;
}
static int campaign_event_scene_action(void *context,const rf_runtime_event *event)
{
    const rf_level_event *record=&event->authored->record;uint32_t i;int status;(void)context;
    if(event->state.type==65){scene_player_holster_set(1);++rf_scene_event_actions[2];return RF_OK;} /* 4b99e0 */
    for(i=0;i<record->link_count;i++) {
        if(event->state.type==31) {
            rf_switch_target target;
            if(record->words[0]>1)return RF_OK;
            if(scene_switch_light_lookup(event->authored->links[i],&target)){++rf_scene_event_actions[3];continue;}
            status=scene_switch_light_set(target.token,1);if(status)return status;++rf_scene_event_actions[0];
        } else if(event->links[i].kind==1 || event->links[i].kind==2) {
            status=scene_event_mover_speed(event->links[i].value,record);
            if(status)++rf_scene_event_actions[3];else ++rf_scene_event_actions[1];
        }
    }
    return RF_OK;
}
#endif
