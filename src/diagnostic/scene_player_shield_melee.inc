/* Shield primary uses authored delayed melee contact, with no ammo debit.
 * Its contact is the riot stick's. */
static scene_player_shield_bash scene_player_shield_bash_state;
static uint32_t scene_player_shield_bash_save_pending(void)
{return scene_player_shield_bash_state.pending || (scene_player_shield_bash_state.cooling &&
    (int32_t)(combat_frame-scene_player_shield_bash_state.next_attack)<0);}
static void scene_player_shield_bash_restore_reset(void)
{scene_player_shield_bash_reset(&scene_player_shield_bash_state);}
static int scene_player_shield_bash_impact(scene_stream *,uint32_t,const float[3],const float[3],const scene_player_shield_bash_event *);
static int scene_player_shield_bash_input(scene_stream *stream,uint32_t frame,
    const float position[3],const float direction[3])
{
    scene_player_shield_bash_event event;int status;
    if(!frame)scene_player_shield_bash_reset(&scene_player_shield_bash_state);
    if(scene_player_weapon_holstered() || campaign_equipped_slot!=11 || campaign_explicit_unarmed || campaign_shield_id<0 ||
       !campaign_player_inventory.owned[campaign_shield_id] || campaign_player_damage.state.effects.health<=0){
        scene_player_shield_bash_reset(&scene_player_shield_bash_state);return RF_OK;
    }
    status=scene_player_shield_bash_tick(&scene_player_shield_bash_state,&campaign_primary[11],.2f,
        frame,1,1,!!player_input.fire,&event);if(status)return status;
    if(event.attack){++rf_scene_combat[0];campaign_last_alt=0;}
    if(event.impact)return scene_player_shield_bash_impact(stream,frame,position,direction,&event);
    return RF_OK;
}
