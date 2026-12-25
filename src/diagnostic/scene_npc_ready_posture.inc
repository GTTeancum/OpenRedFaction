#ifndef RF_SCENE_NPC_READY_POSTURE_INCLUDED
#define RF_SCENE_NPC_READY_POSTURE_INCLUDED
/* Weapon-ready posture, reconstructed from the original AI frame 403320 and
 * the entity state selector 41f400.
 *
 * 407310 (every AI frame): unless entity810&0x10 or mode 1 (catatonic), an
 * actor that is not yet ready (AI530 bit0 == entity7d0 bit0) and not blocked
 * (7d0 bit8) but has a target becomes ready:
 *   - no idle_to_ready action (entity+0xc14 == -1): ready at once (408ea0);
 *   - otherwise, non-humanoids only (40a150, class724 0x20000): play
 *     idle_to_ready (action 0x1c) and set 7d0 bit1; when it has finished,
 *     set ready, clear bit1 and set 810|=0x10 (ready for good).
 * 407420: a ready actor that loses its target, has ready_to_idle (+0xc24,
 * action 0x1d), is not class724 0x8000000, not humanoid and alive plays
 * ready_to_idle (7d0 bit2) and then clears ready (408eb0). Humanoids have no
 * such path, so once alerted they stay ready.
 *
 * 41f950 reads these bits (ready, or bit1 while alive) to decide the combat
 * posture, which 41f400 turns into states (41f6ee..41f729):
 *   - mode 17: idle stand, move flail_run (7) or run (4) without flail_run;
 *   - mode 7 (flee), or mode 12 with substate 1: idle cower (13), move
 *     flee_run (6), run state falls back to run (4) without flee_run;
 *   - combat posture, alive, not holstered: idle attack_stand (1), move from
 *     41f9f0, ordinarily attack_walk (3) / attack_run (5); the 12mm handgun in
 *     substate 1 uses walk (2) / run (4);
 *   - otherwise stand (0), walk (2), run (4).
 * Moving actors use the walk state at speed mode 0 (429fc0) and the run state
 * at speed mode 1 (429ff0). Crouch, swim, priority and turret states keep
 * their existing owners. Missing authored states fall back to the relaxed
 * equivalent. */
uint32_t rf_scene_npc_ready[6]; /* readied at once, idle_to_ready started, idle_to_ready finished, ready_to_idle started, relaxed, posture swaps */
static uint32_t scene_npc_ready_bits(const campaign_npc_body *o){return o->view.flags_7d0;}
static void scene_npc_ready_set(campaign_npc_body *o,uint32_t set,uint32_t clear)
{
    o->view.flags_7d0=(o->view.flags_7d0&~clear)|set;
    o->firing.flags_7d0=(o->firing.flags_7d0&~clear)|set;
    o->ai_mode.flags_530=(o->ai_mode.flags_530&~clear)|set;
}
static uint32_t scene_npc_ready_class_flags(const campaign_npc_body *o)
{
    uint32_t slot=(uint32_t)(o-campaign_npc_bodies),cls;
    if(!campaign_seeds.items||slot>=campaign_seeds.records.count)return 0;
    cls=campaign_seeds.items[slot].class_index;
    return cls<campaign_seeds.class_count?campaign_seeds.classes[cls].physics.flags:0;
}
/* Start an authored action once (rate 1, no freeze), or report whether it is
 * still playing. */
