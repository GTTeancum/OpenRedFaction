#ifndef RF_SCENE_THROW_TIMING_INC
#define RF_SCENE_THROW_TIMING_INC
/* Authored "$Impact Delay:" and "$Alt Impact Delay:" of the three thrown things,
 * in sixtieths (RF.exe 4a57a5..4a57f8 arms entity +4c0/+4c4 from weapon
 * +150/+154 and +158/+15c; 4a281b..4a289e releases when one ends). A missing
 * delay releases at once. Until weapons.tbl is read the installed game's own
 * values stand. Fire waits are in campaign_primary. */
enum {SCENE_THROW_GRENADE,SCENE_THROW_REMOTE,SCENE_THROW_CANISTER,SCENE_THROW_KINDS};
#define SCENE_THROW_RELEASE_MAX 600u
static uint32_t scene_throw_release[SCENE_THROW_KINDS][2]={{102,96},{21,15},{108,108}};
static uint32_t scene_throw_ticks(float seconds)
{
    /* 573528 truncates seconds*1000+.5 to milliseconds; 60 Hz rounds up. */
    uint32_t ms=(uint32_t)((double)seconds*1000.0+.5),ticks=(ms*60u+999u)/1000u;
    return ticks?ticks:1u;
}
static uint32_t scene_throw_wait(float seconds)
{return !(seconds>0)?0:seconds>=60?3600u:scene_throw_ticks(seconds);}
static int scene_throw_timing_load(rf_vpp *tables)
{
    static const char *const names[SCENE_THROW_KINDS]={"Grenade","Remote Charge","Flamethrower"};
    uint32_t next[SCENE_THROW_KINDS][2],i;
    for(i=0;i<SCENE_THROW_KINDS;i++) {
        rf_weapon_impact_delays d;int status=rf_weapon_impact_delays_load(tables,names[i],128*1024,&d);if(status)return status;
        if(d.primary_seconds[0]>10 || d.alt_seconds[0]>10)return RF_RANGE;
        next[i][0]=scene_throw_ticks(d.primary_count?d.primary_seconds[0]:0);
        next[i][1]=scene_throw_ticks(d.alt_count?d.alt_seconds[0]:0);
    }
    memcpy(scene_throw_release,next,sizeof(next));return RF_OK;
}
#endif
