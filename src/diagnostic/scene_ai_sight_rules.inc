#ifndef RF_SCENE_AI_SIGHT_RULES_INCLUDED
#define RF_SCENE_AI_SIGHT_RULES_INCLUDED
/* Original RF.exe target selection 401de0 (scanned by 403a80), shared by the
 * ordinary player scan and the actor-versus-actor scan. Include after the
 * alarm state, player holster state and combat_obstructed declaration.
 *
 *  - Hostility: byte table 593b70[self*4+target] on entity1f8 affiliation
 *    (0 unfriendly, 1 neutral, 2 friendly, 3 outcast). 4011b0 falls back to
 *    the actor4ac grudge list; here that is reactive mode 2 (combat_scripted 2).
 *  - Candidates skip self, dead (810&1), hidden (7c&2), 7c&0x4000 (40a110)
 *    and Catatonic targets (520==1).
 *  - Range: approximate body-origin distance (4faf30/4fa7a0) below
 *    max(weapon AI range, 100) (403aa3..403ab1).
 *  - Disguise (target 2000&0x10000, set by 4b00f0): ignored unless it
 *    carries a corpse (75c, not yet modelled for the player), the alarm is
 *    raised (7cabb0: 4b0590 on, 4b05d0/4b0560 off), it fired within 1000 ms
 *    (timer 13fc reset by the fire path 425830), its weapon is drawn
 *    (428e60: 810&0x800 clear), an actor in Attack mode targets it (402110)
 *    or it is within 4.0 (double 5893f0).
 *  - Self 2000&0x80 restricts candidates to players.
 *  - Self mode 11 only notices a target whose newest noise (428c50: max of
 *    7b0 moving (40cb50, |dx|+|dz| > 0.01 per update), 7b4 jump/land
 *    (4288b0/4289d0), 7b8 fire (425830)) is at most 0.2 s old (double
 *    5893e8). The player's land/fire stamps are recorded; moving is read from
 *    current velocity for the player and for actors.
 *  - FOV 4020c0: normalized body-origin direction against actor840, skipped
 *    while self 2000&0x20000. 408ac0 sets that bit on same-affiliation actors
 *    in modes 2/4 when one acquires (single player only); the first candidate
 *    that passes the cone clears it.
 *  - Line of sight 498e80 between the candidate's eye and self, alternating
 *    self's body origin and eye per checked candidate (2000&0x40000).
 *  - The nearest passing candidate wins.
 * The two per-actor bits live in this host-side table, never in entity flags
 * (other code snapshots and copies view/firing 7d0).
 *
 * Noise broadcast 408280(source, point, radius, react): listeners in modes
 * 2/4 that can attack (4270a0), are not deaf (40a240 class724&0x2000,
 * 40a2a0), not friendly (1f8!=2) and within radius take the source as target
 * (409050); Wandering4 becomes Waiting2. With react set, an armed listener
 * that cannot see the point investigates it (mode 6) and an unarmed one flees
 * (4085f0). Callers: player/actor gunfire 40.0 react (425830/426ca0),
 * footsteps 3.0 (42fb20), spotted shout 10.0 react (403bb0), startle 10.0
 * (403a80). Room gating (listener room160) and the same-room 1000.0 radius
 * are not modelled. Here a player source goes through the existing hearing
 * owners (investigation/flight); an actor source is taken only by listeners
 * hostile to it (593b70), which the original leaves to its attack test. */
