#ifndef RF_SCENE_AI_FLAME_INCLUDED
#define RF_SCENE_AI_FLAME_INCLUDED
/* NPC primary flame, after the shared player flame/particle adapters.
 * Owns a synchronous accepted pulse only. Existing RFNC inventory, ordinary
 * combat/reload deadlines, RFAP burns and pooled cosmetic particles retain
 * their current owners. No per-NPC allocation, active-flight or timer sidecar.
 * Practical eye-origin, cone width and batched fuel match the existing port
 * flame policy; they are not original emitter/collider reconstruction. */
uint32_t rf_scene_ai_flame[8]; /* pulses,fuel,contacts,player hits,NPC hits,deaths,last source,status */
typedef struct scene_ai_flame_contact_context {scene_stream *stream;uint32_t source;} scene_ai_flame_contact_context;
static int scene_ai_flame_cover(void *context,const float *start,const float *end,uint32_t *blocked)
{
    scene_ai_flame_contact_context *q=context;rf_weapon_flight_contact contact={0};
    float delta[3];uint32_t liquid=0,found=0;int status;
    status=scene_driller_flame_cover(q->stream,q->source,start,end,blocked);if(status||*blocked)return status;
    for(uint32_t j=0;j<3;j++)delta[j]=end[j]-start[j];
    /* Opaque props also stop the volume. This is a read-only query; a flame
     * pulse does not silently substitute bullet damage on intervening props. */
    status=scene_clutter_projectile_compose(q->source,start,delta,0,&contact,&liquid,&found);
    if(!status)*blocked=found;return status;
}
static int scene_ai_flame_body_contact(scene_ai_flame_contact_context *q,const rf_physics_body *body,
    const float origin[3],const float forward[3],uint32_t *hit)
{
    uint32_t i,j,k,inside;int status;float center[3];
    if(!q || !body || !hit || (body->spheres.count&&!body->spheres.items))return RF_RANGE;
    *hit=0;
    for(i=0;i<body->spheres.count;i++){
        const rf_physics_sphere *sphere=body->spheres.items+i;
        for(j=0;j<3;j++){
            center[j]=body->state.position[j];
            for(k=0;k<3;k++)center[j]+=sphere->center[k]*body->state.orientation[k*3+j];
        }
        status=rf_flame_contact(origin,forward,SCENE_FLAME_RANGE,SCENE_FLAME_RADIUS,
            center,sphere->radius,scene_ai_flame_cover,q,&inside);if(status)return status;
        if(inside){*hit=1;return RF_OK;} /* Sphere union: one dose per body. */
    }
    return RF_OK;
}
static uint32_t scene_ai_flame_source_live(uint32_t slot,uint32_t handle,int32_t weapon,uint64_t epoch)
{
    campaign_npc_body *o;
    if(epoch!=scene_robot_death_epoch)return 0;
    o=scene_ai_melee_npc_live(slot,handle);
    return o && o->view.weapons[0]==weapon && o->inventory.owned[weapon];
}
/* Visible NPC flame stream. Original: 41a870 creates the shooter's stream once
 * and 41ac60 re-aims it every frame at the held weapon's muzzle (41b5a0) while
 * the NPC keeps firing. The port's damage pulses come at combat cadence, so a
 * stream updated only on pulse frames was released four frames later (the
 * idle sweep) and showed at most a single puff. Each accepted pulse now holds
 * the shooter's stream for SCENE_AI_FLAME_HOLD frames, re-aimed every frame
 * from the muzzle along the pulse's aim. Cosmetic only: damage, fuel and the
 * eye-origin contact volume are unchanged. Host-side table, fixed size. */