static int scene_npc_ready_action(uint32_t slot,int32_t action,uint32_t start,int *active)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;rf_entity_pose *pose;rf_entity_playback_model *model;
    int32_t sounds[45],sound,motion;int status;
    *active=0;
    if(slot>=campaign_poses.count||!campaign_poses.items)return RF_NOT_FOUND;
    status=campaign_actor_pose(slot,&pose);if(status)return status;if(!pose)return RF_NOT_FOUND;
    if(pose->skeleton>=campaign_playback_resources.model_count||o->selection.mapping.skeleton!=pose->skeleton)return RF_NOT_FOUND;
    motion=o->selection.mapping.actions[action];if(motion<0)return RF_NOT_FOUND;
    model=campaign_playback_resources.models+pose->skeleton;
    if(start){
        status=campaign_npc_motion_require(pose->skeleton,(uint32_t)motion);if(status)return status;
        for(uint32_t i=0;i<45;i++)sounds[i]=-1;
        status=rf_motion_start_action(&pose->playback,model->resources,model->count,
            o->selection.mapping.actions,sounds,action,1,0,0,&sound);if(status)return status;
    }
    return rf_motion_action_active(&pose->playback,model->resources,model->count,o->selection.mapping.actions,action,active);
}
static uint32_t scene_npc_ready_has_target(const campaign_npc_body *o)
{return o->combat_alert||o->combat_scripted;}
/* 407310 + 407420 for one actor. */
static int scene_npc_ready_tick(uint32_t slot)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;uint32_t bits,cls,humanoid;int active=0,status;
    if(!o->registration.view||rf_entity_lookup(&campaign_entities,(int32_t)o->registration.handle)!=&o->view)return RF_OK;
    if((o->view.flags_810&0x10u)||o->view.action_520==1)return RF_OK;
    bits=scene_npc_ready_bits(o);cls=scene_npc_ready_class_flags(o);humanoid=!!(cls&0x20000u);
    if(cls&0x2000u)return RF_OK; /* turret classes: scene_turret_generated_activation owns 407310 */
    if(!(bits&1u)){
        if((bits&0x100u)||!scene_npc_ready_has_target(o))return RF_OK;
        if(o->selection.mapping.actions[28]<0){scene_npc_ready_set(o,1u,0);++rf_scene_npc_ready[0];return RF_OK;}
        if(humanoid)return RF_OK;
        if(!(bits&2u)){
            status=scene_npc_ready_action(slot,28,1,&active);
            if(status==RF_NOT_FOUND){scene_npc_ready_set(o,1u,0);return RF_OK;}if(status)return status;
            scene_npc_ready_set(o,2u,0);++rf_scene_npc_ready[1];return RF_OK;
        }
        status=scene_npc_ready_action(slot,28,0,&active);if(status&&status!=RF_NOT_FOUND)return status;
        if(!active){
            scene_npc_ready_set(o,1u,2u);
            o->view.flags_810|=0x10u;o->damage.effects.flags_810|=0x10u;o->firing.flags_810|=0x10u;
            ++rf_scene_npc_ready[2];
        }
        return RF_OK;
    }
    if(scene_npc_ready_has_target(o)||o->selection.mapping.actions[29]<0||(cls&0x8000000u)||humanoid||
       !(o->damage.effects.health>0))return RF_OK;
    if(!(bits&4u)){
        status=scene_npc_ready_action(slot,29,1,&active);
        if(status==RF_NOT_FOUND){scene_npc_ready_set(o,0,1u);return RF_OK;}if(status)return status;
        scene_npc_ready_set(o,4u,0);++rf_scene_npc_ready[3];return RF_OK;
    }
    status=scene_npc_ready_action(slot,29,0,&active);if(status&&status!=RF_NOT_FOUND)return status;
    if(!active){scene_npc_ready_set(o,0,1u|4u);++rf_scene_npc_ready[4];}
    return RF_OK;
}
static int32_t scene_npc_posture_state(const campaign_npc_body *o,int32_t state)
{
    /* Relaxed fallback for states this class does not author. */
    static const int8_t fallback[23]={-1,0,-1,2,2,3,4,4,0,8,9,9,9,0,-1,-1,-1,-1,-1,-1,-1,-1,-1};
    for(uint32_t n=0;n<4&&state>=0&&state<23&&o->selection.mapping.states[state]<0;n++)state=fallback[state];
    return state>=0&&state<23&&o->selection.mapping.states[state]>=0?state:0;
}
/* 41f6ee..41f729 candidate states. */
static void scene_npc_posture_states(const campaign_npc_body *o,int32_t *idle,int32_t *walk,int32_t *run)
{
    int32_t mode=scene_npc_fear_panicking(o)?17:o->view.action_520;int ready=0,eligible=0;
    *idle=0;*walk=2;*run=4;
    if(mode==17){*walk=*run=o->selection.mapping.states[7]>=0?7:4;}
    else if(mode==7||(mode==12&&o->ai_mode.state_2b4==1)){
        *idle=13;*walk=6;*run=o->selection.mapping.states[6]>=0?6:4;
    }else if(!rf_entity_combat_predicates(&campaign_entities,&o->view,NULL,0,&ready,&eligible)&&
             ready&&eligible&&o->damage.effects.health>0){
        *idle=1;*walk=3;*run=5;
        if(o->view.weapons[0]>=0&&o->view.weapons[0]==campaign_pistol_id&&o->ai_mode.state_2b4==1){*walk=2;*run=4;}
    }
    *idle=scene_npc_posture_state(o,*idle);*walk=scene_npc_posture_state(o,*walk);*run=scene_npc_posture_state(o,*run);
}
/* 41f6c1..41f6e9: in the combat posture a standing actor still moving
 * faster than 0.3 (5894d8) of its speed (8c0) keeps the moving state as its
 * idle, unless its attack style (740, 464010 via 59c028) is 2: authored
 * style 3, stand ground. Single player only (6fc4d8 clear). The port uses
 * the body's full velocity and the authored style only. */
