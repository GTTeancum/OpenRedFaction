#ifndef RF_SCENE_NPC_CHECKPOINT_CAPTURE_INCLUDED
#define RF_SCENE_NPC_CHECKPOINT_CAPTURE_INCLUDED
#include "rf/npc_checkpoint.h"
#include "scene_blind_pursuit_checkpoint.inc"
#include "scene_pursuit_delay_checkpoint.inc"
#include "scene_tactical_checkpoint.inc"
#include "scene_pursuit_return_weapon_gate.inc"
#include "scene_pursuit_source.inc"
#include "scene_pursuit_return_tactical_join.inc"
#include "scene_pursuit_return_checkpoint.inc"
#include "scene_medic_flight_checkpoint.inc"
#include "scene_npc_pain_checkpoint.inc"
#include "scene_npc_speech_checkpoint.inc"
#include "scene_npc_reload_checkpoint.inc"
#include "scene_npc_drone_checkpoint.inc"
#include "scene_npc_airborne_checkpoint.inc"
#include "scene_guard_retreat_checkpoint.inc"
/* Include after campaign NPC/seed/pose/persistence declarations. Caller owns
 * stable scene state throughout both passes. Global projectile, shield, burn,
 * mover, event and pickup admission remains the composed caller's duty. */
/* Persistence canonicalizes ASCII names, while the loaded archive member may
 * retain authored capitalization. Compare bounded names without mutating either. */
static int scene_npc_checkpoint_level_equal(const char *a,const char *b)
{
    uint32_t i;
    for(i=0;i<64;i++){
        unsigned char x=(unsigned char)a[i],y=(unsigned char)b[i];
        if(x>='A'&&x<='Z')x=(unsigned char)(x+32);
        if(y>='A'&&y<='Z')y=(unsigned char)(y+32);
        if(x!=y)return 0;
        if(!x)return i!=0;
    }
    return 0;
}
#include "scene_robot_death_checkpoint_npc.inc"
uint32_t rf_scene_npc_checkpoint_reject_state[6]; /* UID, reason hash, part, value bits, status, frame */
/* Ordinary-save leniency. Set ONLY around the composed world save's NPC
 * section (scene_world_snapshot.inc). Load preflight, rollback capture and
 * initialization keep the strict contract. Under it, transient live combat
 * state that the restore cannot represent is dropped (NPC restored alert or
 * idle at its current position) instead of refusing the whole save. */
static uint32_t scene_npc_save_lenient;
static void scene_npc_checkpoint_save_scope(uint32_t on){scene_npc_save_lenient=!!on;}
/* Last NPC refusal: NPC UID (0 = not row-specific), source line in this
 * file, RF status, combat frame, running count. */
uint32_t rf_scene_npc_save_reject[5];
/* Lenient simplifications: events, last NPC UID, last source line, frame. */
uint32_t rf_scene_npc_save_relaxed[4];
static uint32_t scene_npc_reject_line;
static int scene_npc_save_reject_note(uint32_t index,uint32_t line,int status)
{
    if(!status)return status;
    rf_scene_npc_save_reject[0]=(index<campaign_npc_body_count&&campaign_seeds.records.items)?
        (uint32_t)campaign_seeds.records.items[index].record.uid:0;
    rf_scene_npc_save_reject[1]=line;rf_scene_npc_save_reject[2]=(uint32_t)status;
    rf_scene_npc_save_reject[3]=combat_frame;++rf_scene_npc_save_reject[4];
    return status;
}
static void scene_npc_save_relax_note(uint32_t index,uint32_t line)
{
    ++rf_scene_npc_save_relaxed[0];
    rf_scene_npc_save_relaxed[1]=(index<campaign_npc_body_count&&campaign_seeds.records.items)?
        (uint32_t)campaign_seeds.records.items[index].record.uid:0;
    rf_scene_npc_save_relaxed[2]=line;rf_scene_npc_save_relaxed[3]=combat_frame;
}
/* Bare row refusal with its source line for rf_scene_npc_save_reject. */
#define NPC_ROW_FAIL(code) do{scene_npc_reject_line=__LINE__;return (code);}while(0)
#define NPC_RELAXED() scene_npc_save_relax_note(index,__LINE__)
#include "scene_npc_checkpoint_velocity_observe.inc"
static int scene_npc_checkpoint_reject_at(uint32_t line,uint32_t index,const char *reason,uint32_t part,double value,int status)
{
    uint32_t hash=2166136261u,bits;float reduced=(float)value;
    scene_npc_reject_line=line;
    memset(rf_scene_npc_checkpoint_velocity_observation,0,sizeof(rf_scene_npc_checkpoint_velocity_observation));
    memset(rf_scene_npc_checkpoint_airborne_observation,0,sizeof(rf_scene_npc_checkpoint_airborne_observation));
    const unsigned char *text=(const unsigned char *)reason;
    while(*text){hash=(hash^*text++)*16777619u;}
    memcpy(&bits,&reduced,4);
    rf_scene_npc_checkpoint_reject_state[0]=(uint32_t)campaign_seeds.records.items[index].record.uid;
    rf_scene_npc_checkpoint_reject_state[1]=hash;
    rf_scene_npc_checkpoint_reject_state[2]=part;
    rf_scene_npc_checkpoint_reject_state[3]=bits;
    rf_scene_npc_checkpoint_reject_state[4]=(uint32_t)status;
    rf_scene_npc_checkpoint_reject_state[5]=combat_frame;
#ifndef RF_IMAGE_XBOX_NATIVE
    const char *enabled=getenv("RF_REPLAY_WORLD_CHECKPOINT_PROBE");
    if(enabled&&!strcmp(enabled,"1"))printf("WORLD_CHECKPOINT_NPC_ADMISSION uid%u reason%s part%u value%.9g status%d\n",
        (uint32_t)campaign_seeds.records.items[index].record.uid,reason,part,value,status);
#else
    (void)index;(void)reason;(void)part;(void)value;
#endif
    return status;
}
#define scene_npc_checkpoint_reject(index,reason,part,value,status) \
    scene_npc_checkpoint_reject_at(__LINE__,(index),(reason),(part),(value),(status))
/* Lenient fallback for the pursuit/tactical tail: all four absent is the
 * ordinary alert-NPC state every validator and restore join accepts. */