#define SCENE_AI_FLAME_HOLDS 8u
#define SCENE_AI_FLAME_HOLD 20u
typedef struct scene_ai_flame_hold {uint32_t source,slot,until;int32_t weapon;float direction[3];} scene_ai_flame_hold;
static scene_ai_flame_hold scene_ai_flame_holds[SCENE_AI_FLAME_HOLDS];
uint32_t rf_scene_ai_flame_hold[4]; /* held stream updates, muzzle origins, eye fallbacks, table full */
static void scene_ai_flame_visual_origin(const campaign_npc_body *owner,int32_t weapon,float origin[3])
{
    float basis[9],muzzle[3];uint32_t j;
    if(!rf_scene_npc_muzzle(owner->registration.handle,weapon,0,-1,muzzle,basis) &&
       isfinite(muzzle[0]) && isfinite(muzzle[1]) && isfinite(muzzle[2])){
        memcpy(origin,muzzle,12);++rf_scene_ai_flame_hold[1];return;}
    for(j=0;j<3;j++)origin[j]=owner->eye_position[j];++rf_scene_ai_flame_hold[2];
}
static void scene_ai_flame_hold_start(uint32_t slot,uint32_t source,int32_t weapon,uint32_t frame,const float direction[3])
{
    uint32_t i,free_slot=SCENE_AI_FLAME_HOLDS;
    for(i=0;i<SCENE_AI_FLAME_HOLDS;i++){
        if(scene_ai_flame_holds[i].source==source)break;
        if(!scene_ai_flame_holds[i].source && free_slot==SCENE_AI_FLAME_HOLDS)free_slot=i;
    }
    if(i==SCENE_AI_FLAME_HOLDS)i=free_slot;
    if(i>=SCENE_AI_FLAME_HOLDS){++rf_scene_ai_flame_hold[3];return;}
    scene_ai_flame_holds[i].source=source;scene_ai_flame_holds[i].slot=slot;scene_ai_flame_holds[i].weapon=weapon;
    scene_ai_flame_holds[i].until=frame+SCENE_AI_FLAME_HOLD;memcpy(scene_ai_flame_holds[i].direction,direction,12);
}
/* Once per frame after the NPC combat pass. */
static int scene_ai_flame_holds_tick(scene_stream *stream,uint32_t frame)
{
    uint32_t i;int status;float origin[3];
    if(!frame){memset(scene_ai_flame_holds,0,sizeof(scene_ai_flame_holds));memset(rf_scene_ai_flame_hold,0,sizeof(rf_scene_ai_flame_hold));return RF_OK;}
    for(i=0;i<SCENE_AI_FLAME_HOLDS;i++){
        scene_ai_flame_hold *h=scene_ai_flame_holds+i;campaign_npc_body *o;uint32_t shooter;
        if(!h->source)continue;
        shooter=1+(h->source&0x7fffu);
        o=scene_ai_melee_npc_live(h->slot,h->source);
        /* A restored or rewound clock (frame below the hold start) also ends it. */
        if(!o || o->view.weapons[0]!=h->weapon || frame>h->until || h->until-frame>SCENE_AI_FLAME_HOLD){
            memset(h,0,sizeof(*h));
            status=scene_flame_visual_tick(stream,frame,shooter,h->source,o?o->eye_position:(const float[3]){0,0,0},(const float[3]){0,0,1},0,0);
            if(status)return status;continue;}
        scene_ai_flame_visual_origin(o,h->weapon,origin);
        status=scene_flame_visual_tick(stream,frame,shooter,h->source,origin,h->direction,SCENE_FLAME_RANGE,1);if(status)return status;
        ++rf_scene_ai_flame_hold[0];
        {   /* 406f40: while the weapon's continuous fire is on (entity46c,
             * 41a830), keep the fire clip from 427f30 playing: fire_crouch (4)
             * when crouched (810 0x400) in Attack, else fire_stand (2). */
            int32_t action=(o->view.action_520==3&&(o->view.flags_810&0x400u))?4:2;int active=0;
            status=scene_npc_ready_action(h->slot,action,0,&active);
            if(!status&&!active)status=scene_npc_ready_action(h->slot,action,1,&active);
            if(status&&status!=RF_NOT_FOUND)return status;
        }
    }
    return RF_OK;
}
static int scene_ai_flame_fire(scene_stream *stream,uint32_t slot,uint32_t frame,
    const float target[3],uint32_t once,uint32_t mode)
{
    campaign_enemy_weapon_selection selected={0};campaign_npc_body *owner;
    scene_ai_flame_contact_context query;rf_damage_request request;
    combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD),0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
        combat_random,combat_notify,combat_playing,combat_play,&feedback};
    float origin[3],direction[3],seconds=(float)frame/60,amount,difficulty;
    double length=0;uint32_t source,player,count,clock,fuel,burst,contact,entered;
    uint64_t epoch=scene_robot_death_epoch;int32_t weapon;int status;
    if(!stream || !target || slot>=campaign_npc_body_count || once>1 || mode>2)return RF_RANGE;
    owner=campaign_npc_bodies+slot;
    status=campaign_enemy_flame_select(owner,&campaign_weapon_supply,&selected);
    if(status==RF_NOT_FOUND)return RF_OK;if(status)return status;
    weapon=owner->view.weapons[0];source=owner->registration.handle;
    if(owner->inventory.loaded[weapon]<=0)return RF_OK;
    memcpy(origin,owner->eye_position,12);
    for(uint32_t j=0;j<3;j++){
        if(!isfinite(origin[j]) || !isfinite(target[j]))return RF_RANGE;
        direction[j]=target[j]-origin[j];length+=(double)direction[j]*direction[j];
    }
    if(!isfinite(length)||length<1e-12)return RF_OK;
    length=sqrt(length);for(uint32_t j=0;j<3;j++)direction[j]=(float)(direction[j]/length);
    /* The installed primary lacks underwater fire. Eye immersion is the
     * bounded NPC policy, matching the actual launch origin. */
    if(stream->collision&&stream->liquid_rooms){rf_collision_room_location location;
        status=rf_geometry_collision_world_locate(stream->collision,origin,&location);if(status)return status;
        if(location.room<stream->swim_room_count){const rf_liquid_room *liquid=stream->liquid_rooms+location.room;
            if(liquid->type>=0&&isfinite(liquid->depth)&&origin[1]<=liquid->minimum_y+liquid->depth)return RF_OK;
        }
    }
    burst=owner->combat_burst_remaining;
    if(!once){status=campaign_npc_cadence(slot,campaign_npc_bodies[slot].view.weapons[0],selected.primary,frame,&owner->combat_burst_remaining,&owner->combat_due);if(status)return status;}
    fuel=owner->inventory.loaded[weapon]<5?(uint32_t)owner->inventory.loaded[weapon]:5u;
    owner->inventory.loaded[weapon]-=(int32_t)fuel;
    request=(rf_damage_request){combat_enemy_primary_damage(selected.primary),source,4,0,UINT32_MAX,0};
    player=campaign_player_object.handle;count=campaign_npc_body_count;
    query=(scene_ai_flame_contact_context){stream,source};memcpy(&clock,&seconds,4);
    /* Acceptance precedes all audio/damage callbacks. A finite forced request
     * is retired before any callback can replace its queue. */
    if(once)campaign_script_single_pop(owner,1);
    ++rf_scene_ai_flame[0];rf_scene_ai_flame[1]+=fuel;rf_scene_ai_flame[6]=source;
    ++rf_scene_enemy_combat[2];++rf_scene_enemy_damage_kinds[4];
    if(owner->combat_scripted==3&&!once)++rf_scene_script_shoot_at[3];
    status=campaign_enemy_fire_presentation(slot,!(once&&mode==2),selected.primary,burst,once);
    rf_scene_enemy_fire[5]=(uint32_t)status;
    if(status==RF_NOT_FOUND)++rf_scene_enemy_fire[2];else if(status)return status;
    if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
    /* Reuse the already bounded shared particle pool. Source-aware sweep
     * prevents the shooter truncating its own jet at its body sphere. */
    /* Visible stream from the held weapon's muzzle toward the same target,
     * kept alive and re-aimed every frame by scene_ai_flame_holds_tick. */
    {float muzzle[3],aim[3];double aim_length=0;uint32_t j;
     scene_ai_flame_visual_origin(owner,weapon,muzzle);
     for(j=0;j<3;j++){aim[j]=target[j]-muzzle[j];aim_length+=(double)aim[j]*aim[j];}
     if(isfinite(aim_length) && aim_length>1e-6){aim_length=sqrt(aim_length);for(j=0;j<3;j++)aim[j]=(float)(aim[j]/aim_length);}
     else memcpy(aim,direction,12);
     scene_ai_flame_hold_start(slot,source,weapon,frame,aim);}
    if(scene_flame_stream_ready())return RF_OK; /* its particles burn */
    if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
    {uint32_t host_contact;float host_amount;
     scene_hurt_by_shot(direction);
     status=scene_driller_flame_pulse(stream,frame,origin,direction,&request,&host_contact,&host_amount);if(status)return status;}
    if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
    if(scene_ai_actor_penetration_player_live(player)&&!scene_ai_actor_ray_related(source,player)){
        status=scene_ai_flame_body_contact(&query,&scene_actor_body,origin,direction,&contact);if(status)return status;
        if(contact&&scene_ai_actor_penetration_player_live(player)){
            ++rf_scene_ai_flame[2];
            status=combat_enemy_player_difficulty(stream,player,&request,&difficulty);if(status)return status;
            scene_hurt_by_shot(direction);
            amount=0;status=rf_scene_player_damage(player,&request,difficulty,clock,&effects,&amount);
            if(!status)status=feedback.status;if(status)return status;
            if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
            if(amount>0){++rf_scene_ai_flame[3];++rf_scene_enemy_combat[3];
                if(scene_ai_melee_player_identity(player))
                    campaign_combat_event(frame,1,source,amount,campaign_player_damage.state.effects.health);}
        }
    }
    for(uint32_t i=0;i<count;i++){
        campaign_npc_body *victim;uint32_t handle;
        if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
        if(i>=campaign_npc_body_count)return RF_OK;
        handle=campaign_npc_bodies[i].registration.handle;
        victim=scene_ai_melee_npc_live(i,handle);
        if(!victim||scene_ai_actor_ray_related(source,handle))continue;
        status=scene_ai_flame_body_contact(&query,&victim->body,origin,direction,&contact);if(status)return status;
        if(!contact)continue;
        victim=scene_ai_melee_npc_live(i,handle);if(!victim)continue;
        ++rf_scene_ai_flame[2];amount=0;
        /* Shared flame policy: generic fire immunity/burn admission owns the
         * result. No invented projectile/Nano debit or shield-bash contact. */
        status=rf_scene_npc_damage(handle,&request,1,clock,&effects,&amount);
        if(!status)status=feedback.status;if(status)return status;
        if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
        if(amount>0){++rf_scene_ai_flame[4];++rf_scene_enemy_combat[3];}
        victim=scene_ai_melee_npc_identity(i,handle);
        if(victim&&victim->damage.effects.health<=0){
            status=rf_scene_npc_death_entry(handle,&entered);if(status)return status;
            if(!scene_ai_flame_source_live(slot,source,weapon,epoch))return RF_OK;
            if(entered&&scene_ai_melee_npc_identity(i,handle)){
                ++rf_scene_ai_flame[5];status=combat_death_start(i);if(status)return status;
            }
        }
    }
    return RF_OK;
}
#endif