static uint8_t scene_npc_posture_moving[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_npc_fast_idle(const campaign_npc_body *o,uint32_t slot)
{
    const float *v=o->body.state.velocity;rf_level_entity_ai ai;float speed;
    if(rf_scene_mp[0]||!isfinite(o->movement.speed)||o->movement.speed<=0)return 0;
    speed=sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
    if(!isfinite(speed)||speed<=o->movement.speed*.3f)return 0;
    if(campaign_seeds.records.items&&slot<campaign_seeds.records.count&&
       !rf_level_entity_ai_read(campaign_seeds.records.items+slot,&ai)&&ai.attack_style==3)return 0;
    return 1;
}
static int32_t scene_npc_posture_desired(const campaign_npc_body *o,uint32_t moving)
{
    int32_t idle,walk,run;uint32_t slot=(uint32_t)(o-campaign_npc_bodies);
    scene_npc_posture_states(o,&idle,&walk,&run);
    if(slot<RF_CAMPAIGN_ACTOR_SLOTS)scene_npc_posture_moving[slot]=moving?1:0;
    if(!moving&&idle==scene_npc_posture_state(o,1)&&idle!=scene_npc_posture_state(o,0)&&scene_npc_fast_idle(o,slot))
        return o->movement.mode==1?run:walk;
    return !moving?idle:o->movement.mode==1?run:walk;
}
/* Per-frame posture swap for actors whose locomotion owner is idle: the
 * original runs 41f400 every frame, so a standing guard raises its weapon as
 * soon as it becomes ready. Only the ordinary six states are swapped
 * (stand/attack_stand, walk/attack_walk, run/attack_run) plus cower/flee;
 * every other owner's state is left alone. */
static int scene_npc_posture_refresh(uint32_t slot)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;rf_entity_pose *pose;int32_t s,desired,idle,walk,run;int status;
    if(!o->registration.view||o->damage.effects.health<=0||(o->view.flags_810&1u)||(o->object_flags&0x4000u)||
       o->script_animation.active||(rf_scene_mp[0]&&slot<SCENE_MP_BOTS))return RF_OK;
    if(slot>=campaign_poses.count||(scene_npc_ready_class_flags(o)&0x2000u))return RF_OK;
    status=campaign_actor_pose(slot,&pose);if(status)return status;if(!pose)return RF_OK;
    if(o->selection.mapping.skeleton!=pose->skeleton)return RF_OK;
    s=pose->controller.next>=0?pose->controller.next:pose->controller.current;
    scene_npc_posture_states(o,&idle,&walk,&run);
    switch(s){
    case 0:case 1:case 13:desired=idle;break;
    case 2:case 3:desired=walk;break;
    case 4:case 5:case 6:case 7:desired=run;break;
    default:return RF_OK;
    }
    /* Fast idle (41f6c1): a standing combat actor swaps between its idle and
     * moving state as its drift speed crosses 0.3 of its speed. */
    if(slot<RF_CAMPAIGN_ACTOR_SLOTS&&!scene_npc_posture_moving[slot]&&!o->script_move.active&&
       idle==scene_npc_posture_state(o,1)&&idle!=scene_npc_posture_state(o,0)){
        uint32_t fast=scene_npc_fast_idle(o,slot);
        if(fast&&(s==0||s==1))desired=o->movement.mode==1?run:walk;
        else if(!fast&&(s==3||s==5))desired=idle;
    }
    if(desired==s||rf_motion_has_state(&pose->controller,desired))return RF_OK;
    ++rf_scene_npc_ready[5];
    return rf_motion_request_state(&pose->controller,o->selection.mapping.states,desired,.25f);
}
#endif
#ifndef RF_SCENE_CRASH_GOD_INCLUDED
#define RF_SCENE_CRASH_GOD_INCLUDED
/* Test-only invincibility for AI test runs (D:\crash-god.flag, never in the
 * tester profile): the player and every living character are topped up to a
 * large health each frame, so hits, pain and reactions still happen but
 * nobody dies and a firefight lasts the whole run. Not original behaviour. */
