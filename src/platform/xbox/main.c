#include "../../../tests/model_skin_fixture.h"
#include "../../../tests/model_collision_fixture.h"
#include "../../../tests/campaign_particle_fixture.h"
#include "../../../tests/burn_retarget_fixture.h"
#include "rf/resource_budget.h"
#include "rf/vpp.h"
#include "rf/object_registry.h"
#include "rf/checksum.h"
#include "rf/level.h"
#include "rf/geometry.h"
#include "rf/material.h"
#include "rf/lightmap.h"
#include "rf/animation_check.h"
#include "rf/entity_assets.h"
#include "rf/scene_preview.h"
#include "rf/frontend_load.h"
#include "audio.h"
#include "menu_audio.h"
#include "rf/frame_clock.h"
#include "rf/particle_pool.h"
#include "renderer.h"
#include "ps2_frontend.h"
#include "file_io.h"
#include "input.h"
#include "igr.h"
#include "settings_storage.h"
#include "rf/settings_ini.h"
#include "rf/mpeg2_intra.h"
#include "rf/pss.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <hal/debug.h>
#include <hal/video.h>
#include <hal/xbox.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

/* Resource admission snapshot only; allocation success is still checked by
 * the individual loaders. This does not assert contiguous GPU availability. */
uint32_t rf_xbox_available_memory_pages(void)
{
    MM_STATISTICS statistics={0};statistics.Length=sizeof(statistics);
    return NT_SUCCESS(MmQueryStatistics(&statistics))?statistics.AvailablePages:0;
}

/* Read-only monitor evidence. Resolve its VA from the matching linker map. */
volatile uint32_t rf_diagnostic[58] = {0x52464447u, 9u, 0};
static rf_geometry resident_geometry;
static rf_scene_world_geometry resident_render_geometry;
static int door_render_frame(void);
static rf_preview_mesh door_mesh;
static uint32_t door_capacity;
rf_frame_clock rf_player_frame_clock;
static uint32_t player_pacing,scene_simulation_frames,campaign_total_frames,campaign_scene_start,campaign_frame_limit;
static int present_decided,present_decision;
/* openrf.ini beside the XBE (port-owned; absent = fixed 60). */
static rf_settings xbox_settings;
/* Frame pacing state: mode in use (RF_FRAME_RATE_*), current tick size,
 * switches to fallback, switches back to 60, last busy ms per update,
 * busy-over-budget streak, busy-under streak, ini unknown|invalid<<16. */
uint32_t rf_xbox_pacing[8];
/* Pacing sleep per update: total ms slept, updates, longest single update's
 * sleep, ms slept in the last update. With the profile's row 0 it splits the
 * time between scene updates into waiting and unmeasured work. */
uint32_t rf_xbox_pacing_sleep[4];
static uint32_t pacing_mode;
/* Recorded inputs consumed so far. At 60 this equals campaign_total_frames;
 * at 30 one record covers two 60ths, so the recording position and its
 * limit follow records, not game time. */
static uint32_t replay_records;
#define replay_position() (pacing_mode==RF_FRAME_RATE_60?campaign_total_frames:replay_records)
static uint64_t pacing_last;static uint32_t pacing_wait_last;
static inline uint64_t pacing_clock(void){return __builtin_ia32_rdtsc();}
/* Video mode chosen from the console's own video settings: encoder
 * settings word, width, height, flags (bit0 progressive, bit1 HDTV pack,
 * bit2 720p allowed, bit3 480p allowed; flicker level << 8). */
uint32_t rf_xbox_video[4];
/* XVideoSetMode(640,480) already takes 480p when the dashboard allows it on
 * component (HDTV) cables, else 480i. 720p needs about 10 MiB more frame
 * buffer than 640x480 while several campaign levels leave 3-6 MiB free, so it
 * stays off on stock 64 MiB. NXDK leaves flicker filter 5, a strong vertical
 * blur; progressive output needs none, interlaced output keeps a light one. */
/* Two-player split screen always runs at 640x480 (docs/SPLIT-SCREEN-2P.md):
 * each frame builds and draws the world twice. */
uint32_t rf_xbox_video_two_player[4]; /* harness: requests, changes, last status, last height */
static void video_mode_open_for(uint32_t two_player);
static void video_mode_open(void){video_mode_open_for(0);}
static void video_mode_open_for(uint32_t two_player)
{
    DWORD encoder=XVideoGetEncoderSettings();uint32_t hdtv=(encoder&VIDEO_ADAPTER_MASK)==AV_PACK_HDTV;
    uint32_t progressive=hdtv && (encoder&VIDEO_MODE_480P)!=0,flicker;
    /* 720p only on request (resolution = 720/auto) and when the dashboard allows it. */
    /* color_depth auto: 16-bit at 720p (frees ~7 MiB for the larger frame
     * buffers), full 32-bit at 480 where memory is not short. */
    /* 720p is always 32-bit: asked for 16-bit, the kernel's AvSetDisplayMode programs
     * 640x480 display timing (console registers, October 25) and the output scrambles. */
    int bpp720=32,bpp480=xbox_settings.color_depth==16?16:32;
    if(rf_xbox_video_two_player[0]){
        /* Between levels: the renderer reopens its device in the new mode. */
        int status;uint32_t wide=!two_player && xbox_settings.resolution!=480 && hdtv && (encoder&VIDEO_MODE_720P);
        status=rf_xbox_video_mode_change(wide?1280:640,wide?720:480,wide?bpp720:bpp480);
        if(status<0 && wide)status=rf_xbox_video_mode_change(640,480,bpp480);
        if(status>0)++rf_xbox_video_two_player[1];
        rf_xbox_video_two_player[2]=(uint32_t)status;
    }
    else if(!(xbox_settings.resolution!=480 && hdtv && (encoder&VIDEO_MODE_720P) && XVideoSetMode(1280,720,bpp720,REFRESH_DEFAULT)))
        XVideoSetMode(640,480,bpp480,REFRESH_DEFAULT);
    if(XVideoGetMode().height==720)progressive=1;
    flicker=xbox_settings.flicker_filter<=5?xbox_settings.flicker_filter:progressive?0u:2u;
    XVideoSetFlickerFilter((int)flicker);XVideoSetSoftenFilter(FALSE);
    rf_xbox_video[0]=encoder;rf_xbox_video[1]=(uint32_t)XVideoGetMode().width;rf_xbox_video[2]=(uint32_t)XVideoGetMode().height;
    rf_xbox_video[3]=progressive|(hdtv<<1)|(((encoder&VIDEO_MODE_720P)!=0)<<2)|(((encoder&VIDEO_MODE_480P)!=0)<<3)|(flicker<<8);
    rf_xbox_video_two_player[3]=(uint32_t)XVideoGetMode().height;
}
/* Offline DXT texture pack beside the XBE (built from the user's own
 * installed archives by tools/dds_pack.c). Absent or disabled in openrf.ini:
 * every texture decodes from the original archives as before. */
static rf_vpp texture_pack;
uint32_t rf_xbox_texture_pack[2]; /* open status+1 (0 never tried), entries */
static void texture_pack_open(void)
{
    int status;
    if(!xbox_settings.compressed_textures)return;
    status=rf_vpp_open(&texture_pack,"D:\\rfdds.vpp");
    rf_xbox_texture_pack[0]=(uint32_t)(status+1);rf_xbox_texture_pack[1]=status?0:texture_pack.count;
    if(!status)rf_materials_set_texture_pack(&texture_pack);
}
static void pacing_settings_load(void)
{
    char text[4096];FILE *f=fopen("D:\\openrf.ini","rb");uint32_t n=0;
    rf_settings_defaults(&xbox_settings);
    if(f){n=(uint32_t)fread(text,1,sizeof(text),f);fclose(f);rf_settings_parse(&xbox_settings,text,n);}
    rf_xbox_pacing[7]=xbox_settings.unknown|(xbox_settings.invalid<<16);
    {extern uint32_t rf_scene_player_tracers;rf_scene_player_tracers=xbox_settings.player_tracers;}
}
/* Start a paced session in the configured mode. Recorded input is consumed
 * one record per update, so a harness disc without openrf.ini stays at 60. */
static void pacing_begin(void)
{
    uint32_t mode=xbox_settings.frame_rate;
    pacing_mode=mode;pacing_last=0;
    rf_tick_frames=1;rf_tick_frames_next=mode==RF_FRAME_RATE_30 || mode==RF_FRAME_RATE_30_SMOOTH?2:1;
    rf_xbox_pacing[0]=mode;rf_xbox_pacing[1]=rf_tick_frames_next;rf_xbox_pacing[4]=rf_xbox_pacing[5]=0;
    /* The game thread outranks the system's ordinary threads. A thread woken
     * from a timed wait gets no priority boost, so at equal priority a busy
     * system/debug thread can hold it for whole quanta after each sleep; the
     * console then lost far more time between updates than it spent working
     * (October 30 logs: ~12 ms busy, 80+ ms per update). */
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_HIGHEST);
}
/* Once per game update, before its pacing wait: busy time is the CPU time
 * since the previous update's wait ended, minus GPU/VBlank waits. */
static void pacing_update(void)
{
    extern uint32_t rf_xbox_wait_total;
    uint64_t now=pacing_clock();uint32_t waits=rf_xbox_wait_total,busy_ms;
    if(!pacing_last){pacing_last=now;pacing_wait_last=waits;return;}
    {uint64_t cycles=now-pacing_last,waited=(uint64_t)(uint32_t)(waits-pacing_wait_last)<<10;
     busy_ms=(uint32_t)((cycles>waited?cycles-waited:0)/733333u);}
    rf_xbox_pacing[3]=busy_ms;
    /* Update size follows the owed time (pacing_wait_done); the earlier
     * auto 60/30 switch is replaced by the PS2 real-frame-time rule. */
    rf_xbox_pacing[1]=rf_tick_frames_next;
}
/* Wait for the next tick in short sleeps (at most 2 ms, as the PC pacer),
 * re-reading the clock after each, so one late wake-up costs little; the
 * last millisecond yields instead of sleeping. Pacing debt the frame clock
 * discarded (stalls beyond its 15-tick limit) is published in milliseconds. */
uint32_t rf_xbox_pacing_discarded_ms;
static void pacing_sleep(void)
{
    uint32_t wait,start=GetTickCount(),slept;
    extern uint32_t rf_xbox_reload_ms[12];if(!rf_xbox_reload_ms[7])rf_xbox_reload_ms[7]=start; /* first paced update after a load */
    while((wait=rf_frame_clock_step(&rf_player_frame_clock,GetTickCount()))!=0){
        if(wait>1)Sleep(wait>2?2:1);else SwitchToThread();}
    slept=GetTickCount()-start;rf_xbox_pacing_sleep[0]+=slept;++rf_xbox_pacing_sleep[1];
    if(slept>rf_xbox_pacing_sleep[2])rf_xbox_pacing_sleep[2]=slept;rf_xbox_pacing_sleep[3]=slept;
    rf_xbox_pacing_discarded_ms=(uint32_t)(rf_player_frame_clock.discarded_units/60u);
}
/* After the wait: the next update covers the owed time (PS2 1fd9e0 frame
 * time, see rf_frame_clock_next), at least two 60ths in the 30 Hz modes.
 * Port limit: at most two 60ths (1/30 s), the step every port system is
 * built for (the 30 Hz mode); several weapon updates reject steps above
 * 0.05 s and 3/60 rounds just above it. The PS2 allows 0.25 s of frame
 * time; the clock keeps that much debt (15 ticks) and pays it in steps. */
static void pacing_wait_done(void)
{
    extern uint32_t rf_xbox_wait_total;pacing_last=pacing_clock();pacing_wait_last=rf_xbox_wait_total;
    rf_tick_frames_next=rf_frame_clock_next(&rf_player_frame_clock,
        pacing_mode==RF_FRAME_RATE_30 || pacing_mode==RF_FRAME_RATE_30_SMOOTH?2u:1u,2u);
    rf_xbox_pacing[1]=rf_tick_frames_next;
}
/* Opt-in tester package: the ordinary authored campaign and live controller
 * path, with no injected input, level override, event or inventory changes.
 * The packager admits only stock assets and this marker in its separate disc. */
static uint32_t tester_profile;
/* Multiplayer level chosen in the PS2 front end: archive name, then level
 * name, 64 bytes each (the campaign-level.bin layout). Empty: campaign. */
static char player_mp_selection[128];
/* The current level is a multiplayer map (levelsm.vpp). */
static uint32_t player_mp_level;
/* PS2 arena data for the PC multiplayer maps the arenas were built from
 * (tools/build_ps2_menu_pack.py): <map>.nav bot paths (section 0x20000) and
 * <map>.ent bot characters (section 0x30000) and <map>.wpt named waypoint
 * lists (section 0x10000), served in place of the map's
 * own sections (docs/MP-BOTS-PS2.md). */
static unsigned char player_mp_nav[16384],player_mp_ent[16384],player_mp_wpt[4096];
uint32_t rf_xbox_mp_paths[6]; /* bytes and status for paths, bot characters, waypoint lists */
static void player_mp_section(rf_vpp *pack,const char *name,size_t stem,const char *suffix,
    unsigned char *buffer,uint32_t capacity,uint32_t type,rf_level *level,uint32_t *report)
{
    rf_vpp_entry e;char file[72];
    memcpy(file,name,stem);strcpy(file+stem,suffix);
    if(rf_vpp_find(pack,file,&e) || e.size>capacity || rf_vpp_read(pack,&e,0,buffer,e.size))return;
    report[0]=e.size;report[1]=(uint32_t)rf_level_override_section(level,type,buffer,e.size);
}
static void player_mp_paths(rf_level *level,const char *name)
{
    rf_vpp pack={0};size_t n=strcspn(name,".");
    memset(rf_xbox_mp_paths,0,sizeof(rf_xbox_mp_paths));
    if(n>60 || rf_vpp_open(&pack,"D:\\ps2menu.vpp"))return;
    player_mp_section(&pack,name,n,".nav",player_mp_nav,sizeof(player_mp_nav),0x20000,level,rf_xbox_mp_paths);
    player_mp_section(&pack,name,n,".ent",player_mp_ent,sizeof(player_mp_ent),0x30000,level,rf_xbox_mp_paths+2);
    player_mp_section(&pack,name,n,".wpt",player_mp_wpt,sizeof(player_mp_wpt),0x10000,level,rf_xbox_mp_paths+4);
    rf_vpp_close(&pack);
}
/* PS2 weapon damage pairs (ps2_damage.txt from the PS2 weapons.tbl) for a
 * multiplayer match, read before the level and its weapons load. */
static void player_ps2_damage_load(void)
{
    static char damage[4096];rf_vpp pack={0};rf_vpp_entry e;
    rf_scene_ps2_damage_text=NULL;rf_scene_ps2_pack_path=NULL;
    if((!rf_scene_mp_bots && rf_scene_mp_players!=2) || rf_vpp_open(&pack,"D:\\ps2menu.vpp"))return;
    rf_scene_ps2_pack_path="D:\\ps2menu.vpp";
    if(!rf_vpp_find(&pack,"ps2_damage.txt",&e) && e.size<sizeof(damage) && !rf_vpp_read(&pack,&e,0,damage,e.size)){
        damage[e.size]=0;rf_scene_ps2_damage_text=damage;}
    rf_vpp_close(&pack);
}
uint32_t rf_xbox_load_stage;
uint32_t rf_xbox_startup_trace[4]; /* sequence,stage,GetTickCount,status */
uint32_t rf_xbox_level_transitions[4]; /* count,last UID,frames at exit,available pages after release */
/* Failed level switch: step (1 player get,2 pose get,3 level open,4 placement,5 item stage,6 player set), status, FNV1a of target level. */
uint32_t rf_xbox_transition_failure[3];
/* Memory after each level release (first rows): available pages, live
 * contiguous blocks, live contiguous pages, committed virtual-memory pages,
 * pool, cache, stack and image pages. */
#define RELOAD_MEMORY_ROWS 16u
uint32_t rf_xbox_reload_memory[RELOAD_MEMORY_ROWS][8];
/* GetTickCount at reload milestones: transition seen, level opened, load
 * section, geometry, collision, lightmaps, scene entry, input/pacing setup;
 * then collision world open, ray probes, sweep probes. */
uint32_t rf_xbox_reload_ms[12];
/* First failing scene_frame return: source line, status, frame. */
uint32_t rf_xbox_frame_failure[3];
#define FRAME_FAIL(expr) do{int frame_status_=(expr);if(frame_status_&&!rf_xbox_frame_failure[1]){rf_xbox_frame_failure[0]=__LINE__;rf_xbox_frame_failure[1]=(uint32_t)frame_status_;rf_xbox_frame_failure[2]=frame;}return frame_status_;}while(0)
uint32_t rf_xbox_event_handoff_probe[2]; /* live refs and pending state after return / after dispatch */
char rf_xbox_transition_target[64]; /* Last successfully opened destination. */
static FILE *player_replay;
/* Crash-harness opt-in: consume replay input on the live 60 Hz frame clock,
 * including presentation skipping, instead of one tick per drawn frame. */
static uint32_t player_replay_paced;
static uint32_t player_replay_size,campaign_exit_uid,campaign_forced_exit_uid,campaign_goal_uid,campaign_goto_uid,campaign_setup_uid,campaign_return_exit_uid,campaign_return_item_uid,campaign_return_place;
static uint32_t campaign_setup_next_uid,campaign_setup_source_uid,campaign_setup_actor_uid,campaign_setup_immediate,campaign_goto_frame;
static uint32_t campaign_disable_auto_uid,campaign_single_fire_uid;
static uint32_t campaign_npc_drop_uid,campaign_npc_drop_frame;
static float campaign_npc_drop_speed;
/* Diagnostic quick-save/quick-load schedule on total replay frames. Legacy
 * file: two u32 (save frame, load frame). Extended: "RFQA", count, then count
 * (frame, kind 1 save / 2 load) pairs in ascending frame order. */
#define QUICK_ACTION_MAX 64u
static uint32_t quick_action_frame[QUICK_ACTION_MAX],quick_action_kind[QUICK_ACTION_MAX];
static uint32_t quick_action_count,quick_action_next;
/* Tester marks go beside the game (tools/get_prop_marks.py reads them). From a
 * disc this fails and the player sees "NOT SAVED". */
static int player_mark_store(const char *text,uint32_t bytes)
{
    FILE *f=fopen("D:\\prop-marks.txt","ab");int failed;
    if(!f)return RF_IO;
    failed=fwrite(text,1,bytes,f)!=bytes;
    if(fclose(f))failed=1;
    return failed?RF_IO:RF_OK;
}
static void quick_actions_reset(void){quick_action_count=quick_action_next=0;}
static int quick_actions_read(FILE *f)
{
    uint32_t words[2],i;quick_actions_reset();
    if(fread(words,sizeof(words),1,f)!=1)return RF_FORMAT;
    if(memcmp(words,"RFQA",4)){
        for(i=0;i<2;i++)if(words[i]!=UINT32_MAX){quick_action_frame[quick_action_count]=words[i];quick_action_kind[quick_action_count++]=i+1;}
        if(quick_action_count==2&&quick_action_frame[1]<quick_action_frame[0]){
            uint32_t t=quick_action_frame[0];quick_action_frame[0]=quick_action_frame[1];quick_action_frame[1]=t;
            quick_action_kind[0]=2;quick_action_kind[1]=1;}
        return fgetc(f)==EOF?RF_OK:RF_FORMAT;}
    if(!words[1]||words[1]>QUICK_ACTION_MAX)return RF_FORMAT;
    for(i=0;i<words[1];i++){uint32_t pair[2];
        if(fread(pair,sizeof(pair),1,f)!=1||(pair[1]<1||pair[1]>3)||(i&&pair[0]<=quick_action_frame[i-1]))return RF_FORMAT;
        quick_action_frame[i]=pair[0];quick_action_kind[i]=pair[1];}
    quick_action_count=words[1];return fgetc(f)==EOF?RF_OK:RF_FORMAT;
}
uint32_t rf_player_replay_diagnostic[4]; /* active, records, consumed, read status */
/* enters,resumes,held polls,status,entry frame,pacing rebases,active,disconnect entries */
volatile uint32_t rf_xbox_pause_diagnostic[8];
static void player_input_close(void)
{
    rf_scene_set_player_feedback_sink(NULL,NULL);
    if(player_replay){fclose(player_replay);player_replay=NULL;}
    rf_player_replay_diagnostic[0]=0;rf_xbox_input_close();rf_xbox_pause_diagnostic[6]=0;
}
static uint32_t profile_milliseconds(void){return GetTickCount();}
/* state:0 boot,1 front end,2 loading/play,3 ended,4 failed; starts,ends,status,
 * available pages after resident release. No storage/replay ABI is changed. */
volatile uint32_t rf_xbox_frontend_diagnostic[5];
/* Per frontend entry: returned polls, neutral/rearmed polls AFTER the latest
 * successful draw, last returned input observation/status, draw calls/returns,
 * last draw status, current boundary (1open,2poll,3draw,4sleep,5loading draw,
 * 6close,7returned,8options,9load preflight). Draw returns include errors. */
volatile uint32_t rf_xbox_frontend_trace[8];
/* Page/selection/last accepted New Game difficulty, for bounded native receipt.
 * Page2 identifies Options,3 Load Game and4 Exit confirmation; root3 is Exit.
 * No scene/input ownership is inferred from this draw-only receipt. */
volatile uint32_t rf_xbox_frontend_menu[3];
/* Explicit source attempts, source enum, outcome enum, RF status. Not restore proof. */
volatile uint32_t rf_xbox_frontend_load[4];
/* Menu audio is an independent cold owner. Admission is read-only: never
 * reset or replace a live/paused scene to make this backend available. */
static int player_menu_audio_idle_status(void)
{
    int status=rf_xbox_menu_audio_idle_status();if(status)return status;
    status=rf_xbox_audio_idle_status();if(status)return status;
    return rf_vpp_checked_idle_status();
}
static int player_frontend_audio_admit(void)
{
    int status;
    if(!tester_profile || player_replay || rf_xbox_pause_diagnostic[6])return RF_RANGE;
    status=rf_scene_session_exit_status();if(status)return status;
    status=rf_xbox_input_idle_status();if(status)return status;
    return player_menu_audio_idle_status();
}
static int player_frontend_audio_begin(uint32_t *owned)
{
    /* PS2 menu sounds live in the locally built PS2 pack under the PC menu
     * sound names (tools/build_ps2_menu_pack.py); absent pack = PC sounds. */
    const char *overlay="D:\\ps2menu.vpp";DWORD attributes,error;int status,idle;
    rf_xbox_menu_audio_config config={"D:\\audio.vpp","D:\\music.vpp",NULL,"music1.wav",1};
    if(!owned)return RF_RANGE;*owned=0;
    /* Same presence rule as the visual owner. An I/O error or present invalid
     * override is never reinterpreted as an absent optional package. */
    attributes=GetFileAttributesA(overlay);
    if(attributes==INVALID_FILE_ATTRIBUTES){
        error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND)overlay=NULL;
        else return RF_IO;
    }else if(attributes&FILE_ATTRIBUTE_DIRECTORY)return RF_FORMAT;
    config.overlay_path=overlay;
    /* Supplied game.tbl selects music1.wav; supplied Bluebeard metadata loops
     * it from frame0. This bounded menu adapter does not replace those parsers. */
    status=rf_xbox_menu_audio_begin(&config);
    if(!status){*owned=1;return RF_OK;}
    printf("MENU_AUDIO begin status%d\n",status);
    /* Optional sound failure may leave a silent visual menu only after its
     * own unwind and every underlying ownership barrier have succeeded. */
    idle=player_menu_audio_idle_status();return idle?idle:RF_OK;
}
static uint32_t player_options_storage_notice=RF_SCENE_OPTIONS_SESSION;
static rf_xbox_input_options player_options_stored;
static int player_audio_options_status;
static uint32_t player_options_storage_flags(const rf_xbox_input_options *options)
{
    if(player_options_storage_notice==RF_SCENE_OPTIONS_STORED &&
       (options->look_sensitivity_percent!=player_options_stored.look_sensitivity_percent ||
        options->invert_y!=player_options_stored.invert_y || options->deadzone_percent!=player_options_stored.deadzone_percent ||
        options->stick_layout!=player_options_stored.stick_layout ||
        options->button_map!=player_options_stored.button_map ||
        options->text_language!=player_options_stored.text_language ||
        options->master_volume_percent!=player_options_stored.master_volume_percent ||
        options->effects_volume_percent!=player_options_stored.effects_volume_percent ||
        options->music_volume_percent!=player_options_stored.music_volume_percent))
        return RF_SCENE_OPTIONS_CHANGED;
    return player_options_storage_notice;
}
static uint32_t player_options_storage_error(int status)
{
    if(rf_xbox_settings_storage_locked())return RF_SCENE_OPTIONS_STORAGE_LOCKED;
    return status==RF_FORMAT || status==RF_RANGE?RF_SCENE_OPTIONS_BLOCKED:RF_SCENE_OPTIONS_STORAGE_ERROR;
}
static void player_options_audio_apply(const rf_xbox_input_options *options)
{
    rf_xbox_audio_options audio={options->master_volume_percent,
        options->effects_volume_percent,options->music_volume_percent};
    /* A native failure retains the backend's requested gains but may leave
     * current voices partially updated. Keep preferences and report this apart
     * from storage; never claim the values were fully applied or unpause audio. */
    player_audio_options_status=rf_xbox_audio_set_options(&audio);
    if(player_audio_options_status)printf("AUDIO_OPTIONS apply status%d\n",player_audio_options_status);
}
static void player_options_restore(void)
{
    rf_xbox_input_options restored;uint32_t degraded=0;
    int status=rf_xbox_settings_storage_load(&restored,&degraded);
    if(!status){
        rf_xbox_input_set_options(&restored);player_options_stored=restored;
        player_options_storage_notice=degraded?RF_SCENE_OPTIONS_RECOVERED:RF_SCENE_OPTIONS_STORED;
    }else player_options_storage_notice=status==RF_NOT_FOUND?RF_SCENE_OPTIONS_MISSING:player_options_storage_error(status);
    {rf_xbox_input_options effective;rf_xbox_input_get_options(&effective);
     int text_status=rf_scene_text_configure("D:\\tables.vpp",effective.text_language);
     player_options_audio_apply(&effective);
     printf("AUTHORED_TEXT language%u status%d\n",effective.text_language,text_status);}
    /* Storage failure must not prevent a session or change safe input defaults.
     * It remains visible on Options, including recovered-but-write-blocked data. */
}
static void player_options_apply(const rf_xbox_input_options *options)
{
    rf_xbox_input_options previous,effective;rf_xbox_input_get_options(&previous);
    rf_xbox_input_set_options(options);rf_xbox_input_get_options(&effective);
    if(previous.master_volume_percent!=effective.master_volume_percent ||
       previous.effects_volume_percent!=effective.effects_volume_percent ||
       previous.music_volume_percent!=effective.music_volume_percent || player_audio_options_status)
        player_options_audio_apply(&effective);
    if(previous.text_language!=effective.text_language){
        int status=rf_scene_text_configure("D:\\tables.vpp",effective.text_language);
        printf("AUTHORED_TEXT language%u status%d\n",effective.text_language,status);
    }
}
/* Called only for one released physical A edge on an explicit Save Settings
 * row. Reset, navigation, disconnect and session transitions never write. */
static void player_options_save(const rf_xbox_input_options *options)
{
    int saved=rf_xbox_settings_storage_save(options);
    if(!saved){player_options_stored=*options;player_options_storage_notice=RF_SCENE_OPTIONS_STORED;}
    else player_options_storage_notice=player_options_storage_error(saved);
}
static uint32_t player_audio_step(uint32_t value,uint32_t decrease)
{
    if(decrease)return value>=RF_XBOX_VOLUME_STEP?value-RF_XBOX_VOLUME_STEP:RF_XBOX_VOLUME_MIN;
    return value<=RF_XBOX_VOLUME_MAX-RF_XBOX_VOLUME_STEP?value+RF_XBOX_VOLUME_STEP:RF_XBOX_VOLUME_MAX;
}
enum player_menu_kind {PLAYER_MENU_FRONTEND,PLAYER_MENU_OPTIONS,PLAYER_MENU_AUDIO,PLAYER_MENU_BUTTONS};
typedef struct player_menu_view {
    uint32_t kind,page,selection,flags,difficulty,load_outcome;
    int session_status,load_status;
    rf_xbox_input_options options;
} player_menu_view;
/* Drain only the accepted navigation's outgoing presentation. Input polling
 * services connection/release latches but dispatches no action, setting or save.
 * Keep the old page's widgets until its body leaves, then the caller performs
 * its existing navigation exactly once. No second canvas or retained callback. */