#define SCENE_SIGHT_ALLY_ALERT 1u
#define SCENE_SIGHT_ORIGIN_EYE 2u
#define SCENE_SIGHT_FIRE_FRAMES 60u  /* 1000 ms at the 60 Hz simulation clock */
#define SCENE_SIGHT_NOISE_FRAMES 12u /* 0.2 s */
static uint8_t scene_sight_bits[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_sight_player_fire_frame=UINT32_MAX,scene_sight_player_noise_frame=UINT32_MAX;
static uint32_t scene_sight_shout_due,scene_sight_shout_random=0x2545f491u; /* see scene_sight_spotted */
/* Result of this frame's actor scan for one slot, read by the player scan. */
static uint32_t scene_sight_eval_frame=UINT32_MAX,scene_sight_eval_slot=UINT32_MAX,scene_sight_eval_player;
/* disguise ignored, disguise seen, ally alerts set, ally cone bypasses,
 * mode11 rejects, hostility rejects, eye-origin casts, last alerted count */
uint32_t rf_scene_sight_rules[8];
uint32_t rf_scene_sight_shouts[3]; /* shouts, voiced, listeners alerted */
/* footstep broadcasts, footstep alerts, actor gunfire broadcasts, actor
 * gunfire takers, startles, startle alerts, actor-target shout takers, status */
uint32_t rf_scene_sight_noise[8];
static void scene_sight_rules_reset(void)
{
    memset(scene_sight_bits,0,sizeof(scene_sight_bits));
    scene_sight_player_fire_frame=scene_sight_player_noise_frame=UINT32_MAX;
    memset(rf_scene_sight_noise,0,sizeof(rf_scene_sight_noise));
    scene_sight_eval_frame=scene_sight_eval_slot=UINT32_MAX;scene_sight_eval_player=0;
    scene_sight_shout_due=0;memset(rf_scene_sight_shouts,0,sizeof(rf_scene_sight_shouts));
    memset(rf_scene_sight_rules,0,sizeof(rf_scene_sight_rules));
}
static void scene_sight_player_fired(uint32_t frame){scene_sight_player_fire_frame=scene_sight_player_noise_frame=frame;}
/* 4288b0/4289d0: jump and landing stamp actor7b4. */
static void scene_sight_player_noise_mark(uint32_t frame){scene_sight_player_noise_frame=frame;}
static uint32_t scene_sight_moving(const float velocity[3])
{
    /*40cb50: |dx|+|dz| above 0.01 per update; 0.6 per second at 60 Hz. */
    float v=fabsf(velocity[0])+fabsf(velocity[2]);
    return isfinite(v)&&v>.6f;
}
static uint32_t scene_sight_hostile(uint32_t self,uint32_t target)
{
    static const uint8_t table[4][4]={{0,0,1,1},{0,0,0,0},{1,0,0,1},{1,1,1,0}};
    return self<4u&&target<4u&&table[self][target];
}
static uint32_t scene_sight_slot(const campaign_npc_body *o)
{
    if(!o||!campaign_npc_bodies||o<campaign_npc_bodies)return UINT32_MAX;
    size_t slot=(size_t)(o-campaign_npc_bodies);
    return slot<campaign_npc_body_count&&slot<RF_CAMPAIGN_ACTOR_SLOTS?(uint32_t)slot:UINT32_MAX;
}
static float scene_sight_distance(const float a[3],const float b[3])
{
    float d=0;for(uint32_t k=0;k<3;k++){float v=b[k]-a[k];d+=v*v;}
    return isfinite(d)?sqrtf(d):INFINITY;
}
/* 4020c0 with the 2000&0x20000 bypass; clears the bypass once passed. */
static uint32_t scene_sight_cone(const campaign_npc_body *o,const float target[3])
{
    uint32_t slot=scene_sight_slot(o);float d[3],len=0,forward=0,fov_cos;
    if(slot!=UINT32_MAX&&(scene_sight_bits[slot]&SCENE_SIGHT_ALLY_ALERT)) {
        scene_sight_bits[slot]&=(uint8_t)~SCENE_SIGHT_ALLY_ALERT;++rf_scene_sight_rules[3];return 1;
    }
    for(uint32_t k=0;k<3;k++){d[k]=target[k]-o->body.state.position[k];len+=d[k]*d[k];}
    if(!isfinite(len)||len<1e-8f)return 0;
    for(uint32_t k=0;k<3;k++)forward+=o->look.orientation[6+k]*d[k];
    memcpy(&fov_cos,&o->field_840,4);
    if(!isfinite(fov_cos))fov_cos=0; /* unset: 180 degrees */
    return forward>=fov_cos*sqrtf(len);
}
/* 402180 -> 40c5b0 (AI+0x29e, tested by 401580): no new shot while a live,
 * visible character of the shooter's own affiliation (outcasts excepted) has a
 * body sphere on the line from the muzzle to the target. The shooter, the
 * target and a carrier of the shooter are skipped. */
static uint32_t scene_sight_body_on_line(const rf_physics_body *body,const float from[3],const float to[3])
{
    float point[3],center[3];
    if(!body->spheres.items||!isfinite(body->state.bounds.radius)||
       !rf_collision_segment_sphere(from,to,body->state.position,body->state.bounds.radius,point))return 0;
    for(uint32_t n=0;n<body->spheres.count;n++){
        for(uint32_t k=0;k<3;k++)center[k]=body->state.position[k]+body->spheres.items[n].center[k];
        if(rf_collision_segment_sphere(from,to,center,body->spheres.items[n].radius,point))return 1;
    }
    return 0;
}
static uint32_t scene_sight_friend_blocks(const campaign_npc_body *self,uint32_t target,const float to[3])
{
    const uint32_t side=self->damage.effects.affiliation;const float *from=self->eye_position;
    if(rf_scene_mp[0]||side==3u)return 0;
    for(uint32_t i=0;i<campaign_npc_body_count;i++){
        const campaign_npc_body *o=campaign_npc_bodies+i;
        if(o==self||!o->registration.view||o->registration.handle==target||o->damage.effects.affiliation!=side||
           !(o->damage.effects.health>0)||(o->view.flags_810&1u)||(o->object_flags&(2u|0x4000u))||
           self->view.linked_handle==(int32_t)o->registration.handle)continue;
        if(scene_sight_body_on_line(&o->body,from,to))return 1;
    }
    return campaign_player_object.view==&campaign_player_view&&campaign_player_object.handle!=target&&
        campaign_player_damage.state.effects.affiliation==side&&campaign_player_damage.state.effects.health>0&&
        scene_sight_body_on_line(&scene_actor_body,from,to);
}
/* 401f9a..401fd3: alternate self's body origin and eye for each cast. */
static const float *scene_sight_origin(const campaign_npc_body *o)
{
    uint32_t slot=scene_sight_slot(o);
    if(slot==UINT32_MAX)return o->eye_position;
    scene_sight_bits[slot]^=SCENE_SIGHT_ORIGIN_EYE;
    if(scene_sight_bits[slot]&SCENE_SIGHT_ORIGIN_EYE)return o->body.state.position;
    ++rf_scene_sight_rules[6];return o->eye_position;
}
/* 402110: another live actor in Attack mode already targets the player. */
static uint32_t scene_sight_player_attacked(const campaign_npc_body *self)
{
    for(uint32_t i=0;i<campaign_npc_body_count;i++) {
        const campaign_npc_body *o=campaign_npc_bodies+i;
        if(o==self||!o->registration.view||(o->object_flags&0x4000u)||o->damage.effects.health<=0)continue;
        if(o->combat_alert&&!o->combat_scripted&&o->combat_target==campaign_player_object.handle)return 1;
    }
    return 0;
}
/* 401ee9..401f47: does the disguise hide the player from this actor? */
static uint32_t scene_sight_disguise_hides(const campaign_npc_body *self,float distance,uint32_t frame)
{
    if(!(campaign_player_view.flags_7d0&0x10000u))return 0;
    /* 401ef5: carrying a corpse (entity+0x75c != -1) always gives it away. */
    if(scene_corpse_carried()||rf_scene_alarm[4]||!scene_player_weapon_holstered()||!(distance>4.f)||
       (scene_sight_player_fire_frame!=UINT32_MAX&&frame-scene_sight_player_fire_frame<=SCENE_SIGHT_FIRE_FRAMES)||
       scene_sight_player_attacked(self)){++rf_scene_sight_rules[1];return 0;}
    ++rf_scene_sight_rules[0];return 1;
}
/* 401f60..401f85: mode 11 requires a fresh noise from the candidate.
 * candidate NULL means the player. */
static uint32_t scene_sight_mode11_hears(const campaign_npc_body *self,const campaign_npc_body *candidate,uint32_t frame)
{
    if(self->ai_mode.action_280!=11)return 1;
    if(candidate){if(scene_sight_moving(candidate->body.state.velocity))return 1;}
    else if(scene_sight_moving(scene_actor_body.state.velocity)||
       (scene_sight_player_noise_frame!=UINT32_MAX&&frame-scene_sight_player_noise_frame<=SCENE_SIGHT_NOISE_FRAMES))return 1;
    ++rf_scene_sight_rules[4];return 0;
}
/* 408ac0 (single player): same-affiliation actors waiting in modes 2/4 skip
 * their next cone test. */
static void scene_sight_alert_allies(const campaign_npc_body *self)
{
    uint32_t count=0;
    if(rf_scene_mp[0]||!self)return;
    for(uint32_t i=0;i<campaign_npc_body_count&&i<RF_CAMPAIGN_ACTOR_SLOTS;i++) {
        const campaign_npc_body *o=campaign_npc_bodies+i;
        if(o==self||!o->registration.view||o->damage.effects.affiliation!=self->damage.effects.affiliation)continue;
        if(o->ai_mode.action_280!=2&&o->ai_mode.action_280!=4)continue;
        scene_sight_bits[i]|=SCENE_SIGHT_ALLY_ALERT;++count;
    }
    rf_scene_sight_rules[2]+=count;rf_scene_sight_rules[7]=count;
}
/* The player as a 401de0 candidate: hostility, range, disguise and mode 11.
 * Cone and line of sight are left to the caller. Returns the distance through
 * *distance on acceptance. */
static uint32_t scene_sight_player_candidate(const campaign_npc_body *self,float range,uint32_t frame,float *distance)
{
    float d;
    if(campaign_player_object.view!=&campaign_player_view||campaign_player_damage.state.effects.health<=0||
       (campaign_player_view.flags_810&1u))return 0;
    if(!scene_sight_hostile(self->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation)){
        ++rf_scene_sight_rules[5];return 0;}
    d=scene_sight_distance(self->body.state.position,scene_actor_body.state.position);
    if(!(d<range))return 0;
    if(scene_sight_disguise_hides(self,d,frame)||!scene_sight_mode11_hears(self,NULL,frame))return 0;
    *distance=d;return 1;
}
/* 408280 listener filter shared by every broadcast: modes 2/4, able to
 * attack, not friendly, idle, not authored deaf (7d0 bit 0x800). Deaf classes
 * (40a240/40a2a0) are not distinguished by the port's class data. */
static uint32_t scene_sight_listener(const campaign_npc_body *o,const campaign_npc_body *source)
{
    return o!=source&&o->registration.view&&isfinite(o->damage.effects.health)&&o->damage.effects.health>0&&
       !(o->object_flags&(2u|0x4000u))&&!(o->view.flags_810&1u)&&!(o->view.flags_7d0&0x800u)&&o->view.weapons[0]>=0&&
       o->damage.effects.affiliation!=2&&!o->combat_alert&&!o->combat_scripted&&!o->alarm.present&&
       !campaign_npc_ai_suppressed(o)&&campaign_enemy_mode_admits(o,0,1);
}
static void scene_sight_take_target(campaign_npc_body *o,uint32_t target,uint32_t frame)
{
    scene_pursuit_token_invalidate_owner(o); /* accepted broadcast target */
    if(campaign_animation_cancel(o))return;
    if(!campaign_script_movement_owns(o)){scene_patrol_combat_begin(o,0);campaign_pursuit_stop(o);o->script_move.active=0;}
    scene_noise_cancel(o);
    o->combat_scripted=target==campaign_player_object.handle?0:2;o->combat_target=target;o->combat_alert=1;
    o->combat_navigation_due=o->combat_burst_remaining=0;o->combat_due=scene_mp_first_shot(frame);scene_blind_sync(o,frame);
}
/* 408280 with react clear and the player as source: listeners hostile to the
 * player within radius take it as target directly. */
static uint32_t scene_sight_player_alert(const campaign_npc_body *source,const float point[3],float radius,uint32_t frame)
{
    uint32_t count=0;
    if(rf_scene_mp[0]||campaign_player_object.view!=&campaign_player_view||
       !isfinite(campaign_player_damage.state.effects.health)||campaign_player_damage.state.effects.health<=0)return 0;
    for(uint32_t i=0;i<campaign_npc_body_count;i++) {
        campaign_npc_body *o=campaign_npc_bodies+i;float heard;
        if(!scene_sight_listener(o,source)||
           !scene_sight_hostile(o->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation)||
           !scene_hearing_admits(o,0,0,radius,&heard)||
           !(scene_sight_distance(o->body.state.position,point)<=heard))continue;
        scene_sight_take_target(o,campaign_player_object.handle,frame);++count;
    }
    return count;
}
/* 408280 for an actor source/target (react set: both callers, the shout and
 * actor gunfire, pass react 1; the same-room widening uses the target's
 * room): hostile listeners within radius take the actor (combat_scripted 2). */
static uint32_t scene_sight_actor_alert(const campaign_npc_body *source,const campaign_npc_body *target,
    const float point[3],float radius,uint32_t frame)
{
    uint32_t count=0;
    if(rf_scene_mp[0]||!target||!target->registration.view||target->damage.effects.health<=0)return 0;
    for(uint32_t i=0;i<campaign_npc_body_count;i++) {
        campaign_npc_body *o=campaign_npc_bodies+i;float heard;
        if(o==target||!scene_sight_listener(o,source)||
           !scene_sight_hostile(o->damage.effects.affiliation,target->damage.effects.affiliation)||
           !scene_hearing_admits(o,target->room.room,1,radius,&heard)||
           !(scene_sight_distance(o->body.state.position,point)<=heard))continue;
        scene_sight_take_target(o,target->registration.handle,frame);++count;
    }
    return count;
}
/* 42fb20 footsteps -> 408280(player, position, 3.0, 0). Port policy: an
 * intact disguise also covers footsteps. */
static void scene_sight_player_footstep(uint32_t frame)
{
    uint32_t n;
    if((campaign_player_view.flags_7d0&0x10000u)&&scene_player_weapon_holstered()&&!rf_scene_alarm[4])return;
    n=scene_sight_player_alert(NULL,scene_actor_body.state.position,3.f,frame);
    ++rf_scene_sight_noise[0];rf_scene_sight_noise[1]+=n;
}
/* 46ac8e: a door, lift or other mover the player sets off is heard within ten
 * metres of it, under the same disguise exemption. */
static void scene_sight_player_mover(const float position[3],uint32_t frame)
{
    if(rf_scene_mp[0]||((campaign_player_view.flags_7d0&0x10000u)&&scene_player_weapon_holstered()&&!rf_scene_alarm[4]))return;
    ++rf_scene_sight_noise[0];rf_scene_sight_noise[1]+=scene_sight_player_alert(NULL,position,10.f,frame);
}
/* 425830 actor gunfire -> 408280(shooter, point, 40.0, react) unless the
 * weapon is silent (4c9260: flags264 bit15) or melee (bit5). */
static void scene_sight_actor_gunfire(campaign_npc_body *shooter,uint32_t frame)
{
    int32_t weapon=shooter?shooter->view.weapons[0]:-1,reset;uint32_t n;
    if(shooter)scene_npc_shout_arm(shooter,frame); /* 401bb5/406543 */
    if(rf_scene_mp[0]||weapon<0||weapon>=64||(uint32_t)weapon>=campaign_weapon_supply.names.count)return;
    reset=rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]);
    if(reset>=0&&(uint32_t)reset<campaign_weapon_reset.names.count&&
       (campaign_weapon_reset.definitions[reset].flags_264&((1u<<15)|(1u<<5))))return;
    n=scene_sight_actor_alert(shooter,shooter,shooter->body.state.position,40.f,frame);
    ++rf_scene_sight_noise[2];rf_scene_sight_noise[3]+=n;
}
/* 403a80 -> 403bb0 target-spotted shout. One global cooldown (5af440, reset
 * to 0 by 4032b0 at level start) of 6000 + rand%4000 ms plus the line length;
 * the port uses 360 + rand%240 frames plus the line length. Human
 * classes only (40a150). Speech is skipped under entity814 bit0x200; a
 * disguised target uses $Under Alert, else $Alert (4304e0/4304b0). The shout
 * then broadcasts 408280(target, self, 10.0, react 1): a player target goes
 * through the gunfire hearing owners (investigate an unseen point, civilian
 * flight, otherwise take the target); an actor target is taken by hostile
 * listeners. */
