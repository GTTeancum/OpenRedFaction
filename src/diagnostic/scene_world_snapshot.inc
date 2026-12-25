#ifndef RF_SCENE_WORLD_SNAPSHOT_INCLUDED
#define RF_SCENE_WORLD_SNAPSHOT_INCLUDED
#include "rf/world_checkpoint.h"
/* Ordinary same-level profile. Components capture one paused endpoint;
 * restore performs resource/world/history admission before publication. */
typedef struct scene_world_snapshot_identity {unsigned char bytes[32];char level[64];} scene_world_snapshot_identity;
static int scene_world_l1s2_authored_terrain(const scene_stream *s)
{
    if(!s || !s->terrain || !s->terrain_authored || !s->terrain_publication ||
       strcmp(campaign_current_level,"L1S2.rfl") ||
       s->terrain_authored->asset_view.source_uid!=8123 || s->terrain_authored->asset_view.room!=8)return 0;
    if(s->terrain_source_count<=1)return 1;
    return s->terrain_source_count==2 && s->terrain_sources &&
        s->terrain_sources[0].authored==s->terrain_authored &&
        s->terrain_sources[0].terrain==s->terrain &&
        s->terrain_sources[1].authored &&
        s->terrain_sources[1].authored->asset_view.source_uid==8219 &&
        s->terrain_sources[1].authored->asset_view.room==8;
}
static int scene_world_snapshot_validate(const void *data,uint32_t bytes,void *context)
{
    const scene_world_snapshot_identity *identity=context;rf_world_checkpoint bundle;int status;
    uint32_t required=RF_WORLD_CHECKPOINT_MASK(RF_WORLD_PLAYER)|RF_WORLD_CHECKPOINT_MASK(RF_WORLD_NPC)|
        RF_WORLD_CHECKPOINT_MASK(RF_WORLD_MOVER)|RF_WORLD_CHECKPOINT_MASK(RF_WORLD_TRIGGER)|
        RF_WORLD_CHECKPOINT_MASK(RF_WORLD_GOALS)|RF_WORLD_CHECKPOINT_MASK(RF_WORLD_PICKUPS)|
        RF_WORLD_CHECKPOINT_MASK(RF_WORLD_CLUTTER)|RF_WORLD_CHECKPOINT_MASK(RF_WORLD_WEAPON_MODES)|
        RF_WORLD_CHECKPOINT_MASK(RF_WORLD_STARTUP)|RF_WORLD_CHECKPOINT_MASK(RF_WORLD_CAMPAIGN_HISTORY);
    status=rf_world_checkpoint_decode(data,bytes,required,&bundle);if(status)return status;
    if(!identity||memcmp(bundle.identity,identity->bytes,32)||strcmp(bundle.level,identity->level))return RF_FORMAT;
    return RF_OK; /* Transport validation only; restore needs semantic staging. */
}
/* Saving may replace a different level's valid save. Select its generation
 * structurally to preserve the previous slot; loading still requires identity. */