uint32_t rf_scene_crash_god;
static void scene_crash_god_tick(void)
{
    if(!rf_scene_crash_god)return;
    if(campaign_player_damage.state.effects.health>0&&campaign_player_damage.state.effects.health<5000.f)
        campaign_player_damage.state.effects.health=5000.f;
    for(uint32_t i=0;i<campaign_npc_body_count;i++){
        campaign_npc_body *o=campaign_npc_bodies+i;
        if(o->registration.view&&isfinite(o->damage.effects.health)&&o->damage.effects.health>0&&o->damage.effects.health<5000.f)
            o->damage.effects.health=5000.f;
    }
}
#endif
#ifndef RF_SCENE_NPC_DODGE_INCLUDED
#define RF_SCENE_NPC_DODGE_INCLUDED
/* Dodging, from 41f9f0 (41fa84..41fd27), run inside the combat posture:
 *  - allowed when the class is not "merc" (class728 bit 4), the actor has a
 *    route (AI+0x2e8 node count > 0) and AI530 bit 8 is set, the "face the
 *    target while moving" flag 405af0 sets for substate 1 when the target is
 *    visible (or the actor crouches). The port's equivalent is a combat
 *    repositioning route, which already steers toward the target while the
 *    body moves along the route;
 *  - the move direction (entity+0x7a0) must be at least 0.1 long and its dot
 *    with the facing must lie in [-0.5, 0.5]: mostly sideways;
 *  - roll (actions roll_left 0x13 / roll_right 0x14, both authored, neither
 *    playing) when the route goal is more than 8.2 from the eye and the
 *    target is visible (AI 29c/29d): run speed (427450(1)), crouch states;
 *  - otherwise sidestep (sidestep_left 0x11 / sidestep_right 0x12, both
 *    authored): walk speed (427450(0)), attack_walk / attack_run states, the
 *    clip restarted whenever neither is playing;
 *  - the side is the sign of the move direction's right-axis component.
 * Otherwise 41fd2a restores run speed (427450(1)) every frame. Port
 * differences: visibility is "seen within the last half second" from the
 * blind-pursuit tracker; the roll's crouch uses the port's three crouch clocks
 * (stance switch, attention, tactical) for the original five. */
uint32_t rf_scene_npc_dodge[8]; /* sidesteps started, rolls started, sideways frames, walk-speed restores, no sidestep motion, sidestep already playing, last UID with no sidestep motion, last UID that sidestepped */
static uint8_t scene_npc_dodge_walk[RF_CAMPAIGN_ACTOR_SLOTS];
static void scene_npc_dodge_reset(void){memset(scene_npc_dodge_walk,0,sizeof(scene_npc_dodge_walk));memset(scene_npc_posture_moving,0,sizeof(scene_npc_posture_moving));memset(rf_scene_npc_dodge,0,sizeof(rf_scene_npc_dodge));}
static int scene_npc_dodge_speed(campaign_npc_body *o,uint32_t slot,int32_t mode)
{
    int status;
    if(o->movement.mode==mode)return RF_OK;
    status=rf_scene_npc_set_speed(o->registration.handle,mode);
    if(!status&&slot<RF_CAMPAIGN_ACTOR_SLOTS)scene_npc_dodge_walk[slot]=mode==0;
    return status;
}
/* 41fd2a: the combat posture restores run speed every frame unless a
 * sidestep holds walk speed, so an actor walking to an order speeds up as
 * soon as it is ready to fight. */
