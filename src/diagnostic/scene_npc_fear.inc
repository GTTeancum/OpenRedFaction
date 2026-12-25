#ifndef RF_SCENE_NPC_FEAR_INCLUDED
#define RF_SCENE_NPC_FEAR_INCLUDED
/* Fear reactions of campaign characters, single player only. Include after the
 * grenade, remote charge, civilian flight, stand-ground and vehicle owners.
 *
 *  406fb0 (every 400..800 ms, not mode 1): humanoids look for live grenades and
 *    remote charges. Noticed when within 1.0, or inside the class FOV with a
 *    clear line and not thrown by the actor itself. Inside the blast radius
 *    (weapon damage radius against distance minus body radius) they flee:
 *    within 1.0 for 3 s from the thrower, otherwise for 1 s from the
 *    explosive. A loose remote charge already fled from is not fled from
 *    again. Second part, not mode 7/12: humanoids flee 4 s from a "crusher"
 *    class vehicle (724 bit15) driven by the player within 6.0; an actor
 *    fighting the player with a melee weapon also from a parked one (6.0,
 *    or 12.0 for unfriendly actors).
 *  407570 ("cower from weapon", authored entity switch, 810 bit 0x800000):
 *    in modes 2/4, every 600/450/300/200 ms by difficulty (593e24), a visible
 *    armed player within 20.0 and with a clear eye line starts a 30..50 s flee.
 *  4034b7..403610 (every 200 ms, not modes 1/7/16): while the player is
 *    disguised and no alarm is up, seeing a corpse within 40.0 (FOV and clear
 *    line) makes an armed actor attack the player and an unarmed one flee for
 *    60..120 s.
 *  41a350 -> 4089f0/4040b0 (mode 17): a character set on fire runs about for
 *    5..10 s (flail_run) unless its class ignores fire (728 bit4).
 *  4085f0: refused under 814&0x10, a Goto latch and for armed actors whose
 *    attack style is stand ground (AI+0x4a0 == 2). Armed actors return to
 *    combat when the timer ends (404f70).
 *  404120: fleeing actors scream ($Flee, 4305..) every 10..13 s plus the line
 *    length; burning ones ($Panic) back to back. It replaces their own speech.
 *  404f70: a cornered one with the player within 5.0 pleads ($Cower) every
 *    10..15 s.
 *  401930/406390 -> 402a20: a humanoid in combat that decides to fire arms one
 *    global shout timer, 6..10 s if another humanoid of affiliation 0 fights
 *    the same target, else 7..10 s; when it runs out the next fighter shouts
 *    $Fight Mult or $Fight Single.
 *
 * Port policy: unarmed characters use the existing flight owner, which runs
 * from the player and needs the player on foot. Armed ones borrow the ordinary
 * combat pursuit route, so saves need no new record; only characters hostile
 * to the player are handled there. Shooting at a known loose charge (4077a0)
 * is not reproduced. */
