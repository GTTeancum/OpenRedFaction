/* Private RFCP scene adapter; included after RFDS restore and before transport. */
enum {SCENE_PLAYER_CHECKPOINT_PROFILE=1,SCENE_PLAYER_CHECKPOINT_PREFIX=32+RF_PLAYER_CHECKPOINT_BYTES};
static uint32_t scene_checkpoint_profile(const scene_stream *s)
{return s->terrain_authored?(s->terrain_source_count>1?RF_COMPOSED_PROFILE_AUTHORED_COLLECTION:RF_COMPOSED_PROFILE_AUTHORED):SCENE_PLAYER_CHECKPOINT_PROFILE;}
static int scene_checkpoint_player_catalog_mode(rf_player_checkpoint_catalog *c,uint32_t modes)
{
    uint32_t i;memset(c,0,sizeof(*c));c->hash=rf_scene_weapon_supply[3];c->count=campaign_weapon_supply.names.count;
    if(!c->count||c->count>64)return RF_FORMAT;
    memcpy(c->weapons,campaign_weapon_supply.definitions,sizeof(c->weapons));
    c->health_capacity=campaign_player_damage.state.effects.class_health;c->armor_capacity=campaign_player_damage.state.effects.class_armor;
    for(i=0;i<SCENE_WEAPON_SLOTS;i++){
        if(i==9 || (!modes && (i==11 || i==12 || i==13 || i>=16)))continue;
        int32_t id=rf_weapon_name_find(&campaign_weapon_supply.names,campaign_weapon_names[i]);const rf_weapon_acquire_definition *d;
        if(id<0||(uint32_t)id>=c->count)return RF_FORMAT;c->supported[id]=1;d=c->weapons+id;
        if(i==11){
            if(d->ammo_type!=-1 || d->capacity!=0)return RF_FORMAT;
            /* Authored shield magazine32 is neither ammunition nor durability. */
            c->weapons[id].magazine=0;continue;
        }
        if(d->ammo_type<0||d->ammo_type>=32||d->capacity<0)return RF_FORMAT;
        if(d->capacity>c->reserve_capacity[d->ammo_type])c->reserve_capacity[d->ammo_type]=d->capacity;
    }
    if(modes){
        int32_t special=rf_weapon_name_find(&campaign_weapon_supply.names,"Machine Pistol Special");
        int32_t owner=rf_weapon_name_find(&campaign_weapon_supply.names,campaign_weapon_names[13]);
        if(special<0 || special>=64 || owner<0 || owner>=64)return RF_FORMAT;
        c->mode_owner[special]=(uint8_t)(owner+1);
    }
    return RF_OK;
}
/* Ordinary same-level saves retain authored support identity, never the runtime
 * registry handle. The mover or passive-vehicle checkpoint carries its pose. */
static int scene_checkpoint_player_support_uid(const scene_stream *s,uint32_t *uid)
{
    uint32_t i;
    if(!uid)return RF_RANGE;*uid=0;
    if(!campaign_support_handle)return RF_OK;
    if(!s)return RF_RANGE;
    if(s->terrain||!(scene_actor_body.state.flags&0x400000u)||campaign_piece_support.tag)return RF_NOT_FOUND;
    for(i=0;i<campaign_movers.count;i++)if(campaign_movers.uids&&campaign_movers.views&&
        campaign_movers.poses&&campaign_movers.views[i].object_id==campaign_support_handle){
        uint32_t value=(uint32_t)campaign_movers.uids[i];
        if(!value||value==UINT32_MAX||
           memcmp(campaign_movers.poses[i].velocity,campaign_support_velocity,12))return RF_NOT_FOUND;
        *uid=value;return RF_OK;
    }
    for(i=0;i<campaign_passive_vehicle_count;i++){
        const scene_passive_vehicle *owner=campaign_passive_vehicles+i;
        if(owner->handle!=campaign_support_handle)continue;
        if(!owner->uid||owner->uid==UINT32_MAX||
           rf_object_registry_lookup(&campaign_registry,owner->handle)!=owner||
           memcmp(owner->velocity,campaign_support_velocity,12))return RF_NOT_FOUND;
        *uid=owner->uid;return RF_OK;
    }
    return RF_NOT_FOUND;
}
/* RFEN7's optional player cache mirrors RFNC support velocity. This read-only
 * admission requires the actual accepted end-frame point and current chassis
 * interval; an unowned detached/hidden/dead host or stale generation cannot gain
 * save scope. Keep the center-only helper above for legacy RFCP callers. */