static int scene_npc_combat_run(uint32_t slot)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;int ready=0,eligible=0;int32_t action=o->view.action_520;
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||!o->registration.view||o->movement.mode!=0||
       scene_npc_dodge_walk[slot]||o->damage.effects.health<=0||(o->view.flags_810&0x401u)||
       (o->object_flags&0x4000u)||action==1||action==7||action==16)return RF_OK;
    if(rf_entity_combat_predicates(&campaign_entities,&o->view,NULL,0,&ready,&eligible)||!ready||!eligible)return RF_OK;
    return rf_scene_npc_set_speed(o->registration.handle,1);
}
/* Called once per moved frame for an actor on a combat repositioning route,
 * after its locomotion state was chosen. move is the horizontal unit step. */
static int scene_npc_dodge(uint32_t slot,const float move[3],uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;const float *r=o->body.state.orientation,*f=o->body.state.orientation+6;
    uint32_t cls;int ready=0,eligible=0,a=0,b=0,status;float side,ahead,length,goal=0;
    if(slot>=campaign_seeds.records.count||!campaign_seeds.items)return RF_OK;
    cls=campaign_seeds.items[slot].class_index;if(cls>=campaign_seeds.class_count)return RF_OK;
    if((campaign_seeds.classes[cls].physics.flags2&4u)||!o->navigation.retained.count)goto normal;
    if(rf_entity_combat_predicates(&campaign_entities,&o->view,NULL,0,&ready,&eligible)||!ready||!eligible)return RF_OK;
    length=sqrtf(move[0]*move[0]+move[1]*move[1]+move[2]*move[2]);
    if(!isfinite(length)||length<.1f)goto normal;
    ahead=move[0]*f[0]+move[1]*f[1]+move[2]*f[2];side=move[0]*r[0]+move[1]*r[1]+move[2]*r[2];
    if(!isfinite(ahead)||ahead>.5f||ahead< -.5f)goto normal;
    ++rf_scene_npc_dodge[2];
    for(uint32_t j=0;j<3;j++){float d=o->script_move.target[j]-o->eye_position[j];goal+=d*d;}
    if(o->selection.mapping.actions[19]>=0&&o->selection.mapping.actions[20]>=0&&
       goal>8.2f*8.2f&&o->blind.present&&frame-o->blind.last_seen<=30) {
        status=scene_npc_ready_action(slot,19,0,&a);if(status&&status!=RF_NOT_FOUND)return status;
        status=scene_npc_ready_action(slot,20,0,&b);if(status&&status!=RF_NOT_FOUND)return status;
        if(!a&&!b){
            status=scene_npc_dodge_speed(o,slot,1);if(status)return status;
            status=scene_npc_ready_action(slot,side>0?20:19,1,&a);if(status&&status!=RF_NOT_FOUND)return status;
            /* 41fc19..41fc6e: the roll ends crouched (7bc=1) with the stance,
             * attention and tactical clocks at 1200 ms. Only actors the crouch
             * owner already serves take the stance. */
            if((o->crouch.flags&SCENE_CROUCH_PRESENT)&&!o->unholster.stance_7bc){
                int32_t now=scene_patrol_now(frame);
                status=rf_timer_set(&o->crouch.switch_due,now,1200);
                if(!status)status=rf_timer_set(&o->crouch.attention_due,now,1200);
                if(!status)status=rf_timer_set(&o->tactical.phase_due,now,1200);
                if(status)return status;
                o->unholster.stance_7bc=1;
            }
            ++rf_scene_npc_dodge[1];return RF_OK;
        }
    }
    if(o->selection.mapping.actions[17]<0||o->selection.mapping.actions[18]<0){++rf_scene_npc_dodge[4];rf_scene_npc_dodge[6]=(uint32_t)campaign_seeds.records.items[slot].record.uid;goto normal;}
    status=scene_npc_dodge_speed(o,slot,0);if(status)return status;
    status=scene_npc_ready_action(slot,17,0,&a);if(status&&status!=RF_NOT_FOUND)return status;
    status=scene_npc_ready_action(slot,18,0,&b);if(status&&status!=RF_NOT_FOUND)return status;
    if(!a&&!b){
        status=scene_npc_ready_action(slot,side>0?18:17,1,&a);if(status&&status!=RF_NOT_FOUND)return status;
        ++rf_scene_npc_dodge[0];rf_scene_npc_dodge[7]=(uint32_t)campaign_seeds.records.items[slot].record.uid;
    } else ++rf_scene_npc_dodge[5];
    return RF_OK;
normal:
    /* 41fd2a: back to run speed, only undoing a walk speed this code set. */
    if(slot<RF_CAMPAIGN_ACTOR_SLOTS&&scene_npc_dodge_walk[slot]){
        scene_npc_dodge_walk[slot]=0;++rf_scene_npc_dodge[3];
        return rf_scene_npc_set_speed(o->registration.handle,1);
    }
    return RF_OK;
}
#endif
#ifndef RF_SCENE_NPC_IDLE_FIDGET_INCLUDED
#define RF_SCENE_NPC_IDLE_FIDGET_INCLUDED
/* Idle fidgets, 42a970 (called each frame by the Waiting handler 403880):
 * in mode 2 (Waiting) or 1, not crouched (810 0x400), not hidden (7c bit3):
 * the 30-60 s timer (entity+0x1370, 429770) is restarted while the actor
 * speaks (1400 voice playing), is not in the stand state (42a650(0): current
 * or next state 0), or a cutscene runs (45be80); 403880 also restarts it while
 * the actor's room is out of the player's view. When it expires it restarts
 * and, with the room in view (or 810 0x40000000), one of the authored
 * idle_1..idle_4 actions (0x1e..0x21) is played at random. The port keeps the
 * timer host-side in frames and arms it on first sight. */