static int player_menu_departure(void *context,uint32_t frame,uint32_t paused,
    const player_menu_view *view,uint32_t shell)
{
    int status=rf_xbox_menu_begin_departure(shell);rf_scene_input ignored;
    if(status)return status;
    while(!rf_xbox_menu_departure_done()){
        uint32_t flags=view->flags;
        if(!paused)rf_xbox_menu_audio_poll();
        if(!rf_xbox_input_connected())flags|=view->kind==PLAYER_MENU_FRONTEND?
            RF_SCENE_FRONTEND_DISCONNECTED:RF_SCENE_OPTIONS_DISCONNECTED;
        if(view->kind==PLAYER_MENU_FRONTEND)
            status=rf_xbox_frontend_draw(flags,view->session_status,view->page,view->selection,
                view->difficulty,view->load_outcome,view->load_status);
        else if(view->kind==PLAYER_MENU_OPTIONS)
            status=rf_xbox_options_page_draw(view->page,view->selection,flags,
                view->options.look_sensitivity_percent,view->options.invert_y,view->options.deadzone_percent);
        else if(view->kind==PLAYER_MENU_AUDIO)
            status=rf_xbox_audio_options_draw(view->selection,flags,view->options.master_volume_percent,
                view->options.effects_volume_percent,view->options.music_volume_percent);
        else{
            const char *actions[RF_XBOX_BIND_COUNT],*controls[RF_XBOX_BIND_COUNT];uint32_t i;
            for(i=0;i<RF_XBOX_BIND_COUNT;i++){actions[i]=rf_xbox_input_action_label(i);controls[i]=rf_xbox_input_binding_label(i);}
            status=rf_xbox_button_mapping_draw(view->selection,flags,actions,controls);
        }
        if(status)return status;
        Sleep(10);status=rf_xbox_input_poll(context,frame,&ignored);
        if(status && (status!=RF_NOT_FOUND || paused))return status;
    }
    return RF_OK;
}
static int player_audio_options_menu(void *context,uint32_t frame,uint32_t paused,uint32_t *resume)
{
    rf_scene_input input;rf_xbox_input_options options,drawn_options={0};
    uint32_t selection=0,drawn_selection=UINT32_MAX,drawn_flags=UINT32_MAX;
    int status;player_menu_view view={0};
    *resume=0;
    /* An ordinary audio poll may have retried an earlier native failure.
     * Reapply the desired values once on entry to show a current result. */
    rf_xbox_input_get_options(&options);player_options_audio_apply(&options);
    for(;;){
        uint32_t flags=(paused?RF_SCENE_OPTIONS_PAUSED:0)|
            (!rf_xbox_input_connected()?RF_SCENE_OPTIONS_DISCONNECTED:0),pressed,left,right;
        if(!paused)rf_xbox_menu_audio_poll();
        rf_xbox_input_get_options(&options);flags|=player_options_storage_flags(&options);
        if(player_audio_options_status)flags|=RF_SCENE_OPTIONS_AUDIO_ERROR;
        view.kind=PLAYER_MENU_AUDIO;view.selection=selection;view.flags=flags;view.options=options;
        if(selection!=drawn_selection || flags!=drawn_flags ||
           options.master_volume_percent!=drawn_options.master_volume_percent ||
           options.effects_volume_percent!=drawn_options.effects_volume_percent ||
           options.music_volume_percent!=drawn_options.music_volume_percent || rf_xbox_menu_redraw_due()){
            status=rf_xbox_audio_options_draw(selection,flags,options.master_volume_percent,
                options.effects_volume_percent,options.music_volume_percent);if(status)return status;
            drawn_selection=selection;drawn_flags=flags;drawn_options=options;
        }
        Sleep(10);status=rf_xbox_input_poll(context,frame,&input);
        if(status){if(status==RF_NOT_FOUND&&!paused)continue;return status;}
        if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost())continue;
        if(rf_xbox_input_pause_pressed()){
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,paused);if(status)return status;
            *resume=paused;return RF_OK;
        }
        pressed=rf_xbox_input_menu_pressed();
        if(pressed&RF_XBOX_MENU_CANCEL){
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
            return RF_OK;
        }
        if(pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)){
            uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
            if(up!=down){
                selection=(selection+(down?1:RF_SCENE_AUDIO_COUNT-1))%RF_SCENE_AUDIO_COUNT;
                if(!paused)rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_PANEL);
            }
            continue;
        }
        left=!!(pressed&RF_XBOX_MENU_LEFT);right=!!(pressed&RF_XBOX_MENU_RIGHT);
        if(left&&right)continue;
        if(selection==RF_SCENE_AUDIO_BACK){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
                return RF_OK;
            }continue;
        }
        if(selection==RF_SCENE_AUDIO_SAVE){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                player_options_save(&options);drawn_flags=UINT32_MAX;
            }
            continue;
        }
        if(selection==RF_SCENE_AUDIO_DEFAULTS){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                options.master_volume_percent=options.effects_volume_percent=options.music_volume_percent=RF_XBOX_VOLUME_DEFAULT;
                player_options_apply(&options);
            }
            continue;
        }
        if(!left && !right && !(pressed&RF_XBOX_MENU_ACCEPT))continue;
        if(selection==RF_SCENE_AUDIO_MASTER)options.master_volume_percent=player_audio_step(options.master_volume_percent,left);
        else if(selection==RF_SCENE_AUDIO_EFFECTS)options.effects_volume_percent=player_audio_step(options.effects_volume_percent,left);
        else options.music_volume_percent=player_audio_step(options.music_volume_percent,left);
        player_options_apply(&options);
    }
}
static int player_button_mapping_menu(void *context,uint32_t frame,uint32_t paused,uint32_t *resume)
{
    rf_scene_input input;rf_xbox_input_options options;
    uint32_t selection=0,drawn_selection=UINT32_MAX,drawn_flags=UINT32_MAX,drawn_map=UINT32_MAX;
    int status;player_menu_view view={0};
    *resume=0;
    for(;;){
        uint32_t flags=(paused?RF_SCENE_OPTIONS_PAUSED:0)|
            (!rf_xbox_input_connected()?RF_SCENE_OPTIONS_DISCONNECTED:0),pressed,left,right,i;
        if(!paused)rf_xbox_menu_audio_poll();
        rf_xbox_input_get_options(&options);
        view.kind=PLAYER_MENU_BUTTONS;view.selection=selection;view.flags=flags;view.options=options;
        if(selection!=drawn_selection || flags!=drawn_flags || options.button_map!=drawn_map || rf_xbox_menu_redraw_due()){
            const char *actions[RF_XBOX_BIND_COUNT],*controls[RF_XBOX_BIND_COUNT];
            for(i=0;i<RF_XBOX_BIND_COUNT;i++){
                actions[i]=rf_xbox_input_action_label(i);controls[i]=rf_xbox_input_binding_label(i);
            }
            status=rf_xbox_button_mapping_draw(selection,flags,actions,controls);if(status)return status;
            drawn_selection=selection;drawn_flags=flags;drawn_map=options.button_map;
        }
        Sleep(10);status=rf_xbox_input_poll(context,frame,&input);
        if(status){if(status==RF_NOT_FOUND&&!paused)continue;return status;}
        if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost())continue;
        if(rf_xbox_input_pause_pressed()){
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,paused);if(status)return status;
            *resume=paused;return RF_OK;
        }
        pressed=rf_xbox_input_menu_pressed();
        if(pressed&RF_XBOX_MENU_CANCEL){
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
            return RF_OK;
        }
        if(pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)){
            uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
            if(up!=down){
                selection=(selection+(down?1:RF_SCENE_BUTTON_COUNT-1))%RF_SCENE_BUTTON_COUNT;
                if(!paused)rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_PANEL);
            }
            continue;
        }
        if(selection==RF_SCENE_BUTTON_BACK){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
                return RF_OK;
            }continue;
        }
        if(selection==RF_SCENE_BUTTON_DEFAULTS){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                options.button_map=0;player_options_apply(&options);
            }
            continue;
        }
        left=!!(pressed&RF_XBOX_MENU_LEFT);right=!!(pressed&RF_XBOX_MENU_RIGHT);
        if(left&&right)continue;
        if(left || right || (pressed&RF_XBOX_MENU_ACCEPT)){
            uint32_t control=rf_xbox_input_binding_control(selection);
            control=(control+(left?RF_XBOX_BUTTON_COUNT-1:1))%RF_XBOX_BUTTON_COUNT;
            status=rf_xbox_input_rebind(selection,control);if(status)return status;
            /* Accepted Xbox rebinding uses the panel-action class. */
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
        }
    }
}
static int player_options_menu(void *context,uint32_t frame,uint32_t paused,uint32_t *resume)
{
    static const uint32_t game_rows[]={RF_SCENE_OPTIONS_LANGUAGE,
        RF_SCENE_OPTIONS_DEFAULTS,RF_SCENE_OPTIONS_SAVE,RF_SCENE_OPTIONS_BACK};
    static const uint32_t control_rows[]={RF_SCENE_OPTIONS_SENSITIVITY,
        RF_SCENE_OPTIONS_INVERT,RF_SCENE_OPTIONS_DEADZONE,RF_SCENE_OPTIONS_STICK_LAYOUT,
        RF_SCENE_OPTIONS_BUTTONS,RF_SCENE_OPTIONS_BACK};
    rf_scene_input input;rf_xbox_input_options options,drawn_options={0};
    uint32_t page=RF_SCENE_OPTIONS_PAGE_ROOT,category=RF_SCENE_OPTIONS_CATEGORY_GAME,row=0;
    uint32_t drawn_page=UINT32_MAX,drawn_selection=UINT32_MAX,drawn_flags=UINT32_MAX;
    int status;player_menu_view view={0};
    *resume=0;
    for(;;){
        const uint32_t *rows=page==RF_SCENE_OPTIONS_PAGE_CONTROLS?control_rows:game_rows;
        uint32_t row_count=page==RF_SCENE_OPTIONS_PAGE_CONTROLS?
            (uint32_t)(sizeof(control_rows)/sizeof(control_rows[0])):
            (uint32_t)(sizeof(game_rows)/sizeof(game_rows[0]));
        uint32_t selection=page==RF_SCENE_OPTIONS_PAGE_ROOT?category:rows[row];
        uint32_t flags=(paused?RF_SCENE_OPTIONS_PAUSED:0)|
            (!rf_xbox_input_connected()?RF_SCENE_OPTIONS_DISCONNECTED:0),pressed,left,right;
        int direction;
        if(!paused)rf_xbox_menu_audio_poll();
        rf_xbox_input_get_options(&options);
        flags|=player_options_storage_flags(&options);
        if(player_audio_options_status)flags|=RF_SCENE_OPTIONS_AUDIO_ERROR;
        if(options.stick_layout==RF_XBOX_STICK_LAYOUT_SOUTHPAW)flags|=RF_SCENE_OPTIONS_SOUTHPAW;
        view.kind=PLAYER_MENU_OPTIONS;view.page=page;view.selection=selection;view.flags=flags;view.options=options;
        if(page!=drawn_page || selection!=drawn_selection || flags!=drawn_flags ||
           options.look_sensitivity_percent!=drawn_options.look_sensitivity_percent ||
           options.invert_y!=drawn_options.invert_y || options.deadzone_percent!=drawn_options.deadzone_percent ||
           options.text_language!=drawn_options.text_language || rf_xbox_menu_redraw_due()){
            status=rf_xbox_options_page_draw(page,selection,flags,options.look_sensitivity_percent,
                options.invert_y,options.deadzone_percent);if(status)return status;
            drawn_page=page;drawn_selection=selection;drawn_flags=flags;drawn_options=options;
        }
        Sleep(10);status=rf_xbox_input_poll(context,frame,&input);
        if(status){if(status==RF_NOT_FOUND&&!paused)continue;return status;}
        if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost())continue;
        /* Start retains the existing cold-options Back / paused Resume policy. */
        if(rf_xbox_input_pause_pressed()){
            if(!paused)rf_xbox_menu_audio_select(page==RF_SCENE_OPTIONS_PAGE_ROOT?
                RF_XBOX_MENU_AUDIO_CATEGORY:RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,1);if(status)return status;
            *resume=paused;return RF_OK;
        }
        pressed=rf_xbox_input_menu_pressed();
        if(pressed&RF_XBOX_MENU_CANCEL){
            if(!paused)rf_xbox_menu_audio_select(page==RF_SCENE_OPTIONS_PAGE_ROOT?
                RF_XBOX_MENU_AUDIO_CATEGORY:RF_XBOX_MENU_AUDIO_PANEL);
            status=player_menu_departure(context,frame,paused,&view,page==RF_SCENE_OPTIONS_PAGE_ROOT);if(status)return status;
            if(page==RF_SCENE_OPTIONS_PAGE_ROOT)return RF_OK;
            page=RF_SCENE_OPTIONS_PAGE_ROOT;row=0;continue;
        }
        if(pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)){
            uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
            if(up!=down){
                if(page==RF_SCENE_OPTIONS_PAGE_ROOT)
                    category=(category+(down?1:RF_SCENE_OPTIONS_CATEGORY_COUNT-1))%RF_SCENE_OPTIONS_CATEGORY_COUNT;
                else row=(row+(down?1:row_count-1))%row_count;
                if(!paused)rf_xbox_menu_audio_highlight(page==RF_SCENE_OPTIONS_PAGE_ROOT?
                    RF_XBOX_MENU_AUDIO_CATEGORY:RF_XBOX_MENU_AUDIO_PANEL);
            }
            continue;
        }
        if(page==RF_SCENE_OPTIONS_PAGE_ROOT){
            if(!(pressed&RF_XBOX_MENU_ACCEPT))continue;
            if(category==RF_SCENE_OPTIONS_CATEGORY_VIDEO){
                /* Focus exposes the renderer's fixed-console explanation.
                 * No unsupported setting, mutation or persistence is implied. */
                continue;
            }
            if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
            if(category==RF_SCENE_OPTIONS_CATEGORY_BACK){
                status=player_menu_departure(context,frame,paused,&view,1);return status;
            }
            if(category==RF_SCENE_OPTIONS_CATEGORY_AUDIO){
                status=player_audio_options_menu(context,frame,paused,resume);
                if(status || *resume)return status;
                drawn_page=drawn_selection=drawn_flags=UINT32_MAX;
                continue;
            }
            page=category==RF_SCENE_OPTIONS_CATEGORY_CONTROLS?
                RF_SCENE_OPTIONS_PAGE_CONTROLS:RF_SCENE_OPTIONS_PAGE_GAME;
            row=0;continue;
        }
        left=!!(pressed&RF_XBOX_MENU_LEFT);right=!!(pressed&RF_XBOX_MENU_RIGHT);
        if(left&&right)continue;
        direction=right?1:left?-1:0;
        if(selection==RF_SCENE_OPTIONS_BACK){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
                page=RF_SCENE_OPTIONS_PAGE_ROOT;row=0;
            }
            continue;
        }
        if(selection==RF_SCENE_OPTIONS_BUTTONS){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                status=player_menu_departure(context,frame,paused,&view,0);if(status)return status;
                status=player_button_mapping_menu(context,frame,paused,resume);
                if(status || *resume)return status;
                drawn_page=drawn_selection=drawn_flags=UINT32_MAX;
            }
            continue;
        }
        if(selection==RF_SCENE_OPTIONS_SAVE){
            /* One released A edge is the only write request. Left/right, Back,
             * Start, default-reset, hotplug and session transitions never save. */
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                player_options_save(&options);
                drawn_flags=UINT32_MAX;
            }
            continue;
        }
        if(selection==RF_SCENE_OPTIONS_DEFAULTS){
            if(pressed&RF_XBOX_MENU_ACCEPT){
                if(!paused)rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_PANEL);
                options=(rf_xbox_input_options){RF_XBOX_LOOK_SENSITIVITY_DEFAULT,0,
                    RF_XBOX_STICK_DEADZONE_DEFAULT,RF_XBOX_STICK_LAYOUT_STANDARD,0,RF_TEXT_ENGLISH,
                    RF_XBOX_VOLUME_DEFAULT,RF_XBOX_VOLUME_DEFAULT,RF_XBOX_VOLUME_DEFAULT};
                player_options_apply(&options);
            }
            continue;
        }
        if(!direction && !(pressed&RF_XBOX_MENU_ACCEPT))continue;
        if(!direction)direction=1;
        if(selection==RF_SCENE_OPTIONS_INVERT)options.invert_y=!options.invert_y;
        else if(selection==RF_SCENE_OPTIONS_LANGUAGE)
            options.text_language=(options.text_language+(direction>0?1:RF_TEXT_LANGUAGE_COUNT-1))%RF_TEXT_LANGUAGE_COUNT;
        else if(selection==RF_SCENE_OPTIONS_STICK_LAYOUT)
            options.stick_layout=options.stick_layout==RF_XBOX_STICK_LAYOUT_STANDARD?
                RF_XBOX_STICK_LAYOUT_SOUTHPAW:RF_XBOX_STICK_LAYOUT_STANDARD;
        else if(selection==RF_SCENE_OPTIONS_SENSITIVITY){
            if(direction>0){
                if(options.look_sensitivity_percent<RF_XBOX_LOOK_SENSITIVITY_MAX)
                    options.look_sensitivity_percent+=RF_XBOX_LOOK_SENSITIVITY_STEP;
            }else if(options.look_sensitivity_percent>RF_XBOX_LOOK_SENSITIVITY_MIN)
                options.look_sensitivity_percent-=RF_XBOX_LOOK_SENSITIVITY_STEP;
        }else if(selection==RF_SCENE_OPTIONS_DEADZONE){
            if(direction>0){if(options.deadzone_percent<RF_XBOX_STICK_DEADZONE_MAX)
                options.deadzone_percent+=RF_XBOX_STICK_DEADZONE_STEP;}
            else if(options.deadzone_percent>RF_XBOX_STICK_DEADZONE_MIN)
                options.deadzone_percent-=RF_XBOX_STICK_DEADZONE_STEP;
        }else continue;
        player_options_apply(&options);
    }
}
static int player_message_history_menu(void *context,uint32_t frame,uint32_t *resume)
{
    rf_scene_input input;
    uint32_t count=rf_scene_message_history_count(),index=count?count-1:0,page=0,pages=1;
    uint32_t drawn_index=UINT32_MAX,drawn_page=UINT32_MAX,drawn_flags=UINT32_MAX;
    int status;
    *resume=0;
    /* Called only inside player_pause_menu: it remains the sole owner of
     * paused input/audio and the eventual frame-clock rebase. */
    for(;;){
        uint32_t flags=!rf_xbox_input_connected()?RF_SCENE_HISTORY_DISCONNECTED:0,pressed;
        if(index!=drawn_index || page!=drawn_page || flags!=drawn_flags){
            status=rf_xbox_message_history_draw(index,page,flags,&pages);if(status)return status;
            drawn_index=index;drawn_page=page;drawn_flags=flags;
        }
        Sleep(10);status=rf_xbox_input_poll(context,frame,&input);if(status)return status;
        if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost())continue;
        if(rf_xbox_input_pause_pressed()){*resume=1;return RF_OK;}
        pressed=rf_xbox_input_menu_pressed();
        if(pressed&RF_XBOX_MENU_CANCEL)return RF_OK;
        if(pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)){
            uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
            if(up!=down){
                if(up&&index){--index;page=0;}
                else if(down&&index+1<count){++index;page=0;}
            }
            continue;
        }
        if(pressed&(RF_XBOX_MENU_LEFT|RF_XBOX_MENU_RIGHT)){
            uint32_t left=!!(pressed&RF_XBOX_MENU_LEFT),right=!!(pressed&RF_XBOX_MENU_RIGHT);
            if(left!=right){if(left&&page)--page;else if(right&&page+1<pages)++page;}
        }
    }
}
static int player_frontend_present(uint32_t flags,int session_status,
    uint32_t page,uint32_t selection,uint32_t difficulty,uint32_t load_outcome,int load_status)
{
    int status;
    rf_xbox_frontend_trace[7]=(flags&RF_SCENE_FRONTEND_LOADING)?5:3;
    ++rf_xbox_frontend_trace[4];rf_xbox_frontend_trace[1]=0;
    status=rf_xbox_frontend_draw(flags,session_status,page,selection,difficulty,load_outcome,load_status);
    rf_xbox_frontend_trace[6]=(uint32_t)status;++rf_xbox_frontend_trace[5];
    return status;
}
/* PS2 Multiplayer (Xbox PS2 menus): Choose Mode, then the setup screen.
 * The main menu entry reads BOT MATCH. Choose Mode offers two routes: one
 * player against the bots, or two players in split screen against them (it
 * needs a second controller; docs/SPLIT-SCREEN-2P.md). *start is set when
 * START GAME is accepted; otherwise the caller returns to the main menu. */
/* PLAYER NAME (state 0x17, 26b870 for one human): d-pad up/down wraps 6
 * rows, left/right wraps 13 columns skipping repeats of the same key;
 * cross on a letter appends it (at most 30 characters and 200 pixels),
 * on backspace removes one, on Space adds a space, on Accept finishes;
 * circle removes one; triangle goes back (or, once accepted, reopens).
 * Returns 1 accepted, 0 back. The name is the human's (+0x144). */
static char player_mp_names[2][32];
/* Menu presses for a setup screen: player 2's own screens take either pad. */
static int player_ps2_pressed(uint32_t player,uint32_t *pressed)
{
    rf_scene_input input;int status;
    *pressed=rf_xbox_input_menu_pressed();if(!player)return RF_OK;
    status=rf_xbox_input_poll_second(NULL,0,&input);if(status && status!=RF_NOT_FOUND)return status;
    *pressed|=rf_xbox_input_second_menu_pressed();return RF_OK;
}
/* player 0 or 1; players 2 titles the screen with whose name it is. */
static int player_ps2_name(uint32_t player,uint32_t players,uint32_t *accepted)
{
    char *player_mp_name=player_mp_names[player];
    uint32_t row=0,col=0,done=0,start=GetTickCount(),level=0,drawn=0;int status;size_t n;
    *accepted=0;
    for(;;){
        rf_scene_input input;uint32_t pressed;
        rf_xbox_menu_audio_poll();
        status=rf_xbox_input_poll(NULL,0,&input);
        if(status && status!=RF_NOT_FOUND)return status;
        if(level<255){uint32_t t=GetTickCount()-start;level=t>=120u?255u:t*255u/120u;drawn=0;}
        if(!drawn || rf_xbox_menu_redraw_due()){status=rf_xbox_ps2_mp_name_frame(players==2?player+1:0,player_mp_name,row,col,done,level);if(status)return status;drawn=1;}
        if(status || !rf_xbox_input_connected() || rf_xbox_input_connection_lost()){Sleep(10);continue;}
        status=player_ps2_pressed(player,&pressed);if(status)return status;
        if(level<255)pressed=0;
        if(!done){
            unsigned char was=rf_xbox_ps2_mp_name_char(row,col);
            if(pressed&RF_XBOX_MENU_UP){row=(row+5)%6;drawn=0;rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);}
            if(pressed&RF_XBOX_MENU_DOWN){row=(row+1)%6;drawn=0;rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);}
            if(pressed&RF_XBOX_MENU_LEFT){was=rf_xbox_ps2_mp_name_char(row,col);do col=(col+12)%13;while(rf_xbox_ps2_mp_name_char(row,col)==was);drawn=0;rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);}
            if(pressed&RF_XBOX_MENU_RIGHT){was=rf_xbox_ps2_mp_name_char(row,col);do col=(col+1)%13;while(rf_xbox_ps2_mp_name_char(row,col)==was);drawn=0;rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);}
            if(pressed&RF_XBOX_MENU_ACCEPT){
                unsigned char key=rf_xbox_ps2_mp_name_char(row,col);n=strlen(player_mp_name);drawn=0;
                if(key==0xacu){if(n)player_mp_name[n-1]=0;}
                else if(key=='$'){*accepted=1;return RF_OK;} /* one human: on to the next screen */
                else if(n<30){
                    player_mp_name[n]=(char)(key=='#'?' ':key);player_mp_name[n+1]=0;
                    if(rf_xbox_ps2_mp_name_width(player_mp_name)>200u)player_mp_name[n]=0;
                }
            }
            if(pressed&RF_XBOX_MENU_CANCEL){n=strlen(player_mp_name);if(n)player_mp_name[n-1]=0;drawn=0;}
        }
        if(pressed&RF_XBOX_MENU_BACK){
            rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
            if(done){done=0;drawn=0;}else return RF_OK;
        }
        Sleep(10);
    }
}
/* The name screens in order; last starts at the last player's (coming back
 * from CHARACTER). *accepted 0: back out of the first one. */
static int player_ps2_names(uint32_t players,uint32_t last,uint32_t *accepted)
{
    uint32_t player=last?players-1:0,named;int status;*accepted=0;
    for(;;){
        status=player_ps2_name(player,players,&named);if(status)return status;
        if(named){if(++player==players){*accepted=1;return RF_OK;}}
        else if(!player--)return RF_OK;
    }
}
/* The setup values persist between matches, as the PS2's globals do. */
static rf_xbox_ps2_multi player_mp_setup;static uint32_t player_mp_setup_ready;
/* MP OPTIONS entry (1ec310): selection 0; the bots entry kept only while
 * the environment's list has it, no bots forcing skill 0. */
static void player_ps2_options_enter(rf_xbox_ps2_multi *m,uint32_t *saved_skill)
{
    m->selection=RF_XBOX_PS2_MP_BOTS;
    if(m->values[RF_XBOX_PS2_MP_BOTS]>=rf_xbox_ps2_multi_count(m,RF_XBOX_PS2_MP_BOTS))m->values[RF_XBOX_PS2_MP_BOTS]=0;
    if(!m->values[RF_XBOX_PS2_MP_BOTS])m->values[RF_XBOX_PS2_MP_SKILL]=0;
    *saved_skill=m->values[RF_XBOX_PS2_MP_BOTS]; /* 1ec310 stores the bots index in 2ac76c */
}
/* Player vs. Bots: PLAYER NAME (0x17), CHARACTER (0x18, input 26c880),
 * ENVIRONMENT (0x16, 26a970) and MP OPTIONS (0x15, 1ebeb0), each fading
 * in over 120 ms (1e2230(0x78)) with no input until it ends. Triangle
 * (Y) steps back a screen. */
