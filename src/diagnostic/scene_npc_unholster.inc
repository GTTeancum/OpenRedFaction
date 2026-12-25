#ifndef RF_SCENE_NPC_UNHOLSTER_INCLUDED
#define RF_SCENE_NPC_UNHOLSTER_INCLUDED
/* Authored "weapon holstered" characters (408f00: 7d0|0x300). Taking a target
 * (408ac0/401580) runs 408f20: play the unholster action, with timer 514 set to
 * its length and 518 to the class delay. 407500, every AI frame: when 514
 * expires it is re-armed for 250 ms and bit 0x100 (no ready, no firing)
 * clears; when 518 expires the weapon appears (0x200 clears). Include after
 * scene_npc_ready_posture.inc. */
uint32_t rf_scene_npc_draw_weapon[4]; /* started, ready, weapon shown, status */
static int scene_npc_unholster_tick(uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;int32_t now=scene_patrol_now(frame);int expired=0,status;
    if(!(o->view.flags_7d0&0x300u)||!o->registration.view||!(o->damage.effects.health>0)||(o->view.flags_810&1u))return RF_OK;
    if(o->view.flags_7d0&0x100u) {
        status=rf_timer_expired(o->pain.ai_timer,now,&expired);if(status)return status;
        if(expired) {
            status=rf_timer_set(&o->pain.ai_timer,now,250);if(status)return status;
            scene_npc_ready_set(o,0,0x100u);++rf_scene_npc_draw_weapon[1];
        }
    }
    status=rf_timer_expired(o->unholster.deadline_518,now,&expired);if(status)return status;
    if(expired){o->unholster.deadline_518=-1;scene_npc_ready_set(o,0,0x200u);++rf_scene_npc_draw_weapon[2];}
    if((o->view.flags_7d0&0x100u)&&scene_npc_ready_has_target(o)) {
        int32_t before=o->pain.ai_timer;
        status=rf_scene_npc_recover_unholster(o->registration.handle,now,combat_death_sound,NULL);
        rf_scene_npc_draw_weapon[3]=(uint32_t)status;if(status&&status!=RF_NOT_FOUND)return status;
        if(o->pain.ai_timer!=before)++rf_scene_npc_draw_weapon[0];
    }
    return RF_OK;
}
#endif