static int scene_world_snapshot_prior_validate(const void *data,uint32_t bytes,void *context)
{
    rf_world_checkpoint world;(void)context;return rf_world_checkpoint_decode(data,bytes,0,&world);
}
static inline void scene_world_history_probe(const rf_world_checkpoint *world,int32_t now)
{
#ifndef RF_IMAGE_XBOX_NATIVE
    scene_campaign_history_checkpoint_stage *history=NULL;scene_campaign_history_rebind_stage *bindings=NULL;
    const rf_world_checkpoint_slice *v=world->sections+RF_WORLD_CAMPAIGN_HISTORY-1;
    const char *enabled=getenv("RF_REPLAY_WORLD_RESTORE_PROBE");int status;
    if(!enabled||strcmp(enabled,"1"))return;
    status=scene_campaign_history_checkpoint_prepare(world->identity,v->data,v->bytes,1024u*1024u,&history);
    if(!status)status=scene_campaign_history_checkpoint_rebind_prepare(history,1024u*1024u,&bindings);
    if(!status)status=scene_campaign_history_checkpoint_rebind_validate(bindings);
    printf("WORLD_RESTORE_HISTORY status%d actors%u carry%u no_publication1\n",status,history?history->actors.count:0,history?history->carry_mask:0);
    scene_campaign_history_checkpoint_rebind_close(&bindings);scene_campaign_history_checkpoint_close(&history);
#else
    (void)world;
#endif
    (void)now;
}
/* Last refused save: FNV1a of the refusing part, status, snapshot stage. */
uint32_t rf_scene_world_snapshot_reject[3];
static int scene_world_snapshot_capture_mode(scene_stream *s,const rf_level *level,const char *tables_path,uint32_t requested)
{
#ifndef RF_IMAGE_XBOX_NATIVE
    const char *path=requested?getenv("RF_REPLAY_QUICKSAVE_BASE"):getenv("RF_REPLAY_WORLD_SNAPSHOT_OUT");
    /* A headless route can save after a section handoff without replacing the
     * user's normal PC quick-save slots in the working directory. */
    if(requested&&(!path||!*path))path="redfaction-save";
#else
    rf_xbox_checkpoint_storage storage={0};uint32_t enabled=0;
    const char *path=RF_XBOX_WORLD_CHECKPOINT_BASE;
#endif
    unsigned char *buffer=NULL;rf_world_checkpoint bundle={0};scene_world_snapshot_identity identity;
    rf_checkpoint_file_selection selection={0};rf_player_checkpoint player;rf_player_checkpoint_catalog catalog;
    rf_weapon_modes_checkpoint modes;rf_campaign_triggers *triggers=NULL;rf_level_uid_object *objects=NULL;
    scene_event_checkpoint_map map;rf_event_checkpoint_refs refs;
    uint32_t at=(scene_robot_death_save_pending()||scene_ai_melee_checkpoint_pending()||scene_turret_heap_pending()||scene_ai_grenade_pending()||scene_ai_rocket_pending()||
        scene_player_rocket_pending(s)||scene_player_rocket_checkpoint_pending(s)||scene_player_grenade_pending()||scene_ai_secondary_checkpoint_pending()||scene_ai_delayed_checkpoint_pending()||scene_ai_laser_pending()||scene_ai_sonar_pending()||scene_fusion_save_pending()||scene_flame_checkpoint_count()||scene_burning_save_pending()||!scene_continuous_charge_is_constructor())?
        RF_WORLD_CHECKPOINT_PREFIX_V3:RF_WORLD_CHECKPOINT_PREFIX;
    uint32_t bytes=0,total=0,i,slot,object_count=0,omissions=0,stage=0;
    int status=RF_OK;int32_t now;const char *part="identity";
#ifdef RF_IMAGE_XBOX_NATIVE
    if(!requested){status=scene_world_storage_flag("D:\\world-hdd-save.flag",&enabled);if(status||!enabled)return status;}
#endif
    if(!path||!*path)return RF_OK;
    rf_scene_world_checkpoint_state[9]=1;
    {uint32_t reload_present,guard_present,noise_present,tags_present,one_way_present,blind_present,tactical_present;scene_npc_reload_player_receipt on_foot;
     part="reload_owner";status=scene_npc_reload_live_present(combat_frame==UINT32_MAX?0:combat_frame,&reload_present);
     if(status)goto done;
     part="guard_owner";status=scene_guard_retreat_live_present(combat_frame==UINT32_MAX?0:combat_frame,&guard_present);
     if(status)goto done;
     part="noise_owner";status=scene_noise_live_present(&noise_present);if(status)goto done;
     part="waypoint_owner";status=scene_waypoint_live_present(&tags_present);if(status)goto done;
     part="one_way_owner";status=scene_patrol_one_way_live_present(&one_way_present);if(status)goto done;
     part="blind_owner";status=scene_blind_live_present(combat_frame==UINT32_MAX?0:combat_frame,&blind_present);if(status)goto done;
     part="tactical_owner";status=scene_tactical_live_present(&tactical_present);if(status)goto done;
     if(reload_present||guard_present||noise_present||tags_present||one_way_present||blind_present||tactical_present){part="reload_guard_player_on_foot";status=scene_npc_reload_player_admit(s,&on_foot);if(status)goto done;}}
    part="identity";
    status=scene_waypoint_boundary();if(status){part="waypoint_arrival";goto done;}
    status=scene_airlock_checkpoint_admit(s?s->collision:NULL);if(status){part="airlock_pending_or_room";goto done;}
    status=scene_medic_save_guard(&part);if(status)goto done;
    part="continuous_charge";status=scene_continuous_charge_checkpoint_save_guard(s);if(status)goto done;part="identity";
    /* RFEC retains pending modal events, but the active modal owner has no
     * sidecar yet. Never silently resume before its already-applied effect. */
    if(campaign_endgame.phase||campaign_defuse.active){status=RF_NOT_FOUND;goto done;}
    {uint32_t rows;part="player_rocket_lock";status=scene_player_rocket_checkpoint_capture(s,NULL,&rows);if(status)goto done;}
    if(scene_fusion_checkpoint_busy()){part="fusion_service";status=RF_NOT_FOUND;goto done;}
    /* Runtime-only NPC strikes/flights cannot be silently omitted from a save. */
    {uint32_t rows;part="robot_death_pending";status=scene_robot_death_checkpoint_capture(NULL,&rows);if(status)goto done;}
    if(scene_ai_melee_checkpoint_busy() || scene_ai_secondary_checkpoint_busy() || scene_ai_direct_checkpoint_busy() || scene_ai_delayed_checkpoint_busy()){part="npc_transient_attack";status=RF_NOT_FOUND;goto done;}
    status=scene_item_pickup_states_valid(s);if(status)goto done;
    /* RFNC14 admits the exact supported NPC freeze/wake owner below. */
    {uint32_t rows;part="delayed_melee";status=scene_ai_melee_checkpoint_capture(NULL,&rows);if(status)goto done;}
    {uint32_t rows;part="turret_heap";status=scene_turret_heap_checkpoint_capture(NULL,&rows);if(status)goto done;}
    scene_turret_player_checkpoint_scope(1);
    if(!s||!level||!tables_path||(s->terrain&&!scene_world_l1s2_authored_terrain(s))||
       combat_frame==UINT32_MAX){status=RF_RANGE;goto done;}
    now=(int32_t)(((uint64_t)combat_frame*1000/60)%RF_TIMER_PERIOD);
    status=scene_world_checkpoint_source_identity(level,tables_path,rf_scene_weapon_supply[3],identity.bytes);if(status)goto done;
    if(strlen(campaign_current_level)>=sizeof(identity.level)){status=RF_RANGE;goto done;}
    memset(identity.level,0,sizeof(identity.level));strcpy(identity.level,campaign_current_level);
    memcpy(bundle.identity,identity.bytes,32);memcpy(bundle.level,identity.level,64);
    buffer=malloc(RF_CHECKPOINT_FILE_MAX);if(!buffer){status=RF_IO;goto done;}
    part="prior_snapshot";
#ifndef RF_IMAGE_XBOX_NATIVE
    status=rf_checkpoint_file_load(path,buffer,RF_CHECKPOINT_FILE_MAX,&bytes,scene_world_snapshot_prior_validate,NULL,&selection);
#else
    (void)path;status=requested==2?rf_xbox_checkpoint_storage_open_world_auto(&storage,1):
        rf_xbox_checkpoint_storage_open_world(&storage,1);
    if(!status)status=rf_xbox_checkpoint_storage_load(&storage,buffer,RF_CHECKPOINT_FILE_MAX,&bytes,scene_world_snapshot_prior_validate,NULL);
#endif
    if(status==RF_NOT_FOUND)status=RF_OK;if(status)goto done;
#define SNAP_START(name) do{part=name;bytes=0;rf_scene_world_checkpoint_state[7]=++stage;}while(0)
#define SNAP_END(type) do{if(status)goto done;if(bytes>RF_CHECKPOINT_FILE_MAX-at){status=RF_RANGE;goto done;}     bundle.sections[(type)-1]=(rf_world_checkpoint_slice){bytes?buffer+at:NULL,bytes};at+=bytes;     printf("WORLD_SNAPSHOT_COMPONENT %s %u\n",part,bytes);}while(0)
    SNAP_START("player");status=scene_driller_active(s)?scene_world_vehicle_player_capture(s,&player,&catalog):
        scene_checkpoint_player_snapshot(s,2,&player,&catalog);
    if(status)printf("WORLD_SNAPSHOT_PLAYER_STATE %d shield%u fusion%u support%u landing%u cooldown%u remaining%u delay%u held%u charge%u velocity %.6g %.6g %.6g\n",
        status,scene_player_shield_damage_save_pending(),
        campaign_fusion_id>=0?campaign_player_inventory.owned[campaign_fusion_id]:0,
        campaign_support_handle,rf_scene_actor_landing[1],combat_trigger.cooldown,
        combat_trigger.remaining,combat_trigger.delay,combat_trigger.held,
        !scene_continuous_charge_is_constructor(),(double)scene_actor_body.state.velocity[0],
        (double)scene_actor_body.state.velocity[1],(double)scene_actor_body.state.velocity[2]);
    if(!status&&RF_PLAYER_CHECKPOINT_BYTES>RF_CHECKPOINT_FILE_MAX-at)status=RF_RANGE;
    if(!status)status=rf_player_checkpoint_encode(&player,&catalog,buffer+at,RF_PLAYER_CHECKPOINT_BYTES);
    bytes=RF_PLAYER_CHECKPOINT_BYTES;SNAP_END(RF_WORLD_PLAYER);
    /* Ordinary saves drop transient NPC combat/animation state the restore
     * cannot represent (NPC restored alert/idle in place) instead of failing. */
    SNAP_START("npc");scene_corpse_lifetime_checkpoint_scope(1);scene_npc_checkpoint_save_scope(1);
    status=scene_npc_checkpoint_export_mode(identity.bytes,now,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes,1,1);
    scene_npc_checkpoint_save_scope(0);scene_corpse_lifetime_checkpoint_scope(0);SNAP_END(RF_WORLD_NPC);
    SNAP_START("mover");status=rf_scene_mover_checkpoint_export(identity.bytes,now,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_MOVER);
    SNAP_START("events");memset(rf_scene_world_snapshot_event_probe,0,sizeof(rf_scene_world_snapshot_event_probe));
    rf_scene_world_snapshot_event_probe[0]=1;
    status=scene_world_checkpoint_uid_map_open(s,&objects,&object_count,RF_CHECKPOINT_FILE_MAX);if(status)goto done;
    rf_scene_world_snapshot_event_probe[0]=2;
    if(campaign_events.count>(RF_CHECKPOINT_FILE_MAX-at)/RF_EVENT_CHECKPOINT_BYTES){status=RF_RANGE;goto done;}
    map=(scene_event_checkpoint_map){objects,object_count,&campaign_registry};
    refs=(rf_event_checkpoint_refs){scene_event_checkpoint_export,scene_event_checkpoint_import,&map};
    for(i=0;i<campaign_events.count;i++){
        const rf_runtime_event *event=campaign_events.items+i;rf_runtime_event saved=*event;
        rf_scene_world_snapshot_event_probe[0]=3;rf_scene_world_snapshot_event_probe[1]=i;
        rf_scene_world_snapshot_event_probe[2]=event->authored->record.uid;
        rf_scene_world_snapshot_event_probe[3]=event->state.type;
        rf_scene_world_snapshot_event_probe[4]=event->state.source;
        rf_scene_world_snapshot_event_probe[5]=event->state.actor;
        if(!event->retired && event->state.deadline>=0 &&
           (rf_event_checkpoint_external_requirements(event->state.type)&RF_EVENT_CHECKPOINT_EXTERNAL_UNIMPLEMENTED)){
            printf("WORLD_SNAPSHOT_EVENT_PENDING_REJECT uid%u type%u deadline%d\n",
                event->authored->record.uid,event->state.type,event->state.deadline);
            status=RF_NOT_FOUND;goto done;
        }
        /* A fired Cutscene event no longer dispatches from its triggering
         * source; RFEN3 owns the active timeline. The source may be a transient
         * effect object with no checkpoint identity. */
        if(saved.state.type==55&&saved.state.deadline<0){saved.state.source=UINT32_MAX;saved.state.actor=UINT32_MAX;}
        status=rf_event_checkpoint_encode_mapped(identity.bytes,&saved,now,&refs,buffer+at+bytes,RF_EVENT_CHECKPOINT_BYTES);
        if(status){printf("WORLD_SNAPSHOT_EVENT_CODEC_REJECT uid%u type%u deadline%d source%u actor%u status%d\n",
            event->authored->record.uid,event->state.type,event->state.deadline,event->state.source,event->state.actor,status);goto done;}
        bytes+=RF_EVENT_CHECKPOINT_BYTES;
    }
    rf_scene_world_snapshot_event_probe[0]=4;
    SNAP_END(RF_WORLD_EVENT);free(objects);objects=NULL;
    SNAP_START("triggers");triggers=malloc(sizeof(*triggers));if(!triggers){status=RF_IO;goto done;}*triggers=campaign_trigger_history;
    for(i=0;i<campaign_triggers.count&&!status;i++){
        const rf_runtime_trigger *trigger=campaign_triggers.items+i;
        status=rf_campaign_trigger_register(triggers,campaign_current_level,trigger->authored->record.uid,&slot);
        if(!status)status=rf_runtime_trigger_save(trigger,now,triggers->states+slot);
        if(!status)status=scene_airlock_capture(trigger,triggers->states+slot);
        if(!status && !rf_object_registry_lookup(&campaign_registry,trigger->handle)){
            if(!(trigger->state.flags&16u)||!(trigger->activation.object_flags&2u))status=RF_FORMAT;
            /* Removal is distinct from a finite trigger that is merely spent
             * but still registered. Use the transport-only high bit. */
            else triggers->states[slot].object_flags|=SCENE_WORLD_TRIGGER_REMOVED;
        }
        if(!status)triggers->items[slot].retired=1;
    }
    if(!status)status=rf_campaign_triggers_checkpoint_encode(identity.bytes,triggers,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);
    SNAP_END(RF_WORLD_TRIGGER);free(triggers);triggers=NULL;
    SNAP_START("goals");status=rf_campaign_goals_checkpoint_encode(identity.bytes,&rf_scene_mission_goals,&campaign_local_goals,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_GOALS);
    SNAP_START("pickups");status=rf_campaign_pickups_checkpoint_encode_states(identity.bytes,&rf_scene_campaign_pickups,
        campaign_pickup_states,RF_CAMPAIGN_PICKUP_SLOTS,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_PICKUPS);
    SNAP_START("clutter");status=scene_clutter_checkpoint_capture(identity.bytes,now,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_CLUTTER);
    SNAP_START("weapon_modes");status=scene_weapon_modes_checkpoint_capture(s,&modes);
    if(!status)status=rf_weapon_modes_checkpoint_encode(scene_remote_checkpoint_catalog_hash(),&modes,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_WEAPON_MODES);
    SNAP_START("remote");status=scene_remote_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_REMOTE);
    SNAP_START("vehicle");if(RF_CHECKPOINT_FILE_MAX-at<RF_JEEP_CHECKPOINT_BYTES+SCENE_WORLD_VEHICLE_ROUTE_BYTES){status=RF_RANGE;goto done;}
    status=scene_vehicle_checkpoint_capture(s,buffer+at,&bytes);
    if(!status&&!bytes&&campaign_vehicle_route.active)status=RF_FORMAT;
    if(!status&&bytes){uint32_t extra=0;
        status=scene_world_vehicle_route_write(buffer+at+bytes,RF_CHECKPOINT_FILE_MAX-at-bytes,&extra);
        if(!status)bytes+=extra;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_passive_vehicle_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_secondary_vehicle_checkpoint_capture(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_physics_checkpoint_capture(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_allegiance_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_attack_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_ai_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_npc_seat_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_turret_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,combat_frame,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        const rf_world_checkpoint_slice *npc=bundle.sections+RF_WORLD_NPC-1;
        status=scene_turret_generated_world_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,
            bytes,combat_frame,2u*1024u*1024u,identity.bytes,npc->data,npc->bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_turret_player_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,combat_frame,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_corpse_lifetime_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,now,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_masako_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_switch_checkpoint_capture(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    if(!status){uint32_t wrapped=0;
        status=scene_vehicle_carry_checkpoint_capture(buffer+at,RF_CHECKPOINT_FILE_MAX-at,bytes,&wrapped);
        if(!status)bytes=wrapped;
    }
    SNAP_END(RF_WORLD_VEHICLE);
    SNAP_START("destruction");status=scene_world_l1s2_authored_terrain(s)?
        (s->terrain_source_count>1?
            scene_authored_collection_checkpoint_write(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes):
            scene_authored_checkpoint_write(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes)):
        scene_campaign_geomod_checkpoint_write(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);
    SNAP_END(RF_WORLD_DESTRUCTION);
    /* Switch records are held by CAMPAIGN_HISTORY instead of duplicated. */
    SNAP_START("startup");status=rf_campaign_pickups_checkpoint_encode(identity.bytes,&campaign_startup_inventory,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_STARTUP);
    SNAP_START("campaign_history");omissions=scene_campaign_history_checkpoint_omissions();
    status=scene_campaign_history_checkpoint_encode(s,identity.bytes,now,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_CAMPAIGN_HISTORY);
    SNAP_START("environment");status=scene_world_environment_encode(identity.bytes,campaign_blackout_now,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);SNAP_END(RF_WORLD_ENVIRONMENT);
    SNAP_START("projectiles");
    status=scene_ai_projectile_checkpoint_capture(s,buffer+at,RF_CHECKPOINT_FILE_MAX-at,&bytes);
    SNAP_END(RF_WORLD_PROJECTILES);
    /* Capture owners share the paused endpoint. Refuse an intervening flight
     * draw instead of letting component order select a different RNG value. */
    {scene_medic_flight_rng rng;const rf_world_checkpoint_slice *npc=bundle.sections+RF_WORLD_NPC-1;
     const unsigned char *p=npc->data;scene_medic_flight_rng_capture(&rng);
     if(npc->bytes<64||checkpoint_u32(p+20)!=rng.present||checkpoint_u32(p+60)!=rng.value){
         part="medic_flight_rng";status=RF_FORMAT;goto done;}}
    part="envelope";status=rf_world_checkpoint_encode(&bundle,0,buffer,RF_CHECKPOINT_FILE_MAX,&total);if(status)goto done;
    (void)scene_world_restore_probe(s,buffer,total,identity.bytes,now);
    (void)scene_world_mission_probe(s,&bundle,now);
    scene_world_history_probe(&bundle,now);
    part="storage";
#ifndef RF_IMAGE_XBOX_NATIVE
    status=rf_checkpoint_file_store(path,buffer,total,scene_world_snapshot_validate,&identity,&selection);
#else
    status=rf_xbox_checkpoint_storage_store(&storage,buffer,total,scene_world_snapshot_validate,&identity);selection=storage.selection;
    if(!status){free(rf_scene_world_checkpoint_data);rf_scene_world_checkpoint_data=buffer;buffer=NULL;}
#endif
    rf_scene_world_checkpoint_state[4]=status?0:total;rf_scene_world_checkpoint_state[5]=selection.generation;rf_scene_world_checkpoint_state[6]=selection.slot;
    if(!status)printf("WORLD_SNAPSHOT_STORED bytes%u slot%u generation%u history_omissions%u restore_available0\n",total,selection.slot,selection.generation,omissions);
#undef SNAP_START
#undef SNAP_END
 done:scene_turret_player_checkpoint_scope(0);free(objects);free(triggers);free(buffer);
#ifdef RF_IMAGE_XBOX_NATIVE
    {int closed=scene_world_storage_close(&storage);if(!status)status=closed;}
#endif
    rf_scene_world_checkpoint_state[3]=(uint32_t)status;
    if(status){uint32_t h=2166136261u;const char *c;
        for(c=part;*c;c++)h=(h^(unsigned char)*c)*16777619u;
        rf_scene_world_snapshot_reject[0]=h;rf_scene_world_snapshot_reject[1]=(uint32_t)status;rf_scene_world_snapshot_reject[2]=stage;}
    if(status)printf("WORLD_SNAPSHOT_REJECT %s %d\n",part,status);return status;
}
static int scene_world_snapshot_capture(scene_stream *s,const rf_level *level,const char *tables_path)
{return scene_world_snapshot_capture_mode(s,level,tables_path,0);}
#endif