static void scene_npc_save_clear_pursuit(rf_npc_checkpoint_record *row)
{
    row->blind_profile=1;row->blind_present=0;row->blind_age=0;
    row->tactical_profile=1;memset(&row->tactical,0,sizeof(row->tactical));
    row->pursuit_delay_profile=1;memset(&row->pursuit_delay,0,sizeof(row->pursuit_delay));
    row->pursuit_return_profile=1;row->pursuit_return_phase=0;
}
static int scene_npc_checkpoint_controller_uid(uint32_t handle,uint32_t *uid)
{
    uint32_t i;
    if(!uid)return RF_RANGE;*uid=0;if(!handle)return RF_OK;
    for(i=0;i<campaign_group_registration.count;i++){
        const rf_group_registered_controller *c=campaign_group_registration.controllers+i;
        if(c->handle==handle){
            if(c->object_kind!=8||rf_object_registry_lookup(&campaign_registry,handle)!=c||
               !c->runtime||!c->runtime->source||!c->runtime->source->keys||
               !c->runtime->source->record.key_count)return RF_FORMAT;
            *uid=c->runtime->source->keys[0].uid;
            return *uid&&*uid!=UINT32_MAX?RF_OK:RF_FORMAT;
        }
    }
    return RF_FORMAT; /* Never omit a persistent NPC with a stale backlink. */
}
static int scene_npc_checkpoint_controller_handle(uint32_t uid,uint32_t *handle)
{
    uint32_t i;uint32_t found=0;
    if(!handle)return RF_RANGE;*handle=0;if(!uid)return RF_OK;
    for(i=0;i<campaign_group_registration.count;i++){
        const rf_group_registered_controller *c=campaign_group_registration.controllers+i;
        if(c->runtime&&c->runtime->source&&c->runtime->source->keys&&
           c->runtime->source->record.key_count&&c->runtime->source->keys[0].uid==uid){
            if(found||!c->handle||c->object_kind!=8||rf_object_registry_lookup(&campaign_registry,c->handle)!=c)return RF_FORMAT;
            *handle=c->handle;found=1;
        }
    }
    return found?RF_OK:RF_NOT_FOUND;
}
static int scene_npc_checkpoint_route_ordinal(const campaign_npc_body *o,
    const rf_entity_navigation_candidate *node,uint32_t *ordinal)
{
    uint32_t i;if(!o||!node||!ordinal)return RF_RANGE;
    if(node==&o->navigation.start){*ordinal=UINT32_MAX;return RF_OK;}
    if(node==&o->navigation.goal){*ordinal=UINT32_MAX-1;return RF_OK;}
    if(!campaign_navigation.references)return RF_RANGE;
    for(i=0;i<campaign_navigation.count;i++)if(campaign_navigation.references[i].candidate==node){*ordinal=i+1;return RF_OK;}
    return RF_NOT_FOUND;
}
static int scene_npc_checkpoint_look_binding(uint32_t uid,uint32_t handle,uint32_t target_uid,const float position[3])
{
    uint32_t i,j,found=0,linked;
    if(!uid||!position)return RF_FORMAT;
    for(i=0;i<campaign_events.count;i++){
        const rf_runtime_event *runtime=campaign_events.items+i;const rf_level_event *record;
        if(!runtime->authored||runtime->authored->record.uid!=uid)continue;
        if(++found!=1)return RF_FORMAT;record=&runtime->authored->record;
        /* Look_At, or a Goto that targets the player on arrival (407820). */
        if((strcmp(record->type,"Look_At")||record->words[0]!=target_uid)&&
           (strcmp(record->type,"Goto")||record->words[0]!=1||target_uid!=(uint32_t)-999))return RF_FORMAT;
        if(
           memcmp(record->position,position,12)||(record->link_count&&!runtime->links))return RF_FORMAT;
        linked=0;for(j=0;j<record->link_count;j++)if((runtime->links[j].kind==1||runtime->links[j].kind==2)&&
            runtime->links[j].value==handle)linked++;
        if(linked!=1)return RF_FORMAT;
    }
    return found==1?RF_OK:RF_NOT_FOUND;
}
static int scene_npc_checkpoint_single_binding(uint32_t uid,uint32_t handle,uint32_t mode)
{
    uint32_t i,j,found=0,linked;
    if(!uid||mode>2)return RF_FORMAT;
    for(i=0;i<campaign_events.count;i++){
        const rf_runtime_event *runtime=campaign_events.items+i;const rf_level_event *record;
        if(!runtime->authored||runtime->authored->record.uid!=uid)continue;
        if(++found!=1)return RF_FORMAT;record=&runtime->authored->record;
        if(mode==2?strcmp(record->type,"Fire_Weapon_No_Anim"):
           (strcmp(record->type,"Shoot_Once")||record->words[0]!=mode))return RF_FORMAT;
        if(record->link_count&&!runtime->links)return RF_FORMAT;
        linked=0;for(j=0;j<record->link_count;j++)if((runtime->links[j].kind==1||runtime->links[j].kind==2)&&
            runtime->links[j].value==handle)linked++;
        if(linked!=1)return RF_FORMAT;
    }
    return found==1?RF_OK:RF_NOT_FOUND;
}
static int scene_npc_checkpoint_shoot_binding(uint32_t uid,uint32_t handle,const float point[3])
{
    uint32_t i,j,found=0,linked;
    if(!uid||!point)return RF_FORMAT;
    for(i=0;i<campaign_events.count;i++){
        const rf_runtime_event *runtime=campaign_events.items+i;const rf_level_event *record;
        if(!runtime->authored||runtime->authored->record.uid!=uid)continue;
        if(++found!=1)return RF_FORMAT;record=&runtime->authored->record;
        if(!strcmp(record->type,"Attack")) { /* scene_prop_attack.inc */
            float prop[3];uint32_t alive,owner=0;
            for(j=0;j<campaign_npc_body_count;j++)if((uint32_t)campaign_seeds.records.items[j].record.uid==record->words[0]&&
                campaign_npc_bodies[j].registration.handle==handle)owner=1;
            if(!owner||scene_prop_attack_target(uid,prop,&alive)!=RF_OK||memcmp(prop,point,12))return RF_FORMAT;
            continue;
        }
        if(strcmp(record->type,"Shoot_At")||memcmp(record->position,point,12)||
           (record->link_count&&!runtime->links))return RF_FORMAT;
        linked=0;for(j=0;j<record->link_count;j++)if((runtime->links[j].kind==1||runtime->links[j].kind==2)&&
            runtime->links[j].value==handle)linked++;
        if(linked!=1)return RF_FORMAT;
    }
    return found==1?RF_OK:RF_NOT_FOUND;
}
static int scene_npc_checkpoint_living_npc_uid(uint32_t handle,uint32_t *uid)
{
    if(!uid||!handle)return RF_RANGE;
    for(uint32_t i=0;i<campaign_npc_body_count;i++){
        const campaign_npc_body *target=campaign_npc_bodies+i;
        uint32_t candidate=(uint32_t)campaign_seeds.records.items[i].record.uid;
        if(target->registration.view&&target->registration.handle==handle&&
           target->damage.effects.health>0&&target->persistence_registered&&
           rf_object_registry_lookup(&campaign_registry,handle)==&target->registration&&
           candidate&&candidate!=UINT32_MAX){*uid=candidate;return RF_OK;}
    }
    return RF_NOT_FOUND;
}
static int scene_npc_checkpoint_attack_target_uid(uint32_t handle,uint32_t *uid)
{
    uint32_t i;int status;
    if(!uid||!handle)return RF_RANGE;
    if(handle==campaign_player_object.handle){*uid=0;return RF_OK;}
    if(campaign_authored_vehicle_uid && handle==campaign_authored_vehicle_handle){
        *uid=(uint32_t)campaign_authored_vehicle_uid;return RF_OK;}
    for(i=0;i<campaign_passive_vehicle_count;i++){
        const scene_passive_vehicle *target=campaign_passive_vehicles+i;
        if(target->handle==handle&&!target->damage.destroyed&&
           target->damage.state.effects.health>0&&
           rf_object_registry_lookup(&campaign_registry,handle)==target){
            *uid=target->uid;return RF_OK;
        }
    }
    status=scene_npc_checkpoint_living_npc_uid(handle,uid);if(status!=RF_NOT_FOUND)return status;
    return scene_turret_attack_checkpoint_uid(handle,uid);
}
/* Lenient idle fallback is legal only where restore needs no saved clip:
 * no speech residual, no script clip, no noise investigation (ai_mode6
 * requires animation), and not a corpse or retired actor. */