static int scene_checkpoint_player_rotating_point(uint32_t handle,const float position[3],
    const float velocity[3],uint32_t *uid)
{
    const scene_passive_vehicle *owner;scene_mover_interval interval={0};float expected[3]={0};uint32_t independent;int status;
    if(!position||!velocity||!uid)return RF_RANGE;*uid=0;
    for(uint32_t i=0;i<3;i++)if(!isfinite(position[i])||!isfinite(velocity[i])||fabsf(velocity[i])>10000.f)return RF_FORMAT;
    if(handle!=campaign_support_handle||!(owner=scene_passive_vehicle_support_owner(handle)))return RF_NOT_FOUND;
    independent=scene_secondary_vehicle_supports(handle);
    if(!owner->uid||owner->uid==UINT32_MAX||(!independent&&(!owner->attached||!owner->group_owned))||
       owner->damage.state.effects.handle!=handle||owner->damage.destroyed||
       !isfinite(owner->damage.state.effects.health)||owner->damage.state.effects.health<=0||
       (owner->damage.object_flags&(2u|0x4000u))||!campaign_passive_vehicle_motion_active||
       (!independent&&(!owner->motion_valid||!campaign_player_support_epoch||
        campaign_player_support_epoch!=campaign_passive_vehicle_motion_epoch||
        !memcmp(owner->previous_basis,owner->pose.input_matrix,36))))return RF_NOT_FOUND;
    /* Independent translating/stopped supports also need RFEN7's point cache:
     * RFVA has no velocity and a fresh boot must not replace it with zero.
     * Frozen intervals admit only the actual neutral cache, never old motion. */
    if(independent&&(!owner->motion_valid||!memcmp(owner->previous_basis,owner->pose.input_matrix,36))){
        if(owner->motion_valid)memcpy(expected,owner->velocity,12);
        if(memcmp(expected,velocity,12))return RF_NOT_FOUND;
        *uid=owner->uid;return RF_OK;
    }
    memcpy(interval.start,owner->previous_position,12);memcpy(interval.end,owner->pose.position,12);
    memcpy(interval.matrix,owner->previous_basis,36);memcpy(interval.end_matrix,owner->pose.input_matrix,36);
    interval.handle=handle;interval.changed=2u|!!memcmp(interval.start,interval.end,12);
    status=rf_scene_npc_support_interval_velocity(&interval,position,scene_step_seconds,expected);if(status)return status;
    if(memcmp(expected,velocity,12))return RF_FORMAT;
    *uid=owner->uid;return RF_OK;
}
static int scene_checkpoint_player_support_state(const scene_stream *s,uint32_t *uid,
    float point[3],uint32_t *present)
{
    int status;if(!uid||!point||!present)return RF_RANGE;
    *present=0;memset(point,0,12);
    if(!scene_secondary_vehicle_supports(campaign_support_handle)){
        status=scene_checkpoint_player_support_uid(s,uid);if(!status)return RF_OK;
    }
    if(!s||s->terrain||!(scene_actor_body.state.flags&0x400000u)||campaign_piece_support.tag||
       rf_scene_actor_landing[1]!=1||campaign_player_view.linked_handle!=-1||
       rf_object_registry_lookup(&campaign_registry,campaign_player_object.handle)!=&campaign_player_object||
       rf_entity_lookup(&campaign_entities,(int32_t)campaign_player_object.handle)!=&campaign_player_view)return RF_NOT_FOUND;
    status=scene_checkpoint_player_rotating_point(campaign_support_handle,scene_actor_body.state.position,
        campaign_support_velocity,uid);if(status)return status;
    memcpy(point,campaign_support_velocity,12);*present=1;return RF_OK;
}
/* modes2 is the ordinary world profile with RFAP flight/input persistence;
 * modes1 retains the settled-only RFCP special-weapon contract. */
