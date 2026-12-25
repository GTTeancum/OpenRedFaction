#ifndef RF_SCENE_CUTSCENE_RULES_INCLUDED
#define RF_SCENE_CUTSCENE_RULES_INCLUDED
/* What the original does around an in-game cutscene besides moving the camera.
 *  45bb00: music and every sound stop, the level's own mixed track plays
 *    (45b950), a body the player carries is removed (42cd60) and the alarm
 *    ends (4b05d0).
 *  409ee0/5af46d: in the four levels listed there nobody thinks, walks or
 *    fires until the camera returns (403320, 403690 and 408280 test the flag);
 *    scripted animation and Fire_Weapon_No_Anim still run.
 *  4bcdf0: outside a cutscene a character who is not on the player's side only
 *    appears where the player cannot see the spot. */
uint32_t rf_scene_cutscene_rules[8]; /* mixes started, last status, sounds stopped, bodies removed, held appearances, last held handle, frozen checks, empty Fighters cleared */
static uint32_t scene_cutscene_level(const char *name)
{return !strcmp(campaign_current_level,name);}
static uint32_t scene_cutscene_frozen(void)
{
    if(!campaign_cutscene_runtime.active||
       !(scene_cutscene_level("L6S3.rfl")||scene_cutscene_level("L8S4.rfl")||
         scene_cutscene_level("L11S3.rfl")||scene_cutscene_level("L14S3.rfl")))return 0;
    ++rf_scene_cutscene_rules[6];return 1;
}
static void scene_cutscene_mix_start(void)
{
    /* 45b950. The archive has no RFCS_10; a missing track leaves silence. */
    static const char *const mixes[][2]={{"L6S3.rfl","RFCS_02_FinalMix.wav"},{"L7S4.rfl","RFCS_03_FinalMix.wav"},
        {"L8S4.rfl","RFCS_04_FinalMix.wav"},{"L11S3.rfl","RFCS_05_FinalMix.wav"},{"L13S3.rfl","RFCS_06_FinalMix.wav"},
        {"L14S3.rfl","RFCS_07_FinalMix.wav"},{"L15S4.rfl","RFCS_08_FinalMix.wav"},{"L17S4.rfl","RFCS_09_FinalMix.wav"},
        {"L20S3.rfl","RFCS_10_FinalMix.wav"}};
    uint32_t i;
    /* 505c70/5059f0 stop every voice, loops too. A looping ambient slot keeps
     * its old handle, so (505ec0) it stays silent until the listener has been
     * out of its range and comes back; weapon and drill loops start again with
     * their next use. */
    scene_weapon_loop_audio_close();
    for(i=0;i<RF_AUDIO_VOICES;i++)if(campaign_audio_mixer.voices[i].active){
        uint32_t handle=campaign_audio_mixer.voices[i].handle;
        rf_audio_voice_stop(&campaign_audio_mixer,handle);
        if(campaign_audio_events.stop)campaign_audio_events.stop(campaign_audio_events_context,handle);
        ++rf_scene_cutscene_rules[2];
    }
    rf_music_stop(&campaign_music_stream,0);++campaign_music_revision;
    for(i=0;i<sizeof(mixes)/sizeof(mixes[0]);i++)if(scene_cutscene_level(mixes[i][0])){
        int status=campaign_audio_archive.stream?
            rf_music_start(&campaign_music_stream,&campaign_audio_archive,mixes[i][1]):RF_NOT_FOUND;
        rf_scene_cutscene_rules[1]=(uint32_t)status;
        if(!status)++rf_scene_cutscene_rules[0];
        printf("CUTSCENE_MIX %s status%d\n",mixes[i][1],status);break;
    }
    rf_scene_music[3]=campaign_music_stream.active;
}
static void scene_corpse_carry_remove(void);
extern float rf_scene_gameplay_eye[3];
static int combat_obstructed(scene_stream *,const float *,const float *,uint32_t *);
static void campaign_alarm_stop(void);
static uint32_t scene_vehicle_manned(uint32_t);
static int campaign_set_visible(void *,uint32_t,uint32_t);
static uint32_t scene_cutscene_selected_fighter(uint32_t *handle);
static uint32_t scene_cutscene_shots_due;
static void scene_cutscene_shots_clear(scene_stream *);
/* 45bb00, L20S2 only: every Fighter01 with nobody aboard (the one the player
 * left standing) is deleted before the picture starts. Port: hidden for good. */
