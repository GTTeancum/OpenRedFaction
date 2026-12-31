/* First-pass NPC shotgun shell. Include beside campaign_enemy_tick after its
 * existing shot/cover and damage callbacks. One trigger consumes one shell;
 * each authored pellet independently samples AI spread and checks geometry,
 * terrain-fragment cover and the nearest actual actor/shield. All orders
 * select the nearest living incidental actor per pellet. No allocation.
 * This reuses the same port spread model as other reconstructed firearms. */
static int campaign_enemy_shotgun_fire(scene_stream *stream,campaign_npc_body *owner,
    campaign_npc_body *victim,uint32_t victim_slot,const rf_weapon_primary_definition *definition,
    const float delta[3],const float player_eye[3],uint32_t point_target,float range,
    uint32_t vehicle_target,float vehicle_health,uint32_t clock_bits,
    const rf_damage_effect_backend *effects,combat_feedback *feedback,float *amount,float *player_amount)
{
    uint32_t pellet,j,shot_frame;float ray[3],distance=0,damage,total=0,player_total=0,clock_seconds;int status;
    if(!stream || !owner || !definition || !delta || !player_eye || !effects || !feedback || !amount || !player_amount ||
       point_target>1 ||
       !definition->projectiles || definition->projectiles>32 ||
       definition->damage_kind<0 || definition->damage_kind>8 ||
       !isfinite(range) || range<=0)return RF_RANGE;
    const int32_t impact_weapon=owner->view.weapons[0];
    /* Preserve the existing API: clock_bits is the caller's frame/60 float. */
    memcpy(&clock_seconds,&clock_bits,4);
    if(!isfinite(clock_seconds)||clock_seconds<0||(double)clock_seconds*60+.5>UINT32_MAX)return RF_RANGE;
    shot_frame=(uint32_t)((double)clock_seconds*60+.5);
    for(j=0;j<3;j++){if(!isfinite(delta[j]))return RF_RANGE;distance+=delta[j]*delta[j];}
    if(!isfinite(distance) || distance<=.0001f)return RF_RANGE;
    damage=combat_enemy_primary_damage(definition);
    if(!isfinite(damage) || damage<0)return RF_RANGE;
    for(j=0;j<3;j++)ray[j]=delta[j]*(range/sqrtf(distance));
    for(pellet=0;pellet<definition->projectiles;pellet++) {
        float spread[3],impact_start[3],impact_point[3],fraction=1,applied=0,body_fraction,end[3];uint32_t blocked,hit;
        campaign_npc_body *pellet_victim=victim;uint32_t pellet_slot=victim_slot;
        scene_ai_shield_ray_selection npc_shield={0};
        rf_weapon_flight_contact vehicle_contact;uint32_t vehicle_hit=0;
        if(!point_target &&
           (victim?victim->damage.effects.health:
            vehicle_target?vehicle_health:campaign_player_damage.state.effects.health)<=0)break;
        ++rf_scene_enemy_spread[0];
        status=rf_weapon_spread_ray(ray,combat_enemy_spread_degrees(owner,definition),&campaign_enemy_spread_random,spread);
        rf_scene_enemy_spread[7]=(uint32_t)status;if(status)return status;
        if(definition->ai_spread_degrees>0)++rf_scene_enemy_spread[1];
        rf_scene_enemy_spread[5]=campaign_enemy_spread_random.value;
        memcpy(impact_start,owner->eye_position,12);
        scene_ai_actor_ray_selection actor;
        status=scene_ai_actor_ray_select(stream,owner,owner->eye_position,spread,player_eye,&actor);if(status)return status;
        pellet_victim=actor.victim;pellet_slot=actor.victim_slot;
        hit=actor.body_hit;body_fraction=actor.body_fraction;fraction=actor.fraction;npc_shield=actor.npc_shield;
        scene_player_shield_candidate player_shield=actor.player_shield;uint32_t shield_hit=actor.shield_hit;
        for(j=0;j<3;j++)end[j]=owner->eye_position[j]+spread[j];
        status=scene_driller_firearm_select(owner->registration.handle,owner->eye_position,spread,
            fraction,&vehicle_contact,&vehicle_hit);if(status)return status;
        if(vehicle_hit)fraction=vehicle_contact.hit.fraction;
        {uint32_t consumed;float contact_fraction;
            status=campaign_clutter_enemy_fire_contact(stream,owner->eye_position,spread,fraction,
                damage,definition->damage_kind,0,&consumed,&contact_fraction);if(status)return status;
            if(contact_fraction>=0)scene_npc_bullet_impact_ray(impact_weapon,-1,impact_start,spread,contact_fraction);
            if(consumed && contact_fraction>=0){status=scene_glass_shot(stream,impact_weapon,impact_start,spread,0,contact_fraction,0);if(status)return status;}
            if(consumed)continue;
        }
        {scene_npc_bullet_contact contact;
            status=combat_enemy_fragment_shot_contact(stream,owner->eye_position,spread,fraction,damage,&blocked,&contact);if(status)return status;
            scene_npc_bullet_impact_stop(stream,impact_weapon,impact_start,spread,&contact);
            status=scene_glass_shot(stream,impact_weapon,impact_start,spread,0,blocked && contact.kind?fminf(fraction,contact.limit):fraction,0);if(status)return status;}
        if(blocked){++rf_scene_enemy_spread[4];continue;}
        if(vehicle_hit){uint32_t handled,impact_live;float vehicle_amount;
            /* Existing world/fragment cover and an earlier shield/body retain priority. */
            status=combat_shot_obstructed(stream,owner->eye_position,spread,fraction,&blocked);if(status)return status;
            if(blocked){++rf_scene_enemy_spread[4];continue;}
            impact_live=scene_npc_bullet_impact_ready(impact_weapon) &&
                scene_driller_projectile_contact_live(&vehicle_contact,owner->registration.handle);
            if(scene_near_miss_vehicle(stream,owner->registration.handle,NULL,impact_weapon,&vehicle_contact,shot_frame))continue;
            scene_hurt_by_shot(spread);
            status=scene_driller_projectile_damage(&vehicle_contact,owner->registration.handle,damage,
                definition->damage_kind,shot_frame,&handled,&vehicle_amount);if(status)return status;
            if(handled && impact_live)scene_npc_bullet_impact_contact(impact_weapon,-1,vehicle_contact.hit.point);
            /* amount remains damage to the intended actor; host damage has its own owner. */
            continue;
        }
        if(shield_hit){uint32_t accepted,broken;rf_damage_request request={damage,owner->registration.handle,definition->damage_kind,0,UINT32_MAX,0};
            status=scene_player_shield_commit(&player_shield,&request,&accepted,&broken);if(status)return status;
            if(accepted)continue;
            if(hit){status=combat_shot_obstructed(stream,owner->eye_position,spread,body_fraction,&blocked);if(status)return status;if(blocked)continue;}
        }
        if(pellet_victim && npc_shield.kind==SCENE_AI_SHIELD_RAY_SHIELD){
            uint32_t accepted,broken;rf_damage_request request={damage,owner->registration.handle,definition->damage_kind,0,UINT32_MAX,0};
            status=scene_ai_shield_ray_commit(&npc_shield,owner->eye_position,end,&request,&accepted,&broken);if(status)return status;
            if(accepted)continue;
            if(hit){status=combat_shot_obstructed(stream,owner->eye_position,spread,body_fraction,&blocked);if(status)return status;if(blocked)continue;}
        }
        if(!hit){++rf_scene_enemy_spread[3];continue;}
        ++rf_scene_enemy_spread[2];++rf_scene_enemy_damage_kinds[definition->damage_kind];
        int32_t impact_material=pellet_victim?(int32_t)pellet_victim->collision_material:(int32_t)campaign_player_material;
        for(j=0;j<3;j++)impact_point[j]=impact_start[j]+spread[j]*body_fraction;
        rf_damage_request request={damage,owner->registration.handle,definition->damage_kind,0,UINT32_MAX,0};
        if(pellet_victim) {
            uint32_t entered;
            uint32_t consumed;status=scene_nano_weapon_contact(pellet_victim,owner->view.weapons[0],request.amount,impact_point,&consumed);
            if(status)return status;if(consumed)continue;
            status=rf_scene_npc_damage(pellet_victim->registration.handle,&request,1,clock_bits,effects,&applied);
            if(!status)status=feedback->status;if(status)return status;
            if(pellet_victim->damage.effects.health<=0) {
                status=rf_scene_npc_death_entry(pellet_victim->registration.handle,&entered);if(status)return status;
                if(entered){pellet_victim->script_move.active=0;status=combat_death_start(pellet_slot);if(status)return status;}
            }
        } else {
            if(scene_near_miss_shot(stream,owner->registration.handle,NULL,impact_weapon,impact_point,shot_frame))continue;
            scene_hurt_by_shot(spread);
            status=rf_scene_player_damage(campaign_player_object.handle,&request,1,clock_bits,effects,&applied);if(status)return status;
            player_total+=applied;
        }
        scene_npc_bullet_impact_contact(impact_weapon,impact_material,impact_point);
        scene_ai_actor_hit_probe(owner,point_target?UINT32_MAX:victim?victim->registration.handle:
            vehicle_target?owner->combat_target:campaign_player_object.handle,
            pellet_victim?pellet_victim->registration.handle:campaign_player_object.handle,shot_frame,applied);
        total+=applied;
    }
    *amount=total;*player_amount=player_total;return RF_OK;
}