/* Source line of the last player-state check that refused a save. */
uint32_t rf_scene_player_save_block;
static int scene_checkpoint_player_state_scope(const scene_stream *s,uint32_t live,uint32_t modes)
{
    uint32_t i,support_uid,rocket_trigger,point_present,drop_trigger,rocket_owned;float point_velocity[3];
    if(scene_turret_player_active()&&!(modes==2&&scene_turret_player_checkpoint_player_allowed())){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(!s||!campaign_spawn||!scene_actor_body.allocated_bytes||!scene_actor_body.spheres.count||scene_actor_body.spheres.count>8){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(!modes && campaign_fusion_id>=0 && campaign_player_inventory.owned[campaign_fusion_id]){rf_scene_player_save_block=__LINE__;return RF_RANGE;} /* Fusion live state is not in RFCP yet. */
    for(i=0;i<4;i++)if(!modes && (i==0 || i==3) && campaign_extra_ids[i]>=0 && campaign_player_inventory.owned[campaign_extra_ids[i]]){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if((!modes && scene_player_shield_damage_save_pending())||scene_player_shield_bash_save_pending()||scene_player_grenade_save_blocked()){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(!modes && scene_machine_carry_disk_pending()){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(!modes && campaign_shield_id>=0 && campaign_player_inventory.owned[campaign_shield_id]){rf_scene_player_save_block=__LINE__;return RF_RANGE;} /* Shield durability is not in RFCP yet. */
    if(!live)return RF_OK;
    if(!modes && scene_player_weapon_holstered()){rf_scene_player_save_block=__LINE__;return RF_RANGE;} /* Legacy RFCP has no posture field. */
    if(modes==2){uint32_t rows;int status=scene_player_rocket_checkpoint_capture(s,NULL,&rows);if(status)return status;}
    else if(scene_player_rocket_lock_save_pending(s))return RF_NOT_FOUND;
    if(scene_fusion_checkpoint_busy() || scene_turret_heap_checkpoint_busy() || (modes!=2&&scene_turret_heap_pending()))return RF_NOT_FOUND;
    {int charge=modes==2?scene_continuous_charge_checkpoint_save_guard(s):scene_continuous_charge_checkpoint_standalone();
        if(charge)return charge;}
    if(scene_player_riot_save_pending() || (modes==2?scene_ai_melee_checkpoint_busy():scene_ai_melee_checkpoint_pending()) || (modes==2?scene_ai_secondary_checkpoint_busy():scene_ai_secondary_checkpoint_pending()) || (modes==2?scene_ai_direct_checkpoint_busy():(scene_ai_laser_pending()||scene_ai_sonar_pending())) || (modes==2?scene_ai_delayed_checkpoint_busy():scene_ai_delayed_checkpoint_pending())){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(modes){rf_weapon_modes_checkpoint state;int status=scene_weapon_modes_checkpoint_capture((scene_stream *)s,&state);if(status)return status;}
    rocket_owned=modes&&campaign_equipped_slot==4&&(scene_player_rocket_pending(s)||
        (modes==2&&scene_player_rocket_checkpoint_pending(s)));
    rocket_trigger=rocket_owned&&
        !combat_trigger.remaining&&!combat_trigger.delay&&combat_trigger.cooldown<=1200&&combat_trigger.held<=1;
    /* Ordinary world saves (modes2) do not carry the player's trigger or reload
     * countdown: rounds are consumed per fired shot, so a queued burst round,
     * refire cooldown, held trigger or an unfinished reload is simply dropped
     * and the restored player keeps the saved inventory/magazine. Only a live
     * rocket whose RFAP row owns the trigger keeps the strict rule above. */
    drop_trigger=modes==2&&!rocket_owned;
    if(campaign_support_handle && (!modes||(modes==2?
       scene_checkpoint_player_support_state(s,&support_uid,point_velocity,&point_present):
       scene_checkpoint_player_support_uid(s,&support_uid)))){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(campaign_player_damage.state.effects.health<=0||campaign_crouched||(rf_scene_actor_stance_flags&0x400u)||
       campaign_climb.region||(campaign_player_view.linked_handle!=-1&&
           !(modes==2&&scene_turret_player_checkpoint_player_allowed()))||
       (rf_scene_actor_landing[1]!=1&&!(modes==2&&rf_scene_actor_landing[1]==4))|| /* 4: swimming, restored by position */
       ((!rocket_trigger)&&!drop_trigger&&(combat_trigger.cooldown||combat_trigger.held))||
       (!drop_trigger&&(combat_trigger.remaining||combat_trigger.delay))||(rf_scene_combat[6]&&modes!=2)||
       scene_ai_grenade_hand_pending()||(!modes&&(rf_scene_rockets[3]||scene_ai_grenade_pending()||scene_ai_rocket_pending()))||(modes!=2&&scene_fusion_save_pending())||(modes!=2&&scene_burning_save_pending())||(modes!=2&&(scene_flame_input_pending()||scene_flame_canister_save_pending()))){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    /* Look motion is input, not saved state: the save keeps body/eye angles and
     * the world load clears command, angular velocity and pending pitch/yaw. */
    for(i=0;i<3;i++)if(!isfinite(scene_actor_body.state.velocity[i])||fabsf(scene_actor_body.state.velocity[i])>32.f){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    return RF_OK;
}
static int scene_checkpoint_player_scope_mode(const scene_stream *s,uint32_t live,uint32_t mutable_props,uint32_t modes)
{
    if(!rf_scene_dev_room_enabled||rf_scene_water_test_enabled||!campaign_spawn||!s->terrain||
       campaign_movers.count||campaign_npc_body_count||
       !scene_actor_body.allocated_bytes||!scene_actor_body.spheres.count||scene_actor_body.spheres.count>8){rf_scene_player_save_block=__LINE__;return RF_RANGE;}
    if(s->terrain_authored) {
        if(strcmp(campaign_current_level,"ctf06.rfl") || !s->checkpoint_clutter ||
           (mutable_props?scene_authored_clutter_baseline_check_mutable:scene_authored_clutter_baseline_check)(s->terrain_source_count>1?s->terrain_sources[0].authored->source_identity:s->terrain_authored->source_identity,0,s->checkpoint_clutter))return RF_RANGE;
    } else if(strcmp(campaign_current_level,"glass_house.rfl") || rf_scene_clutter_bodies[1])return RF_RANGE;
    return scene_checkpoint_player_state_scope(s,live,modes);
}
static int scene_checkpoint_player_scope(const scene_stream *s,uint32_t live)
{return scene_checkpoint_player_scope_mode(s,live,1,s->terrain_authored!=NULL);}
static const unsigned char *scene_checkpoint_prop_source(const scene_stream *s)
{return s->terrain_source_count>1?s->terrain_sources[0].authored->source_identity:s->terrain_authored->source_identity;}
static int scene_checkpoint_composed_read(scene_stream *s,const void *data,uint32_t bytes,
    const rf_player_checkpoint_catalog *catalog,rf_composed_checkpoint_v3 *composed,
    const unsigned char **props,uint32_t *prop_bytes,rf_weapon_modes_checkpoint *modes,uint32_t *modes_present)
{
    const unsigned char *p=data;unsigned char identity[32]={0};rf_composed_checkpoint_v5 value;int status;
    if(bytes>=8 && (p[4]==4 || p[4]==5)){
        if(!s->terrain_authored || !campaign_clutter_records.count)return RF_RANGE;
        status=scene_clutter_checkpoint_identity(scene_checkpoint_prop_source(s),identity);if(status)return status;
    }
    status=rf_composed_checkpoint_preflight_v5(data,bytes,scene_checkpoint_profile(s),catalog,
        scene_remote_checkpoint_level_hash(),scene_remote_checkpoint_catalog_hash(),identity,&value);
    if(status)return status;
    *composed=value.base.base;*props=value.base.clutter;*prop_bytes=value.base.clutter_bytes;*modes=value.modes;*modes_present=value.modes_present;return RF_OK;
}
static void scene_checkpoint_placement(scene_stream *s,const rf_player_checkpoint *player,const float body[9],rf_checkpoint_placement *p)
{
    memset(p,0,sizeof(*p));p->world=s->collision;p->replaced_room=s->terrain_collision.room;
    /* Dry swimming transition retains liquid-query bit 0x1000. Placement tests
     * solid clearance only, matching rf_physics_ground_probe_prepare; it does
     * not treat a liquid surface as an enclosing solid. Other flags survive. */
    p->query_flags=(scene_actor_body.state.state_124&~0x1000u)|4u;p->spheres=scene_actor_body.spheres.items;p->count=scene_actor_body.spheres.count;
    memcpy(p->position,player->position,12);memcpy(p->basis,body,36);
}
/* Transport RF_NOT_FOUND means absent files. A present RFCP whose physical
 * candidate has no valid fit/support is malformed, never an empty save store. */
static int scene_checkpoint_player_semantic_status(int status)
{return status==RF_NOT_FOUND?RF_FORMAT:status;}
static int scene_checkpoint_dispatch_validate_once(const void *data,uint32_t bytes,void *context)
{
    scene_stream *s=context;rf_player_checkpoint_catalog catalog;rf_composed_checkpoint candidate;rf_composed_checkpoint_v3 composed;scene_vehicle_checkpoint_record vehicle;rf_checkpoint_placement placement;rf_physics_sphere seat_scratch;
    float body[9];const unsigned char *props=NULL;uint32_t prop_bytes=0,modes_present=0;rf_weapon_modes_checkpoint modes={0};int status;
    if(!rf_scene_player_checkpoint_enabled)return scene_checkpoint_validate(data,bytes,s);
    status=scene_checkpoint_player_scope_mode(s,0,bytes>=8 && ((const unsigned char *)data)[4]>=4,bytes>=8 && ((const unsigned char *)data)[4]==5);if(status)return status;
    status=scene_checkpoint_player_catalog_mode(&catalog,bytes>=8 && ((const unsigned char *)data)[4]==5);if(status)return status;
    status=scene_checkpoint_composed_read(s,data,bytes,&catalog,&composed,&props,&prop_bytes,&modes,&modes_present);if(status)return status;
    if(prop_bytes){scene_clutter_restore_stage *stage=NULL;
        status=scene_clutter_checkpoint_prepare(scene_checkpoint_prop_source(s),props,prop_bytes,0,0,&stage);
        free(stage);if(status)return status;}
    candidate=composed.base.base;
    if(modes_present){status=scene_weapon_modes_checkpoint_prepare(s,&candidate.player.player,&modes);if(status)return status;}
    status=scene_vehicle_checkpoint_read(s,composed.vehicle,composed.vehicle_bytes,&vehicle);if(status)return status;
    status=rf_player_checkpoint_validate(&candidate.player,&catalog,body,NULL);if(status)return status;
    scene_checkpoint_placement(s,&candidate.player,body,&placement);
    if(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied){status=scene_vehicle_checkpoint_player_placement(s,&vehicle,&candidate.player,&placement,&seat_scratch);if(status)return status;}
    if(s->terrain_authored && s->terrain_source_count>1) {
        scene_authored_collection_stage *stage=NULL;
        status=scene_authored_collection_stage_prepare(s,candidate.rfds,candidate.rfds_bytes,&stage);
        if(!status && !(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied))status=scene_authored_collection_stage_player(stage,&placement);
        if(!status && composed.vehicle_bytes)status=scene_vehicle_checkpoint_fit(s,stage,NULL,&vehicle,&placement);
        scene_authored_collection_stage_discard(&stage);
    } else if(s->terrain_authored) {
        scene_authored_checkpoint_stage *stage=NULL;
        status=scene_authored_checkpoint_stage_prepare(s,candidate.rfds,candidate.rfds_bytes,(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied)?NULL:&placement,&stage);
        if(!status && composed.vehicle_bytes)status=scene_vehicle_checkpoint_fit(s,NULL,stage,&vehicle,&placement);
        scene_authored_checkpoint_stage_discard(&stage);
    } else status=scene_checkpoint_validate_player(candidate.rfds,candidate.rfds_bytes,s,&placement);
    if(!status)status=scene_remote_checkpoint_preflight(s,composed.base.remote,composed.base.remote_bytes);
    if(!status)status=scene_remote_checkpoint_holster_admit(!!(modes.flags&RF_WEAPON_MODES_PLAYER_HOLSTERED));
    scene_remote_checkpoint_discard();
    return scene_checkpoint_player_semantic_status(status);
}
static int scene_checkpoint_dispatch_validate(const void *data,uint32_t bytes,void *context)
{
#ifndef RF_IMAGE_XBOX_NATIVE
    if(rf_scene_player_checkpoint_enabled && getenv("RF_DEV_GEOMOD_CHECKPOINT_VALIDATE_AUDIT")){
        unsigned char before[32],after[32];int status,repeat,check;
        check=scene_checkpoint_audit_hash(context,data,bytes,before);if(check)return check;
        status=scene_checkpoint_dispatch_validate_once(data,bytes,context);
        check=scene_checkpoint_audit_hash(context,data,bytes,after);if(check)return check;if(memcmp(before,after,32))return RF_FORMAT;
        repeat=scene_checkpoint_dispatch_validate_once(data,bytes,context);
        check=scene_checkpoint_audit_hash(context,data,bytes,after);if(check)return check;if(repeat!=status||memcmp(before,after,32))return RF_FORMAT;
        printf("PLAYER_CHECKPOINT_VALIDATE_AUDIT PASS %d %u\n",status,bytes);return status;
    }
#endif
    return scene_checkpoint_dispatch_validate_once(data,bytes,context);
}
static int scene_checkpoint_dispatch_restore(scene_stream *s,unsigned char *data,uint32_t bytes)
{
    rf_player_checkpoint_catalog catalog;rf_composed_checkpoint candidate;rf_composed_checkpoint_v3 composed;scene_vehicle_checkpoint_record vehicle;rf_physics_body_state body;rf_physics_sphere seat_scratch;float basis[9],eye[9];const unsigned char *props=NULL;uint32_t prop_bytes=0,modes_present=0;rf_weapon_modes_checkpoint modes={0};scene_clutter_restore_stage *prop_stage=NULL;int status;
    if(!rf_scene_player_checkpoint_enabled)return scene_checkpoint_restore(s,data,bytes);
    if(scene_player_rocket_lock_save_pending(s))return RF_NOT_FOUND;
    status=scene_continuous_charge_checkpoint_standalone();if(status)return status;
    status=scene_checkpoint_dispatch_validate(data,bytes,s);if(status)return status;
    status=scene_checkpoint_player_catalog_mode(&catalog,bytes>=8 && ((const unsigned char *)data)[4]==5);if(status)return status;
    status=scene_checkpoint_composed_read(s,data,bytes,&catalog,&composed,&props,&prop_bytes,&modes,&modes_present);if(status)return status;
    candidate=composed.base.base;
    if(modes_present){status=scene_weapon_modes_checkpoint_prepare(s,&candidate.player.player,&modes);if(status)return status;}
    status=scene_vehicle_checkpoint_read(s,composed.vehicle,composed.vehicle_bytes,&vehicle);if(status)return status;
    status=rf_player_checkpoint_validate(&candidate.player,&catalog,basis,eye);if(status)return status;
    if(scene_driller_active(s))return RF_RANGE; /* Existing driver must exit before an in-session load. */
    body=scene_actor_body.state;memcpy(body.position,candidate.player.position,12);memcpy(body.next_position,body.position,12);
    memcpy(body.orientation,basis,36);memcpy(body.next_orientation,basis,36);memcpy(body.velocity,candidate.player.velocity,12);
    status=rf_physics_spheres_bounds(scene_actor_body.spheres.items,scene_actor_body.spheres.count,body.position,&body.bounds);if(status)return status;
    status=rf_physics_tensor_world(body.local_tensor,basis,body.world_tensor);if(status)return status;
    status=scene_remote_checkpoint_preflight(s,composed.base.remote,composed.base.remote_bytes);if(status)return status;
    status=scene_remote_checkpoint_holster_admit(!!(modes.flags&RF_WEAPON_MODES_PLAYER_HOLSTERED));
    if(status){scene_remote_checkpoint_discard();return status;}
    if(prop_bytes){
        /* Boot-time restore preserves fresh attachment/glare ownership. */
        status=scene_clutter_checkpoint_prepare(scene_checkpoint_prop_source(s),props,prop_bytes,0,1,&prop_stage);
        if(!status)status=scene_clutter_checkpoint_targets_valid(prop_stage);
        if(status){free(prop_stage);scene_remote_checkpoint_discard();return status;}
    }
    /* Existing RFDS semantic validator and candidate body fit have succeeded.
     * Prepare all fallible player work before RFDS publication; only assignments follow. */
    if(s->terrain_authored && s->terrain_source_count>1) {
        scene_authored_collection_stage *stage=NULL;rf_checkpoint_placement placement;
        scene_checkpoint_placement(s,&candidate.player,basis,&placement);
        if(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied){status=scene_vehicle_checkpoint_player_placement(s,&vehicle,&candidate.player,&placement,&seat_scratch);if(status){free(prop_stage);scene_remote_checkpoint_discard();return status;}}
        status=scene_authored_collection_stage_prepare(s,candidate.rfds,candidate.rfds_bytes,&stage);
        if(!status && composed.vehicle_bytes)status=scene_vehicle_checkpoint_fit(s,stage,NULL,&vehicle,&placement);
        if(!status)status=scene_authored_collection_stage_commit(stage,(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied)?NULL:&placement);
        scene_authored_collection_stage_discard(&stage);
    } else if(s->terrain_authored) {
        scene_authored_checkpoint_stage *stage=NULL;rf_checkpoint_placement placement;
        scene_checkpoint_placement(s,&candidate.player,basis,&placement);
        if(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied){status=scene_vehicle_checkpoint_player_placement(s,&vehicle,&candidate.player,&placement,&seat_scratch);if(status){free(prop_stage);scene_remote_checkpoint_discard();return status;}}
        status=scene_authored_checkpoint_stage_prepare(s,candidate.rfds,candidate.rfds_bytes,(composed.vehicle_bytes && vehicle.value.vehicle.player_occupied)?NULL:&placement,&stage);
        if(!status && composed.vehicle_bytes)status=scene_vehicle_checkpoint_fit(s,NULL,stage,&vehicle,&placement);
        if(!status)status=scene_authored_checkpoint_stage_commit(stage);
        scene_authored_checkpoint_stage_discard(&stage);
    } else status=scene_checkpoint_restore(s,(unsigned char *)candidate.rfds,candidate.rfds_bytes);
    if(status){free(prop_stage);scene_remote_checkpoint_discard();return status;}
    /* RFDS publication changes terrain, not registered prop ownership. */
    if(prop_stage){scene_clutter_checkpoint_assign(prop_stage);free(prop_stage);}
    scene_remote_checkpoint_publish();
    if(composed.vehicle_bytes){s->vehicle_record=vehicle;s->vehicle_checkpoint=vehicle.value.vehicle;s->vehicle_checkpoint_pending=1;}
    s->weapon_modes_checkpoint=modes;s->weapon_modes_pending=modes_present;
    scene_actor_body.state=body;scene_player_drag_refresh();s->player_checkpoint_value=candidate.player;s->player_checkpoint_look=1;
    memcpy(s->actor_spawn,body.position,12);memcpy(campaign_position,body.position,12);memcpy(campaign_orientation,eye,36);
    scene_machine_carry_reset();
    scene_undercover_carry_reset_all();scene_player_holster_carry_reset();
    campaign_player_import=candidate.player.player;campaign_import_pending=1;campaign_item_pending_count=0;
    rf_scene_player_checkpoint_state[1]=1;rf_scene_player_checkpoint_state[5]=candidate.rfds_bytes;
    rf_scene_player_checkpoint_state[6]=scene_actor_body.spheres.count;
    scene_player_riot_reset();scene_ai_drone_smash_reset();scene_ai_drone_secondary_reset();scene_ai_drone_missile_reset();scene_ai_laser_reset();scene_ai_tribeam_reset();scene_ai_cane_reset();scene_ai_spit_reset();scene_ai_sonar_reset();
    scene_player_rocket_lock_reset(s,!!player_input.alt_fire);
    printf("PLAYER_CHECKPOINT_LOAD %u %u %u\n",bytes,candidate.rfds_bytes,scene_actor_body.spheres.count);return RF_OK;
}
/* RFCP profile 1 admits only settled standing on static world support.
 * Reconstruct that locomotion state after ordinary scene initialization; using
 * the new-game falling state would integrate one gravity step before landing. */
static void scene_checkpoint_player_locomotion(const scene_stream *s)
{
    if(!rf_scene_player_checkpoint_enabled || !rf_scene_player_checkpoint_state[1] || s->vehicle_checkpoint.player_occupied)return;
    rf_scene_actor_landing[1]=1;rf_scene_actor_landing[2]=0;
    scene_actor_body.state.flags&=~(0x200000u|0x400000u);
    /* Restore already supplied the saved ground velocity (zero for RFPL v1). */
    campaign_support_handle=0;memset(campaign_support_velocity,0,sizeof(campaign_support_velocity));
}
/* Common settled player capture, independent of DEV terrain. World/actor fit
 * and the rest of scene persistence remain the composing caller's duty. */
static int scene_checkpoint_player_snapshot(scene_stream *s,uint32_t modes,
    rf_player_checkpoint *output,rf_player_checkpoint_catalog *output_catalog)
{
    rf_player_checkpoint value,*player=&value;rf_player_checkpoint_catalog definition,*catalog=&definition;int status;
    if(!output||!output_catalog)return RF_RANGE;
    status=scene_checkpoint_player_state_scope(s,1,modes);if(status)return status;
    status=scene_checkpoint_player_catalog_mode(catalog,modes);if(status)return status;
    memset(player,0,sizeof(*player));player->player.inventory=campaign_player_inventory;
    player->player.health=campaign_player_damage.state.effects.health;player->player.armor=campaign_player_damage.state.effects.armor;
    {int32_t weapon=campaign_slot_weapon(campaign_equipped_slot);
     player->player.weapon=campaign_explicit_unarmed||weapon<0||weapon>=64||!campaign_player_inventory.owned[weapon]?UINT32_MAX:(uint32_t)weapon;}
    player->player.catalog_hash=rf_scene_weapon_supply[3];memcpy(player->position,scene_actor_body.state.position,12);
    memcpy(player->body_angles,actor_look.state.body_angles,12);memcpy(player->eye_angles,actor_look.state.eye_angles,12);
    memcpy(player->velocity,scene_actor_body.state.velocity,12);
    status=rf_player_checkpoint_validate(player,catalog,NULL,NULL);if(status)return status;
    *output=value;*output_catalog=definition;return RF_OK;
}
static int scene_checkpoint_player_capture(scene_stream *s,rf_player_checkpoint *player,rf_player_checkpoint_catalog *catalog)
{
    rf_geomod_terrain_view view;rf_checkpoint_placement placement;float body[9];int status;
    if(scene_driller_active(s))return scene_vehicle_checkpoint_player_capture(s,player,catalog);
    status=scene_checkpoint_player_scope(s,1);if(status){
        printf("PLAYER_CHECKPOINT_REJECT scope %d dev%u water%u spawn%u movers%u npcs%u clutter%u body%u spheres%u health%g crouch%u stance%u climb%u link%d support%u landing%u cooldown%u remaining%u delay%u held%u reload%u charge%u rockets%u\n",status,
            rf_scene_dev_room_enabled,rf_scene_water_test_enabled,campaign_spawn,campaign_movers.count,campaign_npc_body_count,rf_scene_clutter_bodies[1],scene_actor_body.allocated_bytes,scene_actor_body.spheres.count,
            (double)campaign_player_damage.state.effects.health,campaign_crouched,rf_scene_actor_stance_flags,campaign_climb.region!=NULL,campaign_player_view.linked_handle,campaign_support_handle,rf_scene_actor_landing[1],combat_trigger.cooldown,combat_trigger.remaining,combat_trigger.delay,combat_trigger.held,rf_scene_combat[6],!scene_continuous_charge_is_constructor(),rf_scene_rockets[3]);
        printf("PLAYER_CHECKPOINT_MOTION velocity %.9g %.9g %.9g command %.9g %.9g %.9g angular %.9g %.9g %.9g pending %.9g %.9g\n",
            (double)scene_actor_body.state.velocity[0],(double)scene_actor_body.state.velocity[1],(double)scene_actor_body.state.velocity[2],
            (double)actor_look.state.command[0],(double)actor_look.state.command[1],(double)actor_look.state.command[2],
            (double)actor_look.state.angular_velocity[0],(double)actor_look.state.angular_velocity[1],(double)actor_look.state.angular_velocity[2],(double)actor_look.state.pending_pitch,(double)actor_look.state.pending_yaw);
        return status;
    }
    status=scene_checkpoint_player_snapshot(s,s->terrain_authored!=NULL,player,catalog);if(status)return status;
    status=rf_player_checkpoint_validate(player,catalog,body,NULL);if(status)return status;
    scene_checkpoint_placement(s,player,body,&placement);status=rf_geomod_terrain_get(s->terrain,&view);if(status)return status;
    if(s->terrain_authored) {
        rf_collision_composition_view composed;
        status=scene_terrain_publication_view(s,&view);if(status)return status;
        status=rf_collision_composition_get(s->terrain_publication->composition,&composed);if(status)return status;
        view.faces=composed.tree->faces;view.tree=composed.tree;view.mesh.face_count=composed.count;
    }
    {rf_checkpoint_placement_result fit;rf_geomod_player_support_context support={s->detached_pieces,&placement};
     scene_collection_support_context collection_support={s,&placement};
     status=rf_checkpoint_standing_check_with_support(&view,&placement,scene_step_seconds,rf_scene_actor_movement_values.speed,
         s->terrain_source_count>1?scene_collection_player_support:rf_geomod_piece_registry_player_support,
         s->terrain_source_count>1?(void *)&collection_support:(void *)&support,&fit);if(status){printf("PLAYER_CHECKPOINT_REJECT placement %d sphere%u reason%u retries%u\n",status,status==RF_NOT_FOUND?fit.sphere:UINT32_MAX,status==RF_NOT_FOUND?fit.reason:0,status==RF_NOT_FOUND?fit.retries:0);return status;}}

    status=s->terrain_source_count>1?scene_collection_player_placement(s,&placement):rf_geomod_piece_registry_placement_check(s->detached_pieces,&placement);if(status){
        uint32_t source_slot;
        for(source_slot=0;source_slot<(s->terrain_source_count?s->terrain_source_count:1);source_slot++) {
        rf_geomod_piece_registry *registry=scene_detached_source_registry(s,source_slot);
        uint32_t b,n,q,k,j;double minimum=1e30;uint32_t source_index=UINT32_MAX,target_index=UINT32_MAX;
        for(b=0;b<rf_geomod_piece_registry_count(registry);b++) {
            rf_geomod_piece_batch *batch=NULL;uint32_t piece_index;
            if(rf_geomod_piece_registry_get(registry,b,&batch))continue;
            for(piece_index=0;piece_index<rf_geomod_piece_batch_count(batch);piece_index++) {
                rf_geomod_owned_piece piece;rf_physics_body *target=NULL;
                if(!rf_geomod_piece_batch_alive(batch,piece_index) || rf_geomod_piece_batch_get(batch,piece_index,&piece,&target))continue;
                if(!(target->state.bounds.radius>.5f && target->state.bounds.radius<=1))continue;
                for(n=0;n<placement.count;n++)for(q=0;q<target->spheres.count;q++) {
                    double distance=0;
                    for(k=0;k<3;k++) {
                        double delta=(double)placement.position[k]-target->state.position[k];
                        for(j=0;j<3;j++)delta+=(double)placement.spheres[n].center[j]*placement.basis[j*3+k]-(double)target->spheres.items[q].center[j]*target->state.orientation[j*3+k];
                        distance+=delta*delta;
                    }
                    distance=sqrt(distance)-placement.spheres[n].radius-target->spheres.items[q].radius;
                    if(distance<minimum){minimum=distance;source_index=n;target_index=q;}
                }
            }
        }
        printf("PLAYER_CHECKPOINT_REJECT rubble %d clearance %.9g source%u target%u position %.9g %.9g %.9g\n",status,minimum,source_index,target_index,
            (double)placement.position[0],(double)placement.position[1],(double)placement.position[2]);
        printf("PLAYER_CHECKPOINT_REJECT source_slot %u\n",source_slot);
        }
        return status;
    }
    rf_scene_player_checkpoint_state[6]=scene_actor_body.spheres.count;rf_scene_player_checkpoint_state[7]=1;return RF_OK;
}