#define SCENE_NPC_SAVE_IDLE_OK() (!o->speech_motion_mask&&!o->script_animation.active&&     o->ai_mode.action_280!=6&&!terminal_dead&&!key->retired)
static int scene_npc_checkpoint_row_profile(uint32_t index,int32_t now,rf_npc_checkpoint_record *row,uint32_t initializing,uint32_t burning_profile,uint32_t restoring)
{
    const campaign_npc_body *o=campaign_npc_bodies+index;
    const rf_campaign_object_record *key;const rf_entity_pose *pose=NULL;
    uint32_t i,slot=o->persistence_slot,controller_uid=0,terminal_dead=0,attack_target_uid=0,attack_target_mode=2,support_uid=0,seated=0,mover_support=0;int pending,status;
    rf_npc_checkpoint_flight flight={0};rf_npc_checkpoint_airborne airborne={0};
    rf_npc_checkpoint_guard_retreat guard={0};rf_npc_checkpoint_alarm alarm={0};
    scene_npc_airborne_failure airborne_failure={0};
    rf_level_waypoint_path authored_path={0};uint32_t authored_mode=0;rf_npc_checkpoint_pain pain={0};rf_campaign_actor_route route={0};uint32_t pain_residual_profile=0;
    uint32_t reload_span=0,reload_frame=combat_frame==UINT32_MAX?0:combat_frame;
    /* Save-only leniency (see scene_npc_save_lenient). Effective combat and
     * reload owners below replace the live fields wherever the row or its
     * restore-side animation ownership is derived from them. */
    uint32_t lenient=scene_npc_save_lenient&&!restoring&&!initializing;
    uint32_t drop_animation=0,combat_dropped=0,reload_dropped=0,crouch_dropped=0,eff_mode=0,reload_pending=0;
    int32_t deadlines[5]={o->pain.ai_timer,o->pain.animation_lock,o->pain.cooldown,
        o->unholster.deadline_518,o->death.deadline_4b8};
    /* Pending clipless deaths have a mandatory RFAP owner and no executable
     * body/animation continuation. Preserve terminal vitals, drops and history. */
    if(o->speech_motion_mask&&(!o->registration.view||o->robot_death.state==1))
        return scene_npc_checkpoint_reject(index,"speech_identity",0,o->speech_motion_mask,RF_FORMAT);
    if(o->robot_death.state==1)return scene_robot_death_checkpoint_npc_row(index,row);
    status=scene_noise_live(index);if(status)return scene_npc_checkpoint_reject(index,"noise_owner",0,o->ai_mode.action_280,status);
    if(o->guard_retreat_fault)return scene_npc_checkpoint_reject(index,"guard_transition_fault",0,1,RF_FORMAT);
    status=scene_alarm_runner_capture(index,&alarm);
    if(status)return scene_npc_checkpoint_reject(index,"alarm_runner",0,o->alarm.phase,status);
    status=scene_guard_retreat_checkpoint_capture(index,o,now,reload_frame,&guard);
    if(status)return scene_npc_checkpoint_reject(index,"guard_retreat",0,o->flight.qualified,status);
    status=scene_npc_reload_live(index,reload_frame,&reload_span);
    /* Lenient: an unbound/mid-transition NPC reload is dropped; the NPC keeps
     * its current magazine and simply reloads again after the load. */
    if(status&&status!=RF_IO&&lenient&&o->combat_reload_pending){reload_dropped=1;reload_span=0;status=RF_OK;NPC_RELAXED();}
    if(status)return scene_npc_checkpoint_reject(index,"reload_owner",0,o->combat_reload_pending,status);
    reload_pending=o->combat_reload_pending&&!reload_dropped;
    if(!o->persistence_registered){NPC_ROW_FAIL(o->registration.view?RF_FORMAT:RF_NOT_FOUND);}
    if(slot>=rf_scene_defeated_actors.count||slot>=RF_CAMPAIGN_ACTOR_SLOTS)NPC_ROW_FAIL(RF_FORMAT);
    key=rf_scene_defeated_actors.items+slot;
    if(o->death_item_fault&&!restoring)return scene_npc_checkpoint_reject(index,"configured_item_fault",0,o->death_item_fault,RF_FORMAT);
    status=scene_death_item_owner_admit(o,rf_scene_defeated_actors.item_drops+slot);
    if(status)return scene_npc_checkpoint_reject(index,"configured_item",0,slot,status);
    if(key->level>=rf_scene_defeated_actors.level_count||key->level>=RF_CAMPAIGN_PICKUP_LEVELS||
       !scene_npc_checkpoint_level_equal(rf_scene_defeated_actors.levels[key->level],campaign_current_level)||
       key->uid!=(uint32_t)campaign_seeds.records.items[index].record.uid||
       campaign_seeds.items[index].class_index>=campaign_seeds.class_count)NPC_ROW_FAIL(RF_FORMAT);
    if(!o->registration.view&&!key->retired)NPC_ROW_FAIL(RF_FORMAT);
    if(!campaign_npc_ai_suppression_consistent(o))
        return scene_npc_checkpoint_reject(index,"ai_suppression_mirrors",0,o->ai_mode.flags_530,RF_FORMAT);
    if(o->registration.view&&(o->registration.view!=&o->view||
       rf_object_registry_lookup(&campaign_registry,o->registration.handle)!=&o->registration||
       rf_entity_lookup(&campaign_entities,(int32_t)o->registration.handle)!=&o->view))NPC_ROW_FAIL(RF_FORMAT);
    if(o->registration.view&&o->damage.effects.health<=0&&!key->retired){
        if(index>=campaign_poses.count||!campaign_poses.items)NPC_ROW_FAIL(RF_FORMAT);
        /* Owned corpses transferred the original array pose at death. */
        pose=(index<campaign_model_owner_count && campaign_model_owners &&
              campaign_model_owners[index].owned)?campaign_model_owners[index].pose:campaign_poses.items+index;
        if(!pose)NPC_ROW_FAIL(RF_FORMAT);
        status=scene_corpse_checkpoint_death_capture(index,pose);
        if(status)return scene_npc_checkpoint_reject(index,"death_unsettled",0,o->death.action_824,status);
        terminal_dead=1;
    }
    status=scene_medic_flight_checkpoint_capture(o,now,&flight);
    if(status)return scene_npc_checkpoint_reject(index,"medic_flight",0,slot,status);
    status=scene_actor_route_capture(o,restoring?2:0,&route);
    if(status)return scene_npc_checkpoint_reject(index,"actor_route",0,o->script_move.origin,status);
    /* Live routes require a separate continuation record. Terminal corpses
     * cannot travel, so their leftover route and steering state is discardable. */
#define NPC_CAPTURE_ZERO(field) do{if(o->field)return scene_npc_checkpoint_reject(index,#field,0,(double)o->field,RF_RANGE);}while(0)
    if(!terminal_dead){
        if(o->script_once.count>16)return scene_npc_checkpoint_reject(index,"single_count",0,o->script_once.count,RF_RANGE);
        if(o->script_move.active){
            if(alarm.present)status=RF_OK;
            else if(o->script_move.origin==SCENE_MOVE_ORIGIN_ACTOR_DEFAULT)
                status=scene_patrol_binding(index,&authored_path,&authored_mode);
            else status=scene_npc_checkpoint_move_binding(o->script_move.event,o->registration.handle,
                o->script_move.follow,&authored_path,&authored_mode);
            if(status)return scene_npc_checkpoint_reject(index,"move_binding",0,o->script_move.event,status);
            if(o->script_move.path.count!=authored_path.count||o->script_move.path_mode!=authored_mode||
               (authored_path.count&&(!o->script_move.path.indices||
                memcmp(o->script_move.path.indices,authored_path.indices,authored_path.count*4))))
                return scene_npc_checkpoint_reject(index,"move_path",0,o->script_move.path.count,RF_FORMAT);
            NPC_CAPTURE_ZERO(script_move.stop);
        }else if(lenient){
            /* Leftover steering/path scratch without an active move is not
             * serialized; restore clears navigation and script_move. */
            if((!(route.flags&2)&&o->script_move.path.count)||o->navigation.retained.count)NPC_RELAXED();
        }else{if(!(route.flags&2)){NPC_CAPTURE_ZERO(script_move.path.count);}NPC_CAPTURE_ZERO(navigation.retained.count);}
    }
    if(!terminal_dead&&!o->script_animation.active&&o->script_animation.freeze&&
       !(o->script_move.active&&index<campaign_poses.count&&campaign_poses.items&&
         !campaign_poses.items[index].playback.completion.frozen))
        return scene_npc_checkpoint_reject(index,"inactive_script_freeze",0,o->script_animation.freeze,RF_RANGE);
    seated=scene_npc_seat_checkpoint_actor(o->registration.handle);
    if(o->view.linked_handle!=-1&&!seated)return scene_npc_checkpoint_reject(index,"linked_handle",0,o->view.linked_handle,RF_RANGE);
    if(o->ai_mode.action_280==13&&!seated)return scene_npc_checkpoint_reject(index,"seat_mode_without_owner",0,13,RF_RANGE);
    NPC_CAPTURE_ZERO(view.occupant_count);
    if(o->attachment_75c!=-1)return scene_npc_checkpoint_reject(index,"attachment_75c",0,o->attachment_75c,RF_RANGE);
    status=scene_npc_checkpoint_controller_uid(o->controller_handle,&controller_uid);
    if(status)return scene_npc_checkpoint_reject(index,"controller_handle",0,o->controller_handle,status);
    if(o->combat_alert>1||(key->retired&&o->combat_alert))
        return scene_npc_checkpoint_reject(index,"combat_alert",0,o->combat_alert,RF_RANGE);
    /* Unalerted combat timers are not serialized; restore derives them. */
    if(!terminal_dead&&!o->combat_alert&&(o->combat_due||o->combat_navigation_due)){
        if(!lenient)return scene_npc_checkpoint_reject(index,"combat_alert",0,o->combat_alert,RF_RANGE);
        NPC_RELAXED();
    }
    if(!terminal_dead&&o->combat_scripted==3&&o->script_shoot.active){
        if(o->script_shoot.active!=1||o->combat_alert!=1||o->combat_target||o->script_move.active||
           o->combat_burst_remaining>256||o->combat_reload_weapon< -1||o->combat_reload_weapon>=64)
            return scene_npc_checkpoint_reject(index,"shoot_state",0,o->combat_scripted,RF_FORMAT);
        status=scene_npc_checkpoint_shoot_binding(o->script_shoot.event,o->registration.handle,o->script_shoot.point);
        if(status)return scene_npc_checkpoint_reject(index,"shoot_binding",0,o->script_shoot.event,status);
    }else if(!terminal_dead&&o->combat_scripted==1){
        /* A generated AutoHead has no authored UID; RFNC11 retains its
         * authored base UID and resolves the dependent role on fresh load. */
        status=scene_turret_generated_attack_key(o->combat_target,&attack_target_uid);
        if(!status)attack_target_mode=3;
        else if(status==RF_NOT_FOUND)
            status=scene_npc_checkpoint_attack_target_uid(o->combat_target,&attack_target_uid);
        if(status||o->combat_alert!=1||o->script_shoot.active||
           (o->script_move.active&&o->script_move.follow!=2)||
           o->combat_burst_remaining>256||o->combat_reload_weapon< -1||o->combat_reload_weapon>=64){
            /* Lenient: target died/vanished or the attack is mid-transition.
             * Save the NPC alert without a typed target; restore aims it at
             * the player and its AI re-acquires normally. */
            if(!lenient||status==RF_IO)
                return scene_npc_checkpoint_reject(index,"attack_state",0,o->combat_target,RF_FORMAT);
            combat_dropped=1;attack_target_uid=0;attack_target_mode=2;status=RF_OK;NPC_RELAXED();
        }
    }else if(!terminal_dead&&o->combat_scripted==2){
        /* RFNC12 distinguishes acquired/retaliatory NPC combat from authored
         * Attack. This slice admits only a real authored living NPC target. */
        status=scene_npc_checkpoint_living_npc_uid(o->combat_target,&attack_target_uid);
        if(status||o->combat_target==o->registration.handle||o->combat_alert!=1||o->script_shoot.active||
           (o->script_move.active&&o->script_move.follow!=2)||
           o->combat_burst_remaining>256||o->combat_reload_weapon< -1||o->combat_reload_weapon>=64){
            if(!lenient||status==RF_IO)
                return scene_npc_checkpoint_reject(index,"reactive_state",0,o->combat_target,status?status:RF_FORMAT);
            combat_dropped=1;attack_target_uid=0;status=RF_OK;NPC_RELAXED();
        }else attack_target_mode=4;
    }else{
        /* A fully admitted terminal corpse may retain the inert mode2
         * reactive marker. Its death continuation below already emits no
         * combat payload; restore clears target/burst/deadlines. Keep other
         * markers and every live reactive-owner check strict. */
        if(!(terminal_dead&&o->combat_scripted==2))NPC_CAPTURE_ZERO(combat_scripted);
        NPC_CAPTURE_ZERO(script_shoot.active);
    }
    if(!terminal_dead){
        if(o->script_look.active){
            status=scene_npc_checkpoint_look_binding(o->script_look.event,o->registration.handle,
                o->script_look.target_uid,o->script_look.position);
            if(status)return scene_npc_checkpoint_reject(index,"look_binding",0,o->script_look.event,status);
        }
    }
    eff_mode=combat_dropped?0u:o->combat_scripted;
    /* Lenient: a stray target handle or burst/reload countdown with no
     * serialized owner is dropped (restore derives target/burst/timers). */
    if(o->combat_target&&!(terminal_dead||(o->combat_alert&&
        (o->combat_target==campaign_player_object.handle||o->combat_scripted==1||o->combat_scripted==2)))){
        if(!lenient)return scene_npc_checkpoint_reject(index,"combat_target",0,o->combat_target,RF_RANGE);
        NPC_RELAXED();
    }
    if(!guard.present&&eff_mode!=3&&eff_mode!=1&&eff_mode!=2){
        if(lenient){if(o->combat_burst_remaining||(!reload_pending&&o->combat_reload_due))NPC_RELAXED();}
        else {NPC_CAPTURE_ZERO(combat_burst_remaining);if(!o->combat_reload_pending){NPC_CAPTURE_ZERO(combat_reload_due);}}
    }
    if(o->damage.effects.burn && (!burning_profile || scene_burning_checkpoint_owner_admit(index)))
        return scene_npc_checkpoint_reject(index,"damage.effects.burn",0,o->damage.effects.burn,RF_RANGE);
#undef NPC_CAPTURE_ZERO
    for(i=0;i<64;i++)if(o->firing.active[i])return scene_npc_checkpoint_reject(index,"firing.active",i,o->firing.active[i],RF_RANGE);
    if(o->registration.view){
        if(index>=campaign_poses.count||!campaign_poses.items)NPC_ROW_FAIL(RF_FORMAT);
        /* Owned corpses transferred the original array pose at death. */
        pose=(index<campaign_model_owner_count && campaign_model_owners &&
              campaign_model_owners[index].owned)?campaign_model_owners[index].pose:campaign_poses.items+index;
        if(!pose)NPC_ROW_FAIL(RF_FORMAT);
        status=scene_npc_pain_checkpoint_capture(index,o,pose,now,&pain);
        /* Lenient: an unrepresentable flinch is dropped (pain absent restores
         * expired timers); its clip then falls to the idle fallback below. */
        if(status&&status!=RF_IO&&lenient&&!terminal_dead){memset(&pain,0,sizeof(pain));status=RF_OK;NPC_RELAXED();}
        if(status)return scene_npc_checkpoint_reject(index,"pain_owner",0,o->pain.selected_action,status);
        if(pain.present&&pain.action>=24)pain_residual_profile=1;
        for(i=0;i<5;i++){status=rf_timer_pending(deadlines[i],now,&pending);
            /* Lenient: pain/unholster timers without a saved owner restore as
             * expired. The death deadline (i==4) stays strict. */
            if(!status&&pending&&lenient&&i<4&&!terminal_dead&&!(i<3&&(pain.present||(burning_profile&&o->damage.effects.burn)))){NPC_RELAXED();continue;}
            if(status||(pending&&!(i<3&&(pain.present||(burning_profile&&o->damage.effects.burn)))))
                return scene_npc_checkpoint_reject(index,"deadline",i,deadlines[i],status?status:RF_RANGE);}
        if(pose->playback.completion.active.count>16)return scene_npc_checkpoint_reject(index,"motion_count",0,pose->playback.completion.active.count,RF_RANGE);
        if(!initializing&&!pose->playback.completion.active.count&&!o->script_animation.active&&
           (pose->controller.override_enabled||pose->controller.duration!=0||pose->controller.current>0||pose->controller.next>0)){
            /* No playback means animation_present=0; restore zeroes the controller. */
            if(!lenient)return scene_npc_checkpoint_reject(index,"controller_without_playback",0,pose->controller.current,RF_RANGE);
            NPC_RELAXED();
        }
        if(pose->playback.completion.frozen&&!o->script_animation.active&&!terminal_dead){
            if(!lenient||!SCENE_NPC_SAVE_IDLE_OK())return scene_npc_checkpoint_reject(index,"motion_frozen",0,pose->playback.completion.frozen,RF_RANGE);
            drop_animation=1;NPC_RELAXED();
        }

        if(!scene_npc_speech_checkpoint_mask(index,&o->selection,&pose->playback,
            NULL,o->object_flags,o->speech_motion_mask))
            return scene_npc_checkpoint_reject(index,"speech_owner",0,o->speech_motion_mask,RF_FORMAT);

        /* A resident looping clip can be restored from its serialized playback
         * even when it is not one of this NPC's controller state mappings.
         * One-shots still need their saved gameplay owner, except the exact
         * independently restorable residual fire/reload presentation below. */
        for(i=0;i<pose->playback.completion.active.count;i++){
            int32_t motion=pose->playback.completion.active.slots[i].motion;
            /* Structural/resource faults stay strict in every mode. */
            if(key->retired||motion<0||
               !campaign_playback_resources.models||pose->skeleton>=campaign_playback_resources.model_count||
               (uint32_t)motion>=campaign_playback_resources.models[pose->skeleton].count||
               !campaign_playback_resources.models[pose->skeleton].resources||
               (terminal_dead&&campaign_playback_resources.models[pose->skeleton].resources[motion].looping))
                return scene_npc_checkpoint_reject(index,"motion_not_idle_loop",(uint32_t)o->selection.mapping.states[0],motion,RF_RANGE);
            /* Ownership mirrors restore's unowned-clip test, using the effective
             * (possibly dropped) combat/reload owners so capture is never looser. */
            if(!initializing&&!o->script_animation.active&&!terminal_dead&&
                !(restoring&&scene_medic_capture_transient(o,motion))&&
                !campaign_playback_resources.models[pose->skeleton].resources[motion].looping&&
                !scene_npc_pain_checkpoint_clip(&pain,&o->selection,motion)&&
                !scene_npc_speech_checkpoint_residual(index,&o->selection,&pose->playback,
                    NULL,o->object_flags,o->speech_motion_mask,motion)&&
                !(burning_profile&&o->damage.effects.burn&&o->pain.selected_action>=0&&o->pain.selected_action<45&&
                  motion==o->selection.mapping.actions[o->pain.selected_action])&&
                !(!reload_pending&&(o->combat_alert==1||eff_mode==3||eff_mode==1||eff_mode==2)&&
                  (motion==o->selection.mapping.actions[2]||
                   motion==o->selection.mapping.actions[39]||
                   scene_crouch_action4(index,!!(o->crouch.flags&SCENE_CROUCH_PRESENT),&o->selection,motion)))&&
                !((reload_pending||(o->combat_alert==0&&eff_mode==0&&(reload_dropped?0u:o->combat_reload_due)==0))&&
                  !key->retired&&isfinite(o->damage.effects.health)&&o->damage.effects.health>0&&
                  !(o->view.flags_810&1u)&&!(o->object_flags&2u)&&
                  scene_npc_checkpoint_residual_weapon_clip(index,campaign_seeds.items[index].class_index,
                    o->view.weapons[0],&o->inventory,&o->selection,&pose->playback,motion,1,!!(o->crouch.flags&SCENE_CROUCH_PRESENT)))&&
                !((pain.present||(burning_profile&&o->damage.effects.burn))&&
                  scene_npc_pain_checkpoint_capture_residual(index,campaign_seeds.items[index].class_index,
                    o->view.weapons[0],&o->selection,&pose->playback,motion,&pain_residual_profile))){
                /* Lenient: an unowned one-shot (attack, flinch, reload, gesture)
                 * is not saved; the row carries no animation and restore poses
                 * the NPC in its class idle loop at the saved position. */
                if(!lenient||!SCENE_NPC_SAVE_IDLE_OK())
                    return scene_npc_checkpoint_reject(index,"motion_not_idle_loop",(uint32_t)o->selection.mapping.states[0],motion,RF_RANGE);
                drop_animation=1;
            }
        }
        if(drop_animation)NPC_RELAXED();
        /* rf_entity_body_open deliberately supports an empty authored sphere
         * set (Cutter/fish): it still owns a body and installs an identity tensor.
         * Capture its real pose, never invent a collision sphere or body. */
        if(!o->body.allocated_bytes)return scene_npc_checkpoint_reject(index,"body_missing",0,0,RF_RANGE);
        if(o->body.spheres.count>8||(o->body.spheres.count&&!o->body.spheres.items)||
           (!o->body.spheres.count&&o->body.spheres.items))
            return scene_npc_checkpoint_reject(index,"body_sphere_storage",0,o->body.spheres.count,RF_FORMAT);
        if(o->support.handle){
            for(i=0;i<campaign_passive_vehicle_count;i++){
                const scene_passive_vehicle *host=campaign_passive_vehicles+i;
                if(host->handle!=o->support.handle)continue;
                if(!terminal_dead&&(host->attached||scene_secondary_vehicle_supports(host->handle))&&!host->damage.destroyed&&
                   host->damage.state.effects.health>0&&o->support.material>=0&&
                   !(o->body.state.flags&1u)&&
                   rf_object_registry_lookup(&campaign_registry,host->handle)==host)support_uid=host->uid;
                break;
            }
            /* Standing on a moving platform (L11S1 scientist 9525 on the vehicle
             * lift): the platform is restored where it was, so the saved
             * position stands and the first physics step finds it again. */
            /* Fresh boots too (L15S4 9551 starts on the service lift). */
            if(!support_uid&&(lenient||initializing)){
                for(i=0;i<campaign_movers.count;i++)
                    if(campaign_movers.views&&campaign_movers.views[i].object_id==o->support.handle)break;
                if(i<campaign_movers.count)mover_support=1;
            }
            /* Stays strict even when lenient: a static placement on a vehicle
             * deck may not fit at load. The save request's settle wait
             * (scene_npc_checkpoint_save_probe) waits this state out. */
            if(mover_support)NPC_RELAXED();
            else if(!support_uid)return scene_npc_checkpoint_reject(index,"support_owner",0,o->support.handle,RF_NOT_FOUND);
        }
        status=scene_npc_airborne_checkpoint_capture(index,o,&airborne,&airborne_failure);
        /* A fresh boot may hold an actor placed just above the floor and
         * slightly turned out of true (L13S1 guard 8203). Its pose is about to
         * be replaced by the saved one. */
        if(status&&initializing){memset(&airborne,0,sizeof(airborne));status=RF_OK;}
        /* Stays strict even when lenient: a mid-air NPC without its airborne
         * record would fail the standing fit at load. Falls are short; the
         * settle wait (scene_npc_checkpoint_save_probe) waits them out. */
        if(status){
            int rejected=scene_npc_checkpoint_reject(index,"ordinary_airborne",0,o->body.state.flags,status);
            uint32_t *w=rf_scene_npc_checkpoint_airborne_observation;
            w[1]=16;w[2]=1;memcpy(w+3,rf_scene_npc_checkpoint_reject_state,24);w[9]=index;
            w[10]=airborne_failure.site;w[11]=airborne_failure.part;w[12]=airborne_failure.kind;
            w[13]=airborne_failure.actual;w[14]=airborne_failure.expected;w[15]=o->body.state.flags;
            w[0]=1; /* Publish format last after the exact current rejection join. */
            return rejected;
        }
        for(i=0;i<3;i++){
            /* Velocity is never serialized (restore zeroes it). Lenient keeps
             * only the non-finite guard. */
            if(lenient&&!airborne.present&&isfinite(o->body.state.velocity[i])){
                if(fabsf(o->body.state.velocity[i])>.001f)NPC_RELAXED();
            }else if(!airborne.present&&(!isfinite(o->body.state.velocity[i])||fabsf(o->body.state.velocity[i])>.001f)){
                int rejected=scene_npc_checkpoint_reject(index,"velocity",i,o->body.state.velocity[i],RF_RANGE);
                scene_npc_checkpoint_velocity_observe(index,terminal_dead);return rejected;
            }
#define NPC_CAPTURE_AXIS(field) do{if(o->field[i]!=0)return scene_npc_checkpoint_reject(index,#field,i,o->field[i],RF_RANGE);}while(0)
            if(!flight.present&&!guard.present&&!alarm.present&&!lenient)NPC_CAPTURE_AXIS(command_714);
            if(!isfinite(o->support_velocity[i])||fabsf(o->support_velocity[i])>10000.f||
               (!lenient&&!support_uid&&!airborne.present&&o->support_velocity[i]!=0))
                return scene_npc_checkpoint_reject(index,"support_velocity",i,o->support_velocity[i],RF_RANGE);
#undef NPC_CAPTURE_AXIS
        }
        if(o->script_animation.active){
            int32_t motion=o->script_animation.motion;const rf_entity_playback_model *model;
            if(o->script_animation.active!=1||o->script_animation.loop>1||o->script_animation.freeze>1||motion<0||
               !campaign_playback_resources.models||pose->skeleton>=campaign_playback_resources.model_count)NPC_ROW_FAIL(RF_FORMAT);
            model=campaign_playback_resources.models+pose->skeleton;
            if(!model->resources||(uint32_t)motion>=model->count||model->resources[motion].looping!=o->script_animation.loop)NPC_ROW_FAIL(RF_FORMAT);
        }
    }
    /* RFNS reconstructs the full admitted host/tag basis, not yaw alone. */
    for(i=0;i<3;i+=2)if(o->look.body_angles[i]!=0&&!seated&&
        !(i==0&&!terminal_dead&&scene_npc_drone_checkpoint_ordinary(index,o))){
        /* Lenient: transient body lean is dropped; restore uses yaw only.
         * A fresh boot may hold an actor authored tilted (L9S2 fish 5795). */
        if((lenient||initializing)&&!terminal_dead&&isfinite(o->look.body_angles[i])){NPC_RELAXED();continue;}
        return scene_npc_checkpoint_reject(index,"body_pitch_roll",i,o->look.body_angles[i],RF_RANGE);
    }
    memset(row,0,sizeof(*row));row->alarm=alarm;row->guard_retreat=guard;row->airborne=airborne;row->flight=flight;row->route=route;row->uid=key->uid;row->class_id=campaign_seeds.items[index].class_index;
    if(reload_pending){
        row->reload_present=1;row->reload_weapon=(uint32_t)o->combat_reload_weapon;
        row->reload_remaining=o->combat_reload_due>reload_frame?o->combat_reload_due-reload_frame:0;
    }
    row->speech_motion_mask=o->speech_motion_mask;
    row->pain=pain;row->pain_residual_profile=pain_residual_profile;row->ai_suppressed=campaign_npc_ai_suppressed(o);
    status=scene_medic_state_capture(o,&row->medic);
    if(status)return scene_npc_checkpoint_reject(index,"medic_state",0,slot,status);
    if(!terminal_dead&&!key->retired)
        row->holster=((o->view.flags_810&0x800u)?1u:0u)|((o->view.flags_7d0&0x200u)?2u:0u);
    row->support_uid=support_uid;if(support_uid)memcpy(row->support_velocity,o->support_velocity,12);
    row->retired=key->retired;row->flags=o->object_flags&0x4004u;row->affiliation=o->damage.effects.affiliation;
    row->health=o->damage.effects.health;row->armor=o->damage.effects.armor;
    memcpy(row->position,o->registration.view?o->body.state.position:o->published,12);
    row->yaw=o->look.body_angles[1];memcpy(row->eye_angles,o->look.angles.angles_87c,12);
    row->primary=o->view.weapons[0];row->secondary=o->view.weapons[1];
    row->item_drop=rf_scene_defeated_actors.item_drops[slot];
    row->drop=rf_scene_defeated_actors.drops[slot];row->inventory=o->inventory;row->ai_mode=o->ai_mode.action_280;
    if(!terminal_dead&&!key->retired){
        uint32_t frame=combat_frame==UINT32_MAX?0:combat_frame;
        for(i=0;i<o->script_once.count;i++){
            const campaign_single_fire_request *request=o->script_once.requests+i;rf_npc_checkpoint_shot *shot;
            if(request->expires<frame)continue; /* Already expired requests cannot fire again. */
            if(request->expires-frame>120){
                if(lenient){NPC_RELAXED();continue;} /* Shot dropped. */
                return scene_npc_checkpoint_reject(index,"single_lifetime",i,request->expires,RF_RANGE);}
            status=scene_npc_checkpoint_single_binding(request->event,o->registration.handle,request->mode);
            if(status&&status!=RF_IO&&lenient){NPC_RELAXED();continue;}
            if(status)return scene_npc_checkpoint_reject(index,"single_binding",i,request->event,status);
            shot=row->shots+row->shot_count++;shot->event=request->event;
            shot->remaining=request->expires-frame;shot->mode=request->mode;memcpy(shot->point,request->point,12);
        }
        if(row->shot_count)row->shot_rng=campaign_enemy_spread_random.value;
    }
    if(o->capek_shield_broken>1 || (o->capek_shield_broken &&
       (!scene_capek_shield_movement_owner(o) || (!terminal_dead&&!key->retired&&
        (o->damage.effects.armor!=0 || !scene_capek_broken_movement_slot(o->movement_slot))))))
        return scene_npc_checkpoint_reject(index,"capek_shield_broken",0,o->capek_shield_broken,RF_FORMAT);
    row->capek_shield_broken=o->capek_shield_broken;
    row->shield_disabled=!!(o->damage.effects.flags_814&0x20u);
    row->controller_uid=controller_uid;
    row->combat_alert=terminal_dead?0:o->combat_alert;
    row->dead_pose=terminal_dead;
    status=scene_crouch_capture(index,now,reload_frame,row);
    /* Lenient: a crouch mid-transition saves standing. Its clip ownership was
     * admitted under the live crouch flag, so drop the animation as well. */
    if(status&&status!=RF_IO&&lenient&&!terminal_dead&&!key->retired&&
       (!(o->registration.view&&pose&&pose->playback.completion.active.count)||SCENE_NPC_SAVE_IDLE_OK())){
        row->crouch_profile=1;memset(&row->crouch,0,sizeof(row->crouch));crouch_dropped=1;status=RF_OK;NPC_RELAXED();
    }
    if(status)return scene_npc_checkpoint_reject(index,"crouch",0,o->crouch.flags,status);
    if(!terminal_dead&&!key->retired){
        if(o->movement_slot>=16||o->movement.mode<0||o->movement.mode>2||
           o->movement_orientation!=campaign_identity[0])
            return scene_npc_checkpoint_reject(index,"movement_state",o->movement_slot,o->movement.mode,RF_NOT_FOUND);
        if(o->capek_shield_broken){
            rf_movement_settings resolved=o->movement;
            /* 427df0 leaves live speed unchanged until a later setter. RFNC
             * retains mode, not that transient speed. Never omit this owner
             * or silently restore .3 while the saved live actor still has8. */
            status=scene_npc_resolve_speed(o,row->class_id,1,o->movement.mode,-1,&resolved);
            if(status||memcmp(&resolved.speed,&o->movement.speed,sizeof(resolved.speed)))
                return scene_npc_checkpoint_reject(index,"capek_speed_transient",o->movement.mode,
                    o->movement.speed,status?status:RF_RANGE);
        }
        row->movement_present=1;row->movement_slot=o->movement_slot;row->speed_mode=(uint32_t)o->movement.mode;
    }
    if(terminal_dead){row->death_flags_810=o->view.flags_810;row->death_action=o->death.action_824;}
    else {
        if(eff_mode==3||eff_mode==1||eff_mode==2){
            uint32_t frame=combat_frame==UINT32_MAX?0:combat_frame;
            row->combat.active=eff_mode==3?1:attack_target_mode;
            row->combat.event=row->combat.active==1?o->script_shoot.event:attack_target_uid;
            row->combat.burst=o->combat_burst_remaining;
            row->combat.due_remaining=o->combat_due>frame?o->combat_due-frame:0;
            row->combat.reload_remaining=!o->combat_reload_pending&&o->combat_reload_due>frame?o->combat_reload_due-frame:0;
            row->combat.reload_weapon=o->combat_reload_pending?0:o->combat_reload_weapon;
            if(lenient&&row->combat.due_remaining>3600)row->combat.due_remaining=3600;
            if(lenient&&row->combat.reload_remaining>3600)row->combat.reload_remaining=3600;
            if(row->combat.active==1)memcpy(row->combat.point,o->script_shoot.point,sizeof(row->combat.point));
            row->combat.spread_rng=campaign_enemy_spread_random.value;
        }
        memcpy(row->look_command,o->look.command_708,sizeof(row->look_command));
        memcpy(row->look_delta,o->look.angles.delta_888,sizeof(row->look_delta));
        memcpy(row->look_offset,o->look.angles.offset_894,sizeof(row->look_offset));
        memcpy(row->look_vector,o->look.angles.vector_870,sizeof(row->look_vector));
        if(o->script_look.active){
            row->look.active=1;row->look.event=o->script_look.event;
            row->look.target_uid=o->script_look.target_uid;
            memcpy(row->look.position,o->script_look.position,sizeof(row->look.position));
        }
        if(o->script_move.active){
            rf_npc_checkpoint_move *m=&row->move;
            m->active=1;m->event=o->script_move.event;m->follow=o->script_move.follow;
            m->path_index=o->script_move.path_index;m->path_mode=o->script_move.path_mode;
            m->path_reverse=o->script_move.path_reverse;m->path_count=o->script_move.path.count;
            m->route_index=o->script_move.route_index;m->retry=o->script_move.retry;
            m->retained_count=o->navigation.retained.count;
            memcpy(m->target,o->script_move.target,sizeof(m->target));m->fall_speed=o->script_move.fall_speed;
            memcpy(m->route_start,o->navigation.start.position,sizeof(m->route_start));
            memcpy(m->route_goal,o->navigation.goal.position,sizeof(m->route_goal));
            if(m->retained_count>4)return scene_npc_checkpoint_reject(index,"route_count",0,m->retained_count,RF_FORMAT);
            for(i=0;i<m->retained_count;i++){
                status=scene_npc_checkpoint_route_ordinal(o,o->navigation.retained.nodes[i],m->retained_nodes+i);
                if(status)return scene_npc_checkpoint_reject(index,"route_node",i,0,status);
            }
        }
    }
    if(crouch_dropped&&o->registration.view&&pose&&pose->playback.completion.active.count)drop_animation=1;
    if(o->registration.view&&pose&&!drop_animation&&(o->script_animation.active||pose->playback.completion.active.count)){
        if(key->retired)NPC_ROW_FAIL(RF_RANGE);
        row->animation_present=1;row->script_animation.active=o->script_animation.active;
        row->script_animation.loop=o->script_animation.active?o->script_animation.loop:0;row->script_animation.freeze=o->script_animation.active?o->script_animation.freeze:0;
        row->script_animation.motion=o->script_animation.active?o->script_animation.motion:0;
        row->playback=pose->playback;row->controller=pose->controller;
        memset(row->playback.completion.active.slots+row->playback.completion.active.count,0,
            (16-row->playback.completion.active.count)*sizeof(row->playback.completion.active.slots[0]));
    }
    status=scene_npc_physics_checkpoint_capture(o,row);
    if(status)return scene_npc_checkpoint_reject(index,"script_physics",0,o->scripted_physics,status);
    /* A fresh authored seed need not be canonical/saveable before a saved
     * candidate replaces it; keep every preexisting initialization guard. */
    status=initializing?RF_OK:scene_npc_drone_checkpoint_capture(index,o,row);
    if(status)return scene_npc_checkpoint_reject(index,"drone_pose",0,o->look.body_angles[0],status);
    status=scene_noise_candidate(index,row,&o->selection);
    if(status)return scene_npc_checkpoint_reject(index,"noise_candidate",0,o->ai_mode.action_280,status);
    status=scene_alarm_runner_candidate(index,row,&o->selection);
    if(status)return scene_npc_checkpoint_reject(index,"alarm_candidate",0,o->alarm.phase,status);
    /* Lenient: blind pursuit, pursuit delay, tactical cover and pursuit return
     * are one coupled cohort. If any part cannot be represented, save all four
     * absent: the NPC loads as an ordinary alert/idle actor and re-engages. */
    if(lenient&&combat_dropped)goto pursuit_fallback; /* Cohort referenced the dropped target. */
    status=scene_blind_capture(index,reload_frame,initializing,row);
    if(status&&status!=RF_IO&&lenient)goto pursuit_fallback;
    if(status)return scene_npc_checkpoint_reject(index,"blind_pursuit",0,o->blind.present,status);
    status=scene_pursuit_delay_capture(index,now,row);
    if(status&&status!=RF_IO&&lenient)goto pursuit_fallback;
    if(status)return scene_npc_checkpoint_reject(index,"pursuit_delay",0,o->pursuit_delay.flags,status);
    status=scene_tactical_capture(index,now,row);
    if(status&&status!=RF_IO&&lenient)goto pursuit_fallback;
    if(status)return scene_npc_checkpoint_reject(index,"tactical",0,o->tactical.phase,status);
    status=scene_pursuit_return_capture(index,row);
    if(status&&status!=RF_IO&&lenient)goto pursuit_fallback;
    if(status)return scene_npc_checkpoint_reject(index,"pursuit_return",0,o->pursuit_return.phase,status);
    return RF_OK;
pursuit_fallback:
    scene_npc_save_clear_pursuit(row);NPC_RELAXED();
    return RF_OK;
}
#undef SCENE_NPC_SAVE_IDLE_OK
static int scene_npc_checkpoint_row_mode(uint32_t index,int32_t now,rf_npc_checkpoint_record *row,uint32_t initializing)
{return scene_npc_checkpoint_row_profile(index,now,row,initializing,0,0);}
static int scene_npc_checkpoint_row(uint32_t index,int32_t now,rf_npc_checkpoint_record *row)
{return scene_npc_checkpoint_row_mode(index,now,row,0);}
static int scene_npc_checkpoint_row_compare(const void *a,const void *b)
{uint32_t x=((const rf_npc_checkpoint_record*)a)->uid,y=((const rf_npc_checkpoint_record*)b)->uid;return x<y?-1:x>y;}
static int scene_npc_checkpoint_capture_mode(const rf_npc_checkpoint_catalog *catalog,int32_t now,
    rf_npc_checkpoint_record *rows,uint32_t capacity,uint32_t *count,uint32_t burning_profile)
{
    rf_npc_checkpoint_record row;unsigned char encoded[RF_NPC_CHECKPOINT_HEADER+RF_NPC_CHECKPOINT_ROW_MAX],identity[32]={0};
    uint32_t i,j,n=0,written;int status;
    /* Bare refusals here record this file's line; row refusals record the
     * refusing row line (scene_npc_reject_line) and the NPC UID. */
#define NPC_CAPTURE_FAIL(slot,code) return scene_npc_save_reject_note((slot),__LINE__,(code))
#define NPC_ROW_STATUS(slot,code) return scene_npc_save_reject_note((slot),scene_npc_reject_line,(code))
    memset(rf_scene_npc_checkpoint_airborne_observation,0,sizeof(rf_scene_npc_checkpoint_airborne_observation));
    if(burning_profile>1||!catalog||!count||now<0||now>RF_TIMER_PERIOD||campaign_npc_body_count>RF_CAMPAIGN_ACTOR_SLOTS||
       (campaign_npc_body_count&&(!campaign_npc_bodies||!campaign_seeds.items||!campaign_seeds.records.items||
        campaign_seeds.records.count<campaign_npc_body_count)))NPC_CAPTURE_FAIL(UINT32_MAX,RF_RANGE);
    status=scene_waypoint_boundary();if(status)NPC_CAPTURE_FAIL(UINT32_MAX,status);
    if(!burning_profile){uint32_t blind_present;
        status=scene_blind_live_present(combat_frame==UINT32_MAX?0:combat_frame,&blind_present);if(status)return status;if(blind_present)return RF_NOT_FOUND;
    }
    if(!burning_profile){uint32_t tags_present;
        status=scene_waypoint_live_present(&tags_present);if(status)return status;if(tags_present)return RF_NOT_FOUND;
    }
    if(!burning_profile){uint32_t noise_present;
        status=scene_noise_live_present(&noise_present);if(status)return status;if(noise_present)return RF_NOT_FOUND;
    }
    if(!burning_profile){uint32_t dwell_present;
        status=scene_patrol_dwell_live_present(&dwell_present);if(status)return status;if(dwell_present)return RF_NOT_FOUND;
    }
    if(!burning_profile){uint32_t one_way_present;
        status=scene_patrol_one_way_live_present(&one_way_present);if(status)return status;if(one_way_present)return RF_NOT_FOUND;
    }
    if(!burning_profile){uint32_t guard_present,reload_present,alarm_present;
        status=scene_alarm_runner_live_present(&alarm_present);if(status)return status;if(alarm_present)return RF_NOT_FOUND;
        status=scene_guard_retreat_live_present(combat_frame==UINT32_MAX?0:combat_frame,&guard_present);
        if(status)return status;if(guard_present)return RF_NOT_FOUND;
        status=scene_npc_reload_live_present(combat_frame==UINT32_MAX?0:combat_frame,&reload_present);
        if(status)return status;if(reload_present)return RF_NOT_FOUND;
    }
    status=rf_npc_checkpoint_encode(identity,catalog,NULL,0,encoded,sizeof(encoded),&written);if(status)NPC_CAPTURE_FAIL(UINT32_MAX,status);
    for(i=0;i<campaign_npc_body_count;i++){
        scene_npc_reject_line=0;
        status=scene_npc_checkpoint_row_profile(i,now,&row,0,burning_profile,0);
        /* Only absent, unregistered actors may be omitted. Registered-owner
         * refusals can also be RF_NOT_FOUND and must abort the save. */
        if(status==RF_NOT_FOUND&&!campaign_npc_bodies[i].persistence_registered&&
           !campaign_npc_bodies[i].registration.view)continue;
        if(status)NPC_ROW_STATUS(i,status);
        if(!campaign_npc_bodies[i].persistence_registered)NPC_CAPTURE_FAIL(i,RF_FORMAT);
        if(row.dead_pose==2&&!burning_profile)NPC_CAPTURE_FAIL(i,RF_NOT_FOUND);
        status=rf_npc_checkpoint_record_validate(&row,catalog);
        if(status){
#ifndef RF_IMAGE_XBOX_NATIVE
            if(getenv("RF_REPLAY_WORLD_CHECKPOINT_PROBE"))printf("WORLD_CHECKPOINT_NPC_CODEC uid%u health%.9g dead%u flags%u action%d frozen%u count%u controller%d/%d script%u phase%.9g\n",
                row.uid,(double)row.health,row.dead_pose,row.death_flags_810,row.death_action,
                row.playback.completion.frozen,row.playback.completion.active.count,row.controller.current,row.controller.next,
                row.script_animation.active,(double)row.playback.phase);
            if(getenv("RF_REPLAY_WORLD_CHECKPOINT_PROBE"))printf("WORLD_CHECKPOINT_NPC_CODEC_DETAIL uid%u flags%u mode%d primary%d secondary%d anim%u slot%d tick%d weight%.9g slots%d/%d/%d primary_flag%u generation%u mask%u duration%.9g elapsed%.9g override%d/%u\n",
                row.uid,row.flags,row.ai_mode,row.primary,row.secondary,row.animation_present,
                row.playback.completion.active.slots[0].motion,row.playback.completion.active.slots[0].tick,
                (double)row.playback.completion.active.slots[0].weight,row.playback.completion.active.freeze_slot,
                row.playback.completion.active.primary_slot,row.playback.completion.active.dominant_slot,
                row.playback.completion.primary_flag,row.playback.generation,row.playback.event_mask,
                (double)row.controller.duration,(double)row.controller.elapsed,row.controller.override_state,row.controller.override_enabled);
#endif
            status=scene_npc_checkpoint_reject(i,"codec",0,row.uid,status);NPC_ROW_STATUS(i,status);
        }
        for(j=0;j<i;j++)if(campaign_npc_bodies[j].persistence_registered&&
            (uint32_t)campaign_seeds.records.items[j].record.uid==row.uid)NPC_CAPTURE_FAIL(i,RF_FORMAT);
        n++;
    }
    if(n>capacity||(n&&!rows))NPC_CAPTURE_FAIL(UINT32_MAX,RF_RANGE);
    n=0;for(i=0;i<campaign_npc_body_count;i++)if(campaign_npc_bodies[i].persistence_registered){
        /* Recheck every result before publishing a scratch row. A failure
         * leaves earlier scratch rows written, but count unpublished. */
        if(n>=capacity||!rows)NPC_CAPTURE_FAIL(i,RF_RANGE);
        scene_npc_reject_line=0;
        status=scene_npc_checkpoint_row_profile(i,now,&row,0,burning_profile,0);
        if(status)NPC_ROW_STATUS(i,status);
        status=rf_npc_checkpoint_record_validate(&row,catalog);if(status)NPC_CAPTURE_FAIL(i,status);
        rows[n++]=row;
    }
    if(n)qsort(rows,n,sizeof(*rows),scene_npc_checkpoint_row_compare);*count=n;return RF_OK;
#undef NPC_CAPTURE_FAIL
#undef NPC_ROW_STATUS
}
/* Cheap pre-save probe for the live save request's settle wait: runs the
 * lenient row capture over every registered NPC (no encode, no allocation)
 * and returns the first refusal, so a save can wait out a short-lived state
 * such as a death animation (RF_NOT_FOUND from death_unsettled) instead of
 * failing. Diagnostics (rf_scene_npc_save_reject) record the blocking NPC. */