static void scene_cutscene_clear_fighters(void)
{
    uint32_t i,handle;
    if(!scene_cutscene_level("L20S2.rfl"))return;
    if(scene_cutscene_selected_fighter(&handle)&&!campaign_set_visible(NULL,handle,0))++rf_scene_cutscene_rules[7];
    for(i=0;i<campaign_passive_vehicle_count;i++){
        const scene_passive_vehicle *v=campaign_passive_vehicles+i;
        if(v->resource_kind!=1||v->damage.destroyed||(v->damage.object_flags&(2u|0x4000u))||scene_vehicle_manned(v->uid))continue;
        if(!campaign_set_visible(NULL,v->handle,0))++rf_scene_cutscene_rules[7];
    }
}
/* 4316a0, on return to play: L20S2's trigger 18344 (it would send the hangar
 * lift back) is switched off. */
static void scene_cutscene_rules_end(void)
{
    if(!scene_cutscene_level("L20S2.rfl"))return;
    for(uint32_t i=0;i<campaign_triggers.count;i++)
        if(campaign_triggers.items[i].authored->record.uid==18344)campaign_triggers.items[i].state.flags|=16u;
}
static void scene_cutscene_rules_begin(void)
{
    scene_cutscene_clear_fighters();
    scene_cutscene_mix_start();
    scene_cutscene_shots_due=1;
    campaign_alarm_stop();
    scene_corpse_carry_remove();
    if(scene_cutscene_frozen())for(uint32_t i=0;i<campaign_npc_body_count;i++)
        campaign_npc_bodies[i].combat_burst_remaining=0;
}
/* 4bcdf0, linked entities only. */
static uint32_t scene_unhide_admits(void *context,uint32_t handle)
{
    const float *position=NULL,*eye=rf_scene_gameplay_eye;const char *name=NULL,*cls=NULL;uint32_t affiliation=2,i,blocked=1;float ray[3];
    static const char *const exempt[3]={"masako_fighter","capek","gryphon"};
    scene_stream *stream=scene_actor_collision_owner;(void)context;
    if(rf_scene_mp[0]||!stream||campaign_cutscene_runtime.active||campaign_player_object.view!=&campaign_player_view||
       !(campaign_player_damage.state.effects.health>0))return 1;
    for(i=0;i<campaign_npc_body_count;i++){
        const campaign_npc_body *o=campaign_npc_bodies+i;
        if(!o->registration.view||o->registration.handle!=handle)continue;
        if(!(o->object_flags&0x4000u)||(o->object_flags&2u)||!(o->damage.effects.health>0))return 1;
        position=o->body.state.position;affiliation=o->damage.effects.affiliation;
        name=campaign_seeds.records.items[i].record.script_name;
        if(campaign_seeds.items[i].class_index<campaign_seeds.class_count)
            cls=campaign_seeds.records.items[i].record.class_name;
        break;
    }
    if(!position)for(i=0;i<campaign_passive_vehicle_count;i++){
        const scene_passive_vehicle *v=campaign_passive_vehicles+i;
        if(v->handle!=handle)continue;
        if(!(v->damage.object_flags&0x4000u)||(v->damage.object_flags&2u)||v->damage.destroyed)return 1;
        position=v->pose.position;affiliation=v->damage.state.effects.affiliation;break;
    }
    if(!position||affiliation==2)return 1;
    for(i=0;i<3;i++)if((name&&rf_emitter_name_lookup(&name,1,exempt[i])==0)||
        (cls&&rf_emitter_name_lookup(&cls,1,exempt[i])==0))return 1;
    /* The published eye is one frame old, and on a level's first frame still
     * the previous level's: then the body stands in for it. */
    {float away=0;for(i=0;i<3;i++){float d=rf_scene_gameplay_eye[i]-scene_actor_body.state.position[i];away+=d*d;}
     if(!(away<9.f))eye=scene_actor_body.state.position;}
    for(i=0;i<3;i++){ray[i]=position[i]-eye[i];if(!isfinite(ray[i]))return 1;}
    if(combat_obstructed(stream,eye,ray,&blocked)||blocked)return 1;
    ++rf_scene_cutscene_rules[4];rf_scene_cutscene_rules[5]=handle;return 0;
}
#endif