static int player_ps2_multi(uint32_t *start,uint32_t options)
{
    rf_xbox_ps2_multi m;uint32_t drawn=0,fade=GetTickCount(),saved_skill=0;int status;
    if(!player_mp_setup_ready){
        /* PS2 defaults 1ddb20: 2 bots, skill 2, 15 kills, 15 minutes. */
        memset(&player_mp_setup,0,sizeof(player_mp_setup));
        rf_xbox_ps2_multi_indices(&player_mp_setup,2,2,15,15);player_mp_setup.players=1;player_mp_setup.second_character=1;player_mp_setup_ready=1;
    }
    m=player_mp_setup;m.loading=0;m.name=player_mp_names[0];m.second_name=player_mp_names[1];m.player=0;m.level=255;
    /* options: straight to MP OPTIONS (state 0x15, from MP STATS). */
    if(options){m.step=RF_XBOX_PS2_MP_SETUP;player_ps2_options_enter(&m,&saved_skill);m.level=0;}
    else{m.step=RF_XBOX_PS2_MP_MODE;m.selection=0;}
    m.second_ready=rf_xbox_input_second_connected();
    *start=0;
#define PLAYER_MP_STEP(next) do{m.step=(next);m.level=0;fade=GetTickCount();drawn=0;}while(0)
    for(;;){
        rf_scene_input input;uint32_t pressed;
        rf_xbox_menu_audio_poll();
        status=rf_xbox_input_poll(NULL,0,&input);
        if(status && status!=RF_NOT_FOUND)return status;
        if(m.level<255){uint32_t t=GetTickCount()-fade;m.level=t>=120u?255u:t*255u/120u;drawn=0;}
        if(!drawn || rf_xbox_menu_redraw_due()){status=rf_xbox_ps2_multi_frame(&m);if(status)return status;drawn=1;}
        if(status || !rf_xbox_input_connected() || rf_xbox_input_connection_lost()){Sleep(10);continue;}
        status=player_ps2_pressed(m.step==RF_XBOX_PS2_MP_CHARACTER_STEP?m.player:0,&pressed);if(status)return status;
        if(m.level<255)pressed=0;
        if(m.step==RF_XBOX_PS2_MP_MODE){
            if(pressed&RF_XBOX_MENU_CANCEL){rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);return RF_OK;}
            uint32_t ready=rf_xbox_input_second_connected();
            if(ready!=m.second_ready){m.second_ready=ready;if(!ready)m.selection=0;drawn=0;}
            if((pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)) && m.second_ready){
                m.selection^=1;drawn=0;rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);
            }
            if(pressed&RF_XBOX_MENU_ACCEPT){
                uint32_t named;
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
                m.players=m.selection+1;m.player=0;
                /* 1e3d10: PLAYER NAME (0x17) first, once per player. */
                status=player_ps2_names(m.players,0,&named);if(status)return status;
                if(named)PLAYER_MP_STEP(RF_XBOX_PS2_MP_CHARACTER_STEP);
                drawn=0;
            }
        }else if(m.step==RF_XBOX_PS2_MP_CHARACTER_STEP || m.step==RF_XBOX_PS2_MP_ENVIRONMENT_STEP){
            /* 26c880 / 26a970: left/right wrap the list; cross goes on (one
             * human: CHARACTER straight to ENVIRONMENT); triangle back. */
            uint32_t row=m.step==RF_XBOX_PS2_MP_CHARACTER_STEP?RF_XBOX_PS2_MP_CHARACTER:RF_XBOX_PS2_MP_ENVIRONMENT;
            uint32_t *value=row==RF_XBOX_PS2_MP_CHARACTER && m.player?&m.second_character:&m.values[row];
            uint32_t n=rf_xbox_ps2_multi_count(&m,row),right=!!(pressed&RF_XBOX_MENU_RIGHT);
            if((pressed&(RF_XBOX_MENU_LEFT|RF_XBOX_MENU_RIGHT)) && right!=!!(pressed&RF_XBOX_MENU_LEFT)){
                *value=(*value+(right?1:n-1))%n;drawn=0;
                rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);
            }
            if(pressed&RF_XBOX_MENU_ACCEPT){
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);player_mp_setup=m;
                if(row==RF_XBOX_PS2_MP_CHARACTER && m.player+1<m.players){m.player=1;PLAYER_MP_STEP(RF_XBOX_PS2_MP_CHARACTER_STEP);}
                else if(row==RF_XBOX_PS2_MP_CHARACTER){m.player=0;PLAYER_MP_STEP(RF_XBOX_PS2_MP_ENVIRONMENT_STEP);}
                else{PLAYER_MP_STEP(RF_XBOX_PS2_MP_SETUP);player_ps2_options_enter(&m,&saved_skill);}
            }else if(pressed&RF_XBOX_MENU_BACK){
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);player_mp_setup=m;
                if(row==RF_XBOX_PS2_MP_ENVIRONMENT){m.player=m.players-1;PLAYER_MP_STEP(RF_XBOX_PS2_MP_CHARACTER_STEP);}
                else if(m.player){m.player=0;PLAYER_MP_STEP(RF_XBOX_PS2_MP_CHARACTER_STEP);}
                else{
                    uint32_t named;
                    status=player_ps2_names(m.players,1,&named);if(status)return status;
                    if(named)PLAYER_MP_STEP(RF_XBOX_PS2_MP_CHARACTER_STEP);
                    else{m.step=RF_XBOX_PS2_MP_MODE;m.selection=m.players-1;m.level=255;}
                    drawn=0;
                }
            }
        }else{
            /* 1ebeb0: up/down wrap the six entries, skipping Skill with no
             * bots; triangle back; the entry takes the rest of the input. */
            uint32_t sel=m.selection-RF_XBOX_PS2_MP_BOTS,skill=m.values[RF_XBOX_PS2_MP_SKILL],bots=m.values[RF_XBOX_PS2_MP_BOTS];
            if(pressed&RF_XBOX_MENU_UP){
                sel=(sel+5)%6;if(sel==1 && !bots)sel=(sel+5)%6;
                rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);drawn=0;
            }
            if(pressed&RF_XBOX_MENU_DOWN){
                sel=(sel+1)%6;if(sel==1 && !bots)sel=(sel+1)%6;
                rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);drawn=0;
            }
            m.selection=RF_XBOX_PS2_MP_BOTS+sel;
            if(pressed&RF_XBOX_MENU_BACK){
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);player_mp_setup=m;
                PLAYER_MP_STEP(RF_XBOX_PS2_MP_ENVIRONMENT_STEP);Sleep(10);continue;
            }
            if(m.selection<RF_XBOX_PS2_MP_OPTIONS){
                /* 1e3750: right or cross +1, left -1, wrapping the list. */
                uint32_t row=m.selection,n=rf_xbox_ps2_multi_count(&m,row);
                if(pressed&(RF_XBOX_MENU_RIGHT|RF_XBOX_MENU_ACCEPT)){m.values[row]=(m.values[row]+1)%n;drawn=0;}
                if(pressed&RF_XBOX_MENU_LEFT){m.values[row]=(m.values[row]+n-1)%n;drawn=0;}
                if(pressed&(RF_XBOX_MENU_RIGHT|RF_XBOX_MENU_ACCEPT|RF_XBOX_MENU_LEFT))rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);
                /* 1ebeb0 tail: with bots, skill 0 steps on past it. */
                if(m.values[RF_XBOX_PS2_MP_BOTS] && !m.values[RF_XBOX_PS2_MP_SKILL])m.values[RF_XBOX_PS2_MP_SKILL]=skill==1?4:1;
                /* 1ec530: bots to none keeps the skill aside; back restores it. */
                if(!m.values[RF_XBOX_PS2_MP_BOTS] && bots){saved_skill=m.values[RF_XBOX_PS2_MP_SKILL];m.values[RF_XBOX_PS2_MP_SKILL]=0;}
                else if(m.values[RF_XBOX_PS2_MP_BOTS] && !bots)m.values[RF_XBOX_PS2_MP_SKILL]=saved_skill;
            }else if((pressed&RF_XBOX_MENU_ACCEPT) && m.selection==RF_XBOX_PS2_MP_OPTIONS){
                /* Player 1 Options: the port's options menu. */
                uint32_t resume=0;
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
                status=player_options_menu(NULL,0,0,&resume);if(status)return status;
                drawn=0;
            }else if(pressed&RF_XBOX_MENU_ACCEPT){
                /* START GAME (1ecbc0): the listed values go to 1ddaa0. */
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
                m.loading=1;status=rf_xbox_ps2_multi_frame(&m);if(status)return status;
                memset(player_mp_selection,0,sizeof(player_mp_selection));
                strcpy(player_mp_selection,"levelsm.vpp");
                strncpy(player_mp_selection+64,rf_xbox_ps2_multi_level(m.values[RF_XBOX_PS2_MP_ENVIRONMENT]),63);
                rf_xbox_ps2_multi_rules(&m,&rf_scene_mp_bots,&rf_scene_mp_kill_limit,&rf_scene_mp_time_limit);
                memcpy(rf_scene_mp_player_name,player_mp_names[0],sizeof(rf_scene_mp_player_name));
                rf_scene_mp_players=m.players;
                if(m.players==2){
                    const char *skin,*entity=rf_xbox_ps2_multi_character(m.second_character,&skin);
                    memcpy(rf_scene_mp_second_name,player_mp_names[1],sizeof(rf_scene_mp_second_name));
                    if(!rf_scene_mp_player_name[0])strcpy(rf_scene_mp_player_name,"Player 1");
                    if(!rf_scene_mp_second_name[0])strcpy(rf_scene_mp_second_name,"Player 2");
                    memset(rf_scene_mp_second_class,0,32);memset(rf_scene_mp_second_skin,0,32);
                    strncpy(rf_scene_mp_second_class,entity,31);strncpy(rf_scene_mp_second_skin,skin,31);
                }
                {const char *skin;const char *entity=rf_xbox_ps2_multi_character(m.values[RF_XBOX_PS2_MP_CHARACTER],&skin);
                 memset(rf_scene_mp_player_class,0,32);memset(rf_scene_mp_player_skin,0,32);
                 strncpy(rf_scene_mp_player_class,entity,31);strncpy(rf_scene_mp_player_skin,skin,31);}
                m.loading=0;player_mp_setup=m;
                /* The skill also sets the game difficulty (1ddaa0 copies it to 2abeec). */
                (void)rf_scene_session_set_difficulty(rf_xbox_ps2_multi_skill(&m));
                *start=1;return RF_OK;
            }
        }
        Sleep(10);
    }
#undef PLAYER_MP_STEP
}
/* MP STATS after a match (PS2 state 0x1a, 2399a0/239570): rows taken at
 * the end of the match, shown when the front end opens. */
static rf_scene_mp_stats_row player_mp_stats_rows[17];static uint32_t player_mp_stats_count,player_mp_stats_elapsed;
enum {PLAYER_MP_STATS_MENU,PLAYER_MP_STATS_OPTIONS,PLAYER_MP_STATS_REPLAY};
static int player_mp_stats(uint32_t *choice)
{
    uint32_t drawn=0,start=GetTickCount(),level=0;int status;
    *choice=PLAYER_MP_STATS_MENU;
    for(;;){
        rf_scene_input input;uint32_t pressed;
        rf_xbox_menu_audio_poll();
        /* 239950: fade in over 0.7 s; the screen redraws while it runs. */
        if(level<255){uint32_t t=GetTickCount()-start;level=t>=700u?255u:t*255u/700u;drawn=0;}
        status=rf_xbox_input_poll(NULL,0,&input);
        if(status && status!=RF_NOT_FOUND)return status;
        if(!drawn || rf_xbox_menu_redraw_due()){
            status=rf_xbox_ps2_mp_stats_frame(player_mp_stats_rows,player_mp_stats_count,player_mp_stats_elapsed,level);if(status)return status;drawn=1;
        }
        if(status || !rf_xbox_input_connected() || rf_xbox_input_connection_lost()){Sleep(10);continue;}
        pressed=level<255?0:rf_xbox_input_menu_pressed(); /* 2399a0: input once the fade-in ends */
        /* 239570: cross -> MP OPTIONS (0x15), circle -> replay (state 4),
         * square -> main menu (239560); one human, so no PLAYER 2 notice. */
        if(pressed&(RF_XBOX_MENU_ACCEPT|RF_XBOX_MENU_CANCEL|RF_XBOX_MENU_ALTERNATE)){
            rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
            *choice=(pressed&RF_XBOX_MENU_ACCEPT)?PLAYER_MP_STATS_OPTIONS:(pressed&RF_XBOX_MENU_CANCEL)?PLAYER_MP_STATS_REPLAY:PLAYER_MP_STATS_MENU;
            return RF_OK;
        }
        Sleep(10);
    }
}
/* PS2 movies (docs/FMV-PLAN.md): 204a90 plays data\movies\<name>.pss at 30
 * pictures a second; with mode bits 1 and 2 clear a button press stops it
 * after the first 60 pictures. The file is read up to MOVIE_AHEAD pictures
 * ahead of the screen so that two full blocks of sound (about 0.17 s) stay
 * queued. The first picture is shown and the sound started on the same tick;
 * that tick is the movie clock. Every picture is an I picture, so one more
 * than a frame late is skipped without decoding and the pictures keep time
 * with the sound. An absent file plays nothing. The sound plays at the music
 * level through the streamed music voice when the audio backend is free
 * (always at start-up).
 * Harness: status, pictures shown, pictures decoded, late pictures skipped,
 * decode ms, colour conversion ms, present ms, elapsed ms, audio frames
 * queued, times the sound ran dry, audio frames buffered at the start,
 * pictures read ahead at most. */
uint32_t rf_xbox_movie_diagnostic[12];
/* Measurement only (D:\\moviebench.flag present): each movie's counters,
 * logo/intro/ending, plus [3][0]=1 once all three have played. */
uint32_t rf_xbox_movie_bench[4][12];
#define MOVIE_AHEAD 16u
#define MOVIE_BLOCK 4096u
typedef struct player_movie_state {
    rf_pss *pss;uint32_t eof,head,count;
    struct {uint8_t *data;uint32_t bytes,capacity;} units[MOVIE_AHEAD];
} player_movie_state;
/* Sound for the voice: whole blocks only until the file has been read out. */
static uint32_t player_movie_fill(void *context,int16_t *stereo,uint32_t frames)
{
    player_movie_state *m=context;uint32_t n;
    if(!m->eof && rf_pss_audio_available(m->pss)<MOVIE_BLOCK)return 0;
    n=rf_pss_audio_read(m->pss,stereo,frames);rf_xbox_movie_diagnostic[8]+=n;return n;
}
/* Reads pictures ahead until two blocks of sound are buffered (always at
 * least one picture waiting), the queue is full or the file ends. */
static int player_movie_read_ahead(player_movie_state *m)
{
    while(!m->eof && m->count<MOVIE_AHEAD && (!m->count || rf_pss_audio_available(m->pss)<2*MOVIE_BLOCK)){
        const uint8_t *unit;uint32_t bytes,slot;int status=rf_pss_next_unit(m->pss,&unit,&bytes);
        if(status==RF_NOT_FOUND){m->eof=1;break;}
        if(status)return status;
        if(bytes<4 || unit[0] || unit[1] || unit[2]!=1)continue;
        slot=(m->head+m->count)%MOVIE_AHEAD;
        if(m->units[slot].capacity<bytes){
            uint8_t *grown=realloc(m->units[slot].data,bytes);if(!grown)return RF_RANGE;
            m->units[slot].data=grown;m->units[slot].capacity=bytes;
        }
        memcpy(m->units[slot].data,unit,bytes);m->units[slot].bytes=bytes;++m->count;
        if(m->count>rf_xbox_movie_diagnostic[11])rf_xbox_movie_diagnostic[11]=m->count;
    }
    return RF_OK;
}
static int player_movie_picture(rf_mpeg2_intra *decoder,const uint8_t *unit,uint32_t bytes,uint32_t *shown_out)
{
    uint32_t decoded=0,t0=GetTickCount(),t1,luma_pitch,chroma_pitch,x,y,w,h;uint8_t *luma,*chroma;
    int status=rf_mpeg2_intra_decode(decoder,unit,bytes,&decoded);if(status)return status;
    t1=GetTickCount();rf_xbox_movie_diagnostic[4]+=t1-t0;
    if(!decoded){*shown_out=0;return RF_OK;}
    ++rf_xbox_movie_diagnostic[2];
    w=decoder->width&~1u;h=decoder->height&~1u;
    status=rf_xbox_movie_planes(w,h,&luma,&luma_pitch,&chroma,&chroma_pitch);if(status)return status;
    /* Copy into the GPU's textures front to back (write-combined memory);
     * the GPU converts to RGB as it draws (movie_fragment). */
    for(y=0;y<h;y++)memcpy(luma+y*luma_pitch,decoder->planes[0]+y*decoder->stride[0],w);
    for(y=0;y<h/2;y++){
        const uint8_t *u=decoder->planes[1]+y*decoder->stride[1],*v=decoder->planes[2]+y*decoder->stride[2];
        uint32_t *out=(uint32_t *)(chroma+y*chroma_pitch);
        for(x=0;x+1<w/2;x+=2)out[x/2]=(uint32_t)u[x]|(uint32_t)v[x]<<8|(uint32_t)u[x+1]<<16|(uint32_t)v[x+1]<<24;
    }
    rf_xbox_movie_diagnostic[5]+=GetTickCount()-t1;*shown_out=1;
    return RF_OK;
}
static int player_movie(const char *path,uint32_t mode)
{
    player_movie_state *m;rf_mpeg2_intra *decoder;uint32_t index=0,start=0,input_owned=0,audio_owned=0,ready=0,skipped=0,i;
    rf_pss *pss=NULL;int status=rf_pss_open(&pss,path);
    memset(rf_xbox_movie_diagnostic,0,sizeof(rf_xbox_movie_diagnostic));
    if(status==RF_NOT_FOUND)return RF_OK;
    if(status){rf_xbox_movie_diagnostic[0]=(uint32_t)status;return status;}
    m=calloc(1,sizeof(*m));decoder=malloc(sizeof(*decoder));
    if(!m || !decoder || rf_mpeg2_intra_open(decoder,720,576)){free(m);free(decoder);rf_pss_close(pss);rf_xbox_movie_diagnostic[0]=(uint32_t)RF_RANGE;return RF_RANGE;}
    m->pss=pss;
    /* Open the input and audio owners when nobody holds them (start-up);
     * otherwise use the open ones: the caller has paused their voices. */
    if(rf_xbox_input_idle_status()==RF_OK){if(!rf_xbox_input_open())input_owned=1;}
    else input_owned=2;
    if(rf_xbox_audio_idle_status()==RF_OK){if(!rf_xbox_audio_open())audio_owned=1;}
    else if(rf_xbox_audio_ready())audio_owned=2;
    for(;;){
        uint32_t shown=0,t,slot;
        status=player_movie_read_ahead(m);if(status)break;
        if(!m->count){status=RF_NOT_FOUND;break;}
        slot=m->head;m->head=(m->head+1)%MOVIE_AHEAD;--m->count;
        if(!ready){
            /* First picture: decode it, queue the sound read ahead with it,
             * then show it and start the sound together. */
            status=player_movie_picture(decoder,m->units[slot].data,m->units[slot].bytes,&shown);if(status)break;
            if(!shown)continue;
            rf_xbox_movie_diagnostic[10]=rf_pss_audio_available(pss);
            if(audio_owned){status=rf_xbox_movie_audio_feed(player_movie_fill,m);if(status)break;}
            t=GetTickCount();status=rf_xbox_movie_present();if(status)break;
            if(audio_owned){status=rf_xbox_movie_audio_start();if(status)break;}
            start=GetTickCount();rf_xbox_movie_diagnostic[6]+=start-t;
            ready=1;index=1;rf_xbox_movie_diagnostic[1]=1;continue;
        }
        if(audio_owned){status=rf_xbox_movie_audio_feed(player_movie_fill,m);if(status)break;}
        else {static int16_t discard[4096*2];while(rf_pss_audio_read(pss,discard,4096)) {}}
        {
            /* Picture n is due when the sound reaches n/30 s (1600 frames a
             * picture); without sound, by the tick clock. */
            uint32_t due=start+index*1000u/30u,sound=index*1600u;++index;
            if(audio_owned?rf_xbox_movie_audio_position()>sound+1600u:(int32_t)(GetTickCount()-due)>33){++rf_xbox_movie_diagnostic[3];continue;}
            status=player_movie_picture(decoder,m->units[slot].data,m->units[slot].bytes,&shown);if(status)break;
            if(!shown){--index;continue;}
            while(audio_owned && !(m->eof && !rf_pss_audio_available(pss) && !rf_xbox_movie_audio_queued())?
                  rf_xbox_movie_audio_position()<sound:(int32_t)(GetTickCount()-due)<0){ /* sound over: tick clock */
                if(audio_owned){status=rf_xbox_movie_audio_feed(player_movie_fill,m);if(status)break;}
                Sleep(1);
            }
            if(status)break;
            t=GetTickCount();status=rf_xbox_movie_present();if(status)break;
            rf_xbox_movie_diagnostic[6]+=GetTickCount()-t;++rf_xbox_movie_diagnostic[1];
        }
        rf_xbox_movie_diagnostic[7]=GetTickCount()-start;
        if(audio_owned)rf_xbox_movie_diagnostic[9]=rf_xbox_movie_audio_restarts();
        if(input_owned && !(mode&2u) && index>60){
            rf_scene_input input;
            if(rf_xbox_input_poll(NULL,0,&input)==RF_OK &&
               ((rf_xbox_input_menu_pressed()&(RF_XBOX_MENU_ACCEPT|RF_XBOX_MENU_CANCEL|RF_XBOX_MENU_BACK)) || rf_xbox_input_pause_pressed())){skipped=1;break;}
        }
    }
    if(status==RF_NOT_FOUND && !skipped){
        /* The end: let the queued sound finish, at most half a second. */
        uint32_t limit=GetTickCount()+500u;
        while(audio_owned && rf_xbox_movie_audio_queued() && (int32_t)(GetTickCount()-limit)<0){
            if(rf_xbox_movie_audio_feed(player_movie_fill,m))break;
            Sleep(5);
        }
    }
    if(status==RF_NOT_FOUND)status=RF_OK;
    rf_xbox_movie_diagnostic[0]=(uint32_t)status;if(ready)rf_xbox_movie_diagnostic[7]=GetTickCount()-start;
    rf_xbox_movie_close();
    if(audio_owned){rf_xbox_movie_diagnostic[9]=rf_xbox_movie_audio_restarts();(void)rf_xbox_movie_audio_stop();if(audio_owned==1)rf_xbox_audio_close();}
    if(input_owned==1)rf_xbox_input_close();
    for(i=0;i<MOVIE_AHEAD;i++)free(m->units[i].data);
    free(m);rf_mpeg2_intra_close(decoder);free(decoder);rf_pss_close(pss);
    return status;
}
/* A movie over open menus or a session: their voices and input pause for
 * it, and the session's clock restarts after it as after the pause menu. */