static inline int scene_npc_checkpoint_save_probe(void)
{
    rf_npc_checkpoint_record row;uint32_t i;int32_t now;int status=RF_OK;
    if(combat_frame==UINT32_MAX||!campaign_npc_body_count)return RF_OK;
    if(!campaign_npc_bodies||!campaign_seeds.items||!campaign_seeds.records.items||
       campaign_seeds.records.count<campaign_npc_body_count)return RF_RANGE;
    now=(int32_t)(((uint64_t)combat_frame*1000/60)%RF_TIMER_PERIOD);
    scene_npc_checkpoint_save_scope(1);
    for(i=0;i<campaign_npc_body_count&&!status;i++){
        if(!campaign_npc_bodies[i].persistence_registered)continue;
        scene_npc_reject_line=0;
        status=scene_npc_checkpoint_row_profile(i,now,&row,0,1,0);
        if(status)scene_npc_save_reject_note(i,scene_npc_reject_line,status);
    }
    scene_npc_checkpoint_save_scope(0);
    return status;
}
/* Preserve direct component callers; composed ordinary saves opt in above. */
static inline int scene_npc_checkpoint_capture(const rf_npc_checkpoint_catalog *catalog,int32_t now,
    rf_npc_checkpoint_record *rows,uint32_t capacity,uint32_t *count)
{return scene_npc_checkpoint_capture_mode(catalog,now,rows,capacity,count,0);}
#endif