uint32_t rf_scene_npc_idle[2]; /* fidgets played, timer restarts */
static uint32_t scene_npc_idle_due[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_npc_idle_random=0x2545f491u;
static void scene_npc_idle_reset(void){memset(scene_npc_idle_due,0,sizeof(scene_npc_idle_due));memset(rf_scene_npc_idle,0,sizeof(rf_scene_npc_idle));}
static uint32_t scene_npc_idle_next(uint32_t frame)
{
    scene_npc_idle_random=scene_npc_idle_random*1664525u+1013904223u;
    return frame+1800u+(scene_npc_idle_random>>16)%1800u;
}
static uint32_t scene_npc_idle_room_visible(const campaign_npc_body *o)
{
    uint32_t room=o->room.room;const rf_visibility *v=scene_hearing_view?&scene_hearing_view->state:NULL;
    if(!room||!v||!v->rooms||!v->count)return 1;
    return room-1<v->count&&v->rooms[room-1].visible;
}
static int scene_npc_idle_tick(uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;rf_entity_pose *pose;int32_t choices[4];uint32_t count=0;int active,status;
    if(slot>=RF_CAMPAIGN_ACTOR_SLOTS||slot>=campaign_poses.count||!o->registration.view||o->damage.effects.health<=0||
       (rf_scene_mp[0]&&slot<SCENE_MP_BOTS))return RF_OK;
    if((o->view.action_520!=2&&o->view.action_520!=1)||(o->view.flags_810&0x400u)||(o->object_flags&8u))return RF_OK;
    status=campaign_actor_pose(slot,&pose);if(status)return status;if(!pose)return RF_OK;
    if(!scene_npc_idle_due[slot]||scene_medic_speech_active(o)||o->script_animation.active||
       (pose->controller.current!=0&&pose->controller.next!=0)||campaign_cutscene_runtime.active||
       (!scene_npc_idle_room_visible(o)&&o->ai_mode.state_2b4!=1)){
        scene_npc_idle_due[slot]=scene_npc_idle_next(frame);++rf_scene_npc_idle[1];return RF_OK;
    }
    if((int32_t)(frame-scene_npc_idle_due[slot])<0)return RF_OK;
    scene_npc_idle_due[slot]=scene_npc_idle_next(frame);
    if(!scene_npc_idle_room_visible(o)&&!(o->view.flags_810&0x40000000u))return RF_OK;
    for(int32_t a=30;a<34;a++)if(o->selection.mapping.actions[a]>=0)choices[count++]=a;
    o->view.flags_810&=~0x40000000u;
    if(!count)return RF_OK;
    scene_npc_idle_random=scene_npc_idle_random*1664525u+1013904223u;
    status=scene_npc_ready_action(slot,choices[(scene_npc_idle_random>>16)%count],1,&active);
    if(status&&status!=RF_NOT_FOUND)return status;
    if(!status)++rf_scene_npc_idle[0];
    return RF_OK;
}
#endif
