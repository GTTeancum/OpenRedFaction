#ifndef RF_SCENE_CUTSCENE_SHOTS_INCLUDED
#define RF_SCENE_CUTSCENE_SHOTS_INCLUDED
/* 45bb00: an in-game cutscene marks every object on the weapon list (8723b4,
 * next +28c) for removal (48ab40): rounds, rockets and grenades in flight and
 * placed remote charges, whoever fired them, without exploding. Wind-ups that
 * have not released a shot yet are left alone. Runs from the first cutscene
 * tick, so no pool is cleared while its own update is running. */
uint32_t rf_scene_cutscene_shots[2]; /* cutscenes served, shots removed */
static uint32_t scene_cutscene_shots_due;
#define SCENE_SHOTS_CLEAR(pool,count,member) do{for(uint32_t q=0;q<(count);q++)if((pool)[q].member){ \
    ++rf_scene_cutscene_shots[1];memset((pool)+q,0,sizeof((pool)[q]));}}while(0)
static void scene_cutscene_shots_clear(scene_stream *s)
{
    if(!scene_cutscene_shots_due||!s)return;
    scene_cutscene_shots_due=0;++rf_scene_cutscene_shots[0];
    scene_projectile_flight_audio_forget();
    scene_cane_flight_audio_forget();
    for(uint32_t kind=SCENE_TRAIL_PLAYER_ROCKET;kind<=SCENE_TRAIL_VEHICLE_ATTACK;kind++)(void)scene_projectile_trail_stop_kind(s,kind);
    for(uint32_t i=0;i<SCENE_ROCKETS;i++)if(s->rockets[i].active){
        ++rf_scene_cutscene_shots[1];memset(s->rockets+i,0,sizeof(s->rockets[i]));s->rocket_targets[i]=0;}
    SCENE_SHOTS_CLEAR(scene_player_rounds,SCENE_PLAYER_ROUND_CAPACITY,active);
    SCENE_SHOTS_CLEAR(scene_grenades,SCENE_GRENADE_CAPACITY,flight.lifecycle.active);
    SCENE_SHOTS_CLEAR(scene_flame_canisters,SCENE_FLAME_CANISTER_CAPACITY,flight.lifecycle.active);
    for(uint32_t i=0;i<RF_REMOTE_CHARGE_CAPACITY;i++)if(scene_remote_charges[i].flight.lifecycle.active){
        ++rf_scene_cutscene_shots[1];memset(scene_remote_charges+i,0,sizeof(scene_remote_charges[i]));scene_remote_host_tags[i]=UINT32_MAX;}
    SCENE_SHOTS_CLEAR(scene_fusion_projectiles,SCENE_FUSION_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_npc_rounds,SCENE_NPC_ROUND_CAPACITY,active);
    SCENE_SHOTS_CLEAR(scene_ai_rockets,SCENE_AI_ROCKET_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_ai_grenades,SCENE_AI_GRENADE_CAPACITY,projectile.flight.lifecycle.active);
    SCENE_SHOTS_CLEAR(scene_ai_lasers,SCENE_AI_LASER_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_ai_tribeams,SCENE_AI_TRIBEAM_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_ai_sonars,SCENE_AI_SONAR_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_ai_canes,SCENE_AI_CANE_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(scene_ai_spits,SCENE_AI_SPIT_CAPACITY,flight.active);
    scene_cane_visual_reset();scene_spit_visual_reset();
    SCENE_SHOTS_CLEAR(s->apc_secondary.rounds,SCENE_APC_SECONDARY_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(s->submarine_weapon.rounds,SCENE_SUBMARINE_WEAPON_CAPACITY,flight.active);
    SCENE_SHOTS_CLEAR(s->fighter_weapon.rockets,4u,flight.active);
    SCENE_SHOTS_CLEAR(s->fighter_weapon.bullets,48u,flight.active);
    for(scene_vehicle_ai_state *a=campaign_vehicle_ai;a;a=a->next){
        SCENE_SHOTS_CLEAR(a->missiles,4u,flight.active);
        SCENE_SHOTS_CLEAR(a->bullets,48u,flight.active);
    }
    printf("CUTSCENE_SHOTS removed%u\n",rf_scene_cutscene_shots[1]);
}
#undef SCENE_SHOTS_CLEAR
#endif
