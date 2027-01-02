#ifndef RF_SCENE_PARTICLE_BURN_INC
#define RF_SCENE_PARTICLE_BURN_INC
/* Emitters that "damages" (emitters.tbl), the flamethrower's stream first of
 * all: who a particle touches is hurt by it, and set alight by "fire_damage"
 * (49542f..4955f0). Only flesh is; vehicles, turrets and props aren't. A nano
 * shield loses strength to every such particle, however far off it flies: the
 * original never looks (4954d0 drops the distance). Its flight from a level
 * emitter with the owner's uid (4085f0) can't happen in a shipped level. */
uint32_t rf_scene_particle_burn[6]; /* particles tried, players hurt, characters hurt, shields worn, shields broken, last source */
static uint32_t scene_particle_burn_room(scene_stream *s,const float position[3])
{
    rf_collision_room_location at;const rf_visibility *v=&s->visibility.state;
    return !rf_geometry_collision_world_locate(s->collision,position,&at) && at.room<v->count && (v->rooms[at.room].visible&255u);
}
static uint32_t scene_particle_burn_source(uint32_t handle)
{
    const scene_trail_entry *e;
    if((handle&0xfe000000u)!=SCENE_TRAIL_HANDLE)return (int32_t)handle>0?handle:UINT32_MAX;
    e=scene_trail_entries+(handle&(SCENE_TRAIL_ENTRIES-1u));
    return e->key && e->handle==handle && e->source?e->source:UINT32_MAX;
}
static uint32_t scene_particle_burn_shielded(uint32_t slot)
{
    const campaign_npc_body *o=campaign_npc_bodies+slot;int32_t shield=scene_npc_shields.weapon;
    if(!scene_npc_shields.owners || slot>=scene_npc_shields.count || shield<0 || shield>=64 || o->view.weapons[0]!=shield || !o->inventory.owned[shield])return 0;
    return !scene_npc_shields.owners[slot].initialized || scene_npc_shields.owners[slot].handle!=o->registration.handle || scene_npc_shields.owners[slot].damage.health>0;
}
static int scene_particle_burn(void *context,rf_particle *p,float amount)
{
    scene_stream *s=context;const uint32_t frame=combat_frame==UINT32_MAX?0:combat_frame;rf_particle try=*p;uint32_t i,bits;float seconds=(float)frame/60,applied;int status;
    combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD),0};
    rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,combat_random,combat_notify,combat_playing,combat_play,&feedback};
    rf_damage_request request={amount,scene_particle_burn_source(p->owner),(p->secondary&RF_PARTICLE_FIRE_DAMAGE)?4:-1,0,UINT32_MAX,0};
    rf_particle_burn_target t={0};scene_human_ref other;uint32_t player=campaign_player_object.handle;
    ++rf_scene_particle_burn[0];if(!s || !s->collision || !(amount>0))return RF_OK;
    memcpy(&bits,&seconds,4);try.owner=request.source;
    if(scene_ai_actor_penetration_player_live(player) && !scene_driller_active(s)) {
        float flat[3]={actor_look.eye_orientation[6],0,actor_look.eye_orientation[8]};
        t.handle=player;t.material=campaign_player_material;t.armor=campaign_player_damage.state.effects.armor;t.radius=scene_actor_body.state.bounds.radius;
        memcpy(t.position,scene_actor_body.state.position,12);memcpy(t.forward,flat,12);
        t.shielded=campaign_equipped_slot==11 && scene_player_shield_damage_state.owned && !scene_player_shield_damage_state.broken;
        if(rf_particle_burns(&try,amount,&t) && scene_particle_burn_room(s,t.position)) {
            float difficulty;status=combat_enemy_player_difficulty(s,player,&request,&difficulty);if(status)return status;
            p->secondary|=RF_PARTICLE_SPENT;++rf_scene_particle_burn[1];rf_scene_particle_burn[5]=request.source;scene_hurt_by_shot(p->velocity);applied=0;
            status=rf_scene_player_damage(player,&request,difficulty,bits,&effects,&applied);if(!status)status=feedback.status;if(status)return status;
            if(applied>0 && scene_ai_melee_player_identity(player))campaign_combat_event(frame,1,request.source,applied,campaign_player_damage.state.effects.health);
        }
    }
    if(scene_human_other(&other) && other.damage->state.effects.health>0) { /* two players: the one that is not live */
        const rf_physics_body *body=scene_human_other_body();memset(&t,0,sizeof(t));
        t.handle=other.handle;t.material=campaign_player_material;t.armor=other.damage->state.effects.armor;t.radius=body->state.bounds.radius;memcpy(t.position,body->state.position,12);
        if(rf_particle_burns(&try,amount,&t)) {
            p->secondary|=RF_PARTICLE_SPENT;++rf_scene_particle_burn[1];scene_hurt_by_shot(p->velocity);
            status=scene_human_other_damage(frame,amount,request.kind,request.source,&applied);if(status)return status;
            if(applied>0)++rf_scene_human_hits[0];
        }
    }
    for(i=0;i<campaign_npc_body_count;i++) {
        campaign_npc_body *o=campaign_npc_bodies+i;uint32_t handle=o->registration.handle,entered,cls=campaign_seeds.items[i].class_index;
        if(!o->registration.view || (o->object_flags&0x4000u) || cls>=campaign_seeds.class_count)continue;
        if(rf_entity_armor_immunity(o->damage.effects.armor,campaign_seeds.classes[cls].physics.flags,o->damage.effects.flags_814)) {
            if(o->object_flags&4u)continue;
            ++rf_scene_particle_burn[3];o->damage.effects.armor=fmaxf(0,o->damage.effects.armor-amount);
            if(!(o->damage.effects.armor>0)){++rf_scene_particle_burn[4];status=scene_capek_shield_break(o);if(status)return status;}
            continue;
        }
        t=(rf_particle_burn_target){handle,o->collision_material,!o->body.allocated_bytes || (o->object_flags&6u) || (o->view.flags_810&1u) || o->damage.effects.health<=0,
            scene_particle_burn_shielded(i),{0},o->body.state.bounds.radius,o->damage.effects.armor,{0}};
        memcpy(t.position,o->body.state.position,12);memcpy(t.forward,o->body.state.orientation+6,12);
        if(!rf_particle_burns(&try,amount,&t) || !scene_particle_burn_room(s,t.position))continue;
        p->secondary|=RF_PARTICLE_SPENT;++rf_scene_particle_burn[2];rf_scene_particle_burn[5]=request.source;applied=0;
        status=rf_scene_npc_damage(handle,&request,1,bits,&effects,&applied);if(!status)status=feedback.status;if(status)return status;
        o=scene_ai_melee_npc_identity(i,handle);if(!o)continue;
        if(applied>0 && request.source==player) {
            combat_hit_frame=frame;campaign_combat_event(frame,0,handle,applied,o->damage.effects.health);
            if(!campaign_npc_ai_suppressed(o) && !o->combat_alert && o->view.weapons[0]>=0){o->combat_alert=1;o->combat_due=frame+30;scene_blind_sync(o,frame);++rf_scene_enemy_combat[1];}
            ++rf_scene_combat[1];rf_scene_combat[3]=handle;memcpy(rf_scene_combat+4,&o->damage.effects.health,4);
        }
        if(o->damage.effects.health<=0) {
            status=rf_scene_npc_death_entry(handle,&entered);if(status)return status;
            if(entered && scene_ai_melee_npc_identity(i,handle)){if(request.source==player)++rf_scene_combat[2];status=combat_death_start(i);if(status)return status;}
        }
    }
    return RF_OK;
}
/* The water a particle's path dips into, and its splash there (4959ad). */
static uint32_t scene_particle_water(void *context,const float from[3],const float to[3],float at[3])
{
    double surface,part;uint32_t i;
    if(!(to[1]<from[1]) || !scene_water_surface(context,from,&surface) || !(from[1]>surface) || to[1]>surface)return 0;
    part=(from[1]-surface)/((double)from[1]-to[1]);for(i=0;i<3;i++)at[i]=(float)(from[i]+(to[i]-from[i])*part);
    return 1;
}
static int scene_particle_splash(void *context,const rf_particle *p,const float at[3])
{return scene_water_splash(context,p->radius<.8f?SCENE_SPLASH_SMALL:SCENE_SPLASH_MEDIUM,at,p->radius,!!(p->flags&0x1000u),combat_frame==UINT32_MAX?0:combat_frame);}
static void scene_particle_surroundings(scene_stream *s)
{
    rf_level_particles *p=&s->particles;
    p->burn=scene_particle_burn;p->burn_context=s;p->water=scene_particle_water;p->splash=scene_particle_splash;
    p->regions=campaign_forces.items;p->region_count=campaign_forces.count;
}
#endif
