#ifndef RF_SCENE_DRILLER_FEEDBACK_INC
#define RF_SCENE_DRILLER_FEEDBACK_INC
/* Driller drill feedback: weapon sounds, bit contact sound, worn-bit HUD
 * message and impact particles. Include after campaign_sound_start, the
 * pickup notice owner, scene_text and the weapon impact visual runtime.
 *
 * Evidence (RF.exe):
 *  - weapons.tbl "Drill": $Start Sound "Drill Start" (drill_up.wav 8 .6),
 *    $Start Delay 1.0, $Launch "Drill Loop" (drill_loop.wav 8 .5),
 *    $Stop Sound "Drill Stop" (drill_down.wav 8 .6) (foley.tbl). The
 *    continuous-weapon loop lives in entity+0x81c and follows the entity
 *    (41e4b0 refresh 5058c0); release stops it and plays the stop sound into
 *    +0x820 (rf_weapon_reset port of the same handles).
 *  - 421310: per contacting bit, sound 0x26 crusher_02.wav (10 1.0) at the
 *    contact point when handle +0x13d0 is free; with bites>24 sound 0x27
 *    drill_grind.wav (10 .9) into the same handle and HUD message strings.tbl
 *    #0 "drill bit maintenance required" (4383c0). No contact on any bit
 *    stops +0x13d0 (505a40). Otherwise 4c8a10 spawns the weapon's $Impact
 *    Vclips "drill_particles_sparks"/"drill_particles_rocks" (radius 1.0)
 *    at the contact on every contact frame.
 * Port policy: one Driller weapon owner; voices are cosmetic and unsaved. */
typedef struct scene_driller_feedback {
    int32_t samples[5];      /* start, loop, stop, crusher, grind */
    int32_t loop_voice,contact_voice;uint32_t declared,looping,was_held;
} scene_driller_feedback;
static scene_driller_feedback scene_driller_feedback_state={{-1,-1,-1,-1,-1},-1,-1,0,0,0};
/* declared, start, loop starts, stops, contact starts, grind starts, worn frames, particle contacts */
uint32_t rf_scene_driller_feedback[8];
static void scene_driller_feedback_declare(scene_driller_feedback *f)
{
    static const struct {const char *name;float near_distance,volume;} sounds[5]={
        {"drill_up.wav",8,.6f},{"drill_loop.wav",8,.5f},{"drill_down.wav",8,.6f},
        {"crusher_02.wav",10,1},{"drill_grind.wav",10,.9f}};
    uint32_t i,index;
    if(f->declared)return;
    f->declared=1;
    for(i=0;i<5;i++)f->samples[i]=rf_audio_bank_declare(&campaign_audio_bank,sounds[i].name,
        sounds[i].near_distance,sounds[i].volume,1,&index)?-1:(int32_t)index;
    rf_scene_driller_feedback[0]=1;
}
static uint32_t scene_driller_feedback_voice_active(int32_t id,uint32_t *handle)
{
    uint32_t h;
    if(id<0 || rf_audio_voice_ids_resolve(&campaign_device_voice_ids,&campaign_audio_mixer,id,&h))return 0;
    if(handle)*handle=h;return 1;
}
static void scene_driller_feedback_stop(int32_t *id)
{
    if(*id>=0){campaign_ambient_stop_voice(NULL,*id);++rf_scene_driller_feedback[3];}
    *id=-1;
}
static void scene_driller_feedback_play(int32_t sample,const float position[3])
{if(sample>=0)(void)campaign_sound_start(sample,position,1,0,1,0);}
/* Call once per Driller runtime tick after scene_driller_weapon_tick.
 * active=0 (no host, dead, hidden vehicle) silences every drill voice. */
static void scene_driller_feedback_tick(scene_stream *s,const scene_driller_weapon *w,
    const float position[3],uint32_t active,const rf_geomod_template shapes[2])
{
    scene_driller_feedback *f=&scene_driller_feedback_state;uint32_t i,handle;
    if(!w || !position)return;
    scene_driller_feedback_declare(f);
    if(!active || !w->held) {
        if(f->was_held && active)scene_driller_feedback_play(f->samples[2],position);
        if(f->loop_voice>=0)scene_driller_feedback_stop(&f->loop_voice);
        if(f->contact_voice>=0)scene_driller_feedback_stop(&f->contact_voice);
        f->was_held=f->looping=0;return;
    }
    if(w->bite_shape && shapes)scene_drill_bite_smoke(s,w->bite_center,shapes[w->bite_shape==2].radius);
    if(!f->was_held){scene_driller_feedback_play(f->samples[0],position);++rf_scene_driller_feedback[1];}
    f->was_held=1;
    /* After $Start Delay the launch loop runs and follows the vehicle. */
    if(w->held_seconds>=w->start_seconds) {
        if(!scene_driller_feedback_voice_active(f->loop_voice,&handle)) {
            f->loop_voice=f->samples[1]>=0?campaign_sound_start(f->samples[1],position,1,0,1,0):-1;
            if(f->loop_voice>=0)++rf_scene_driller_feedback[2];
        } else memcpy(campaign_spatial_voices[handle&0xffff].position,position,12);
        f->looping=1;
    }
    if(!w->feedback_count) {
        if(f->contact_voice>=0)scene_driller_feedback_stop(&f->contact_voice);
        return;
    }
    if(f->contact_voice<0) {
        int32_t sample=f->samples[w->worn?4:3];
        f->contact_voice=sample>=0?campaign_sound_start(sample,w->feedback_points[0],1,0,1,0):-1;
        if(f->contact_voice>=0)++rf_scene_driller_feedback[w->worn?5:4];
    }
    if(w->worn) {
        snprintf(rf_scene_pickup_notice,sizeof(rf_scene_pickup_notice),"%s",
            scene_text(0,"drill bit maintenance required"));
        campaign_pickup_notice_frame=combat_frame==UINT32_MAX?0:combat_frame;
        ++rf_scene_driller_feedback[6];return;
    }
    for(i=0;i<w->feedback_count;i++) {
        scene_drill_impact_visual(s,w->feedback_points[i],w->feedback_normals[i]);
        ++rf_scene_driller_feedback[7];
    }
}
static void scene_driller_feedback_close(void)
{
    scene_driller_feedback *f=&scene_driller_feedback_state;
    if(f->loop_voice>=0)scene_driller_feedback_stop(&f->loop_voice);
    if(f->contact_voice>=0)scene_driller_feedback_stop(&f->contact_voice);
    f->was_held=f->looping=0;f->declared=0;
}
#endif