typedef struct scene_npc_fear_state {
    uint32_t handle,until,explosive_due,cower_due,corpse_due,scream_due,plead_due,charges,burned;
    uint8_t panic,cowers,hurt,pad;
} scene_npc_fear_state;
static scene_npc_fear_state scene_npc_fears[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_npc_fear_seed=0x1b56c4e9u,scene_npc_shout_due;
/* explosives fled, vehicles fled, cower starts, corpses found, fire panics,
 * armed runs, screams, pleas, shouts armed, shouts spoken, no destination */
uint32_t rf_scene_npc_fear[12];
static uint32_t scene_npc_fear_random(uint32_t range)
{
    scene_npc_fear_seed=scene_npc_fear_seed*1664525u+1013904223u;
    return range?(scene_npc_fear_seed>>16)%range:0;
}
static void scene_npc_fear_reset(void)
{
    memset(scene_npc_fears,0,sizeof(scene_npc_fears));memset(rf_scene_npc_fear,0,sizeof(rf_scene_npc_fear));
    scene_npc_shout_due=0;
}
static uint32_t scene_npc_fear_live(const campaign_npc_body *o)
{
    return o->registration.view&&isfinite(o->damage.effects.health)&&o->damage.effects.health>0&&
        !(o->view.flags_810&1u)&&!(o->object_flags&(2u|0x4000u));
}
static uint32_t scene_npc_fear_humanoid(uint32_t slot)
{
    uint32_t cls;if(!campaign_seeds.items||slot>=campaign_seeds.records.count)return 0;
    cls=campaign_seeds.items[slot].class_index;
    return cls<campaign_seeds.class_count&&(campaign_seeds.classes[cls].physics.flags&0x20000u);
}
static scene_npc_fear_state *scene_npc_fear_slot(uint32_t slot)
{
    campaign_npc_body *o;scene_npc_fear_state *f;
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||slot>=campaign_npc_body_count||slot>=campaign_seeds.records.count)return NULL;
    o=campaign_npc_bodies+slot;f=scene_npc_fears+slot;
    if(f->handle!=o->registration.handle){
        uint32_t cower=0;memset(f,0,sizeof(*f));f->handle=o->registration.handle;
        if(!rf_level_entity_cower_read(campaign_seeds.records.items+slot,&cower))f->cowers=(uint8_t)cower;
    }
    return f;
}
static uint32_t scene_npc_fear_panicking(const campaign_npc_body *o)
{
    uint32_t slot=scene_sight_slot(o);
    return slot!=UINT32_MAX&&!rf_scene_mp[0]&&scene_npc_fears[slot].handle==o->registration.handle&&
        scene_npc_fears[slot].until&&scene_npc_fears[slot].panic;
}
/* 4081ec..408229: hit by its target, an armed humanoid without a melee-only
 * weapon runs for 2..3 s one time in four. The pistol guard owner
 * (scene_guard_retreat.inc) consumes its own hits before this. */
static void scene_npc_fear_hurt(const campaign_npc_body *o)
{
    uint32_t slot=scene_sight_slot(o);
    if(slot==UINT32_MAX||rf_scene_mp[0]||scene_npc_fears[slot].handle!=o->registration.handle||
       !scene_npc_fear_humanoid(slot)||o->view.weapons[0]<0||scene_npc_fear_random(4))return;
    scene_npc_fears[slot].hurt=1;
}
static uint32_t scene_npc_fear_melee(const campaign_npc_body *o)
{
    int32_t weapon=o->view.weapons[0],reset;
    if(weapon<0||(uint32_t)weapon>=campaign_weapon_supply.names.count||o->view.weapons[1]>=0)return 0;
    reset=rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]);
    return reset>=0&&(uint32_t)reset<campaign_weapon_reset.names.count&&
        (campaign_weapon_reset.definitions[reset].flags_264&(1u<<5));
}
static void scene_npc_fear_end(campaign_npc_body *o,scene_npc_fear_state *f)
{
    f->until=0;f->panic=0;
    if(o->script_move.follow==2&&o->script_move.origin==SCENE_MOVE_ORIGIN_NONE)campaign_pursuit_stop(o);
    o->combat_navigation_due=0;
}
/* A route node (or a straight run) that leads away from the point; without a
 * point, any reachable neighbourhood (40b520 for burning actors). */