static int campaign_enemy_hear_player_shot(scene_stream *,const float[3],float,uint32_t,uint32_t,uint64_t,uint32_t *);
static int scene_civilian_hear_player_shot(scene_stream *,const float[3],float,uint32_t,uint32_t,uint64_t);
static int scene_sight_spotted(scene_stream *stream,campaign_npc_body *owner,const campaign_npc_body *target,uint32_t frame)
{
    uint32_t slot=scene_sight_slot(owner),cls,alerted=0,player=!target;int32_t sample=-1;int status;
    if(slot==UINT32_MAX||rf_scene_mp[0]||slot>=campaign_seeds.records.count)return RF_OK;
    if(owner->ai_mode.action_280!=2&&!(owner->ai_mode.action_280==4&&owner->damage.effects.affiliation==0))return RF_OK;
    if(scene_sight_shout_due&&(int32_t)(frame-scene_sight_shout_due)<0)return RF_OK;
    cls=campaign_seeds.items[slot].class_index;
    if(cls>=campaign_seeds.class_count||!(campaign_seeds.classes[cls].physics.flags&0x20000u)||
       owner->view.weapons[0]<0||owner->damage.effects.health<=0)return RF_OK;
    if(!((owner->view.flags_814|owner->damage.effects.flags_814)&0x200u)) {
        if(player&&(campaign_player_view.flags_7d0&0x10000u))sample=scene_npc_alert_choose(owner,1);
        if(sample<0)sample=scene_npc_alert_choose(owner,0);
        if(sample>=0)scene_npc_persona_play(owner,sample,0);
    }
    if(player&&frame<=UINT32_MAX-30&&campaign_player_object.view==&campaign_player_view) {
        uint64_t epoch=scene_continuous_charge_runtime.epoch;
        status=campaign_enemy_hear_player_shot(stream,owner->body.state.position,10.f,frame,
            campaign_player_object.handle,epoch,&alerted);
        if(!status&&stream)status=scene_civilian_hear_player_shot(stream,owner->body.state.position,10.f,frame,
            campaign_player_object.handle,epoch);
        if(status){rf_scene_sight_noise[7]=(uint32_t)status;return status;}
    } else if(!player) {
        alerted=scene_sight_actor_alert(owner,target,owner->body.state.position,10.f,frame);
        rf_scene_sight_noise[6]+=alerted;
    }
    scene_sight_shout_random=scene_sight_shout_random*1664525u+1013904223u;
    {   /* 403cd5..403cfb: 6000 + rand%4000 ms plus the line length (505bc0). */
        uint32_t line=0;const rf_wave_pcm *pcm=sample>=0?rf_audio_bank_sample(&campaign_audio_bank,(uint32_t)sample):NULL;
        if(pcm&&pcm->rate&&pcm->frames){uint64_t f=((uint64_t)pcm->frames*60+pcm->rate-1)/pcm->rate;line=f<1200?(uint32_t)f:1200;}
        scene_sight_shout_due=frame+360u+(scene_sight_shout_random>>16)%240u+line;
    }
    if(!scene_sight_shout_due)scene_sight_shout_due=1;
    ++rf_scene_sight_shouts[0];rf_scene_sight_shouts[1]+=sample>=0;rf_scene_sight_shouts[2]+=alerted;
    return RF_OK;
}
/* 403a80 else branch: an actor with an authored alarm link (entity76c) and a
 * class $StartleSnd (class168, 41c681) plays the startle line instead and
 * broadcasts 408280(target, self, 10.0, react 0). No global cooldown. */