static int player_movie_over(const char *path,uint32_t mode)
{
    int status,resumed;
    rf_xbox_input_set_paused(1);
    status=rf_xbox_audio_ready()?rf_xbox_audio_set_paused(1):RF_OK;
    if(!status)status=player_movie(path,mode);
    resumed=rf_xbox_audio_ready()?rf_xbox_audio_set_paused(0):RF_OK;
    rf_xbox_input_set_paused(0);
    rf_player_frame_clock.last_ms=rf_player_frame_clock.last_present_ms=GetTickCount();
    rf_player_frame_clock.credit=rf_player_frame_clock.skipped=0;
    return status?status:resumed;
}
static uint32_t player_intro_pending;
static int player_frontend(uint32_t ended,int session_status,char saved_level[64],uint32_t *dashboard_exit)
{
    rf_scene_input input;uint32_t drawn=UINT32_MAX,i,page=RF_SCENE_FRONTEND_MAIN,selection=0;
    uint32_t difficulty=rf_scene_session_get_difficulty(),load_notice=0,load_outcome=RF_SCENE_FRONTEND_LOAD_READY;
    uint32_t input_owned=0,audio_owned=0,visual_owned=0,ps2=0;
    int status,load_status=RF_OK;
    if(!saved_level || !dashboard_exit)return RF_RANGE;saved_level[0]=0;*dashboard_exit=0;
    memset((void *)rf_xbox_frontend_load,0,sizeof(rf_xbox_frontend_load));
    for(i=0;i<8;i++)rf_xbox_frontend_trace[i]=0;
    rf_xbox_frontend_trace[7]=1;
    rf_xbox_frontend_diagnostic[0]=session_status?4:1;
    rf_xbox_frontend_diagnostic[3]=(uint32_t)session_status;
    if(!session_status){
        status=player_frontend_audio_admit();if(status)return status;
        status=rf_xbox_menu_open();if(status)return status;visual_owned=1;
        ps2=(uint32_t)rf_xbox_ps2_active();if(ps2)rf_xbox_ps2_main_enter();
        status=player_frontend_audio_begin(&audio_owned);if(status)goto frontend_close;
    }
#ifdef RF_PS2_MENU_PREVIEW
    /* Capture aid (build-time only): draw one PS2 screen without input.
     * High nibble: 1 difficulty, 2 options pages 0-2, 3 load, 4 quit,
     * 5 extras, 6 multiplayer (0 mode, 1 MP OPTIONS, 2 CHARACTER, 3/4
     * ENVIRONMENT on arenas 0/5, 5 MP OPTIONS on START GAME), 7 pause,
     * 8 audio, 9 buttons,
     * 10 multiplayer START GAME on environment arg (as accepted in the menu),
     * 11 MP STATS with arg + 1 sample rows, 12 PLAYER NAME (cursor row arg). */
    if(ps2)for(;;){
        uint32_t preview=RF_PS2_MENU_PREVIEW,kind=preview>>4,arg=preview&15;
        if(kind==10){
            memset(player_mp_selection,0,sizeof(player_mp_selection));strcpy(player_mp_selection,"levelsm.vpp");
            strncpy(player_mp_selection+64,rf_xbox_ps2_multi_level(arg),63);
            ++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;status=RF_OK;goto frontend_close;
        }
        static const char *const actions[RF_SCENE_BUTTON_ACTION_COUNT]={"Fire","Alt Fire","Jump","Use","Reload","Crouch","Next","Prev","Fine Aim","Holster"};
        static const char *const controls[RF_SCENE_BUTTON_ACTION_COUNT]={"Right Trigger","Left Trigger","A","X","B","Y","White","Black","Click Right","Click Left"};
        if(kind==1)status=player_frontend_present(0,RF_OK,RF_SCENE_FRONTEND_DIFFICULTY,1,1,0,RF_OK);
        else if(kind==3)status=player_frontend_present(0,RF_OK,RF_SCENE_FRONTEND_LOAD,0,1,0,RF_OK);
        else if(kind==4)status=player_frontend_present(0,RF_OK,RF_SCENE_FRONTEND_EXIT,1,1,0,RF_OK);
        else if(kind==5)status=player_frontend_present(0,RF_OK,RF_XBOX_PS2_PAGE_EXTRAS,2,1,0,RF_OK);
        else{
            if(kind==2)status=rf_xbox_options_page_draw(arg,arg==RF_SCENE_OPTIONS_PAGE_ROOT?1:
                arg==RF_SCENE_OPTIONS_PAGE_GAME?RF_SCENE_OPTIONS_LANGUAGE:RF_SCENE_OPTIONS_SENSITIVITY,0,100,1,10);
            else if(kind==6){
                static const uint8_t steps[6]={RF_XBOX_PS2_MP_MODE,RF_XBOX_PS2_MP_SETUP,RF_XBOX_PS2_MP_CHARACTER_STEP,
                    RF_XBOX_PS2_MP_ENVIRONMENT_STEP,RF_XBOX_PS2_MP_ENVIRONMENT_STEP,RF_XBOX_PS2_MP_SETUP};
                rf_xbox_ps2_multi m;memset(&m,0,sizeof(m));m.step=steps[arg%6];m.level=255;m.name="Parker";
                m.selection=arg==5?RF_XBOX_PS2_MP_START:arg?RF_XBOX_PS2_MP_BOTS:1;
                rf_xbox_ps2_multi_indices(&m,2,2,15,15);m.values[RF_XBOX_PS2_MP_ENVIRONMENT]=arg==4?5:0;m.values[RF_XBOX_PS2_MP_CHARACTER]=6;
                status=rf_xbox_ps2_multi_frame(&m);
            }else if(kind==12){
                /* PLAYER NAME with a sample name, cursor on row arg / 3. */
                status=rf_xbox_ps2_mp_name_frame(0,"Parker",arg%6,arg&1?12:2,0,255);
            }else if(kind==11){
                /* Sample values for the layout only. */
                rf_scene_mp_stats_row rows[16];uint32_t k;memset(rows,0,sizeof(rows));
                for(k=0;k<=arg;k++){strcpy(rows[k].name,k?"Bot":"PLAYER");rows[k].kills=(int32_t)(12-k*2);rows[k].deaths=(int32_t)(k+2);rows[k].longest=4-(k&3);rows[k].accuracy=k?.215f*k:.453f;}
                status=rf_xbox_ps2_mp_stats_frame(rows,arg+1,754,255);
            }else if(kind==7)status=rf_xbox_session_menu_draw(RF_SCENE_SESSION_LOAD,arg?RF_SCENE_SESSION_CONFIRM:0);
            else if(kind==8)status=rf_xbox_audio_options_draw(RF_SCENE_AUDIO_EFFECTS,0,80,70,60);
            else status=rf_xbox_button_mapping_draw(2,0,actions,controls);
            ++rf_xbox_frontend_trace[5];
        }
        if(status)goto frontend_close;
        Sleep(30);
    }
#endif
    {char last_selection[sizeof(player_mp_selection)];uint32_t last_rules[4]={rf_scene_mp_bots,rf_scene_mp_kill_limit,rf_scene_mp_time_limit,rf_scene_mp_players};
    uint32_t stats=player_mp_stats_count;
    memcpy(last_selection,player_mp_selection,sizeof(last_selection));player_mp_stats_count=0;
    memset(player_mp_selection,0,sizeof(player_mp_selection));
    rf_scene_mp_bots=rf_scene_mp_kill_limit=rf_scene_mp_time_limit=0;rf_scene_mp_players=1;
    status=rf_xbox_input_open();if(status)goto frontend_close;input_owned=1;
    rf_xbox_input_set_paused(1);
    if(stats && ps2 && !session_status){
        uint32_t choice,go=0;
        player_mp_stats_count=stats;status=player_mp_stats(&choice);player_mp_stats_count=0;
        if(status)goto frontend_close;
        if(choice==PLAYER_MP_STATS_REPLAY){
            /* 2ac534 = 1, state 4: the same level and rules again. */
            memcpy(player_mp_selection,last_selection,sizeof(player_mp_selection));
            rf_scene_mp_bots=last_rules[0];rf_scene_mp_kill_limit=last_rules[1];rf_scene_mp_time_limit=last_rules[2];rf_scene_mp_players=last_rules[3];
            ++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;status=RF_OK;goto frontend_close;
        }
        if(choice==PLAYER_MP_STATS_OPTIONS){
            status=player_ps2_multi(&go,1);if(status)goto frontend_close;
            if(go){++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;goto frontend_close;}
            selection=RF_XBOX_PS2_MULTIPLAYER;
        }
        rf_xbox_ps2_main_enter();
    }}
    for(;;){
        uint32_t flags=(ended?RF_SCENE_FRONTEND_ENDED:0)|
            (load_notice?RF_SCENE_FRONTEND_LOAD_NOTICE:0),pressed,start;
        if(audio_owned)rf_xbox_menu_audio_poll();
        rf_xbox_frontend_menu[0]=page;rf_xbox_frontend_menu[1]=selection;rf_xbox_frontend_menu[2]=difficulty;
        rf_xbox_frontend_trace[7]=2;
        status=rf_xbox_input_poll(NULL,0,&input);
        rf_xbox_frontend_trace[2]=rf_xbox_input_menu_observation;
        rf_xbox_frontend_trace[3]=(uint32_t)status;
        ++rf_xbox_frontend_trace[0];
        if(!status && (rf_xbox_frontend_trace[2]&RF_XBOX_MENU_OBS_NEUTRAL) &&
           rf_xbox_frontend_trace[4] && rf_xbox_frontend_trace[4]==rf_xbox_frontend_trace[5] &&
           !rf_xbox_frontend_trace[6])++rf_xbox_frontend_trace[1];
        /* Back+Start has no session to end here. Never reinterpret a held
         * chord as New Game, navigation or an options change. */
        if(status && status!=RF_NOT_FOUND)break;
        if(!rf_xbox_input_connected())flags|=RF_SCENE_FRONTEND_DISCONNECTED;
        /* A lost/replaced controller disarms a selected destructive choice.
         * Its existing attach/release latch still owns every button edge. */
        if(page==RF_SCENE_FRONTEND_EXIT && selection &&
           (!rf_xbox_input_connected() || rf_xbox_input_connection_lost())){
            selection=0;drawn=UINT32_MAX;
        }
        if(flags!=drawn || rf_xbox_menu_redraw_due()){
            int shown=player_frontend_present(flags,session_status,page,selection,difficulty,load_outcome,load_status);
            if(shown){status=shown;break;}drawn=flags;
        }
        if(!status && !session_status && rf_xbox_input_connected() && !rf_xbox_input_connection_lost()){
            pressed=rf_xbox_input_menu_pressed();start=rf_xbox_input_pause_pressed();
            if(page!=RF_SCENE_FRONTEND_MAIN && (start || (pressed&RF_XBOX_MENU_CANCEL))){
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
                selection=ps2?(page==RF_SCENE_FRONTEND_LOAD?RF_XBOX_PS2_LOAD:
                    page==RF_SCENE_FRONTEND_DIFFICULTY?RF_XBOX_PS2_NEW_GAME:RF_XBOX_PS2_EXTRAS):
                    page==RF_SCENE_FRONTEND_LOAD?2:page==RF_SCENE_FRONTEND_EXIT?3:0;
                page=RF_SCENE_FRONTEND_MAIN;load_notice=0;drawn=UINT32_MAX;
            }else if(ps2 && page==RF_SCENE_FRONTEND_MAIN &&
                     (pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN|RF_XBOX_MENU_LEFT|RF_XBOX_MENU_RIGHT))){
                /* PS2 main menu: six slots with d-pad neighbours (1e5e60). */
                uint32_t direction=(pressed&RF_XBOX_MENU_LEFT)?0:(pressed&RF_XBOX_MENU_RIGHT)?1:
                    (pressed&RF_XBOX_MENU_UP)?2:3;
                selection=rf_xbox_ps2_slot_neighbor(selection,direction);drawn=UINT32_MAX;
                rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);
            }else if(pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN)){
                uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
                uint32_t count=page==RF_SCENE_FRONTEND_DIFFICULTY?5:
                    page==RF_SCENE_FRONTEND_MAIN?4:page==RF_SCENE_FRONTEND_EXIT?2:3;
                if(up!=down){
                    selection=(selection+(down?1:count-1))%count;load_notice=0;drawn=UINT32_MAX;
                    rf_xbox_menu_audio_highlight(RF_XBOX_MENU_AUDIO_CATEGORY);
                }
            }else if((pressed&RF_XBOX_MENU_ACCEPT) || (start&&page==RF_SCENE_FRONTEND_MAIN)){
                rf_xbox_menu_audio_select(RF_XBOX_MENU_AUDIO_CATEGORY);
                if(ps2 && page==RF_SCENE_FRONTEND_MAIN){
                    if(selection==RF_XBOX_PS2_NEW_GAME){page=RF_SCENE_FRONTEND_DIFFICULTY;selection=difficulty;drawn=UINT32_MAX;}
                    else if(selection==RF_XBOX_PS2_MULTIPLAYER){
                        uint32_t go=0;
                        status=player_ps2_multi(&go,0);if(status)break;
                        if(go){++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;break;}
                        rf_xbox_ps2_main_enter();drawn=UINT32_MAX;
                    }else if(selection==RF_XBOX_PS2_LOAD){page=RF_SCENE_FRONTEND_LOAD;selection=0;load_notice=0;drawn=UINT32_MAX;}
                    else if(selection==RF_XBOX_PS2_OPTIONS){
                        uint32_t resume=0;
                        rf_xbox_frontend_menu[0]=RF_SCENE_FRONTEND_OPTIONS;rf_xbox_frontend_trace[7]=8;
                        status=player_options_menu(NULL,0,0,&resume);if(status)break;
                        rf_xbox_ps2_main_enter();drawn=UINT32_MAX;
                    }else if(selection==RF_XBOX_PS2_EXTRAS){page=RF_SCENE_FRONTEND_EXIT;selection=0;drawn=UINT32_MAX;} /* EXIT GAME: the quit question */
                    else if(selection==RF_XBOX_PS2_TRAINING){
                        /* TRAINING: the PS2's own training levels (training_ps2_01/02)
                         * exist only in PS2 formats, so the PC's are played: train01
                         * from levels1.vpp, whose Load_Level events go on to train02
                         * and then to L1S1, as on the PC. No bots, no match rules. */
                        memset(player_mp_selection,0,sizeof(player_mp_selection));
                        strcpy(player_mp_selection,"levels1.vpp");strcpy(player_mp_selection+64,"train01.rfl");
                        rf_scene_mp_bots=rf_scene_mp_kill_limit=rf_scene_mp_time_limit=0;rf_scene_mp_players=1;
                        status=player_frontend_present(RF_SCENE_FRONTEND_LOADING,RF_OK,page,selection,difficulty,
                            RF_SCENE_FRONTEND_LOAD_READY,RF_OK);
                        if(!status){++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;}
                        break;
                    }
                }else if(page==RF_XBOX_PS2_PAGE_EXTRAS){
                    /* Credits and the trailer (an advert for another game,
                     * out of scope) are not available; QUIT asks first. */
                    if(selection==2){page=RF_SCENE_FRONTEND_EXIT;selection=0;drawn=UINT32_MAX;}
                }else if(page==RF_SCENE_FRONTEND_MAIN){
                    /* Difficulty is an Xbox-only adapted page: commit its
                     * navigation immediately instead of draining a stock shell. */
                    if(selection==1 || selection==2){
                        player_menu_view view={0};view.kind=PLAYER_MENU_FRONTEND;view.page=page;
                        view.selection=selection;view.flags=flags;view.difficulty=difficulty;
                        view.session_status=session_status;view.load_outcome=load_outcome;view.load_status=load_status;
                        status=player_menu_departure(NULL,0,0,&view,1);if(status)break;
                    }
                    if(!selection){page=RF_SCENE_FRONTEND_DIFFICULTY;selection=difficulty;drawn=UINT32_MAX;}
                    else if(selection==1){
                        uint32_t resume=0;
                        rf_xbox_frontend_menu[0]=RF_SCENE_FRONTEND_OPTIONS;rf_xbox_frontend_trace[7]=8;
                        status=player_options_menu(NULL,0,0,&resume);if(status)break;
                        drawn=UINT32_MAX;
                    }else if(selection==2){page=RF_SCENE_FRONTEND_LOAD;selection=0;load_notice=0;drawn=UINT32_MAX;}
                    else {page=RF_SCENE_FRONTEND_EXIT;selection=0;load_notice=0;drawn=UINT32_MAX;}
                }else if(page==RF_SCENE_FRONTEND_EXIT){
                    if(!selection){page=RF_SCENE_FRONTEND_MAIN;selection=ps2?RF_XBOX_PS2_EXTRAS:3;drawn=UINT32_MAX;}
                    else {
                        /* Fresh A on the second row is the only confirmation.
                         * Do not launch here: frontend still owns its input. */
                        status=player_frontend_present(RF_SCENE_FRONTEND_LOADING,RF_OK,
                            page,selection,difficulty,RF_SCENE_FRONTEND_LOAD_READY,RF_OK);
                        if(!status)*dashboard_exit=1;
                        break;
                    }
                }else if(page==RF_SCENE_FRONTEND_LOAD){
                    if(selection==2){page=RF_SCENE_FRONTEND_MAIN;selection=ps2?RF_XBOX_PS2_LOAD:2;load_notice=0;drawn=UINT32_MAX;}
                    else {
                        /* A source is opened only for this fresh acceptance.
                         * Menu display/navigation never scans saved storage. */
                        status=player_frontend_present(RF_SCENE_FRONTEND_LOADING,RF_OK,
                            page,selection,difficulty,RF_SCENE_FRONTEND_LOAD_READY,RF_OK);
                        if(status)break; /* Do not start storage work if presentation failed. */
                        rf_xbox_frontend_trace[7]=9;++rf_xbox_frontend_load[0];
                        rf_xbox_frontend_load[1]=selection;
                        load_status=rf_scene_frontend_load_prepare(selection,saved_level,&load_outcome);
                        rf_xbox_frontend_load[2]=load_outcome;rf_xbox_frontend_load[3]=(uint32_t)load_status;
                        if(!load_status && load_outcome==RF_SCENE_FRONTEND_LOAD_READY && saved_level[0]){
                            ++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;
                            break; /* Existing cold load is armed; no reset or difficulty seed follows. */
                        }
                        /* Contradictory completion cannot authorize a retry over
                         * a possibly armed cold load. Helper errors clear level. */
                        if(!load_status || load_outcome==RF_SCENE_FRONTEND_LOAD_READY){
                            load_status=RF_FORMAT;load_outcome=RF_SCENE_FRONTEND_LOAD_BLOCKED;
                            rf_xbox_frontend_load[2]=load_outcome;rf_xbox_frontend_load[3]=(uint32_t)load_status;
                        }
                        load_notice=1;drawn=UINT32_MAX;
                        if(load_outcome==RF_SCENE_FRONTEND_LOAD_BLOCKED){
                            session_status=load_status;rf_xbox_frontend_diagnostic[0]=4;
                            rf_xbox_frontend_diagnostic[3]=(uint32_t)session_status;
                        }
                    }
                }else if(selection==4){page=RF_SCENE_FRONTEND_MAIN;selection=0;drawn=UINT32_MAX;if(ps2)rf_xbox_ps2_main_enter();}
                else {
                    status=rf_scene_session_set_difficulty(selection);if(status)break;
                    player_intro_pending=1; /* 1ecc80: New Game plays intro.pss */
                    difficulty=selection;rf_xbox_frontend_menu[2]=difficulty;
                    status=player_frontend_present(RF_SCENE_FRONTEND_LOADING,RF_OK,page,selection,difficulty,
                        RF_SCENE_FRONTEND_LOAD_READY,RF_OK);
                    if(!status){++rf_xbox_frontend_diagnostic[1];rf_xbox_frontend_diagnostic[0]=2;}
                    break;
                }
            }
        }
        rf_xbox_frontend_trace[7]=4;Sleep(10);
    }
    /* Gameplay opens its own controller; its first attached sample rearms
     * all buttons/triggers held through New Game instead of firing them. */
frontend_close:
    rf_xbox_frontend_trace[7]=6;if(input_owned)player_input_close();
    {
        int audio_closed=audio_owned?rf_xbox_menu_audio_end():RF_OK;
        int visual_closed=visual_owned?rf_xbox_menu_close():RF_OK;
        /* Preserve every failed owner. Cleanup failure always blocks the next
         * game/dashboard; no optional-audio fallback applies to retirement. */
        if(audio_closed)status=audio_closed;else if(visual_closed)status=visual_closed;
    }
    rf_xbox_frontend_trace[7]=7;return status;
}
static int player_session_ended_draw(void)
{
    int status=rf_xbox_session_menu_draw(RF_SCENE_SESSION_EXIT,
        RF_SCENE_SESSION_ENDED|(tester_profile?RF_SCENE_SESSION_FRONTEND_EXIT:0));
    if(!status && tester_profile)rf_scene_session_end();
    return status;
}
/* Session actions reuse the ordinary save/load and fresh-section owners. No
 * gameplay tick occurs while this menu owns the input-provider call. */
/* Multiplayer: the kill or time limit ended the match (see the end-screen
 * notes at the call). */
static int player_mp_end(void *context,uint32_t frame,rf_scene_input *input)
{
    uint32_t start=GetTickCount(),pressed_at=0,full_at=0,now;float prompt=0,last=0,t,fade=1;int shown;
    rf_scene_split_view=0; /* the results use the whole screen; the scene ends here */
    rf_xbox_mp_results_open();
    for(;;){
        /* The game loop no longer runs: service its audio here so the
         * announcer lines play out (the prompt waits for them). */
        if(rf_xbox_audio_events.poll)rf_xbox_audio_events.poll(NULL);
        now=GetTickCount();t=(float)(now-start)/1000.0f;
        if(rf_scene_mp_results_audio())prompt=0;
        else{prompt+=(t-last)/.5f;if(prompt>1)prompt=1;}
        last=t;
        if(pressed_at){fade=1.0f-(float)(now-pressed_at)/1000.0f;if(fade<=0)break;}
        shown=rf_xbox_mp_results_draw(t,prompt,fade);if(shown){rf_xbox_mp_results_close();return shown;}
        Sleep(10);
        if(!player_replay){
            shown=rf_xbox_input_poll(context,frame,input);
            if(shown){rf_xbox_mp_results_close();return shown;}
        }
        if(prompt<1)full_at=0;else if(!full_at)full_at=now?now:1;
        /* Replays have no controller: continue 1 s after the prompt is full. */
        if(!pressed_at && prompt>=1 && (player_replay?now-full_at>=1000u:!!(rf_xbox_input_menu_pressed()&RF_XBOX_MENU_ACCEPT)))pressed_at=now?now:1;
    }
    rf_xbox_mp_results_close();
    /* 163b30(0xc) with 2ac530 set: MP STATS next (state 0x1a). */
    player_mp_stats_count=rf_scene_mp_stats(player_mp_stats_rows,17);player_mp_stats_elapsed=(uint32_t)rf_scene_mp_elapsed;
    shown=player_session_ended_draw();
    return shown?shown:RF_NOT_FOUND;
}
static int player_pause_menu_body(void *context,uint32_t frame,rf_scene_input *input);
/* PS2 menus: the paused screen owns the small in-game picture set (buttons,
 * PAUSED, popup, options frame) for its whole lifetime; Options reuses it. */
static int player_pause_menu(void *context,uint32_t frame,rf_scene_input *input)
{
    int status,closed;uint32_t owned=0,split=rf_scene_split_view;
    rf_scene_split_view=0; /* two-player: the menu owns the whole screen */
    /* Without the PS2 set (e.g. too little memory) the plain pause runs. */
    if(rf_xbox_ps2_available() && !rf_xbox_menu_open())owned=1;
    status=player_pause_menu_body(context,frame,input);
    if(owned){closed=rf_xbox_menu_close();if(!status)status=closed;}
    rf_scene_split_view=split;return status;
}
static int player_pause_menu_body(void *context,uint32_t frame,rf_scene_input *input)
{
    uint32_t selection=rf_xbox_ps2_active()?(rf_scene_mp[0]?RF_SCENE_SESSION_OPTIONS:RF_SCENE_SESSION_SAVE):RF_SCENE_SESSION_RESUME,confirm=0,unavailable=0,options_unavailable=0;
    uint32_t drawn_selection=UINT32_MAX,drawn_flags=UINT32_MAX;
    int status;
    ++rf_xbox_pause_diagnostic[0];rf_xbox_pause_diagnostic[4]=frame;
    if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost())++rf_xbox_pause_diagnostic[7];
    rf_xbox_pause_diagnostic[6]=1;rf_xbox_input_set_paused(1);
    status=rf_xbox_audio_set_paused(1);
    rf_xbox_pause_diagnostic[3]=(uint32_t)status;if(status)return status;
    for(;;){
        uint32_t flags=(confirm?RF_SCENE_SESSION_CONFIRM:0)|
            (unavailable?RF_SCENE_SESSION_UNAVAILABLE:0)|
            (options_unavailable?RF_SCENE_SESSION_OPTIONS_UNAVAILABLE:0)|
            (tester_profile?RF_SCENE_SESSION_FRONTEND_EXIT:0)|
            (!rf_xbox_input_connected()?RF_SCENE_SESSION_DISCONNECTED:0);
        uint32_t pressed;
        /* Redraw only changed menu state. USB hotplug keeps pumping at10ms;
         * the ordinary world, deadlines and sound remain suspended. */
        if(selection!=drawn_selection || flags!=drawn_flags || (rf_xbox_ps2_active() && rf_xbox_menu_redraw_due())){
            status=rf_xbox_session_menu_draw(selection,flags);
            rf_xbox_pause_diagnostic[3]=(uint32_t)status;if(status)return status;
            drawn_selection=selection;drawn_flags=flags;
        }
        Sleep(10);status=rf_xbox_input_poll(context,frame,input);
        ++rf_xbox_pause_diagnostic[2];rf_xbox_pause_diagnostic[3]=(uint32_t)status;
        if(status){
            if(status==RF_NOT_FOUND){
                int shown=player_session_ended_draw();
                if(shown)return shown;
            }
            return status; /* Ordinary close releases paused voices. */
        }
        if(!rf_xbox_input_connected() || rf_xbox_input_connection_lost()){
            /* Reconnection must not retain an armed destructive confirmation. */
            confirm=unavailable=0;selection=RF_SCENE_SESSION_RESUME;continue;
        }
        if(rf_xbox_input_pause_pressed())break;
        pressed=rf_xbox_input_menu_pressed();
        if(pressed&RF_XBOX_MENU_CANCEL){if(confirm){confirm=0;continue;}break;}
        if(!confirm && rf_xbox_ps2_active() &&
           (pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN|RF_XBOX_MENU_LEFT|RF_XBOX_MENU_RIGHT))){
            uint32_t direction=(pressed&RF_XBOX_MENU_LEFT)?0:(pressed&RF_XBOX_MENU_RIGHT)?1:
                (pressed&RF_XBOX_MENU_UP)?2:3;
            /* Multiplayer: OPTIONS and QUIT only; any direction swaps them. */
            if(rf_scene_mp[0])selection=selection==RF_SCENE_SESSION_OPTIONS?RF_SCENE_SESSION_EXIT:RF_SCENE_SESSION_OPTIONS;
            else selection=rf_xbox_ps2_pause_item(rf_xbox_ps2_slot_neighbor(rf_xbox_ps2_pause_slot(selection),direction));
            unavailable=0;continue;
        }
        if(!confirm && (pressed&(RF_XBOX_MENU_UP|RF_XBOX_MENU_DOWN))){
            uint32_t up=!!(pressed&RF_XBOX_MENU_UP),down=!!(pressed&RF_XBOX_MENU_DOWN);
            if(up!=down)selection=(selection+(down?1:RF_SCENE_SESSION_COUNT-1))%RF_SCENE_SESSION_COUNT;
            unavailable=0;continue;
        }
        if(!(pressed&RF_XBOX_MENU_ACCEPT))continue;
        if(selection==RF_SCENE_SESSION_RESUME)break;
        if(selection==RF_SCENE_SESSION_OPTIONS){
            uint32_t resume=0;
            uint32_t art_failure;int closed;
            options_unavailable=0;
            status=rf_xbox_menu_open();
            if(!status)status=player_options_menu(context,frame,1,&resume);
            art_failure=status && rf_xbox_menu_art_failed();
            closed=rf_xbox_menu_close();if(closed)status=closed;
            if(art_failure && !closed){
                /* The current world/settings remain owned and paused. Only
                 * a fenced image-source failure returns to this menu; native
                 * close, input, settings and renderer errors still propagate. */
                rf_xbox_pause_diagnostic[3]=(uint32_t)status;
                options_unavailable=1;unavailable=0;
                drawn_selection=drawn_flags=UINT32_MAX;continue;
            }
            rf_xbox_pause_diagnostic[3]=(uint32_t)status;
            if(status){
                if(status==RF_NOT_FOUND){int shown=player_session_ended_draw();if(shown)return shown;}
                return status;
            }
            if(resume)break;
            drawn_selection=drawn_flags=UINT32_MAX;continue;
        }
        if(selection==RF_SCENE_SESSION_HISTORY){
            uint32_t resume=0;
            status=player_message_history_menu(context,frame,&resume);
            rf_xbox_pause_diagnostic[3]=(uint32_t)status;
            if(status){
                if(status==RF_NOT_FOUND){int shown=player_session_ended_draw();if(shown)return shown;}
                return status;
            }
            if(resume)break;
            drawn_selection=drawn_flags=UINT32_MAX;continue;
        }
        if(selection==RF_SCENE_SESSION_SAVE){
            rf_scene_save_button(1);rf_scene_save_button(0);break;
        }
        if(!confirm){confirm=1;continue;}
        if(selection==RF_SCENE_SESSION_LOAD){
            rf_scene_load_button(1);rf_scene_load_button(0);break;
        }
        if(selection==RF_SCENE_SESSION_RESTART){
            status=rf_scene_session_restart();
            if(!status)return RF_NOT_FOUND; /* Existing fresh-section teardown. */
            rf_xbox_pause_diagnostic[3]=(uint32_t)status;
            confirm=0;unavailable=1;continue;
        }
        status=player_session_ended_draw();
        return status?status:RF_NOT_FOUND;
    }
    rf_xbox_input_set_paused(0);
    status=rf_xbox_audio_set_paused(0);
    rf_xbox_pause_diagnostic[3]=(uint32_t)status;if(status)return status;
    ++rf_xbox_pause_diagnostic[1];rf_xbox_pause_diagnostic[6]=0;
    /* Paused wall time must not create catch-up simulation debt. All held
     * action buttons still need a release, including after reconnect/reload. */
    rf_player_frame_clock.last_ms=rf_player_frame_clock.last_present_ms=GetTickCount();
    rf_player_frame_clock.credit=rf_player_frame_clock.skipped=0;
    ++rf_xbox_pause_diagnostic[5];
    memset(input,0,sizeof(*input));return RF_OK;
}
#include "ram_log.inc"
/* Bounded startup checkpoints; emitted only when crash RAM logging is enabled. */
static void startup_trace(uint32_t stage,int status)
{
    rf_vpp_io_stage(stage==1?0:stage);
    ++rf_xbox_startup_trace[0];rf_xbox_startup_trace[1]=stage;
    rf_xbox_startup_trace[2]=GetTickCount();rf_xbox_startup_trace[3]=(uint32_t)status;
    rf_ram_log_sample(1);
}
static int player_poll_paced(void *context,uint32_t frame,rf_scene_input *input)
{
    present_decided=0;
    rf_ram_log_sample(0);
    if(campaign_single_fire_uid && campaign_total_frames==30){
        int status=rf_scene_npc_fixture_single_fire(campaign_single_fire_uid);if(status)return status;
        campaign_single_fire_uid=0;
    }
    if(campaign_npc_drop_uid && campaign_total_frames==campaign_npc_drop_frame) {
        int status=rf_scene_npc_fixture_fall(campaign_npc_drop_uid,campaign_npc_drop_speed);
        if(status)return status;
        campaign_npc_drop_uid=0;
    }
    if(campaign_setup_uid && !campaign_total_frames) {
        int status=campaign_setup_immediate?
            rf_scene_fire_setup_event_immediate(campaign_setup_uid,0):campaign_setup_source_uid?
            rf_scene_fire_setup_event_with_refs(campaign_setup_uid,campaign_setup_source_uid,campaign_setup_actor_uid,0):
            rf_scene_fire_setup_event(campaign_setup_uid,0);if(status)return status;
    }
    if(campaign_setup_next_uid && campaign_total_frames==60) {
        int status=rf_scene_fire_setup_event(campaign_setup_next_uid,1000);if(status)return status;
    }
    if(campaign_setup_source_uid && campaign_total_frames==210)
        rf_xbox_event_handoff_probe[0]=rf_scene_event_ref_probe(campaign_setup_uid,campaign_setup_source_uid,campaign_setup_actor_uid);
    if(campaign_setup_source_uid && campaign_total_frames==330)
        rf_xbox_event_handoff_probe[1]=rf_scene_event_ref_probe(campaign_setup_uid,campaign_setup_source_uid,campaign_setup_actor_uid);
    if(campaign_disable_auto_uid && campaign_total_frames==30) {
        int status=rf_scene_disable_auto_trigger(campaign_disable_auto_uid);campaign_disable_auto_uid=0;if(status)return status;
    }
    if(campaign_goto_uid && campaign_total_frames==(campaign_goto_frame?campaign_goto_frame:(campaign_setup_next_uid?360:(campaign_setup_uid?300:30)))) {
        int status=rf_scene_fire_npc_event(campaign_goto_uid,(int32_t)((uint64_t)frame*1000/60));
        campaign_goto_uid=0;if(status)return status;
    }
    if(campaign_goal_uid && campaign_total_frames==30) {
        int status=rf_scene_fire_goal_setter(campaign_goal_uid,(int32_t)((uint64_t)frame*1000/60));
        campaign_goal_uid=0;if(status)return status;
    }
    if(campaign_return_exit_uid && campaign_total_frames==180) {
        int status=rf_scene_fire_level_exit(campaign_return_exit_uid,(int32_t)((uint64_t)frame*1000/60));
        campaign_forced_exit_uid=campaign_return_exit_uid;campaign_return_exit_uid=0;campaign_return_place=campaign_return_item_uid!=0;if(status)return status;
    }
    if(campaign_exit_uid && campaign_total_frames==60) {
        int status=rf_scene_fire_level_exit(campaign_exit_uid,(int32_t)((uint64_t)frame*1000/60));
        campaign_forced_exit_uid=campaign_exit_uid;campaign_exit_uid=0;if(status)return status;
    }
    /* Test-only capture hold (crash-hold.flag): the last frame stays on
     * screen for 2.5 s so the 1 Hz harness capture sees the event. */
    if(rf_scene_crash_hold==1){rf_scene_crash_hold=2;Sleep(2500);}
    if(player_replay && rf_scene_mp_match_over())return player_mp_end(context,frame,input);
    if(player_replay) {
        if(player_pacing) {
            pacing_update();pacing_sleep();
            pacing_wait_done();
        }
        {uint32_t kind=0;
            /* Updates may cover two 60ths: act on the first update at or past each frame. */
            if(quick_action_next<quick_action_count&&quick_action_frame[quick_action_next]<=campaign_total_frames)kind=quick_action_kind[quick_action_next++];
            rf_scene_save_button(kind==1);rf_scene_load_button(kind==2);rf_scene_mark_button(kind==3);}
        memset(input,0,sizeof(*input));
        /* Paced updates may cover several 60ths, so frame and record counts part. */
        int status=!player_pacing && rf_tick_frames_next==1 && pacing_mode==RF_FRAME_RATE_60 && frame+campaign_scene_start!=rf_player_replay_diagnostic[2]?RF_FORMAT:
            fread(input,player_replay_size,1,player_replay)!=1?(pacing_mode!=RF_FRAME_RATE_60 && feof(player_replay)?RF_NOT_FOUND:RF_IO):RF_OK;
        rf_player_replay_diagnostic[3]=(uint32_t)status;
        if(!status){++rf_player_replay_diagnostic[2];++replay_records;}return status;
    }
    if(player_pacing) {
        pacing_update();pacing_sleep();
        pacing_wait_done();
    }
    {
        int status=rf_xbox_input_poll(context,frame,input);
        if(status){
            if(status==RF_NOT_FOUND){
                int shown=player_session_ended_draw();
                if(shown)return shown;
            }
            return status;
        }
        /* Only open-ended live play waits for a controller. Bounded native
         * input diagnostics retain their existing headless/no-pad behavior. */
        /* Multiplayer: the kill or time limit ended the match. PS2 1dc1a0
         * end screen: its text fades in from 0.7 s; the continue prompt
         * (2ac560) rises over 0.5 s once no announcer line plays and
         * accepts the continue button when full; the screen then fades
         * out over 1 s and the session ends (main menu in the tester; the
         * PS2 returns to its multiplayer menu, 163b30 0xc). Replays with no
         * controller continue as soon as the prompt is full. */
        if(rf_scene_mp_match_over())return player_mp_end(context,frame,input);
#ifdef RF_PS2_MENU_PREVIEW
        /* Capture aid: play 4 s before the missing-controller pause. */
        if(frame<240)return RF_OK;
#endif
        if(rf_xbox_input_pause_pressed() || (player_pacing &&
           (!rf_xbox_input_connected() || rf_xbox_input_connection_lost())))
            return player_pause_menu(context,frame,input);
        return RF_OK;
    }
}
volatile uint32_t rf_door_render_diagnostic[10]={0x52464452u};
static rf_geometry_collision_world resident_collision;
volatile uint32_t rf_collision_diagnostic[9]={0x52464357u};
volatile uint32_t rf_sweep_diagnostic[8]={0x52465357u};
static rf_group_mover_memberships resident_memberships;
static rf_group_object *resident_mover_objects;
static uint32_t *resident_controller_handles;
static uint32_t resident_membership_ready;
static rf_object_registry resident_registry;
volatile uint32_t rf_registry_diagnostic[6]={0x52465247u};
volatile uint32_t rf_group_membership_diagnostic[11]={0x5246474du};
static int membership_check(void);
static rf_group_runtime_collection resident_group_runtime;
volatile uint32_t rf_group_runtime_diagnostic[8]={0x52464752u};
static uint32_t group_runtime_hash(void)
{
    uint32_t i,j,part,hash=2166136261u;
    for(i=0;i<resident_group_runtime.count;i++) {
        const rf_group_runtime_entry *e=resident_group_runtime.items+i;
        const void *data[4]={&e->kind,&e->initial_flags,&e->translation,&e->pose};uint32_t sizes[4]={4,4,76,236};
        for(part=0;part<4;part++)for(j=0;j<sizes[part];j++)hash=(hash^((const unsigned char *)data[part])[j])*16777619u;
    }
    return hash;
}
static rf_level_owned_triggers resident_triggers;
static rf_level_owned_events resident_events;
static rf_level_owned_entities resident_entities;
rf_entity_physics_config resident_miner_config;
volatile uint32_t rf_actor_creation_diagnostic[6]={0x52464143u};
uint32_t rf_actor_world_diagnostic[8];
uint32_t rf_actor_fall_diagnostic[8];
static int actor_body_preview,actor_follow_preview;
extern uint32_t rf_scene_actor_live_enabled;
extern uint32_t rf_scene_actor_initial_world[8],rf_scene_actor_initial_fall[8];
volatile uint32_t rf_level_logic_diagnostic[12]={0x52464c47u};
static uint32_t logic_hash_part(uint32_t hash,const void *data,uint32_t bytes)
{
    uint32_t i;for(i=0;i<bytes;++i)hash=(hash^((const unsigned char *)data)[i])*16777619u;
    return hash;
}
static uint32_t logic_storage_hash(void)
{
    uint32_t i,hash=2166136261u;
    for(i=0;i<resident_triggers.count;++i) {
        const rf_level_owned_trigger *v=resident_triggers.items+i;
        hash=logic_hash_part(hash,&v->record,sizeof(v->record));
        hash=logic_hash_part(hash,v->links,v->record.link_count*4);
    }
    for(i=0;i<resident_events.count;++i) {
        const rf_level_owned_event *v=resident_events.items+i;
        hash=logic_hash_part(hash,&v->record,sizeof(v->record));
        hash=logic_hash_part(hash,v->links,v->record.link_count*4);
    }
    for(i=0;i<resident_entities.count;++i) {
        const rf_level_owned_entity *v=resident_entities.items+i;
        hash=logic_hash_part(hash,&v->record,sizeof(v->record));
        hash=logic_hash_part(hash,v->raw,v->record.bytes);
    }
    return hash;
}
static int logic_storage_check(void)
{
    uint32_t hash=logic_storage_hash();rf_level_logic_diagnostic[8]=hash;rf_level_logic_diagnostic[9]++;
    if(hash!=rf_level_logic_diagnostic[7]) {rf_level_logic_diagnostic[1]=(uint32_t)RF_FORMAT;return RF_FORMAT;}
    return RF_OK;
}
static int logic_storage_open(const rf_level *level)
{
    uint32_t i;int status=rf_level_owned_triggers_open(level,512u*1024u,&resident_triggers);
    if(status==RF_NOT_FOUND && !rf_level_find(level,0x60000)) {
        resident_triggers.allocated_bytes=sizeof(resident_triggers);status=RF_OK;
    }
    if(!status) {
        uint32_t remaining=512u*1024u-resident_triggers.allocated_bytes;
        status=rf_level_owned_events_open(level,remaining,&resident_events);
        if(status==RF_NOT_FOUND && !rf_level_find(level,0x600)) {
            if(remaining<sizeof(resident_events))status=RF_RANGE;
            else {resident_events.allocated_bytes=sizeof(resident_events);status=RF_OK;}
        }
    }
    if(!status) {
        uint32_t remaining=512u*1024u-resident_triggers.allocated_bytes-resident_events.allocated_bytes;
        status=rf_level_owned_entities_open(level,remaining,&resident_entities);
        /* Valid levels can omit entity records. The diagnostic owner is then
         * empty; campaign player creation is a separate runtime operation. */
        if(status==RF_NOT_FOUND && !rf_level_find(level,0x30000)) {
            if(remaining<sizeof(resident_entities))status=RF_RANGE;
            else {resident_entities.allocated_bytes=sizeof(resident_entities);status=RF_OK;}
        }
    }
    if(status) {
        rf_level_owned_triggers_close(&resident_triggers);rf_level_owned_events_close(&resident_events);
        rf_level_owned_entities_close(&resident_entities);
        rf_level_logic_diagnostic[1]=(uint32_t)status;return status;
    }
    rf_level_logic_diagnostic[1]=1;rf_level_logic_diagnostic[2]=resident_triggers.count;
    rf_level_logic_diagnostic[3]=resident_events.count;
    rf_level_logic_diagnostic[4]=resident_triggers.allocated_bytes+resident_events.allocated_bytes+resident_entities.allocated_bytes;
    rf_level_logic_diagnostic[10]=resident_entities.count;rf_level_logic_diagnostic[11]=resident_entities.allocated_bytes;
    for(i=0;i<resident_triggers.count;++i)rf_level_logic_diagnostic[5]+=resident_triggers.items[i].record.link_count;
    for(i=0;i<resident_events.count;++i)rf_level_logic_diagnostic[6]+=resident_events.items[i].record.link_count;
    rf_level_logic_diagnostic[7]=logic_storage_hash();
    for(i=0;i<resident_entities.count;++i)if(resident_entities.items[i].record.uid==9858) {
        rf_vpp tables;
        rf_actor_creation_diagnostic[1]=2;rf_actor_creation_diagnostic[2]=9858;
        status=rf_vpp_open(&tables,"D:\\tables.vpp");
        if(!status) {
            status=rf_entity_physics_config_load(&tables,resident_entities.items[i].record.class_name,
                512u*1024u,&resident_miner_config);
            rf_vpp_close(&tables);
        }
        rf_actor_creation_diagnostic[1]=status?(uint32_t)status:1;
        rf_actor_creation_diagnostic[2]=9858;
        rf_actor_creation_diagnostic[3]=sizeof(resident_miner_config);
        if(!status) {
            rf_actor_creation_diagnostic[4]=logic_hash_part(2166136261u,&resident_miner_config,sizeof(resident_miner_config));
            rf_actor_creation_diagnostic[5]=resident_miner_config.spheres.count;
        }
        if(status)return status;break;
    }
    return RF_OK;
}
static rf_level_owned_groups resident_groups;
volatile uint32_t rf_group_storage_diagnostic[10]={0x52464753u};
static uint32_t group_storage_hash(void)
{
    uint32_t i,j,part,hash=2166136261u;
    for(i=0;i<resident_groups.count;i++) {
        const rf_level_owned_group *g=resident_groups.groups+i;
        const void *data[5]={&g->record,g->keys,g->legacy,g->ids[0],g->ids[1]};
        uint32_t sizes[5]={sizeof(g->record),g->record.key_count*sizeof(*g->keys),g->record.legacy_count*sizeof(*g->legacy),g->record.ids_count[0]*4,g->record.ids_count[1]*4};
        for(part=0;part<5;part++)for(j=0;j<sizes[part];j++)hash=(hash^((const unsigned char *)data[part])[j])*16777619u;
    }
    return hash;
}
static int group_storage_check(void)
{
    uint32_t hash;if(logic_storage_check())return RF_FORMAT;
    hash=group_storage_hash();rf_group_storage_diagnostic[8]=hash;rf_group_storage_diagnostic[9]++;
    if(hash!=rf_group_storage_diagnostic[7]) {rf_group_storage_diagnostic[1]=(uint32_t)RF_FORMAT;return RF_FORMAT;}
    hash=group_runtime_hash();rf_group_runtime_diagnostic[7]=hash;
    if(hash!=rf_group_runtime_diagnostic[6]) {rf_group_runtime_diagnostic[1]=(uint32_t)RF_FORMAT;return RF_FORMAT;}
    return resident_membership_ready?membership_check():RF_OK;
}
/* Immutable diagnostic copies are checked at setup/teardown and in replay
 * mode. Do not rehash every authored byte after every live simulation frame. */
