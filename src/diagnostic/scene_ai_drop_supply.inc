#ifndef RF_SCENE_AI_DROP_SUPPLY_INCLUDED
#define RF_SCENE_AI_DROP_SUPPLY_INCLUDED
/* Stable scene slots are a resource policy, not weapon-table ordinals. */
static int32_t scene_enemy_drop_weapon_slot(const rf_weapon_names *names,int32_t weapon)
{
    static const char *supported[17]={"12mm handgun","Assault Rifle","Riot Stick","Shotgun","Rocket Launcher","Grenade",
        "Sniper Rifle","rail_gun","Remote Charge",NULL,"Flamethrower",NULL,"shoulder_cannon",
        "Machine Pistol","heavy_machine_gun","scope_assault_rifle","Undercover 12mm handgun"};uint32_t i;
    if(!names||names->count>64||weapon<0||(uint32_t)weapon>=names->count)return -1;
    for(i=0;i<17;i++)if(supported[i]&&rf_weapon_name_find(names,supported[i])==weapon)return (int32_t)i;
    return -1;
}
/* 42ae10, always called with 0 (4205fb at death, 4b9c74 by script, 408a8a and
 * 42aaea in fear): a weapon with any ammunition left is laid on the level's
 * floor below its owner, on its side and turned as it was held. It offers a
 * clip less up to a fifth, four rounds at least. Grenades are never dropped,
 * nor anything by someone standing on a mover. One drop per actor is kept. */