static uint32_t scene_npc_fear_destination(const campaign_npc_body *o,const float *from,float out[3])
{
    const float *p=o->body.state.position;float best=-1e9f;uint32_t found=0;
    for(uint32_t i=0;i<campaign_navigation.count;i++){
        const float *n=campaign_navigation.nodes[i].candidate.position;
        float x=n[0]-p[0],y=n[1]-p[1],z=n[2]-p[2],run=sqrtf(x*x+z*z),score;
        if(!isfinite(run)||run<3.f||run>25.f||fabsf(y)>4.f)continue;
        if(from){
            float ax=p[0]-from[0],az=p[2]-from[2],a=sqrtf(ax*ax+az*az),bx=n[0]-from[0],bz=n[2]-from[2];
            float ahead=a>.01f?(x*ax+z*az)/(run*a):0;
            if(ahead<-.2f)continue; /* never past the threat */
            score=fminf(sqrtf(bx*bx+bz*bz),20.f)+ahead*6.f-run*.35f;
        }else score=(float)scene_npc_fear_random(1000)-run;
        if(score>best){best=score;memcpy(out,n,12);found=1;}
    }
    if(!found&&from){
        float x=p[0]-from[0],z=p[2]-from[2],length=sqrtf(x*x+z*z);
        if(!isfinite(length))return 0;
        if(length<.01f){x=-o->body.state.orientation[6];z=-o->body.state.orientation[8];length=sqrtf(x*x+z*z);if(length<.01f)return 0;}
        out[0]=p[0]+x/length*6.f;out[1]=p[1];out[2]=p[2]+z/length*6.f;found=1;
    }
    return found;
}
/* 4085f0/4089f0 for armed actors. */
static uint32_t scene_npc_fear_run(scene_stream *stream,uint32_t slot,const float *from,float seconds,uint32_t panic,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;scene_npc_fear_state *f=scene_npc_fears+slot;
    uint32_t until=frame+(uint32_t)(seconds*60.f);float target[3];int32_t action=o->ai_mode.action_280;
    if(!scene_npc_fear_live(o)||o->view.weapons[0]<0||o->movement_slot>=16||
       (campaign_modes[o->movement_slot].index!=1&&campaign_modes[o->movement_slot].index!=3)||
       ((o->view.flags_814|o->damage.effects.flags_814)&0x10u)||campaign_npc_ai_suppressed(o)||
       (action!=0&&action!=2&&action!=3&&action!=4)||
       o->alarm.present||o->medic.pending||scene_guard_retreat_active(o)||o->flight.entered||
       o->combat_scripted||o->script_animation.active||o->script_animation.freeze||o->script_look.active||
       o->script_shoot.active||o->script_once.count||o->scripted_physics||campaign_script_movement_owns(o)||
       o->view.linked_handle!=-1||scene_npc_seat_attached(o->registration.handle)||
       campaign_player_object.view!=&campaign_player_view||campaign_player_damage.state.effects.health<=0||
       !scene_sight_hostile(o->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation))return 0;
    if(f->until>frame){if(until>f->until)f->until=until;f->panic|=(uint8_t)panic;return 1;}
    if(!o->combat_alert)scene_sight_take_target(o,campaign_player_object.handle,frame);
    if(!o->combat_alert||(!panic&&scene_stand_ground_combat(stream,slot)))return 0;
    if(!scene_npc_fear_destination(o,from,target)){++rf_scene_npc_fear[10];return 0;}
    campaign_pursuit_stop(o);
    if(o->script_move.active)return 0;
    campaign_pursuit_target(o,target);
    o->combat_burst_remaining=0;f->until=until;f->panic=(uint8_t)panic;++rf_scene_npc_fear[5];
    return 1;
}
/* Combat tick gate: the actor neither aims, fires nor re-routes until then. */
static uint32_t scene_npc_fear_holds(uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o;scene_npc_fear_state *f;
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||slot>=campaign_npc_body_count)return 0;
    o=campaign_npc_bodies+slot;f=scene_npc_fears+slot;
    if(!f->until)return 0;
    if(f->handle!=o->registration.handle){memset(f,0,sizeof(*f));return 0;}
    if(!scene_npc_fear_live(o)||!o->combat_alert||o->combat_scripted||o->script_once.count||
       campaign_npc_ai_suppressed(o)||campaign_script_movement_owns(o)){f->until=0;f->panic=0;return 0;}
    if(frame>=f->until||f->until-frame>3600u){scene_npc_fear_end(o,f);return 0;}
    if(f->panic&&!o->script_move.active){
        float target[3];if(scene_npc_fear_destination(o,NULL,target))campaign_pursuit_target(o,target);
    }
    return 1;
}
static int scene_npc_fear_clear(scene_stream *stream,const float from[3],const float to[3],uint32_t *clear)
{
    float ray[3];uint32_t blocked=1;int status;*clear=0;
    for(uint32_t j=0;j<3;j++)ray[j]=to[j]-from[j];
    status=combat_obstructed(stream,from,ray,&blocked);if(!status)*clear=!blocked;return status;
}
static int scene_npc_fear_explosives(scene_stream *stream,uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;scene_npc_fear_state *f=scene_npc_fears+slot;
    const uint32_t armed=o->view.weapons[0]>=0;int status;
    for(uint32_t i=0;i<SCENE_GRENADE_CAPACITY+RF_REMOTE_CHARGE_CAPACITY;i++){
        const uint32_t remote=i>=SCENE_GRENADE_CAPACITY,k=remote?i-SCENE_GRENADE_CAPACITY:i;
        const rf_grenade_flight *flight=remote?&scene_remote_charges[k].flight:&scene_grenades[k].flight;
        float distance,radius=remote?campaign_remote.damage_radius:campaign_grenade.damage_radius;uint32_t clear=1,close;
        const float *from=flight->position;
        if(!flight->lifecycle.active){if(remote)f->charges&=~(1u<<k);continue;}
        distance=scene_sight_distance(flight->position,o->body.state.position);close=distance<=1.f;
        if(!close){
            if(!(distance<40.f)||!scene_sight_cone(o,flight->position))continue;
            status=scene_npc_fear_clear(stream,o->eye_position,flight->position,&clear);if(status)return status;
            if(!clear)continue;
        }
        if(!(distance-(isfinite(o->model_radius_78)?o->model_radius_78:0)<radius))continue;
        if(remote&&(f->charges&(1u<<k))&&!scene_remote_charges[k].host_bound)continue;
        if(remote)f->charges|=1u<<k;
        if(close)from=scene_actor_body.state.position;
        ++rf_scene_npc_fear[0];
        if(armed)(void)scene_npc_fear_run(stream,slot,from,close?3.f:1.f,0,frame);
        else return scene_civilian_flee_player(stream,slot,frame,close?3.f:1.f,NULL);
        return RF_OK;
    }
    return RF_OK;
}
static void scene_npc_fear_vehicles(scene_stream *stream,uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;const float *p=o->body.state.position;
    uint32_t kind=campaign_selected_vehicle_resource_kind();
    if(o->view.weapons[0]<0||o->ai_mode.action_280==7||o->ai_mode.action_280==12)return;
    /* Resource kind 0 is the submarine, the only non-crusher. */
    if(stream->driller_runtime&&scene_driller_active(stream)&&kind&&kind<6u&&
       scene_sight_distance(stream->driller_runtime->physics.state.position,p)<6.f){
        rf_scene_npc_fear[1]+=scene_npc_fear_run(stream,slot,stream->driller_runtime->physics.state.position,4.f,0,frame);return;}
    if(!o->combat_alert||o->combat_scripted||!scene_npc_fear_melee(o))return;
    /* 405af0: a melee fighter runs 5 s from a manned vehicle it can see. */
    if(stream->driller_runtime&&scene_driller_active(stream)){
        const float *at=stream->driller_runtime->physics.state.position;uint32_t clear;
        if(!scene_npc_fear_clear(stream,o->eye_position,rf_scene_gameplay_eye,&clear)&&clear)
            rf_scene_npc_fear[1]+=scene_npc_fear_run(stream,slot,at,5.f,0,frame);
        return;
    }
    for(uint32_t i=0;i<campaign_passive_vehicle_count;i++){
        const scene_passive_vehicle *v=campaign_passive_vehicles+i;
        if(!v->resource_kind||v->damage.destroyed||(v->damage.object_flags&(2u|0x4000u))||
           !(scene_sight_distance(v->pose.position,p)<(o->damage.effects.affiliation==0?12.f:6.f)))continue;
        rf_scene_npc_fear[1]+=scene_npc_fear_run(stream,slot,scene_actor_body.state.position,4.f,0,frame);return;
    }
}
static int scene_npc_fear_corpses(scene_stream *stream,uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;int status;
    for(uint32_t i=0;i<RF_CORPSE_CAPACITY;i++)if(campaign_live_corpses.pool.active_mask&(1u<<i)){
        const rf_corpse_owned *owned=campaign_live_corpses.slots+i;const float *at=owned->body.state.position;uint32_t clear;
        if(owned->construction!=RF_CORPSE_CONSTRUCT_COMPLETE||owned->corpse.deletion.lifecycle)continue;
        if(scene_corpse_carried()==owned)at=scene_actor_body.state.position; /* 403539 */
        if(!(scene_sight_distance(o->body.state.position,at)<40.f)||!scene_sight_cone(o,at))continue;
        {float raised[3]={at[0],at[1]+.3f,at[2]};status=scene_npc_fear_clear(stream,o->eye_position,raised,&clear);if(status)return status;}
        if(!clear)continue;
        if(o->view.weapons[0]<0){
            uint32_t started=0;
            status=scene_civilian_flee_player(stream,slot,frame,60.f+(float)scene_npc_fear_random(6001)*.01f,&started);
            rf_scene_npc_fear[3]+=started;return status;
        }
        if(!scene_sight_hostile(o->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation))return RF_OK;
        scene_sight_alert_allies(o);scene_sight_take_target(o,campaign_player_object.handle,frame);++rf_scene_npc_fear[3];
        return RF_OK;
    }
    return RF_OK;
}
static uint32_t scene_npc_fear_voice(campaign_npc_body *o,uint32_t lane,uint32_t replace,uint32_t *frames)
{
    int32_t sample;const rf_wave_pcm *pcm;uint32_t slot=scene_sight_slot(o);
    *frames=0;if(slot==UINT32_MAX||((o->view.flags_814|o->damage.effects.flags_814)&0x200u))return 0;
    sample=scene_npc_action_choose(o,lane);if(sample<0)return 0;
    if(replace)for(uint32_t i=0;i<RF_AUDIO_ORDINARY_SLOTS;i++){ /* 429ab0 */
        scene_message_voice *v=campaign_message_voices+i;
        if(v->route==SCENE_MESSAGE_ACTOR&&v->key==(uint32_t)campaign_seeds.records.items[slot].record.uid&&
           campaign_message_active(v))campaign_message_release(v);
    }
    scene_npc_persona_play(o,sample,0);
    pcm=rf_audio_bank_sample(&campaign_audio_bank,(uint32_t)sample);
    if(pcm&&pcm->rate&&pcm->frames){uint64_t n=((uint64_t)pcm->frames*60+pcm->rate-1)/pcm->rate;*frames=n<1200?(uint32_t)n:1200;}
    return 1;
}
static void scene_npc_fear_voices(uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;scene_npc_fear_state *f=scene_npc_fears+slot;uint32_t length;
    const uint32_t burning=o->damage.effects.burn!=0,fleeing=o->ai_mode.action_280==7||f->until>frame;
    float speed=fabsf(o->command_714[0])+fabsf(o->command_714[2]);
    if(!burning&&!fleeing)return;
    if((burning||o->view.weapons[0]>=0||speed>=.1f)&&frame>=f->scream_due){
        if(scene_npc_fear_voice(o,burning?4:1,1,&length))++rf_scene_npc_fear[6];
        f->scream_due=frame+(burning?(length>6?length:180u):600u+scene_npc_fear_random(180)+length);
    }
    if(!burning&&o->flight.qualified==1&&o->ai_mode.action_280==7&&speed<.1f&&frame>=f->plead_due){
        f->plead_due=frame+600u+scene_npc_fear_random(300);
        if((o->flight.visible_published_29c||o->flight.visible_eye_29d)&&
           scene_sight_distance(o->body.state.position,scene_actor_body.state.position)<5.f&&
           scene_npc_fear_voice(o,0,0,&length))++rf_scene_npc_fear[7];
    }
}
static void scene_npc_shout_arm(const campaign_npc_body *o,uint32_t frame)
{
    uint32_t slot=scene_sight_slot(o),ally=0;
    if(rf_scene_mp[0]||scene_npc_shout_due||slot==UINT32_MAX||!o->combat_alert||!scene_npc_fear_humanoid(slot))return;
    for(uint32_t i=0;i<campaign_npc_body_count&&!ally;i++){
        const campaign_npc_body *a=campaign_npc_bodies+i;
        ally=a!=o&&a->damage.effects.affiliation==0&&scene_npc_fear_live(a)&&a->combat_alert&&
            a->combat_target==o->combat_target&&!(a->view.flags_810&0x800u)&&scene_npc_fear_humanoid(i);
    }
    scene_npc_shout_due=frame+(ally?360u+scene_npc_fear_random(240):420u+scene_npc_fear_random(180));
    if(!scene_npc_shout_due)scene_npc_shout_due=1;
    ++rf_scene_npc_fear[8];
}
static void scene_npc_shout_tick(uint32_t frame)
{
    if(!scene_npc_shout_due||(int32_t)(frame-scene_npc_shout_due)<0)return;
    for(uint32_t i=0;i<campaign_npc_body_count;i++){
        campaign_npc_body *o=campaign_npc_bodies+i;uint32_t ally=0,length;
        if(!scene_npc_fear_live(o)||!o->combat_alert||!scene_npc_fear_humanoid(i)||
           ((o->view.flags_814|o->damage.effects.flags_814)&0x200u)||scene_npc_seat_attached(o->registration.handle))continue;
        for(uint32_t j=0;j<campaign_npc_body_count&&!ally;j++){
            const campaign_npc_body *a=campaign_npc_bodies+j;
            ally=a!=o&&a->damage.effects.affiliation==0&&scene_npc_fear_live(a)&&a->combat_alert&&
                a->combat_target==o->combat_target&&!(a->view.flags_810&0x800u)&&scene_npc_fear_humanoid(j);
        }
        rf_scene_npc_fear[9]+=scene_npc_fear_voice(o,ally?3:2,0,&length);
        break;
    }
    scene_npc_shout_due=0;
}
static int scene_npc_fear_tick(scene_stream *stream,uint32_t frame)
{
    static const uint32_t period[4]={36,27,18,12};uint32_t player,disguised;int status;
    uint64_t epoch=scene_robot_death_epoch;
    if(!frame||rf_scene_mp[0]||campaign_cutscene_runtime.active||campaign_endgame.phase||!stream)return RF_OK;
    player=campaign_player_object.view==&campaign_player_view&&isfinite(campaign_player_damage.state.effects.health)&&
        campaign_player_damage.state.effects.health>0;
    disguised=player&&(campaign_player_view.flags_7d0&0x10000u)&&!rf_scene_alarm[4];
    scene_npc_shout_tick(frame);
    for(uint32_t i=0;i<campaign_npc_body_count&&i<RF_CAMPAIGN_ACTOR_SLOTS;i++){
        campaign_npc_body *o=campaign_npc_bodies+i;scene_npc_fear_state *f=scene_npc_fear_slot(i);int32_t action;uint32_t human,cls;
        if(!f||!scene_npc_fear_live(o))continue;
        action=o->ai_mode.action_280;human=scene_npc_fear_humanoid(i);
        if(human)scene_npc_fear_voices(i,frame);
        if(!player||action==1)continue;
        cls=campaign_seeds.items[i].class_index;
        if(o->damage.effects.burn!=f->burned){
            f->burned=o->damage.effects.burn;
            if(f->burned&&cls<campaign_seeds.class_count&&!(campaign_seeds.classes[cls].physics.flags2&0x10u)&&human)
                rf_scene_npc_fear[4]+=scene_npc_fear_run(stream,i,NULL,5.f+(float)scene_npc_fear_random(501)*.01f,1,frame);
        }
        if(f->hurt){
            f->hurt=0;
            if(o->combat_alert&&!scene_npc_fear_melee(o))
                (void)scene_npc_fear_run(stream,i,scene_actor_body.state.position,2.f+(float)scene_npc_fear_random(101)*.01f,0,frame);
        }
        if(f->until>frame&&f->panic)continue;
        if(human&&frame>=f->explosive_due){
            f->explosive_due=frame+24u+scene_npc_fear_random(25);
            status=scene_npc_fear_explosives(stream,i,frame);if(status)return status;
            if(epoch!=scene_robot_death_epoch)return RF_OK;
            scene_npc_fear_vehicles(stream,i,frame);
        }
        action=o->ai_mode.action_280;
        if(disguised&&action!=7&&action!=16&&!o->combat_alert&&!o->combat_scripted&&!o->alarm.present&&
           !campaign_npc_ai_suppressed(o)&&!campaign_script_movement_owns(o)&&frame>=f->corpse_due){
            f->corpse_due=frame+12u;
            status=scene_npc_fear_corpses(stream,i,frame);if(status)return status;
            if(epoch!=scene_robot_death_epoch)return RF_OK;
        }
        if(f->cowers&&human&&action==2&&o->view.weapons[0]<0&&frame>=f->cower_due){
            float d;uint32_t clear,started=0;
            f->cower_due=frame+period[rf_scene_session_get_difficulty()&3];
            if(campaign_player_view.flags_810&0x800u)continue; /* 428e60: weapon put away */
            d=scene_sight_distance(o->body.state.position,scene_actor_body.state.position);
            if(!(d<20.f)||!scene_sight_cone(o,scene_actor_body.state.position))continue;
            status=scene_npc_fear_clear(stream,o->eye_position,rf_scene_gameplay_eye,&clear);if(status)return status;
            if(!clear)continue;
            status=scene_civilian_flee_player(stream,i,frame,30.f+(float)scene_npc_fear_random(2001)*.01f,&started);
            if(status)return status;
            rf_scene_npc_fear[2]+=started;
            if(epoch!=scene_robot_death_epoch)return RF_OK;
        }
    }
    return RF_OK;
}
#endif