static int scene_frame_storage_check(void)
{return rf_scene_diagnostic_checksums_enabled?group_storage_check():RF_OK;}
static int group_storage_open(const rf_level *level)
{
    uint32_t i;int status=logic_storage_open(level);if(status)return status;
    status=rf_level_owned_groups_open(level,256u*1024u,&resident_groups);
    /* Authored levels may omit the optional group section entirely. */
    if(status==RF_NOT_FOUND) {resident_groups.allocated_bytes=sizeof(resident_groups);status=RF_OK;}
    rf_group_storage_diagnostic[1]=status?(uint32_t)status:1;if(status)return status;
    rf_group_storage_diagnostic[2]=resident_groups.count;rf_group_storage_diagnostic[3]=resident_groups.allocated_bytes;
    for(i=0;i<resident_groups.count;i++) {
        const rf_level_group *g=&resident_groups.groups[i].record;
        rf_group_storage_diagnostic[4]+=g->key_count;rf_group_storage_diagnostic[5]+=g->ids_count[0]+g->ids_count[1];rf_group_storage_diagnostic[6]+=g->legacy_count;
    }
    status=rf_group_runtime_open(&resident_groups,0,64u*1024u,&resident_group_runtime);
    rf_group_runtime_diagnostic[1]=status?(uint32_t)status:1;if(status)return status;
    rf_group_runtime_diagnostic[2]=resident_group_runtime.count;rf_group_runtime_diagnostic[3]=resident_group_runtime.allocated_bytes;
    for(i=0;i<resident_group_runtime.count;i++) {
        rf_group_runtime_diagnostic[4]+=resident_group_runtime.items[i].kind==RF_GROUP_RUNTIME_TRANSLATION;
        rf_group_runtime_diagnostic[5]+=resident_group_runtime.items[i].kind==RF_GROUP_RUNTIME_ROTATION_PENDING;
    }
    rf_group_runtime_diagnostic[6]=group_runtime_hash();
    rf_group_storage_diagnostic[7]=group_storage_hash();return group_storage_check();
}
static rf_geometry_collision_movers resident_movers;
volatile uint32_t rf_mover_diagnostic[12]={0x52464d56u};
static uint32_t membership_hash(void)
{
    uint32_t i,j,part,hash=2166136261u;const unsigned char *objects=(const unsigned char *)resident_mover_objects;
    for(j=0;j<resident_movers.count*sizeof(*resident_mover_objects);j++)hash=(hash^objects[j])*16777619u;
    for(i=0;i<resident_memberships.count;i++) {
        const rf_group_mover_membership *m=resident_memberships.items+i;
        const void *data[3]={&m->count,&m->rotation_sign,m->handles};uint32_t sizes[3]={4,4,m->count*4};
        for(part=0;part<3;part++)for(j=0;j<sizes[part];j++)hash=(hash^((const unsigned char *)data[part])[j])*16777619u;
    }
    return hash;
}
static int membership_check(void)
{
    uint32_t i,hash;
    if((resident_movers.count && !resident_mover_objects) ||
       (resident_group_runtime.count && !resident_controller_handles))return RF_FORMAT;
    hash=membership_hash();rf_group_membership_diagnostic[8]=hash;rf_group_membership_diagnostic[9]++;
    for(i=0;i<resident_movers.count;i++)if(resident_movers.poses[i].flags!=resident_mover_objects[i].flags ||
        resident_movers.views[i].object_id!=resident_mover_objects[i].handle)goto failed;
    for(i=0;i<resident_movers.count;i++)if(rf_object_registry_lookup(&resident_registry,resident_mover_objects[i].handle)!=resident_mover_objects+i)goto failed;
    for(i=0;i<resident_group_runtime.count;i++)if(rf_object_registry_lookup(&resident_registry,resident_controller_handles[i])!=resident_group_runtime.items+i)goto failed;
    rf_registry_diagnostic[5]++;
    if(hash==rf_group_membership_diagnostic[7])return RF_OK;
 failed:
    rf_registry_diagnostic[1]=(uint32_t)RF_FORMAT;rf_group_membership_diagnostic[1]=(uint32_t)RF_FORMAT;return RF_FORMAT;
}
static int membership_open(void)
{
    uint32_t i;int status;resident_membership_ready=0;
    if((uint64_t)resident_movers.count+resident_group_runtime.count>1024)return RF_RANGE;
    resident_mover_objects=calloc(resident_movers.count?resident_movers.count:1,sizeof(*resident_mover_objects));
    resident_controller_handles=calloc(resident_group_runtime.count?resident_group_runtime.count:1,4);
    if(!resident_mover_objects || !resident_controller_handles) {status=RF_RANGE;goto failed;}
    rf_object_registry_init(&resident_registry);
    for(i=0;i<resident_movers.count;i++) {
        rf_group_object *o=resident_mover_objects+i;o->uid=resident_movers.uids[i];o->type=9;
        o->parent=UINT32_MAX;o->flags=resident_movers.poses[i].flags;
        status=rf_object_registry_insert(&resident_registry,o,&o->handle);if(status)goto failed;
        resident_movers.views[i].object_id=o->handle;
    }
    for(i=0;i<resident_group_runtime.count;i++) {
        status=rf_object_registry_insert(&resident_registry,resident_group_runtime.items+i,resident_controller_handles+i);if(status)goto failed;
    }
    rf_registry_diagnostic[1]=1;rf_registry_diagnostic[2]=resident_movers.count;
    rf_registry_diagnostic[3]=resident_group_runtime.count;rf_registry_diagnostic[4]=sizeof(resident_registry);
    status=rf_group_mover_memberships_open(&resident_group_runtime,resident_mover_objects,resident_movers.count,
        resident_controller_handles,0,64u*1024u,&resident_memberships);if(status)goto failed;
    for(i=0;i<resident_movers.count;i++)resident_movers.poses[i].flags=resident_mover_objects[i].flags;
    rf_group_membership_diagnostic[1]=1;rf_group_membership_diagnostic[2]=resident_memberships.count;rf_group_membership_diagnostic[3]=resident_movers.count;
    rf_group_membership_diagnostic[4]=resident_memberships.allocated_bytes;rf_group_membership_diagnostic[5]=resident_memberships.peak_bytes;
    for(i=0;i<resident_memberships.count;i++)rf_group_membership_diagnostic[6]+=resident_memberships.items[i].count;
    rf_group_membership_diagnostic[7]=membership_hash();
    rf_group_membership_diagnostic[10]=resident_movers.count*sizeof(*resident_mover_objects)+resident_group_runtime.count*4;
    status=membership_check();resident_membership_ready=status==RF_OK;return status;
 failed:
    rf_object_registry_init(&resident_registry);rf_registry_diagnostic[1]=(uint32_t)status;
    free(resident_mover_objects);resident_mover_objects=NULL;free(resident_controller_handles);resident_controller_handles=NULL;
    rf_group_mover_memberships_close(&resident_memberships);rf_group_membership_diagnostic[1]=(uint32_t)status;return status;
}

volatile uint32_t rf_door_motion_diagnostic[8]={0x5246444du};
static int door_motion_check(void)
{
    rf_group_pose_slot *slots=NULL;uint32_t i,j,k,frame,step,hash=2166136261u,view_hash=2166136261u;int status=RF_OK;MM_STATISTICS memory={0};
    float dt=.25f;uint32_t render_steps=600;
    FILE *render_flag=fopen("D:\\door-motion.flag","rb");
    if(render_flag) {
        fclose(render_flag);
        if(rf_diagnostic[31]!=5 || !resident_render_geometry.world){status=RF_RANGE;goto done;}
        door_capacity=rf_diagnostic[46];door_mesh.vertices=malloc(door_capacity);
        if(!door_mesh.vertices){status=RF_RANGE;goto done;}
        rf_door_render_diagnostic[3]=resident_render_geometry.allocated_bytes;
        rf_door_render_diagnostic[4]=door_capacity;rf_door_render_diagnostic[5]=2166136261u;
        dt=1.0f/60.0f;
        render_flag=fopen("D:\\door-motion-frames.txt","rb");
        if(render_flag){int parsed=fscanf(render_flag,"%u",&render_steps);fclose(render_flag);if(parsed!=1 || !render_steps || render_steps>600){status=RF_RANGE;goto done;}}
        for(i=0;i<resident_movers.count;++i)if(i>=resident_render_geometry.movers.count ||
            resident_movers.uids[i]!=resident_render_geometry.movers.items[i].uid){status=RF_FORMAT;goto done;}
    }
    slots=calloc(resident_movers.count?resident_movers.count:1,sizeof(*slots));if(!slots) {status=RF_RANGE;goto done;}
    for(i=0;i<resident_movers.count;i++) {slots[i].handle=resident_movers.views[i].object_id;slots[i].pose=resident_movers.poses+i;}
    rf_door_motion_diagnostic[7]=resident_movers.count*sizeof(*slots);
    for(step=0;step<(door_mesh.vertices?render_steps:resident_group_runtime.count);++step) {
    for(i=door_mesh.vertices?0:step;i<(door_mesh.vertices?resident_group_runtime.count:step+1);i++) {
        rf_group_runtime_entry *entry=resident_group_runtime.items+i;const rf_level_owned_group *g=entry->source;
        const rf_group_mover_membership *m=resident_memberships.items+i;rf_group_controller_view binding={0};rf_group_attached_pose *mover;uint32_t index;
        if(entry->kind!=RF_GROUP_RUNTIME_TRANSLATION)continue;
        /* Diagnostic fixture: real two-key doors, unobstructed gates, absent events. */
        if(g->record.key_count!=2 || g->record.ids_count[0] || m->count!=1) {status=RF_RANGE;goto done;}
        for(j=0;j<2;j++)for(k=0;k<3;k++)if(g->keys[j].links[k]!=UINT32_MAX) {status=RF_RANGE;goto done;}
        index=m->handles[0]&0xffffu;if(index>=resident_movers.count || slots[index].handle!=m->handles[0]) {status=RF_RANGE;goto done;}
        mover=slots[index].pose;binding.runtime=&entry->translation;binding.first_key=g->keys;binding.mover_handles=m->handles;binding.mover_count=m->count;
        if(!door_mesh.vertices || !step) {
            status=rf_group_motion_activate(&entry->translation.motion,2);if(status)goto done;
            rf_door_motion_diagnostic[2]++;
        }
        for(frame=door_mesh.vertices?step:0;frame<(door_mesh.vertices?step+1:40u);frame++) {
            rf_group_translation_frame tick;uint32_t sounds=0;const void *data[4]={&status,&entry->translation,&entry->pose,mover};uint32_t sizes[4]={4,76,236,236};
            status=rf_group_translation_tick_begin(&entry->translation,g->keys,2,dt,(int32_t)(door_mesh.vertices?frame*1000/60:frame*250),&tick);if(status)goto done;
            if(tick.stage==RF_GROUP_TICK_GATES) {status=rf_group_translation_tick_move(&entry->translation,&tick);if(status)goto done;}
            if(tick.stage==RF_GROUP_TICK_ARRIVAL) {status=rf_group_translation_tick_finish(&entry->translation,&tick,2,&sounds);if(status)goto done;}
            entry->pose.flags=entry->translation.object_flags;memcpy(entry->pose.pending,entry->translation.pending,12);memcpy(entry->pose.velocity,entry->translation.velocity,12);
            status=rf_group_translation_bind_pose(mover,m->handles[0],&binding,1,dt,0);if(status)goto done;
            status=rf_group_commit_positions(&entry->translation.motion.flags,&entry->pose,&binding,slots,resident_movers.count);if(status)goto done;
            memcpy(entry->translation.position,entry->pose.position,12);entry->translation.object_flags=entry->pose.flags;
            status=rf_geometry_collision_movers_sync(&resident_movers);if(status)goto done;
            for(j=0;j<4;j++)for(k=0;k<sizes[j];k++)hash=(hash^((const unsigned char *)data[j])[k])*16777619u;
            rf_door_motion_diagnostic[3]++;
        }
    }
    if(door_mesh.vertices){status=door_render_frame();if(status)goto done;}
    }
    for(i=0;i<resident_movers.count;i++)for(j=0;j<120;j++)view_hash=(view_hash^((const unsigned char *)resident_movers.views[i].minimum)[j])*16777619u;
    rf_door_motion_diagnostic[4]=hash;rf_door_motion_diagnostic[5]=view_hash;
    rf_group_runtime_diagnostic[7]=group_runtime_hash();memory.Length=sizeof(memory);
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_door_motion_diagnostic[6]=memory.AvailablePages;
 done:
    if(door_mesh.vertices) {
        rf_door_render_diagnostic[8]=(uint32_t)door_mesh.vertices;rf_door_render_diagnostic[9]=door_mesh.bytes;
        rf_door_render_diagnostic[1]=status?(uint32_t)status:1;
        memory.Length=sizeof(memory);if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_diagnostic[47]=memory.AvailablePages;
    }
    free(slots);rf_door_motion_diagnostic[1]=status?(uint32_t)status:1;return status;
}
static int mover_check(const rf_level *level)
{
    rf_geometry_movers source={0};uint32_t *ids=NULL,i,j,k,v,group,hash=2166136261u;
    int status;MM_STATISTICS memory={0};
    status=group_storage_open(level);if(status)goto done;
    status=rf_geometry_movers_open(level,1024u*1024u,&source);
    if(status==RF_NOT_FOUND) {source.allocated_bytes=sizeof(source);status=RF_OK;}
    if(status)goto done;
    ids=(uint32_t *)malloc(source.count?source.count*4:4);if(!ids) {status=RF_RANGE;goto done;}
    for(i=0;i<source.count;i++)ids[i]=UINT32_MAX; /* Replaced by registration before queries or attachments. */
    status=rf_geometry_collision_movers_open(&source,ids,1024u*1024u,&resident_movers);
    free(ids);ids=NULL;rf_geometry_movers_close(&source);if(status)goto done;
    status=membership_open();if(status)goto done;
    rf_mover_diagnostic[2]=resident_movers.count;rf_mover_diagnostic[3]=resident_movers.allocated_bytes;
    rf_mover_diagnostic[4]=resident_movers.peak_bytes;
    for(group=0;group<2;group++)for(i=0;i<(group?resident_movers.count:resident_collision.room_count);i++) {
        const rf_collision_face *faces=group?resident_movers.owned[i].faces:resident_collision.rooms[i].tree.faces;
        uint32_t count=group?resident_movers.owned[i].count:(resident_collision.rooms[i].tree.face_count?1:0);
        for(j=0;j<count;j++) {
            const rf_collision_face *face=faces+j;float start[3],end[3];uint32_t visible;
            rf_collision_ray_hit local={0},global;
            struct {int32_t status;uint32_t matched;rf_collision_solid_hit hit;} out;
            const unsigned char *raw=(const unsigned char *)&out;
            for(v=0;v<face->count;v++)for(k=0;k<3;k++)local.point[k]+=face->vertices[v][k];
            for(k=0;k<3;k++) {local.point[k]/=face->count;local.normal[k]=face->plane[k];}
            global=local;
            if(group) {status=rf_collision_contact_world(&local,resident_movers.views[i].output_origin,resident_movers.views[i].output_matrix,&global);if(status)goto done;}
            for(k=0;k<3;k++) {start[k]=global.point[k]+global.normal[k]+.0037f*(k+1);end[k]=global.point[k]-global.normal[k]+.005f*(k+1);}
            memset(&out,0xa5,sizeof(out));out.status=rf_geometry_collision_ray(&resident_collision,&resident_movers,start,end,0x26,&out.hit,&out.matched);
            rf_mover_diagnostic[5]++;
            if(out.status) {status=out.status;goto done;}
            status=rf_geometry_collision_ray(&resident_collision,&resident_movers,start,end,0x26,NULL,&visible);
            if(status || visible!=out.matched) {status=RF_FORMAT;goto done;}
            rf_mover_diagnostic[6]+=out.matched;
            if(out.matched)rf_mover_diagnostic[out.hit.solid_index==UINT32_MAX?8:7]++;
            for(k=0;k<sizeof(out);k++)hash=(hash^raw[k])*16777619u;
        }
    }
    rf_mover_diagnostic[9]=hash;memory.Length=sizeof(memory);
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_mover_diagnostic[10]=memory.AvailablePages;
 done:
    free(ids);rf_geometry_movers_close(&source);rf_mover_diagnostic[1]=status?(uint32_t)status:1;
    if(status)rf_mover_diagnostic[11]++;
    return status;
}
static int sweep_check(void)
{
    uint32_t i,j,k,q,hash=2166136261u;MM_STATISTICS memory={0};
    for(i=0;i<resident_collision.room_count;i++)for(q=0;q<3;q++) {
        const rf_collision_tree *tree=&resident_collision.rooms[i].tree;const rf_collision_face *face;
        float start[3]={0},delta[3];struct {int32_t status;uint32_t matched;rf_geometry_world_sweep_hit hit;} out;
        const unsigned char *bytes=(const unsigned char*)&out;
        if(!tree->face_count)continue;face=tree->faces;
        for(j=0;j<face->count;j++)for(k=0;k<3;k++)start[k]+=face->vertices[j][k];
        for(k=0;k<3;k++) {
            float anchor=q==0?start[k]/face->count:q==1?face->vertices[0][k]:(face->vertices[0][k]+face->vertices[1%face->count][k])*.5f;
            start[k]=anchor+face->plane[k]+.0037f*(k+1);delta[k]=-2*face->plane[k]+.0013f*(k+1);
        }
        memset(&out,0xa5,sizeof(out));out.status=rf_geometry_collision_world_sweep(&resident_collision,0x460,start,delta,.25f*(q+1),1,&out.hit,&out.matched);
        rf_sweep_diagnostic[2]++;
        if(out.status)rf_sweep_diagnostic[5]++;
        else {rf_sweep_diagnostic[3]+=out.matched;if(out.matched)rf_sweep_diagnostic[4]+=out.hit.edge!=0;}
        for(j=0;j<sizeof(out);j++)hash=(hash^bytes[j])*16777619u;
    }
    rf_sweep_diagnostic[6]=hash;memory.Length=sizeof(memory);
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_sweep_diagnostic[7]=memory.AvailablePages;
    rf_sweep_diagnostic[1]=rf_sweep_diagnostic[5]?(uint32_t)RF_FORMAT:1;
    return rf_sweep_diagnostic[5]?RF_FORMAT:RF_OK;
}
static uint32_t GetTickCount_ms(void){return GetTickCount();}
static int collision_check(const rf_level *level)
{
    uint32_t i,j,k,hash=2166136261u;MM_STATISTICS memory={0};int status;
    {extern uint32_t (*rf_geometry_profile_clock)(void),rf_geometry_world_open_ms[5];
     rf_geometry_profile_clock=GetTickCount_ms;memset(rf_geometry_world_open_ms,0,sizeof(rf_geometry_world_open_ms));}
    status=rf_geometry_collision_world_open(&resident_geometry,8u*1024u*1024u,&resident_collision);rf_xbox_reload_ms[8]=GetTickCount();
    if(status) {rf_collision_diagnostic[1]=(uint32_t)status;return status;}
    rf_collision_diagnostic[2]=resident_collision.allocated_bytes;rf_collision_diagnostic[3]=resident_collision.peak_bytes;
    for(i=0;i<resident_collision.room_count;i++) {
        const rf_collision_tree *tree=&resident_collision.rooms[i].tree;const rf_collision_face *face;
        float start[3]={0},delta[3];struct {int32_t status;uint32_t matched;rf_geometry_world_hit hit;} out;
        const unsigned char *bytes=(const unsigned char*)&out;
        if(!tree->face_count)continue;face=tree->faces;
        for(j=0;j<face->count;j++)for(k=0;k<3;k++)start[k]+=face->vertices[j][k];
        for(k=0;k<3;k++) {start[k]=start[k]/face->count+face->plane[k]+.0037f*(k+1);delta[k]=-2*face->plane[k]+.0013f*(k+1);}
        memset(&out,0xa5,sizeof(out));out.status=rf_geometry_collision_world_ray(&resident_collision,0x460,start,delta,1,&out.hit,&out.matched);
        rf_collision_diagnostic[4]++;if(out.status)rf_collision_diagnostic[6]++;else rf_collision_diagnostic[5]+=out.matched;
        for(j=0;j<sizeof(out);j++)hash=(hash^bytes[j])*16777619u;
    }
    rf_collision_diagnostic[7]=hash;memory.Length=sizeof(memory);
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_collision_diagnostic[8]=memory.AvailablePages;
    rf_collision_diagnostic[1]=rf_collision_diagnostic[6]?(uint32_t)RF_FORMAT:1;
    if(rf_collision_diagnostic[6])return RF_FORMAT;
    rf_xbox_reload_ms[9]=GetTickCount();status=sweep_check();rf_xbox_reload_ms[10]=GetTickCount();return status?status:mover_check(level);
}
static rf_materials resident_materials;
static rf_lightmaps resident_lightmaps;
static int door_render_frame(void)
{
    uint32_t i,hash=2166136261u,pair[2];int status;
    status=rf_scene_world_update(&resident_render_geometry,resident_movers.poses,resident_movers.count,&door_mesh,door_capacity);
    if(status)return status;
    for(i=0;i<door_mesh.bytes;++i)hash=(hash^((const unsigned char *)door_mesh.vertices)[i])*16777619u;
    pair[0]=door_mesh.count;pair[1]=hash;
    for(i=0;i<sizeof(pair);++i)rf_door_render_diagnostic[5]=(rf_door_render_diagnostic[5]^((const unsigned char *)pair)[i])*16777619u;
    rf_door_render_diagnostic[6]=door_mesh.count;rf_door_render_diagnostic[7]=hash;
    rf_diagnostic[57]=door_mesh.count;
    status=rf_xbox_scene_stream_frame(&door_mesh,&resident_materials,&resident_lightmaps,door_mesh.count,&rf_diagnostic[32],&rf_diagnostic[44]);
    if(!status)rf_door_render_diagnostic[2]++;
    return status;
}
/* One presentation decision per tick, taken before the world build so an
 * undrawn tick skips it; scene_frame consumes the same decision. */