typedef struct scene_weapon_drop_context {
    campaign_npc_body *owner;int32_t weapon;float normal[3];rf_entity_death_drop_item item;rf_weapon_drop_request made;uint32_t created;
} scene_weapon_drop_context;
/* How drops lie, by actor; a restored one lies down again when first drawn. */
static float (*scene_weapon_drop_bases)[9];static uint32_t scene_weapon_drop_base_count;
static void scene_weapon_drops_close(void)
{free(scene_weapon_drop_bases);scene_weapon_drop_bases=NULL;scene_weapon_drop_base_count=0;}
static float *scene_weapon_drop_base(const campaign_npc_body *owner)
{
    uint32_t slot;
    if(!campaign_npc_bodies || owner<campaign_npc_bodies || owner>=campaign_npc_bodies+campaign_npc_body_count)return NULL;
    slot=(uint32_t)(owner-campaign_npc_bodies);
    if(scene_weapon_drop_base_count!=campaign_npc_body_count) {
        scene_weapon_drops_close();scene_weapon_drop_bases=calloc(campaign_npc_body_count,sizeof(*scene_weapon_drop_bases));
        if(!scene_weapon_drop_bases)return NULL;scene_weapon_drop_base_count=campaign_npc_body_count;
    }
    return scene_weapon_drop_bases[slot];
}
static uint32_t scene_weapon_drop_pose(void *context,rf_weapon_drop_pose *out)
{
    const campaign_npc_body *o=((scene_weapon_drop_context *)context)->owner;rf_weapon_hand_placement held;
    if(!o->weapon_hand_count)return 1; /* 418e8a */
    if(rf_scene_npc_weapon_placement(o->registration.handle,0,&held))return 0; /* its model isn't loaded here */
    memcpy(out->position,held.position,12);memcpy(out->basis,held.basis,36);return 0;
}
static int32_t scene_weapon_drop_item(void *context,int32_t weapon)
{(void)context;return scene_enemy_drop_weapon_slot(&campaign_weapon_supply.names,weapon)<0?-1:weapon;}
static uint32_t scene_weapon_drop_remote(void *context,int32_t item){(void)context;(void)item;return 0;} /* one pickup here */
static int32_t scene_weapon_drop_charge(void *context){(void)context;return -1;}
static void scene_weapon_drop_remove(void *context,int32_t weapon){(void)context;(void)weapon;} /* the caller's */
static int scene_weapon_drop_query(void *context,const float start[3],const float delta[3],rf_entity_death_drop_hit *out)
{
    scene_weapon_drop_context *c=context;rf_geometry_world_sweep_hit hit={0};uint32_t matched=0;int status;
    memset(out,0,sizeof(*out));if(!campaign_trigger_collision)return RF_RANGE;
    status=rf_geometry_collision_world_sweep(campaign_trigger_collision,0x2000u,start,delta,.1f,1,&hit,&matched);
    if(status || !matched)return status;
    out->count=(int32_t)(hit.hits>INT32_MAX?INT32_MAX:hit.hits);memcpy(out->point,hit.hit.point,12);memcpy(out->normal,hit.hit.normal,12);
    memcpy(c->normal,hit.hit.normal,12);return RF_OK;
}
static rf_entity_death_drop_item *scene_weapon_drop_create(void *context,const rf_weapon_drop_request *request)
{
    scene_weapon_drop_context *c=context;uint32_t k;
    c->made=*request;c->created=1;c->item.model=rf_weapon_world_model_token(campaign_weapon_models.weapons,request->item);
    memcpy(c->item.base_position,request->pose.position,12);
    if(rf_scene_mp[0]) { /* 42aef2, 42b1d3 */
        c->made.quantity=c->owner->inventory.loaded[c->weapon]+c->owner->inventory.reserve[campaign_weapon_supply.definitions[c->weapon].ammo_type];
        for(k=0;k<3;k++)c->item.base_position[k]+=c->normal[k]*.5f;
    }
    memcpy(c->item.position,c->item.base_position,12);return &c->item;
}
static void scene_weapon_drop_notify(void *context,uint32_t owner,int32_t item,const float point[3]){(void)context;(void)owner;(void)item;(void)point;}
/* 503310: the model's half thickness. */
static int scene_weapon_drop_bounds(void *context,uint32_t model,float *second_x)
{
    const rf_static_render_resource *r;uint32_t i;(void)context;*second_x=0;
    if(!model || model>campaign_weapon_models.count)return RF_OK;
    r=&campaign_weapon_models.items[model-1].render;
    for(i=0;i<r->part_count;i++)if(!i || r->parts[i].maximum[0]>*second_x)*second_x=r->parts[i].maximum[0];
    return RF_OK;
}
static int campaign_weapon_drop_emit(campaign_npc_body *owner)
{
    scene_weapon_drop_context c={0};rf_weapon_drop_source source={0};static rf_weapon_drop_definition definitions[64];uint32_t i;int status;float *basis;
    const rf_weapon_drop_backend backend={scene_weapon_drop_pose,scene_weapon_drop_item,scene_weapon_drop_remote,scene_weapon_drop_charge,scene_weapon_drop_remove,
        scene_weapon_drop_query,scene_weapon_drop_create,scene_weapon_drop_notify,scene_weapon_drop_bounds,&c};
    rf_entity_death_drop_item *item=NULL;int32_t id=owner->view.weapons[0];
    if(!owner->persistence_registered || owner->persistence_slot>=rf_scene_defeated_actors.count || id<0 || id>=64 || !owner->inventory.owned[id])return RF_OK;
    if(rf_scene_defeated_actors.drops[owner->persistence_slot].state || campaign_weapon_supply.definitions[id].ammo_type<0 || campaign_weapon_supply.definitions[id].ammo_type>=32)return RF_OK;
    for(i=0;i<64;i++){definitions[i].ammo_type=campaign_weapon_supply.definitions[i].ammo_type;definitions[i].quantity=campaign_weapon_supply.definitions[i].magazine;}
    c.owner=owner;c.weapon=id;source.current=id;source.flags_1a8=owner->body.state.flags;source.handle=owner->registration.handle;
    source.extent_7c4=owner->death_item_extent_7c4;memcpy(source.position,owner->body.state.position,12);
    status=rf_weapon_drop_sp(&source,&owner->inventory,definitions,rf_weapon_name_find(&campaign_weapon_supply.names,"Grenade"),0,
        &combat_pain_random,&backend,&item);if(status || !item)return status;
    status=rf_campaign_actor_drop_emit(&rf_scene_defeated_actors,owner->persistence_slot,id,c.made.quantity,item->position);if(status)return status;
    if((basis=scene_weapon_drop_base(owner))!=NULL)memcpy(basis,c.made.pose.basis,36);
    ++rf_scene_weapon_drops[0];return RF_OK;
}
static void scene_weapon_drop_lie(const campaign_npc_body *owner,const rf_campaign_weapon_drop *drop,float out[9])
{
    static const float flat[9]={0,-1,0,1,0,0,0,0,1}; /* on its side on a level floor */
    float *basis=scene_weapon_drop_base(owner);
    if(!basis){memcpy(out,flat,36);return;}
    if(basis[0]==0 && basis[1]==0 && basis[2]==0) {
        rf_geometry_world_sweep_hit hit={0};uint32_t matched=0;float start[3],delta[3]={0,-1,0};
        memcpy(basis,flat,36);memcpy(start,drop->position,12);start[1]+=.2f;
        if(campaign_trigger_collision && !rf_geometry_collision_world_sweep(campaign_trigger_collision,0x2000u,start,delta,.1f,1,&hit,&matched) && matched)
            (void)rf_weapon_drop_lie(basis,hit.hit.normal);
    }
    memcpy(out,basis,36);
}
#endif