static void scene_sight_startle(campaign_npc_body *owner,uint32_t frame)
{
    int32_t sample=scene_npc_alert_choose(owner,2);uint32_t n;
    if(rf_scene_mp[0])return;
    if(sample>=0)scene_npc_persona_play(owner,sample,0);
    n=scene_sight_player_alert(owner,owner->body.state.position,10.f,frame);
    rf_scene_sight_noise[4]+=sample>=0;rf_scene_sight_noise[5]+=n;
}
/* 42560f..425640 and 4256a4: the player starting to reload is heard within
 * twelve metres, and is that moment's noise for who only goes by ear. */
static int scene_sight_player_reload(scene_stream *stream,uint32_t reload_left,uint32_t frame)
{
    static uint32_t before[2];uint32_t human=scene_pass_human(),started=reload_left>before[human],alerted;int status;
    uint64_t epoch=scene_continuous_charge_runtime.epoch;
    before[human]=reload_left;
    if(!started||!stream||rf_scene_mp[0]||frame>UINT32_MAX-30||campaign_player_object.view!=&campaign_player_view)return RF_OK;
    scene_sight_player_noise_mark(frame);
    status=campaign_enemy_hear_player_shot(stream,scene_actor_body.state.position,12.f,frame,campaign_player_object.handle,epoch,&alerted);
    if(!status)status=scene_civilian_hear_player_shot(stream,scene_actor_body.state.position,12.f,frame,campaign_player_object.handle,epoch);
    if(!status)rf_scene_sight_noise[1]+=alerted;
    return status;
}
#endif