extern int (*rf_scene_present_query)(void);
static int scene_present_query(void)
{
    if(!player_pacing)return 1;
    if(!present_decided){present_decision=rf_frame_clock_present(&rf_player_frame_clock,GetTickCount());present_decided=1;}
    return present_decision;
}
static int scene_frame(void *context,uint32_t frame,const rf_preview_mesh *mesh,
    const rf_materials *materials,uint32_t world)
{
    (void)context;
    if(rf_scene_movie_request==1){
        /* The ending before the credits roll (PS2 case 0xc -> 0x1b). */
        rf_scene_movie_request=0;(void)player_movie_over("D:\\movies\\ending.pss",4);
    }
    /* Two-player split screen: the bottom view finishes the frame the top view
     * started; the frame was already counted and its presentation decided. */
    if(rf_scene_split_view==2){
        int status=actor_follow_preview?rf_xbox_scene_stream_frame_sized(mesh,materials,&resident_lightmaps,world,&rf_diagnostic[32],&rf_diagnostic[44],RF_SCENE_FOLLOW_GPU_CAPACITY):rf_xbox_scene_stream_frame(mesh,materials,&resident_lightmaps,world,&rf_diagnostic[32],&rf_diagnostic[44]);
        if(status)FRAME_FAIL(status);return RF_OK;
    }
    if(frame<scene_simulation_frames)return RF_FORMAT; /* Updates may cover two 60ths. */
    if(!frame){rf_vpp_io_stage(9);rf_xbox_reload_ms[11]=GetTickCount();} /* load finished: first world frame */
    campaign_total_frames+=frame?frame+1-scene_simulation_frames:1;scene_simulation_frames=frame+1;
    if(frame==(rf_scene_actor_live_enabled?663u:63u) && actor_body_preview) {
        memcpy(rf_actor_world_diagnostic,rf_scene_actor_initial_world,sizeof(rf_actor_world_diagnostic));
        memcpy(rf_actor_fall_diagnostic,rf_scene_actor_initial_fall,sizeof(rf_actor_fall_diagnostic));
    } else if(frame==63 && !actor_body_preview) {
        int status=rf_scene_actor_world_check(&resident_collision,rf_actor_world_diagnostic);if(status)return status;
        status=rf_scene_actor_fall_check(&resident_collision,rf_actor_fall_diagnostic);if(status)return status;
    }
    rf_diagnostic[57]=world;
    if(player_pacing){int present=scene_present_query();present_decided=0;if(!present){rf_xbox_frame_skipped();return scene_frame_storage_check();}}
    {int status=actor_follow_preview?rf_xbox_scene_stream_frame_sized(mesh,materials,&resident_lightmaps,world,&rf_diagnostic[32],&rf_diagnostic[44],RF_SCENE_FOLLOW_GPU_CAPACITY):rf_xbox_scene_stream_frame(mesh,materials,&resident_lightmaps,world,&rf_diagnostic[32],&rf_diagnostic[44]);
     if(status)FRAME_FAIL(status);FRAME_FAIL(scene_frame_storage_check());}
}
static int scene_preview(rf_level *level,rf_preview_mesh *mesh)
{
    static const char *paths[]={"D:\\maps1.vpp","D:\\maps2.vpp","D:\\maps3.vpp","D:\\maps4.vpp","D:\\maps_en.vpp"};
    rf_vpp maps[5];uint32_t opened=0,world;int status,player_controls=0;FILE *stream_flag;
    if(!campaign_total_frames) {
        rf_scene_crash_loadout=0;
        FILE *aim_file=tester_profile?NULL:fopen("D:\\crash-aim.flag","rb");
        rf_scene_crash_aim=aim_file!=NULL;if(aim_file)fclose(aim_file);
        {FILE *god_file=tester_profile?NULL:fopen("D:\\crash-god.flag","rb");rf_scene_crash_god=god_file!=NULL;if(god_file)fclose(god_file);}
        {FILE *bot_file=tester_profile?NULL:fopen("D:\\crash-bot.flag","rb");rf_scene_crash_bot=bot_file!=NULL;if(bot_file)fclose(bot_file);}
        {FILE *swap_file=tester_profile?NULL:fopen("D:\\player-swap-test.flag","rb");rf_scene_player_swap_test=swap_file!=NULL;if(swap_file)fclose(swap_file);}
        {extern uint32_t rf_scene_human_face_test;FILE *face_file=tester_profile?NULL:fopen("D:\\human-face.flag","rb");rf_scene_human_face_test=0;if(face_file){int c=fgetc(face_file);rf_scene_human_face_test=c=='2'?2u:1u;fclose(face_file);}}
        {FILE *split_file=tester_profile?NULL:fopen("D:\\split-test.flag","rb");rf_scene_split_test=split_file!=NULL;if(split_file)fclose(split_file);}
        /* A two-player match runs at 480; a one-player level returns to the
         * player's setting. Only changes when the mode differs. */
        ++rf_xbox_video_two_player[0];video_mode_open_for(rf_scene_split_test || rf_scene_mp_players==2);
        {FILE *hold_file=tester_profile?NULL:fopen("D:\\crash-hold.flag","rb");unsigned char mode=0;rf_scene_crash_hold=0;rf_scene_crash_hold_enabled=0;
         if(hold_file){if(fread(&mode,1,1,hold_file)==1)rf_scene_crash_hold_enabled=mode;fclose(hold_file);}}
        FILE *point_file=tester_profile?NULL:fopen("D:\\crash-aim-point.bin","rb");
        if(point_file){int invalid=fread(rf_scene_crash_aim_point,4,3,point_file)!=3 || fgetc(point_file)!=EOF;
            fclose(point_file);
            for(uint32_t i=0;i<3;i++)if(!isfinite(rf_scene_crash_aim_point[i]) || fabsf(rf_scene_crash_aim_point[i])>100000.f)invalid=1;
            if(invalid)return RF_FORMAT;rf_scene_crash_aim=2;}
        FILE *actor_file=tester_profile?NULL:fopen("D:\\crash-aim-actor.bin","rb");
        if(actor_file){extern uint32_t rf_scene_crash_aim_uid;
            int invalid=rf_scene_crash_aim || fread(&rf_scene_crash_aim_uid,4,1,actor_file)!=1 ||
                fgetc(actor_file)!=EOF || rf_scene_crash_aim_uid>INT32_MAX;
            fclose(actor_file);if(invalid)return RF_FORMAT;rf_scene_crash_aim=3;}
        {extern uint32_t rf_xbox_experiment;FILE *experiment=tester_profile?NULL:fopen("D:\\crash-experiment.bin","rb");
         rf_xbox_experiment=0;if(experiment){uint32_t bits=0;int invalid=fread(&bits,4,1,experiment)!=1 || fgetc(experiment)!=EOF || bits>255;
          fclose(experiment);if(invalid)return RF_FORMAT;rf_xbox_experiment=bits;}}
        FILE *scenario_file=tester_profile?NULL:fopen("D:\\crash-scenario.flag","rb");
        rf_scene_crash_scenario=0;
        if(scenario_file){int mode=fgetc(scenario_file);
            rf_scene_crash_scenario=mode==EOF?1u:mode=='2'?2u:mode=='3'?3u:mode=='4'?4u:0u;
            int invalid=!rf_scene_crash_scenario || fgetc(scenario_file)!=EOF;
            fclose(scenario_file);if(invalid)return RF_FORMAT;}
        FILE *loadout_file=tester_profile?NULL:fopen("D:\\crash-loadout.bin","rb");
        if(loadout_file){int invalid=fread(&rf_scene_crash_loadout,4,1,loadout_file)!=1 ||
            fgetc(loadout_file)!=EOF || !rf_scene_crash_loadout || rf_scene_crash_loadout==3 || rf_scene_crash_loadout>8;
            fclose(loadout_file);if(invalid)return RF_FORMAT;}
        FILE *exit_file=fopen("D:\\campaign-exit.bin","rb");
        if(exit_file){int invalid=fread(&campaign_exit_uid,4,1,exit_file)!=1 || fgetc(exit_file)!=EOF;fclose(exit_file);if(invalid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-return.bin","rb");
        if(exit_file){uint32_t data[2];int invalid=fread(data,4,2,exit_file)!=2 || fgetc(exit_file)!=EOF;fclose(exit_file);
            if(invalid || !data[0])return RF_FORMAT;campaign_return_exit_uid=data[0];campaign_return_item_uid=data[1];}
        exit_file=fopen("D:\\campaign-watch.bin","rb");
        if(exit_file){int invalid=fread(&rf_scene_watch_test_uid,4,1,exit_file)!=1 || fgetc(exit_file)!=EOF;fclose(exit_file);if(invalid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-vehicle-shot.bin","rb");
        if(exit_file){uint32_t values[2]={0};size_t bytes=fread(values,1,sizeof(values),exit_file);
            int invalid=(bytes!=4&&bytes!=8)||fgetc(exit_file)!=EOF;fclose(exit_file);
            if(invalid||!values[0]||values[1]>1)return RF_FORMAT;
            rf_scene_vehicle_shot_uid=values[0];rf_scene_vehicle_shot_mode=values[1];}
        exit_file=fopen("D:\\campaign-item-effect.bin","rb");
        if(exit_file){uint32_t mode=0;size_t bytes=fread(&mode,1,4,exit_file);
            int invalid=bytes!=4||fgetc(exit_file)!=EOF;fclose(exit_file);
            if(invalid||mode<1||mode>2)return RF_FORMAT;rf_scene_item_effect_mode=mode;}
        exit_file=fopen("D:\\campaign-turret-test.bin","rb");
        if(exit_file){uint32_t uid=0;int invalid=fread(&uid,1,4,exit_file)!=4;
            if(fgetc(exit_file)!=EOF)invalid=1;fclose(exit_file);
            if(invalid||!uid)return RF_FORMAT;rf_scene_turret_test_uid=uid;}
        exit_file=fopen("D:\\campaign-auto-head-test.bin","rb");
        if(exit_file){uint32_t uid=0;int invalid=fread(&uid,1,4,exit_file)!=4;
            if(fgetc(exit_file)!=EOF)invalid=1;fclose(exit_file);
            if(invalid||!uid)return RF_FORMAT;rf_scene_turret_generated_test_uid=uid;}
        exit_file=fopen("D:\\campaign-auto-head-remove.bin","rb");
        if(exit_file){uint32_t uid=0;int invalid=fread(&uid,1,4,exit_file)!=4;
            if(fgetc(exit_file)!=EOF)invalid=1;fclose(exit_file);
            if(invalid||!uid)return RF_FORMAT;rf_scene_turret_head_remove_uid=uid;}
        exit_file=fopen("D:\\campaign-auto-attack.bin","rb");
        if(exit_file){uint32_t config[3]={0};int invalid=fread(config,1,sizeof(config),exit_file)!=sizeof(config);
            if(fgetc(exit_file)!=EOF)invalid=1;fclose(exit_file);
            if(invalid||!config[0]||!config[1]||(config[2]!=1&&config[2]!=2))return RF_FORMAT;
            memcpy(rf_scene_turret_generated_attack_config,config,sizeof(config));}
        exit_file=fopen("D:\\campaign-burning-save.bin","rb");
        if(exit_file){uint32_t uid=0;int invalid=fread(&uid,1,4,exit_file)!=4;
            if(fgetc(exit_file)!=EOF)invalid=1;fclose(exit_file);
            if(invalid||!uid)return RF_FORMAT;rf_scene_burning_test_uid=uid;}
        exit_file=fopen("D:\\campaign-special-save.bin","rb");
        if(exit_file){uint32_t mode=0;size_t bytes=fread(&mode,1,4,exit_file);
            int invalid=bytes!=4||fgetc(exit_file)!=EOF;fclose(exit_file);
            if(invalid||mode<1||mode>4)return RF_FORMAT;rf_scene_special_save_mode=mode;}
        exit_file=fopen("D:\\campaign-nano-shield.bin","rb");
        if(exit_file){uint32_t values[2]={0};size_t bytes=fread(values,1,sizeof(values),exit_file);
            int invalid=(bytes!=4&&bytes!=8)||fgetc(exit_file)!=EOF;
            fclose(exit_file);if(invalid||!values[0]||values[1]>3)return RF_FORMAT;
            rf_scene_nano_test_uid=values[0];rf_scene_nano_test_mode=values[1];}
        exit_file=fopen("D:\\campaign-setup.bin","rb");
        if(exit_file){uint32_t values[3]={0};size_t bytes=fread(values,1,sizeof(values),exit_file);fclose(exit_file);
            if((bytes!=4 && bytes!=8 && bytes!=12) || !values[0] ||
               (bytes==8 && !values[1]) || (bytes==12 && (!values[1]||!values[2])))return RF_FORMAT;
            campaign_setup_uid=values[0];
            if(bytes==12){campaign_setup_source_uid=values[1];campaign_setup_actor_uid=values[2];}
            else campaign_setup_next_uid=values[1];}
        exit_file=fopen("D:\\campaign-setup-immediate.flag","rb");
        if(exit_file){campaign_setup_immediate=1;fclose(exit_file);if(!campaign_setup_uid||campaign_setup_source_uid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-disable-auto.bin","rb");
        if(exit_file){int invalid=fread(&campaign_disable_auto_uid,4,1,exit_file)!=1 ||
            !campaign_disable_auto_uid || fgetc(exit_file)!=EOF;fclose(exit_file);if(invalid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-follow.bin","rb");
        if(exit_file){int invalid=fread(&rf_scene_follow_npc_uid,4,1,exit_file)!=1 || !rf_scene_follow_npc_uid || fgetc(exit_file)!=EOF;fclose(exit_file);if(invalid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-goto.bin","rb");
        if(exit_file){uint32_t values[3]={0};size_t bytes=fread(values,1,sizeof(values),exit_file);fclose(exit_file);
            if((bytes!=4 && bytes!=8) || !values[0] || (bytes==8 && !values[1]))return RF_FORMAT;
            campaign_goto_uid=values[0];campaign_goto_frame=values[1];}
        exit_file=fopen("D:\\campaign-goal.bin","rb");
        if(exit_file){int invalid=fread(&campaign_goal_uid,4,1,exit_file)!=1 || fgetc(exit_file)!=EOF;fclose(exit_file);if(invalid)return RF_FORMAT;}
        exit_file=fopen("D:\\campaign-npc-drop.bin","rb");
        if(exit_file){uint32_t words[3]={0};float speed;
            size_t bytes=fread(words,1,sizeof(words),exit_file);int extra=fgetc(exit_file);
            fclose(exit_file);memcpy(&speed,words+1,4);
            if((bytes!=8 && bytes!=12) || extra!=EOF || !words[0] || !(speed>0) || speed>100)return RF_FORMAT;
            campaign_npc_drop_uid=words[0];campaign_npc_drop_speed=speed;campaign_npc_drop_frame=words[2];}
    }
    {FILE *actions=fopen("D:\\campaign-quick-actions.bin","rb");
     quick_actions_reset();rf_scene_mark_sink=player_mark_store;
     if(actions){int invalid=quick_actions_read(actions);
         fclose(actions);if(invalid)return RF_FORMAT;}}
    {FILE *fixture=fopen("D:\\campaign-single-fire.bin","rb");
     campaign_single_fire_uid=0;
     if(fixture){int invalid=fread(&campaign_single_fire_uid,4,1,fixture)!=1||fgetc(fixture)!=EOF;
         fclose(fixture);if(invalid||!campaign_single_fire_uid)return RF_FORMAT;}}
    campaign_scene_start=campaign_total_frames;
    player_pacing=0;scene_simulation_frames=0;memset(&rf_player_frame_clock,0,sizeof(rf_player_frame_clock));
    rf_scene_set_profile(profile_milliseconds);
    rf_scene_set_diagnostic_checksums(1); /* Preserve existing bounded/replay diagnostics. */
    rf_xbox_enable_retained_world();
    stream_flag=fopen("D:\\renderer-draw-audit.flag","rb");rf_xbox_draw_audit[0]=stream_flag!=NULL;
    if(stream_flag)fclose(stream_flag);
    {extern uint32_t rf_xbox_command_batching_disabled;
     stream_flag=fopen("D:\\renderer-batch-off.flag","rb");rf_xbox_command_batching_disabled=stream_flag!=NULL;
     if(stream_flag)fclose(stream_flag);}
    {extern uint32_t rf_xbox_model_culling_disabled;
     stream_flag=fopen("D:\\renderer-cull-on.flag","rb");rf_xbox_model_culling_disabled=stream_flag==NULL;
     if(stream_flag)fclose(stream_flag);}
    {extern uint32_t rf_xbox_world_grouping_disabled;FILE *stream_flag;
     stream_flag=fopen("D:\\renderer-world-off.flag","rb");rf_xbox_world_grouping_disabled=stream_flag!=NULL;
     if(stream_flag)fclose(stream_flag);}
    {extern uint32_t rf_xbox_world_indexed_disabled;FILE *flag;
     flag=fopen("D:\\renderer-world-indices-off.flag","rb");rf_xbox_world_indexed_disabled=flag!=NULL;
     if(flag)fclose(flag);}
    {extern uint32_t rf_scene_debris_player_test_enabled;FILE *flag=fopen("D:\\debris-player-test.flag","rb");
     rf_scene_debris_player_test_enabled=flag!=NULL;if(flag)fclose(flag);}
    {extern uint32_t rf_scene_ripple_test_enabled;FILE *ripple_flag=fopen("D:\\ripple-test.flag","rb");
     rf_scene_ripple_test_enabled=ripple_flag!=NULL;if(ripple_flag)fclose(ripple_flag);}
    stream_flag=fopen("D:\\vehicle-test.flag","rb");rf_scene_vehicle_enabled=stream_flag!=NULL;if(stream_flag){int mode=fgetc(stream_flag);if(mode=='2' || mode=='3' || mode=='4' || mode=='5')rf_scene_vehicle_enabled=(uint32_t)(mode-'0');fclose(stream_flag);}
    {extern uint32_t rf_scene_tracer_hold;FILE *hold=fopen("D:\\tracer-hold.flag","rb");rf_scene_tracer_hold=hold!=NULL;if(hold)fclose(hold);}
    {extern uint32_t rf_scene_dev_start_slot;FILE *slot=fopen("D:\\dev-slot.bin","rb");rf_scene_dev_start_slot=0;
     if(slot){int invalid=fread(&rf_scene_dev_start_slot,4,1,slot)!=1 || fgetc(slot)!=EOF || rf_scene_dev_start_slot>18;fclose(slot);if(invalid)return RF_FORMAT;}}
    stream_flag=fopen("D:\\firearms-test.flag","rb");rf_scene_firearms_enabled=0;if(stream_flag){int mode=fgetc(stream_flag);fclose(stream_flag);if(mode<'1' || mode>'4')return RF_FORMAT;rf_scene_firearms_enabled=(uint32_t)(mode-'0');}
    stream_flag=fopen("D:\\fusion-test.flag","rb");rf_scene_fusion_enabled=stream_flag!=NULL;if(stream_flag)fclose(stream_flag);
    stream_flag=fopen("D:\\dev-npc.flag","rb");rf_scene_dev_npc_enabled=stream_flag!=NULL;if(stream_flag){int mode=fgetc(stream_flag);if(mode>='2' && mode<='9')rf_scene_dev_npc_enabled=(uint32_t)(mode-'0');else if(mode>='A' && mode<='C')rf_scene_dev_npc_enabled=(uint32_t)(mode-'A'+10);fclose(stream_flag);}
    stream_flag=fopen("D:\\fragment-platform-test.flag","rb");rf_scene_fragment_platform_enabled=stream_flag!=NULL;if(stream_flag){int mode=fgetc(stream_flag);if(mode=='2' || mode=='3' || mode=='4')rf_scene_fragment_platform_enabled=(uint32_t)(mode-'0');fclose(stream_flag);}
    stream_flag=fopen("D:\\moving-support-test.flag","rb");rf_scene_moving_support_enabled=stream_flag!=NULL;
    if(stream_flag){int mode=fgetc(stream_flag);if(mode>='2'&&mode<='4')rf_scene_moving_support_enabled=(uint32_t)(mode-'0');fclose(stream_flag);}
    stream_flag=fopen("D:\\campaign-passive-roof.bin","rb");
    if(stream_flag){uint32_t values[3]={0};size_t bytes=fread(values,1,sizeof(values),stream_flag);
        int invalid=fgetc(stream_flag)!=EOF;fclose(stream_flag);
        if(invalid || (bytes!=8 && bytes!=12) || !values[0] || values[1]>1000 ||
           (bytes==12 && (values[2]<2 || values[2]>9)))return RF_FORMAT;
        rf_scene_passive_roof_fixture[0]=values[0];rf_scene_passive_roof_fixture[1]=values[1];
        rf_scene_passive_roof_fixture[9]=bytes==12?values[2]:1;}
    stream_flag=fopen("D:\\dev-room.flag","rb");rf_scene_dev_room_enabled=stream_flag!=NULL;
    if(stream_flag)fclose(stream_flag);
    stream_flag=fopen("D:\\fragment-contact-test.flag","rb");
    if(stream_flag){int audit;fclose(stream_flag);if(!rf_scene_dev_room_enabled)return RF_FORMAT;
        audit=rf_scene_fragment_contact_check();if(audit)return audit;}
    stream_flag=fopen("D:\\player-checkpoint.flag","rb");rf_scene_player_checkpoint_enabled=stream_flag!=NULL;
    if(stream_flag)fclose(stream_flag);
    if(rf_scene_player_checkpoint_enabled && !rf_scene_dev_room_enabled)return RF_FORMAT;
    if(rf_scene_vehicle_enabled==4 || rf_scene_vehicle_enabled==5){
        FILE *checkpoint;
        const char *vehicle_level=rf_scene_vehicle_enabled==4?"L5S3.rfl":"ctf06.rfl";
        if(!rf_scene_dev_room_enabled || strcmp(level->entry.name,vehicle_level) ||
           (rf_scene_dev_npc_enabled && !(rf_scene_vehicle_enabled==4 && rf_scene_dev_npc_enabled==7) &&
            !(rf_scene_vehicle_enabled==5 && (rf_scene_dev_npc_enabled==3 || rf_scene_dev_npc_enabled==4))) ||
           (rf_scene_vehicle_enabled==4 && rf_scene_player_checkpoint_enabled))return RF_FORMAT;
        if(rf_scene_vehicle_enabled==4){
        /* The separate DEV GeoMod checkpoint profile remains unsupported for
         * static underwater terrain; ordinary world saves use RFVC4. */
        checkpoint=fopen("D:\\geomod-checkpoint.bin","rb");
        if(checkpoint){fclose(checkpoint);return RF_FORMAT;}
        checkpoint=fopen("D:\\geomod-checkpoint-out.flag","rb");
        if(checkpoint){fclose(checkpoint);return RF_FORMAT;}
        }
    }
    {FILE *water_flag=fopen("D:\\water-test.flag","rb");
     rf_scene_water_test_enabled=water_flag!=NULL;
     if(water_flag){fclose(water_flag);status=rf_scene_water_test_place(level);if(status)return status;rf_scene_dev_room_enabled=1;}}
    {FILE *swim_flag=fopen("D:\\swim-test.flag","rb");
     rf_scene_swim_test_enabled=swim_flag!=NULL;
     if(swim_flag){int mode=fgetc(swim_flag),failed=ferror(swim_flag);fclose(swim_flag);
         if(failed)return RF_IO;
         if(mode!=EOF && mode!='1' && mode!='2' && mode!='3')return RF_FORMAT;
         rf_scene_swim_test_enabled=mode==EOF?1u:(uint32_t)(mode-'0');
         if(rf_scene_water_test_enabled)return RF_FORMAT;
         status=rf_scene_swim_test_place(level);if(status)return status;}}
    if(rf_scene_dev_room_enabled && !strcmp(level->entry.name,"ctf06.rfl")) {
        if(rf_scene_water_test_enabled || rf_scene_swim_test_enabled)return RF_FORMAT;
        uint32_t uid=94;FILE *source=fopen("D:\\authored-source.bin","rb");
        if(source) {
            int valid=fread(&uid,1,4,source)==4 && fgetc(source)==EOF;fclose(source);
            if(!valid)return RF_FORMAT;
        }
        uint32_t count=1;source=fopen("D:\\authored-count.bin","rb");
        if(source) {
            int valid=fread(&count,1,4,source)==4 && fgetc(source)==EOF;fclose(source);
            if(!valid)return RF_FORMAT;
        }
        status=rf_scene_authored_post_place_group(level,uid,count);if(status)return status;
    }
    stream_flag=fopen("D:\\campaign-spawn.flag","rb");
    if(rf_scene_vehicle_enabled){status=rf_scene_vehicle_test_place(level);if(status){if(stream_flag)fclose(stream_flag);return status;}}
    rf_scene_follow_level_exits=(tester_profile || stream_flag!=NULL) && !rf_scene_dev_room_enabled && !rf_scene_swim_test_enabled &&
        !player_mp_level; /* multiplayer: respawn in place, no level exits */
    if(tester_profile || stream_flag){if(stream_flag)fclose(stream_flag);status=rf_scene_set_campaign_spawn(level);}
    else if(rf_scene_swim_test_enabled)status=rf_scene_set_campaign_spawn(level);
    else status=rf_scene_preview_camera(level,9858);
    if(status)return status;
    actor_body_preview=0;stream_flag=fopen("D:\\actor-body.flag","rb");
    if(stream_flag){fclose(stream_flag);actor_body_preview=1;}
    stream_flag=fopen("D:\\actor-drive.flag","rb");rf_scene_actor_drive(stream_flag!=NULL);
    if(stream_flag){fclose(stream_flag);actor_body_preview=1;}
    stream_flag=fopen("D:\\actor-contact.flag","rb");
    if(stream_flag){fclose(stream_flag);rf_scene_actor_drive(2);actor_body_preview=1;}
    {extern uint32_t rf_scene_actor_route_enabled;
     stream_flag=fopen("D:\\actor-routes.flag","rb");rf_scene_actor_route_enabled=stream_flag!=NULL;
     if(stream_flag){fclose(stream_flag);rf_scene_actor_drive(1);actor_body_preview=1;}}
    {extern uint32_t rf_scene_actor_live_enabled;
     stream_flag=fopen("D:\\actor-live.flag","rb");rf_scene_actor_live_enabled=stream_flag!=NULL;
     if(stream_flag){fclose(stream_flag);rf_scene_actor_drive(1);actor_body_preview=1;}}
    stream_flag=fopen("D:\\actor-follow.flag","rb");actor_follow_preview=stream_flag!=NULL;
    if(stream_flag){fclose(stream_flag);rf_scene_actor_live_enabled=1;rf_scene_actor_drive(1);actor_body_preview=1;}
    stream_flag=fopen("D:\\actor-eye.flag","rb");rf_scene_actor_eye_enabled=stream_flag!=NULL;
    if(stream_flag){fclose(stream_flag);actor_follow_preview=1;rf_scene_actor_live_enabled=1;rf_scene_actor_drive(1);actor_body_preview=1;}
    stream_flag=fopen("D:\\actor-look.flag","rb");rf_scene_actor_look_enabled=stream_flag!=NULL;
    if(stream_flag){fclose(stream_flag);rf_scene_actor_eye_enabled=1;actor_follow_preview=1;rf_scene_actor_live_enabled=1;rf_scene_actor_drive(1);actor_body_preview=1;}
    stream_flag=fopen("D:\\actor-turn.flag","rb");rf_scene_actor_turn_enabled=stream_flag!=NULL;
    if(stream_flag){fclose(stream_flag);rf_scene_actor_look_enabled=1;rf_scene_actor_eye_enabled=1;actor_follow_preview=1;rf_scene_actor_live_enabled=1;rf_scene_actor_drive(1);actor_body_preview=1;}
    stream_flag=fopen("D:\\player-control.flag","rb");
    if(tester_profile || stream_flag) {
        uint32_t limit=0;FILE *frames;if(stream_flag)fclose(stream_flag);
        frames=tester_profile?NULL:fopen("D:\\player-control-frames.txt","rb");
        if(frames){int scanned=fscanf(frames,"%u",&limit);fclose(frames);if(scanned!=1 || limit>60000)return RF_FORMAT;}
        player_replay=tester_profile?NULL:fopen("D:\\player-replay.bin","rb");
        memset(rf_player_replay_diagnostic,0,sizeof(rf_player_replay_diagnostic));
        if(player_replay) {
            if(rf_scene_replay_header(player_replay,&limit,&player_replay_size)){player_input_close();return RF_FORMAT;}
            long replay_offset=ftell(player_replay);
            rf_player_replay_diagnostic[0]=1;rf_player_replay_diagnostic[1]=limit;
            if(replay_offset<0 || replay_position()>=limit || fseek(player_replay,replay_offset+(long)((uint64_t)replay_position()*player_replay_size),SEEK_SET)){player_input_close();return RF_RANGE;}
            rf_player_replay_diagnostic[2]=replay_position();
        } else {status=rf_xbox_input_open();if(status)return status;}
        if(player_replay && !tester_profile) {
            FILE *paced=fopen("D:\\crash-paced.flag","rb");
            player_replay_paced=paced!=NULL;if(paced)fclose(paced);
        } else player_replay_paced=0;
        player_controls=1;player_pacing=(!player_replay && limit==0) || player_replay_paced;
        rf_scene_set_diagnostic_checksums(!player_pacing);
        if(player_pacing)rf_scene_set_profile(profile_milliseconds);
        rf_scene_present_query=player_pacing?scene_present_query:NULL;present_decided=0;
        rf_xbox_reload_ms[6]=GetTickCount();
        if(player_pacing)pacing_begin();else{rf_tick_frames=rf_tick_frames_next=1;pacing_mode=RF_FRAME_RATE_60;}
        campaign_frame_limit=limit;
        if(limit && replay_position()>=limit){player_input_close();return RF_RANGE;}
        /* Off 60, the recording's end (not a 60ths count) closes the session. */
        rf_scene_set_input(player_poll_paced,NULL,limit && pacing_mode==RF_FRAME_RATE_60?limit-campaign_total_frames:0);
        rf_scene_set_second_input(player_replay?NULL:rf_xbox_input_poll_second);
        if(player_pacing && !player_replay)rf_scene_set_player_feedback_sink(rf_xbox_input_player_feedback,NULL);
        rf_scene_actor_turn_enabled=rf_scene_actor_look_enabled=rf_scene_actor_eye_enabled=1;
        actor_follow_preview=rf_scene_actor_live_enabled=actor_body_preview=1;rf_scene_actor_drive(1);
    }
    /* Explicit fast-path timing option for an existing bounded run. This
     * controls diagnostics only; simulation, input, RNG and save checks stay. */
    stream_flag=fopen("D:\\diagnostic-checksums-off.flag","rb");
    if(stream_flag){fclose(stream_flag);rf_scene_set_diagnostic_checksums(0);}
    printf("SCENE_DIAGNOSTIC_CHECKSUMS %u\n",rf_scene_diagnostic_checksums_enabled);
    if(rf_scene_actor_live_enabled) {
        stream_flag=fopen("D:\\campaign-spawn.flag","rb");
        if(tester_profile || stream_flag){if(stream_flag)fclose(stream_flag);status=rf_scene_set_campaign_spawn(level);}
        else {rf_scene_set_campaign_spawn(NULL);status=rf_scene_preview_route_camera(level,9858);}
        if(status){if(player_controls){rf_scene_set_input(NULL,NULL,0);player_input_close();}return status;}
    }
    stream_flag=fopen("D:\\door-view.flag","rb");
    if(stream_flag){fclose(stream_flag);status=rf_scene_preview_mover_camera(level,8544,6.0f);if(status){if(player_controls){rf_scene_set_input(NULL,NULL,0);player_input_close();}return status;}}
    stream_flag=fopen("D:\\showcase.flag","rb");rf_scene_showcase_enabled=stream_flag!=NULL;
    if(stream_flag){fclose(stream_flag);status=rf_scene_showcase_camera(level);if(status){if(player_controls){rf_scene_set_input(NULL,NULL,0);player_input_close();}return status;}}
    rf_preview_close(mesh);rf_materials_close(&resident_materials);
    while(!status && opened<5) {status=rf_vpp_open(maps+opened,paths[opened]);if(!status)++opened;}
    if(!status)status=rf_scene_world_open_retained(level,&resident_geometry,maps,opened,mesh,&resident_materials,8*1024*1024,RF_CAMPAIGN_MATERIAL_BUDGET,&resident_render_geometry);
    if(!status && actor_follow_preview)rf_scene_actor_follow(&resident_render_geometry);
    world=mesh->count;
    stream_flag=fopen("D:\\scene-stream.flag","rb");
    if(stream_flag || player_controls) {
        if(stream_flag)fclose(stream_flag);rf_diagnostic[31]=4;rf_diagnostic[56]=9858;
        stream_flag=fopen("D:\\audio-output.flag","rb");
        rf_scene_set_audio(NULL,NULL);
        /* APU event backend; deterministic replays enable it explicitly. */
        if(stream_flag || player_pacing) {
            if(stream_flag)fclose(stream_flag);
            if(!status && !rf_xbox_audio_open())rf_scene_set_audio_events(&rf_xbox_audio_events,NULL);
        }
        stream_flag=fopen("D:\\scene-states.flag","rb");
        if(stream_flag || player_controls) {
            if(stream_flag)fclose(stream_flag);rf_diagnostic[31]=5;
            if(!status && actor_body_preview)status=rf_scene_stream_miner_body(level,9858,"D:\\meshes.vpp","D:\\motions.vpp","D:\\tables.vpp",
                maps,opened,mesh,&resident_materials,8*1024*1024,RF_CAMPAIGN_MATERIAL_BUDGET,scene_frame,NULL,&resident_collision,&resident_geometry);
            else if(!status)status=rf_scene_stream_miner_states(level,9858,"D:\\meshes.vpp","D:\\motions.vpp","D:\\tables.vpp",
                maps,opened,mesh,&resident_materials,8*1024*1024,RF_CAMPAIGN_MATERIAL_BUDGET,scene_frame,NULL);
        } else if(!status)status=rf_scene_stream_miner(level,9858,"D:\\meshes.vpp","D:\\motions.vpp","D:\\tables.vpp",
            maps,opened,mesh,&resident_materials,8*1024*1024,RF_CAMPAIGN_MATERIAL_BUDGET,scene_frame,NULL);
        while(opened)rf_vpp_close(maps+--opened);
        rf_scene_set_audio(NULL,NULL);rf_xbox_audio_close();rf_scene_set_audio_events(NULL,NULL);
        if(player_controls){rf_scene_set_input(NULL,NULL,0);player_input_close();}
        return status;
    }
    if(!status)status=rf_scene_preview_miner(level,9858,"D:\\meshes.vpp","D:\\motions.vpp","D:\\tables.vpp",
        maps,opened,mesh,&resident_materials,8*1024*1024,RF_CAMPAIGN_MATERIAL_BUDGET);
    while(opened)rf_vpp_close(maps+--opened);
    if(!status) {
        rf_diagnostic[31]=3;rf_diagnostic[56]=9858;rf_diagnostic[57]=world;
        status=rf_xbox_scene_preview(mesh,&resident_materials,&resident_lightmaps,world,&rf_diagnostic[32],&rf_diagnostic[44]);
    }
    return status;
}
static int model_frame(void *context,uint32_t frame,rf_preview_mesh *mesh)
{
    rf_model_materials *bundle=context;uint32_t i;
    if(rf_diagnostic[37]!=frame)return RF_FORMAT;
    for(i=0;i<mesh->count;++i) {
        uint32_t material=mesh->vertices[i].material;
        if(material>=bundle->count)return RF_FORMAT;
        memcpy(&mesh->vertices[i].material,bundle->items[material].record.bytes+0x10,4);
    }
    return rf_xbox_model_stream_frame(mesh,&bundle->textures,&rf_diagnostic[32],&rf_diagnostic[44]);
}
static int model_preview(void)
{
    static const char *paths[]={"D:\\maps1.vpp","D:\\maps2.vpp","D:\\maps3.vpp","D:\\maps4.vpp","D:\\maps_en.vpp"};
    rf_vpp meshes,archives[5];rf_model_file model;rf_model_materials bundle={0};rf_preview_mesh mesh={0};
    uint32_t opened=0,i;int status;FILE *stream_flag;
    static rf_entity_assets skin_assets;const char *skin_names[64];
    memset(&skin_assets,0,sizeof(skin_assets));
    FILE *skin_file=fopen("D:\\model-skin.txt","rb");
    if(skin_file) {
        char skin[64],compiled[64];size_t size=fread(skin,1,sizeof(skin),skin_file);
        int failed=ferror(skin_file);fclose(skin_file);
        if(failed || size==sizeof(skin))return RF_RANGE;
        while(size && (skin[size-1]=='\r' || skin[size-1]=='\n'))--size;
        if(!size || memchr(skin,0,size))return RF_FORMAT;skin[size]=0;
        status=rf_entity_assets_load("D:\\tables.vpp","miner1",skin,&skin_assets,512*1024);
        if(status)return status;
        status=rf_entity_skeletal_filename(skin_assets.model,compiled);
        if(status || strcmp(compiled,"miner.v3c"))return RF_FORMAT;
        for(i=0;i<skin_assets.texture_count;++i)skin_names[i]=skin_assets.textures[i];
        rf_diagnostic[56]=rf_filename_checksum(skin);rf_diagnostic[57]=skin_assets.texture_count;
    }
    status=rf_vpp_open(&meshes,"D:\\meshes.vpp");if(status)return status;
    status=rf_model_file_open(&model,&meshes,"miner.v3c");
    while(!status && opened<5) {status=rf_vpp_open(archives+opened,paths[opened]);if(!status)++opened;}
    if(!status)status=rf_model_materials_open_skin(&bundle,&model,skin_names,skin_assets.texture_count,archives,opened,4*1024*1024);
    stream_flag=fopen("D:\\model-stream.flag","rb");
    if(stream_flag) {
        rf_animation_placement placement={0};
        fclose(stream_flag);rf_diagnostic[31]=2;
        /* Equivalent inspection framing through a translated quarter-turn
         * entity, exercising model-local view conversion on the Xbox. */
        placement.world_view.camera[0]=2.2f;placement.world_view.camera[1]=8;placement.world_view.camera[2]=16;
        placement.world_view.rotation[2]=1;placement.world_view.rotation[4]=1;placement.world_view.rotation[6]=-1;
        placement.world_view.perspective=placement.world_view.compute_clip=placement.world_view.clipping=1;
        placement.world_view.screen[0]=320;placement.world_view.screen[1]=-240;placement.world_view.screen[2]=320;placement.world_view.screen[3]=240;
        placement.position[1]=8;placement.position[2]=16;
        placement.orientation[2]=-1;placement.orientation[4]=placement.orientation[6]=1;
        placement.clip_projection.scale[0]=320;placement.clip_projection.scale[1]=240;placement.clip_projection.clamp=1;
        if(!status)status=rf_animation_stream_placed("D:\\meshes.vpp","D:\\motions.vpp",1024*1024,&placement,model_frame,&bundle);
    } else {
    if(!status)status=rf_animation_preview("D:\\meshes.vpp","D:\\motions.vpp",0,&mesh,1024*1024);
    if(!status)for(i=0;i<mesh.count;++i) {
        uint32_t material=mesh.vertices[i].material;
        if(material>=bundle.count) {status=RF_FORMAT;break;}
        memcpy(&mesh.vertices[i].material,bundle.items[material].record.bytes+0x10,4);
    }
    if(!status) {rf_diagnostic[31]=1;status=rf_xbox_model_preview(&mesh,&bundle.textures,&rf_diagnostic[32],&rf_diagnostic[44]);}
    }
    rf_preview_close(&mesh);rf_model_materials_close(&bundle);
    while(opened)rf_vpp_close(archives+--opened);
    rf_vpp_close(&meshes);return status;
}
static int load_materials(void)
{
    static const char *paths[] = {"D:\\maps1.vpp", "D:\\maps2.vpp", "D:\\maps3.vpp", "D:\\maps4.vpp", "D:\\maps_en.vpp"};
    rf_vpp archives[5];
    uint32_t i, opened = 0, checksum = 0;
    int result = RF_OK;
    for (i = 0; i < 5; ++i) {
        result = rf_vpp_open(archives + i, paths[i]);
        if (result) break;
        ++opened;
    }
    if (!result) result = rf_materials_open(&resident_materials, &resident_geometry, archives, 5, RF_CAMPAIGN_MATERIAL_BUDGET);
    while (opened) rf_vpp_close(archives + --opened);
    if (result) return result;
    for (i = 0; i < resident_materials.count; ++i) {
        const rf_image *image = &resident_materials.items[i].image;
        uint32_t j, hash = 2166136261u;
        if (!image->rgba) continue;
        for (j = 0; j < image->bytes; ++j) hash = (hash ^ rf_image_pixel(image,(j/4)%image->width,(j/4)/image->width)[j%4]) * 16777619u;
        checksum ^= hash;
    }
    rf_diagnostic[38] = resident_materials.loaded;
    rf_diagnostic[39] = resident_materials.allocated_bytes;
    rf_diagnostic[40] = checksum; rf_diagnostic[41] = resident_materials.missing;
    return RF_OK;
}

/* Observe native x87 state without changing its precision or exception masks. */
volatile uint32_t rf_fp_control_diagnostic[5]; /* entry, main, pre-effects, post-effects, post-scene */
static void record_fp_control(unsigned slot)
{
    uint16_t control;
#if defined(_MSC_VER) && !defined(__clang__)
    __asm { fnstcw control }
#else
    __asm__ volatile("fnstcw %0" : "=m"(control));
#endif
    rf_fp_control_diagnostic[slot]=control;
}
void WinMainCRTStartup(void);
void __attribute__((no_stack_protector)) rf_diagnostic_start(void)
{
    record_fp_control(0);
    rf_diagnostic[2] = 10;
    WinMainCRTStartup();
}

volatile uint32_t rf_explosion_loading_diagnostic[6]; /* status, recipes, hash, peak, vclip hash, resolved mask */
static int explosion_loading_check(void)
{
    static const char *names[]={"generic","space","geomod","shoulder mounted geomod","rocket hit","flamethrower-alt","FGatE","FGatE_lilspark","FGatE_bigspark"};
    rf_vclip_definition vclip;rf_explosion_definition definition;rf_vpp tables;
    unsigned i;uint32_t hash=2166136261u;int status;
    rf_explosion_loading_diagnostic[0]=2;
    for(i=0;i<9;++i) {
        status=rf_vpp_open(&tables,"D:\\tables.vpp");if(status)goto fail;
        status=rf_explosion_definition_load(&tables,names[i],65536,&definition);rf_vpp_close(&tables);
        if(status)goto fail;
        hash=logic_hash_part(hash,&definition,sizeof(definition));
        if(definition.peak_bytes>rf_explosion_loading_diagnostic[3])rf_explosion_loading_diagnostic[3]=definition.peak_bytes;
        ++rf_explosion_loading_diagnostic[1];
    }
    status=rf_vpp_open(&tables,"D:\\tables.vpp");if(status)goto fail;
    status=rf_vclip_definition_load(&tables,"charge_explode",65536,&vclip);
    if(!status)status=rf_explosion_definition_load(&tables,vclip.explosion,65536,&definition);
    rf_vpp_close(&tables);if(status)goto fail;
    rf_explosion_loading_diagnostic[2]=hash;
    rf_explosion_loading_diagnostic[4]=logic_hash_part(2166136261u,&vclip,sizeof(vclip));
    rf_explosion_loading_diagnostic[5]=definition.resolved;
    rf_explosion_loading_diagnostic[0]=1;return RF_OK;
fail:
    rf_explosion_loading_diagnostic[0]=(uint32_t)status;return status;
}
/* Replay fixture evaluation in the native guest, using the shared pool step. */
volatile uint32_t rf_particle_step_diagnostic[4]; /* status, cases, hash, record storage bytes */
static int particle_step_check(void)
{
    FILE *file=fopen("D:\\particle-step-fixtures.bin","rb");
    rf_particle *records;rf_particle_list lists[5];rf_particle_pool pool;
    struct {float dt;rf_particle particle;} in;
    struct {int32_t status;uint32_t live;rf_particle particle;} out;
    uint32_t hash=2166136261u;size_t got;int status=RF_OK;
    _Static_assert(sizeof(in)==124 && sizeof(out)==128,"Native particle fixture layout");
    if(!file)return RF_OK; /* Optional diagnostic payload; replay harness requires it. */
    rf_particle_step_diagnostic[0]=2;
    records=malloc(RF_PARTICLE_CAPACITY*sizeof(*records));
    if(!records){fclose(file);return RF_RANGE;}
    rf_particle_step_diagnostic[3]=RF_PARTICLE_CAPACITY*sizeof(*records);
    rf_particle_pool_init(&pool,records,lists,5);
    while((got=fread(&in,1,sizeof(in),file))!=0) {
        if(got!=sizeof(in)){status=RF_FORMAT;break;}
        records[0]=in.particle;pool.live[0]=1;pool.live[1]=0;
        lists[0].next=lists[0].previous=1600;lists[2].next=lists[2].previous=0;
        out.status=rf_particle_pool_step_free(&pool,0,in.dt);out.live=pool.live[0];out.particle=records[0];
        hash=logic_hash_part(hash,&out,sizeof(out));++rf_particle_step_diagnostic[1];
    }
    if(ferror(file))status=RF_IO;
    free(records);fclose(file);rf_particle_step_diagnostic[2]=hash;
    rf_particle_step_diagnostic[0]=status?(uint32_t)status:1;return status;
}
/* Replay-only resource lifetime check; no host input or rendering. */
uint32_t rf_burn_retarget_diagnostic[8];
volatile uint32_t rf_particle_resource_diagnostic[7]; /* status, loads, hash, peak bytes, pages before/min/after */
static void particle_resource_check(void)
{
    FILE *flag=fopen("D:\\player-replay.bin","rb");rf_vpp maps;int status;unsigned round,i;
    MM_STATISTICS memory={0};uint32_t hash=2166136261u;
    if(!flag)return;fclose(flag);rf_particle_resource_diagnostic[0]=2;
    status=burn_retarget_fixture(rf_burn_retarget_diagnostic);if(status){rf_particle_resource_diagnostic[0]=(uint32_t)status;return;}
    status=particle_step_check();if(status){rf_particle_resource_diagnostic[0]=(uint32_t)status;return;}
    status=explosion_loading_check();if(status){rf_particle_resource_diagnostic[0]=(uint32_t)status;return;}
    status=rf_vpp_open(&maps,"D:\\maps2.vpp");if(status){rf_particle_resource_diagnostic[0]=(uint32_t)status;return;}
    memory.Length=sizeof(memory);
    for(round=0;round<3;++round) {
        for(i=0;i<3;++i) {
            rf_particle_definition definition={0};rf_particle_bitmap bitmap={0};uint32_t x,y;
            strcpy(definition.bitmap,i?"boom01.vbm":"LightCorona01.tga");
            status=rf_particle_bitmap_open(&bitmap,&definition,&maps,1,i==2?15:0,65536);
            if(status)goto done;
            if(round) {
                if(bitmap.resident_bytes>rf_particle_resource_diagnostic[3])rf_particle_resource_diagnostic[3]=bitmap.resident_bytes;
                if(NT_SUCCESS(MmQueryStatistics(&memory)) && memory.AvailablePages<rf_particle_resource_diagnostic[5])rf_particle_resource_diagnostic[5]=memory.AvailablePages;
                for(y=0;y<bitmap.image.height;++y)for(x=0;x<bitmap.image.width;++x) {
                    unsigned k;unsigned char *pixel=rf_image_pixel(&bitmap.image,x,y);
                    for(k=0;k<4;++k)hash=(hash^pixel[k])*16777619u;
                }
                ++rf_particle_resource_diagnostic[1];
            }
            rf_particle_bitmap_close(&bitmap);
        }
        if(!round && NT_SUCCESS(MmQueryStatistics(&memory)))rf_particle_resource_diagnostic[4]=rf_particle_resource_diagnostic[5]=memory.AvailablePages;
    }
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_particle_resource_diagnostic[6]=memory.AvailablePages;
    rf_particle_resource_diagnostic[2]=hash;
done:
    rf_vpp_close(&maps);rf_particle_resource_diagnostic[0]=status?(uint32_t)status:1;
}
uint32_t rf_campaign_particle_diagnostic[16];
static void campaign_particle_test(void)
{
    static const char *names[6]={"L4S1a.rfl","L4S1b.rfl","L5S2.rfl","L7S4.rfl","L9S3.rfl","L18S3.rfl"};
    static const uint32_t packs[6]={1,1,1,2,2,3};uint32_t i,j;int status=0;MM_STATISTICS memory={0};
    rf_campaign_particle_diagnostic[0]=0x52464350;rf_campaign_particle_diagnostic[1]=1;
    memory.Length=sizeof(memory);if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_campaign_particle_diagnostic[4]=memory.AvailablePages;
    for(i=0;i<6;i++) {
        rf_vpp archive={0},maps[4]={{0}};rf_level level={0};rf_geometry geometry={0};rf_geometry_collision_world world={0};
        rf_level_particles particles={0};char path[64];
        snprintf(path,sizeof(path),"D:\\levels%u.vpp",packs[i]);status=rf_vpp_open(&archive,path);if(status)goto cleanup;
        status=rf_level_open(&level,&archive,names[i]);if(status)goto cleanup;
        status=rf_geometry_open(&geometry,&level,8*1024*1024);if(status)goto cleanup;
        status=rf_geometry_collision_world_open(&geometry,8*1024*1024,&world);if(status)goto cleanup;
        rf_geometry_close(&geometry);
        for(j=0;j<4;j++){snprintf(path,sizeof(path),"D:\\maps%u.vpp",j+1);status=rf_vpp_open(maps+j,path);if(status)goto cleanup;}
        status=rf_level_particles_open(&particles,&level,&world,maps,4,123,0,1024*1024);if(status)goto cleanup;
        campaign_trace("LEVEL %s\n",names[i]);status=campaign_particle_events(&level,&particles);
        if(rf_campaign_particle_text_size>=sizeof(rf_campaign_particle_text))status=RF_RANGE;
cleanup:
        rf_level_particles_close(&particles);rf_geometry_collision_world_close(&world);rf_geometry_close(&geometry);
        for(j=0;j<4;j++)rf_vpp_close(maps+j);rf_vpp_close(&archive);
        if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_campaign_particle_diagnostic[6+i]=memory.AvailablePages;
        if(status)break;rf_campaign_particle_diagnostic[2]=i+1;
    }
    rf_campaign_particle_diagnostic[3]=rf_campaign_particle_text_size;
    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_campaign_particle_diagnostic[5]=memory.AvailablePages;
    rf_campaign_particle_diagnostic[1]=status?0x80000000u|(uint32_t)(-status):2;
}
volatile uint32_t rf_model_skin_test[8];
volatile uint32_t rf_model_collision_test[8];
/* scene_miner has already retired its animation/AI/audio borrowers. Drain
 * renderer DMA and drop texture aliases before freeing their world owners.
 * This is also the established section-transition release path. */
static void player_resident_close(void)
{
    rf_xbox_scene_stream_close();rf_scene_actor_follow(NULL);
    rf_preview_close(&door_mesh);door_capacity=0;
    rf_scene_world_geometry_close(&resident_render_geometry);
    rf_materials_close(&resident_materials);rf_lightmaps_close(&resident_lightmaps);
    resident_membership_ready=0;
    rf_group_mover_memberships_close(&resident_memberships);
    free(resident_mover_objects);resident_mover_objects=NULL;
    free(resident_controller_handles);resident_controller_handles=NULL;
    rf_geometry_collision_movers_close(&resident_movers);
    rf_group_runtime_close(&resident_group_runtime);rf_level_owned_groups_close(&resident_groups);
    rf_level_owned_triggers_close(&resident_triggers);rf_level_owned_events_close(&resident_events);
    rf_level_owned_entities_close(&resident_entities);
    rf_geometry_collision_world_close(&resident_collision);rf_geometry_close(&resident_geometry);
    rf_object_registry_init(&resident_registry);
}
static void player_session_counters_reset(void)
{
    player_pacing=scene_simulation_frames=campaign_total_frames=campaign_scene_start=campaign_frame_limit=replay_records=0;
    player_replay_size=campaign_exit_uid=campaign_forced_exit_uid=campaign_goal_uid=campaign_goto_uid=0;
    campaign_setup_uid=campaign_return_exit_uid=campaign_return_item_uid=campaign_return_place=0;
    campaign_setup_next_uid=campaign_setup_source_uid=campaign_setup_actor_uid=campaign_setup_immediate=campaign_goto_frame=0;
    campaign_disable_auto_uid=campaign_single_fire_uid=campaign_npc_drop_uid=campaign_npc_drop_frame=0;
    campaign_npc_drop_speed=0;quick_actions_reset();
    actor_body_preview=actor_follow_preview=0;rf_xbox_load_stage=0;
    memset(&rf_player_frame_clock,0,sizeof(rf_player_frame_clock));
    memset(rf_xbox_level_transitions,0,sizeof(rf_xbox_level_transitions));
    memset(rf_xbox_event_handoff_probe,0,sizeof(rf_xbox_event_handoff_probe));
    memset(rf_xbox_transition_target,0,sizeof(rf_xbox_transition_target));
}
static int player_dashboard_exit(uint32_t *present_error)
{
    int status;
    if(!present_error)return RF_RANGE;*present_error=1;
    /* This is reachable only after the normal full-session reset (or cold
     * idle startup) and after the confirmed frontend has closed its input.
     * It never requests End Session, retries cleanup or steals a live owner. */
    if(!tester_profile || player_replay || rf_xbox_pause_diagnostic[6] ||
       resident_geometry.data || resident_render_geometry.world ||
       resident_geometry.texture_offsets || resident_geometry.room_offsets || resident_geometry.face_offsets ||
       resident_render_geometry.offsets || resident_render_geometry.slots ||
       resident_materials.items || resident_lightmaps.images || resident_collision.storage ||
       resident_movers.storage || resident_memberships.storage || resident_membership_ready ||
       resident_group_runtime.items || resident_groups.storage || resident_triggers.storage ||
       resident_events.storage || resident_entities.storage ||
       resident_mover_objects || resident_controller_handles || door_mesh.vertices)
        return RF_RANGE;
    status=rf_scene_session_exit_status();if(status)return status;
    status=rf_xbox_settings_storage_idle_status();if(status)return status;
    status=player_menu_audio_idle_status();if(status)return status;
    status=rf_xbox_input_idle_status();if(status)return status;
    *present_error=0;
    status=rf_xbox_frontend_exit_status();if(status)return status;
    *present_error=1;
    /* EXIT GAME is an in-game reset (igr.c): dashboard launch page, then a
     * quick reboot; it does not return. */
    rf_xbox_igr_reset();
    return RF_IO;
}
/* One level/session transaction. Diagnostic profiles retain their existing
 * flags, bounded frame limits, post-run checks and terminal residency. */
static int player_campaign_run(const char *saved_level)
{
    rf_vpp archive={0};MM_STATISTICS memory={0};
    int result=RF_OK,live_mines_door_fixture=1;
    uint32_t cold_load=saved_level && saved_level[0];
    if(cold_load && (!tester_profile || !memchr(saved_level,0,64) || !rf_scene_quickload_pending()))return RF_RANGE;
    /* A cold menu must retire its PCM/archive owner as well as native audio.
     * No backend open may erase a failed menu or checked-close admission. */
    result=player_menu_audio_idle_status();if(result)return result;
    memory.Length=sizeof(memory);
    if (result == RF_OK) {
        char selection[128]={0},archive_path[80];int selected=0;
        FILE *selection_file=tester_profile?NULL:fopen("D:\\campaign-level.bin","rb");
        if(selection_file) {
            selected=1;
            if(fread(selection,1,sizeof(selection),selection_file)!=sizeof(selection) ||
               fgetc(selection_file)!=EOF || !memchr(selection,0,64) || !memchr(selection+64,0,64) ||
               !selection[64] || (strcmp(selection,"levels1.vpp") && strcmp(selection,"levels2.vpp") &&
               strcmp(selection,"levels3.vpp") && strcmp(selection,"levelsm.vpp") && strcmp(selection,"fragment-platform.vpp") && strcmp(selection,"scene-fixture.vpp")))result=RF_FORMAT;
            fclose(selection_file);
        }
        /* PS2 front end, Multiplayer: one player alone in the chosen map
         * (no bots or match rules yet). */
        if(tester_profile && !cold_load && player_mp_selection[64]){
            memcpy(selection,player_mp_selection,sizeof(selection));selected=1;
        }
        /* Harness: mp-match.bin (bots, kill limit, seconds) with a levelsm map. */
        if(!tester_profile && selected){
            FILE *mp=fopen("D:\\mp-match.bin","rb");uint32_t rules[3];
            if(mp){if(fread(rules,4,3,mp)==3){rf_scene_mp_bots=rules[0];rf_scene_mp_kill_limit=rules[1];rf_scene_mp_time_limit=rules[2];
                /* Optional: character class and skin, 32 bytes each. */
                char who[64];if(fread(who,1,64,mp)==64){memcpy(rf_scene_mp_player_class,who,31);rf_scene_mp_player_class[31]=0;
                    memcpy(rf_scene_mp_player_skin,who+32,31);rf_scene_mp_player_skin[31]=0;}}fclose(mp);}
            /* Two-player match: the second human's name, class and skin. */
            rf_scene_mp_players=1;mp=fopen("D:\\mp-second.bin","rb");
            if(mp){char second[96];if(fread(second,1,96,mp)==96){
                second[31]=second[63]=second[95]=0;strcpy(rf_scene_mp_second_name,second);strcpy(rf_scene_mp_second_class,second+32);
                strcpy(rf_scene_mp_second_skin,second+64);if(!rf_scene_mp_player_name[0])strcpy(rf_scene_mp_player_name,"Player 1");rf_scene_mp_players=2;}fclose(mp);}
        }
        player_ps2_damage_load();
        if(result==RF_OK && !cold_load) {
            snprintf(archive_path,sizeof(archive_path),"D:\\%s",selected?selection:"levels1.vpp");
            result = rf_vpp_open(&archive, archive_path);
        }
        if (result == RF_OK) {
            rf_level level;
            FILE *damage_file=fopen("D:\\campaign-damage.bin","rb");
            FILE *death_flag=fopen("D:\\campaign-death-animation.flag","rb");
            rf_scene_death_animation_test_enabled=death_flag!=NULL;if(death_flag)fclose(death_flag);
            FILE *regen_flag=fopen("D:\\campaign-lightmap-regen.flag","rb");
            rf_scene_lightmap_regeneration_test=regen_flag?(fgetc(regen_flag)=='2'?2u:1u):0u;if(regen_flag)fclose(regen_flag);
            FILE *loss_flag=fopen("D:\\campaign-glare-loss.flag","rb");
            FILE *volume_flag=fopen("D:\\campaign-volume-test.flag","rb");
            rf_scene_volume_test_enabled=volume_flag!=NULL;if(volume_flag)fclose(volume_flag);
            rf_scene_glare_loss_test_enabled=loss_flag!=NULL;if(loss_flag)fclose(loss_flag);
            FILE *pair_flag=fopen("D:\\campaign-actor-pairs.flag","rb");
            rf_scene_actor_pair_test_enabled=pair_flag!=NULL;if(pair_flag)fclose(pair_flag);
            rf_scene_npc_damage_test_uid=UINT32_MAX;
            if(damage_file) {
                if(fread(&rf_scene_npc_damage_test_uid,4,1,damage_file)!=1 || fgetc(damage_file)!=EOF) {
                    fclose(damage_file);rf_vpp_close(&archive);return RF_FORMAT;
                }
                fclose(damage_file);
            }
            FILE *climb_flag=fopen("D:\\campaign-climb.flag","rb");
            int staged_climb=climb_flag!=NULL;
            FILE *door_flag=fopen("D:\\campaign-door.flag","rb");
            int staged_door=door_flag!=NULL;if(door_flag)fclose(door_flag);
            FILE *lift_flag=fopen("D:\\campaign-lift.flag","rb");
            int staged_lift=lift_flag!=NULL;if(lift_flag)fclose(lift_flag);
            live_mines_door_fixture=!tester_profile && !staged_climb && !selected;
            int climb_mode=climb_flag && fgetc(climb_flag)=='2'?2:1;
            if(climb_flag)fclose(climb_flag);
            result = cold_load?rf_level_campaign_open(&level,&archive,"D:\\",saved_level):
                selected && staged_climb?RF_FORMAT:
                rf_level_open(&level, &archive, selected?selection+64:staged_climb?"L1S2.rfl":"L1S1.rfl");
            /* The first level opened also counts as a destination (harness). */
            if(result==RF_OK){const char *first=cold_load?saved_level:selected?selection+64:staged_climb?"L1S2.rfl":"L1S1.rfl";
             strncpy(rf_xbox_transition_target,first,sizeof(rf_xbox_transition_target)-1);}
            player_mp_level=selected && !strcmp(selection,"levelsm.vpp");
            if(result==RF_OK && player_mp_level)player_mp_paths(&level,selection+64);
            if(result==RF_OK && staged_climb) {
                result=rf_scene_stage_climb(&level,(uint32_t)climb_mode);
            }
            if(result==RF_OK && staged_lift)result=staged_door || staged_climb?RF_FORMAT:rf_scene_stage_lift(&level);
            if(result==RF_OK && staged_door)result=selected || staged_climb?RF_FORMAT:rf_scene_stage_door(&level);
            if(result==RF_OK) {
                FILE *force_file=fopen("D:\\campaign-force.bin","rb");
                if(force_file) {
                    uint32_t uid;
                    if(staged_door || staged_climb || staged_lift || fread(&uid,4,1,force_file)!=1 || fgetc(force_file)!=EOF)result=RF_FORMAT;
                    else result=rf_scene_stage_force(&level,uid);
                    fclose(force_file);
                }
            }
            if(result==RF_OK) {
                FILE *actor_file=fopen("D:\\campaign-actor.bin","rb");
                if(actor_file) {
                    uint32_t uid;FILE *force_file=fopen("D:\\campaign-force.bin","rb");
                    if(staged_door || staged_climb || staged_lift || force_file || fread(&uid,4,1,actor_file)!=1 || fgetc(actor_file)!=EOF)result=RF_FORMAT;
                    else result=rf_scene_stage_actor(&level,uid);
                    if(force_file)fclose(force_file);fclose(actor_file);
                }
            }
            if(result==RF_OK) {
                FILE *item_file=fopen("D:\\campaign-item.bin","rb");
                if(item_file) {
                    uint8_t raw[9];size_t size=fread(raw,1,sizeof(raw),item_file);uint32_t uid=0;float approach=0;
                    FILE *actor_file=fopen("D:\\campaign-actor.bin","rb"),*force_file=fopen("D:\\campaign-force.bin","rb");
                    if(size==4 || size==8){memcpy(&uid,raw,4);if(size==8)memcpy(&approach,raw+4,4);}
                    if(staged_door || staged_climb || staged_lift || actor_file || force_file ||
                       (size!=4 && size!=8) || !(approach>=0 && approach<=2.5f))result=RF_FORMAT;
                    else {
                        result=rf_scene_stage_item(&level,uid);
                        /* Optional process-local approach shortens the staged gap for items over a ledge. */
                        if(result==RF_OK)level.player_position[2]+=approach;
                    }
                    if(actor_file)fclose(actor_file);if(force_file)fclose(force_file);fclose(item_file);
                }
            }
            if(result==RF_OK) {
                FILE *exit_start=fopen("D:\\campaign-exit-start.bin","rb");
                if(exit_start){uint32_t uid;int invalid=fread(&uid,4,1,exit_start)!=1 || fgetc(exit_start)!=EOF;fclose(exit_start);
                    result=invalid?RF_FORMAT:rf_scene_stage_exit(&level,uid);}
            }
            if(result==RF_OK) {
                FILE *trigger_start=fopen("D:\\campaign-trigger-start.bin","rb");
                if(trigger_start){uint32_t uid;int invalid=fread(&uid,4,1,trigger_start)!=1 || fgetc(trigger_start)!=EOF;fclose(trigger_start);
                    rf_scene_defuse_fixed_seed=UINT32_C(0x5a17c0de);result=invalid || !uid?RF_FORMAT:rf_scene_stage_trigger(&level,uid);}
            }
campaign_load_section:
            rf_xbox_reload_ms[2]=GetTickCount();rf_xbox_load_stage=1;startup_trace(6,result);
            if (result == RF_OK) {
                const rf_level_section *geometry = rf_level_find(&level, 0x100);
                const rf_level_section *lightmaps = rf_level_find(&level, 0x1200);
                uint32_t i;
                rf_diagnostic[8] = level.version;
                rf_diagnostic[9] = level.section_count;
                rf_diagnostic[10] = level.entry.size;
                rf_diagnostic[11] = geometry ? geometry->size : 0;
                rf_diagnostic[12] = lightmaps ? lightmaps->size : 0;
                for (i = 0; i < 3; ++i) {
                    uint32_t bits;
                    memcpy(&bits, &level.player_position[i], sizeof(bits));
                    rf_diagnostic[13 + i] = bits;
                }
                OutputDebugStringA("RF_LEVEL_DIRECTORY_VALIDATED\n");
                rf_xbox_load_stage=2;
                result = rf_geometry_open(&resident_geometry, &level, 8u * 1024u * 1024u);rf_xbox_reload_ms[3]=GetTickCount();
                if (result == RF_OK) {
                    float vertex[3];
                    rf_diagnostic[16] = resident_geometry.textures;
                    rf_diagnostic[17] = resident_geometry.rooms;
                    rf_diagnostic[18] = resident_geometry.vertices;
                    rf_diagnostic[19] = resident_geometry.faces;
                    rf_diagnostic[20] = resident_geometry.corners;
                    rf_diagnostic[21] = resident_geometry.mappings;
                    rf_diagnostic[22] = resident_geometry.allocated_bytes;
                    if (NT_SUCCESS(MmQueryStatistics(&memory))) rf_diagnostic[23] = memory.AvailablePages;
                    rf_geometry_vertex(&resident_geometry, 0, vertex);
                    for (i = 0; i < 3; ++i) { uint32_t bits; memcpy(&bits, &vertex[i], 4); rf_diagnostic[24 + i] = bits; }
                    rf_geometry_vertex(&resident_geometry, resident_geometry.vertices - 1, vertex);
                    for (i = 0; i < 3; ++i) { uint32_t bits; memcpy(&bits, &vertex[i], 4); rf_diagnostic[27 + i] = bits; }
                    rf_diagnostic[30] = resident_geometry.bytes - resident_geometry.tail_offset - 4;
                    {
                        rf_preview_mesh mesh={0};uint32_t scene_mode=tester_profile;FILE *scene_flag;
                        rf_xbox_load_stage=3;result = collision_check(&level);rf_xbox_reload_ms[4]=GetTickCount();
                        rf_xbox_load_stage=4;
                        if(result == RF_OK) result = rf_lightmaps_open(&resident_lightmaps, &level, RF_CAMPAIGN_LIGHTMAP_BUDGET);
                        if (result == RF_OK) {
                            uint32_t mapping, image;
                            for (mapping = 0; mapping < resident_geometry.mappings && result == RF_OK; ++mapping)
                                result = rf_geometry_lightmap(&resident_geometry, mapping, resident_lightmaps.count, &image);
                            rf_diagnostic[43] = resident_lightmaps.count;
                        }
                        rf_xbox_load_stage=5;
                        scene_flag=fopen("D:\\scene-preview.flag","rb");
                        if(scene_flag){scene_mode=1;fclose(scene_flag);}
                        /* scene_preview owns its combined world/mover images
                         * and mesh. Loading the diagnostic copies first both
                         * wastes memory and bypasses its bounded fallback. */
                        if (result == RF_OK && !scene_mode) result = load_materials();
                        if(scene_mode)for(i=38;i<=41;i++)rf_diagnostic[i]=0;
                        if (NT_SUCCESS(MmQueryStatistics(&memory))) rf_diagnostic[42] = memory.AvailablePages;
                        rf_xbox_load_stage=6;
                        if (result == RF_OK && !scene_mode) result = rf_preview_build(&mesh, &resident_geometry, &level, 8u*1024u*1024u);
                        if (result == RF_OK) {
                            rf_xbox_load_stage=7;startup_trace(7,result);
                            rf_xbox_reload_ms[5]=GetTickCount();
                            if(scene_mode)result=scene_preview(&level,&mesh);
                            else {
                                FILE *model_flag=fopen("D:\\model-preview.flag","rb");
                                if(model_flag) {fclose(model_flag);result=model_preview();}
                                else result = rf_xbox_preview(&mesh, &resident_materials, &resident_lightmaps, &rf_diagnostic[32], &rf_diagnostic[44]);
                            }
                            rf_preview_close(&mesh);
                            if (NT_SUCCESS(MmQueryStatistics(&memory))) rf_diagnostic[47] = memory.AvailablePages;
                        }
                    }
                }
            }
            if(result==RF_OK && rf_scene_follow_level_exits && rf_scene_level_transition.pending &&
               (!campaign_frame_limit || replay_position()<campaign_frame_limit)) {
                rf_campaign_player_state state;rf_level_transition_request next=rf_scene_level_transition;float departing_position[3],departing_orientation[9];
                uint32_t reload=rf_scene_quickload_pending(),restart=rf_scene_restart_pending(),fresh=reload||restart;
                memset(rf_xbox_reload_ms,0,sizeof(rf_xbox_reload_ms));rf_xbox_reload_ms[0]=GetTickCount();
                memset(&state,0,sizeof(state));memset(departing_position,0,sizeof(departing_position));memset(departing_orientation,0,sizeof(departing_orientation));
                uint32_t step=1;
                {uint32_t h=2166136261u,k;for(k=0;k<sizeof(next.level)&&next.level[k];k++)h=(h^(unsigned char)next.level[k])*16777619u;rf_xbox_transition_failure[2]=h;}
                if(!fresh){result=rf_scene_campaign_player_get(&state);
                    if(result==RF_OK){step=2;result=rf_scene_campaign_pose_get(departing_position,departing_orientation);}}
                if(result==RF_OK) {
                    player_resident_close();
                    if(!fresh)rf_vpp_close(&archive);
                    ++rf_xbox_level_transitions[0];rf_xbox_level_transitions[1]=next.uid;rf_xbox_level_transitions[2]=campaign_total_frames;
                    if(NT_SUCCESS(MmQueryStatistics(&memory)))rf_xbox_level_transitions[3]=memory.AvailablePages;
                    {extern uint32_t rf_xbox_contiguous[4];uint32_t n=rf_xbox_level_transitions[0];
                     if(n<=RELOAD_MEMORY_ROWS){uint32_t *row=rf_xbox_reload_memory[n-1];row[0]=memory.AvailablePages;row[1]=rf_xbox_contiguous[0];row[2]=rf_xbox_contiguous[1]>>12;
                         row[3]=memory.VirtualMemoryBytesCommitted>>12;row[4]=memory.PoolPagesCommitted;row[5]=memory.CachePagesCommitted;row[6]=memory.StackPagesCommitted;row[7]=memory.ImagePagesCommitted;}}
                    step=3;
                    if(fresh){result=rf_level_open(&level,&archive,next.level);
                        if(result==RF_NOT_FOUND){rf_vpp_close(&archive);result=rf_level_campaign_open(&level,&archive,"D:\\",next.level);}
                        memset(&rf_scene_level_transition,0,sizeof(rf_scene_level_transition));}
                    else result=rf_level_campaign_open(&level,&archive,"D:\\",next.level);
                    rf_xbox_reload_ms[1]=GetTickCount();
                    if(result==RF_OK)memcpy(rf_xbox_transition_target,next.level,sizeof(rf_xbox_transition_target));
                    if(result==RF_OK && !fresh && next.uid!=campaign_forced_exit_uid) {
                        step=4;result=rf_level_transition_place(&next,&level,departing_position,departing_orientation);
                        if(result==RF_OK || result==RF_NOT_FOUND)rf_scene_vehicle_carry_place(&level,&next,departing_position,result==RF_OK);
                        if(result==RF_NOT_FOUND)result=RF_OK;
                    }
                    if(result==RF_OK && !fresh && campaign_return_place){step=5;result=rf_scene_stage_item(&level,campaign_return_item_uid);campaign_return_place=0;}
                    campaign_forced_exit_uid=0;
                    if(result==RF_OK){step=6;result=rf_scene_campaign_player_set(fresh?NULL:&state);}
                    if(result==RF_OK && restart)printf("LEVEL_RESTART %s %u\n",next.level,campaign_total_frames);
                    live_mines_door_fixture=0;
                    if(result==RF_OK)goto campaign_load_section;
                }
                if(result!=RF_OK){rf_xbox_transition_failure[0]=step;rf_xbox_transition_failure[1]=(uint32_t)result;}
            }
            rf_vpp_close(&archive);
        }
        if(result==RF_OK && !tester_profile)result=group_storage_check(); /* Level archive is closed; owned data remains resident. */
        if(result==RF_OK && live_mines_door_fixture)result=door_motion_check(); /* Two-key L1S1 fixture, not campaign simulation. */
        record_fp_control(4);
        rf_diagnostic[2] = result == RF_OK ? 5u : 0x80000100u | (uint32_t)(-result);
    }
    return result;
}
int main(void)
{
    rf_vpp archive;
    MM_STATISTICS memory = {0};
    int result;
    record_fp_control(1);
    rf_diagnostic[2] = 1;
    pacing_settings_load();
    video_mode_open();
    texture_pack_open();
    {FILE *profile=fopen("D:\\tester-profile.flag","rb");
     if(profile){char value[8];int valid=fread(value,1,8,profile)==8 &&
         !memcmp(value,"RFTEST1\n",8) && fgetc(profile)==EOF;fclose(profile);
         if(!valid){rf_diagnostic[2]=0x80000100u|(uint32_t)(-RF_FORMAT);
             debugPrint("Invalid tester launch profile.\n");for(;;)Sleep(1000);}
         tester_profile=1;}}
    {FILE *test=fopen("D:\\model-skin-test.bin","rb");if(test){fclose(test);rf_model_skin_fixture("D:\\model-skin-test.bin","D:\\",rf_model_skin_test);for(;;)Sleep(1000);}}
    {FILE *test=fopen("D:\\model-collision-test.bin","rb");if(test){fclose(test);rf_model_collision_fixture("D:\\model-collision-test.bin","D:\\",rf_model_collision_test);for(;;)Sleep(1000);}}
    {FILE *test=fopen("D:\\particle-view.flag","rb");if(test){fclose(test);rf_scene_particle_view_enabled=1;}}
    {FILE *test=fopen("D:\\campaign-particle-test.flag","rb");if(test){fclose(test);campaign_particle_test();for(;;)Sleep(1000);}}
    { FILE *test=fopen("D:\\particle-render-test.flag","rb");
      if(test){fclose(test);rf_xbox_particle_pixel_test();for(;;)Sleep(1000);} }

    memory.Length = sizeof(memory);
    /* No start-up text: the loading wheel turns until the first picture. Only
     * a start that cannot go on writes on the screen. */
    rf_xbox_boot_wheel_start();
    if (NT_SUCCESS(MmQueryStatistics(&memory))) {
        rf_diagnostic[3] = memory.TotalPhysicalPages;
        rf_diagnostic[4] = memory.AvailablePages;
        if(tester_profile && memory.TotalPhysicalPages!=16384){
            rf_diagnostic[2]=0x80000100u|(uint32_t)(-RF_RANGE);
            rf_xbox_boot_wheel_stop();debugPrint("Tester profile requires stock 64 MiB RAM.\n");for(;;)Sleep(1000);
        }
    }else if(tester_profile){
        rf_diagnostic[2]=0x80000100u|(uint32_t)(-RF_IO);
        rf_xbox_boot_wheel_stop();debugPrint("Unable to verify tester memory configuration.\n");for(;;)Sleep(1000);
    }
    OutputDebugStringA("RF_DIAGNOSTIC_BOOT\n");
    rf_ram_log_sample(1);
    record_fp_control(2);
    startup_trace(1,RF_OK);
    if(!tester_profile)particle_resource_check();
    startup_trace(2,RF_OK);
    record_fp_control(3);
    result = rf_vpp_open(&archive, "D:\\tables.vpp");
    if (result == RF_OK) {
        rf_diagnostic[5] = archive.count;
        rf_diagnostic[6] = archive.length;
        rf_diagnostic[7] = rf_filename_checksum("tables.vpp");
        OutputDebugStringA("RF_VPP_VALIDATED\n");
        rf_vpp_close(&archive);
        rf_diagnostic[2] = 2;
    } else {
        rf_xbox_boot_wheel_stop();debugPrint("tables.vpp unavailable or invalid: %d\n", result);
        OutputDebugStringA("RF_VPP_FAILED\n");
        rf_diagnostic[2] = 0x80000000u | (uint32_t)(-result);
    }
    startup_trace(3,result);
    if (result == RF_OK && !tester_profile) {
        uint32_t animation[8], i;
        result=rf_animation_check("D:\\meshes.vpp","D:\\motions.vpp",animation);
        for (i=0;i<8;++i) rf_diagnostic[48+i]=animation[i];
        if (result!=RF_OK) rf_diagnostic[2]=0x80000200u | (uint32_t)(-result);
    }
    startup_trace(4,result);
    if(result==RF_OK && tester_profile){
        uint32_t ended=0;
        /* Read once per normal tester boot, before any controller/session opens.
         * Diagnostic/replay launches do not acquire settings storage. */
        player_options_restore();
        /* 1b1000 stage 1: the THQ logo at start-up, before the menus. A
         * movie failure is reported but never keeps the game from starting. */
        /* Measurement only: D:\\moviebench.flag plays all three movies and
         * records each one's counters (rf_xbox_movie_bench). */
        {FILE *bench_flag=fopen("D:\\moviebench.flag","rb");
         if(bench_flag){fclose(bench_flag);
        {static const char *const bench[3]={"D:\\movies\\thqlogo.pss","D:\\movies\\intro.pss","D:\\movies\\ending.pss"};uint32_t b;
         for(b=0;b<3;b++){(void)player_movie(bench[b],2);memcpy(rf_xbox_movie_bench[b],rf_xbox_movie_diagnostic,sizeof(rf_xbox_movie_diagnostic));}
         rf_xbox_movie_bench[3][0]=1;}
         }else
        (void)player_movie("D:\\movies\\thqlogo.pss",0);
        }
        for(;;){
            char saved_level[64]={0};uint32_t dashboard_exit=0;
            /* A failed load/teardown stays visibly failed. Never relabel it as
             * an ordinary End Session or retry over partially owned resources. */
            if(!result)result=rf_scene_session_reset();
            {int menu=player_frontend(ended,result,saved_level,&dashboard_exit);if(menu){
                result=menu;rf_diagnostic[2]=0x80000100u|(uint32_t)(-result);
                debugPrint("Session front end unavailable: %d\n",result);break;}}
            if(dashboard_exit){
                uint32_t present_error=0;
                result=player_dashboard_exit(&present_error);
                rf_xbox_frontend_diagnostic[0]=4;rf_xbox_frontend_diagnostic[3]=(uint32_t)result;
                rf_diagnostic[2]=0x80000100u|(uint32_t)(-result);
                /* A failed/timeout GPU admission must not immediately retry
                 * its wait through the ordinary error-screen renderer. */
                if(present_error)(void)player_frontend_present(0,result,RF_SCENE_FRONTEND_EXIT,0,
                    rf_scene_session_get_difficulty(),RF_SCENE_FRONTEND_LOAD_READY,RF_OK);
                debugPrint("Dashboard exit stopped: %d\n",result);break;
            }
            /* 1ecc80/27d4c0: the intro before a New Game's first level. */
            if(player_intro_pending){player_intro_pending=0;(void)player_movie("D:\\movies\\intro.pss",4);}
            player_session_counters_reset();
            result=player_campaign_run(saved_level);
            rf_scene_set_input(NULL,NULL,0);player_input_close();
            rf_scene_set_audio(NULL,NULL);rf_xbox_audio_close();rf_scene_set_audio_events(NULL,NULL);
            player_resident_close();
            ended=1;++rf_xbox_frontend_diagnostic[2];
            rf_xbox_frontend_diagnostic[0]=result?4:3;
            rf_xbox_frontend_diagnostic[3]=(uint32_t)result;
            rf_xbox_frontend_diagnostic[4]=rf_xbox_available_memory_pages();
            printf("SESSION_RETURN status%d pages%u\n",result,rf_xbox_frontend_diagnostic[4]);
        }
    }else if(result==RF_OK){startup_trace(5,RF_OK);result=player_campaign_run(NULL);startup_trace(8,result);}
    rf_ram_log_sample(1);
    for (;;) Sleep(1000);
    return 0;
}
