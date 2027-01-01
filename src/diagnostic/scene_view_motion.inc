#ifndef RF_SCENE_VIEW_MOTION_INC
#define RF_SCENE_VIEW_MOTION_INC
/* How the player's own weapon is put away, taken out and carried:
 *   4a4d84, 4aa0b0  choosing another weapon plays "holster" on the one held;
 *   4aad4f  .15 s after that is over, or at once where there is none,
 *   4aaece  the other one is in hand and plays "draw" (4aa1a2). Until that is
 *           over nothing fires (4a4f40, 4a9dc0).
 *   4aada8, 4aadce  "jump" on leaving the ground and again on landing, unless
 *           a shot, a change or a mode is being played (4aad6c);
 *   4a52de  "fire_fail" with the sound of an empty weapon;
 *   4aab51  one of "idle_1" to "idle_3" after 20 to 40 s without moving,
 *           looking around or using the weapon (4ad980, 4aaac5);
 *   4103bb  "custom_start" of the riot shield at a hit it holds.
 * Port: what is chosen counts at once (ammunition shown, saves); only the
 * view and the trigger wait. A multiplayer change runs half as fast again
 * (4aac8f). Clips that are not authored or did not fit take no time. */
enum {SCENE_RAISE_STEADY,SCENE_RAISE_LOWER,SCENE_RAISE_GAP,SCENE_RAISE_DRAW};
typedef struct scene_view_motion_player {
    uint32_t phase,shown,frame,jumps,landings,empty,hit;float wait,idle,position[3],forward[3];
} scene_view_motion_player;
static scene_view_motion_player scene_view_motion[2]={{.shown=UINT32_MAX},{.shown=UINT32_MAX}};
/* holsters, draws, jumps, dry shots, idle moves, shield hits, held triggers */
uint32_t rf_scene_view_motion[7];
static uint32_t scene_view_wanted(const scene_stream *s)
{
    int32_t weapon=campaign_slot_weapon(campaign_equipped_slot);
    if(scene_player_weapon_holstered() || campaign_explicit_unarmed || weapon<0 || weapon>=64 || !campaign_player_inventory.owned[weapon])return UINT32_MAX;
    return s->player_weapon[campaign_view_slot()]?campaign_view_slot():UINT32_MAX;
}
/* The view model drawn now, or UINT32_MAX between two. */
static uint32_t scene_view_shown(void)
{const scene_view_motion_player *p=scene_view_motion+scene_pass_human();return p->phase==SCENE_RAISE_GAP?UINT32_MAX:p->shown;}
static uint32_t scene_view_changing(const scene_stream *s)
{
    const scene_view_motion_player *p=scene_view_motion+scene_pass_human();uint32_t wanted=scene_view_wanted(s);
    return p->phase!=SCENE_RAISE_STEADY || (p->frame && wanted!=UINT32_MAX && wanted!=p->shown);
}
static void scene_view_motion_rest(scene_view_motion_player *p) /* 4ad980 */
{uint32_t draw;rf_random_next(&scene_view_fx_random,&draw);p->idle=20+(float)draw/32767.f*20;}
/* 4103bb. */
static void scene_view_motion_hit(void){scene_view_motion[scene_pass_human()].hit=1;}
static void scene_view_motion_reset(void)
{uint32_t i;for(i=0;i<2;i++){memset(scene_view_motion+i,0,sizeof(scene_view_motion[i]));scene_view_motion[i].shown=UINT32_MAX;}memset(rf_scene_view_motion,0,sizeof(rf_scene_view_motion));}
static uint32_t scene_view_play(rf_player_weapon *w,uint32_t clip,int *request,uint32_t counter)
{if(!w->payloads[clip])return 0;*request=(int)clip;++rf_scene_view_motion[counter];return 1;}
/* One frame of a change. Returns 1 while another model or none is in hand;
 * *fresh: the wanted one has just come into it. */
static int scene_view_motion_change(scene_stream *s,uint32_t frame,uint32_t *busy,uint32_t *fresh)
{
    scene_view_motion_player *p=scene_view_motion+scene_pass_human();uint32_t wanted=scene_view_wanted(s);rf_player_weapon *w;int status,request=-1;
    const float dt=scene_step_seconds*(rf_scene_mp[0]?1.5f:1.f);
    *busy=0;*fresh=0;
    if(!frame || !p->frame){p->phase=SCENE_RAISE_GAP;p->wait=0;p->shown=UINT32_MAX;scene_view_motion_rest(p);}
    p->frame=frame+1;
    if((p->phase==SCENE_RAISE_STEADY || p->phase==SCENE_RAISE_DRAW) && wanted!=p->shown) {
        int32_t old=p->shown<SCENE_WEAPON_SLOTS?campaign_slot_weapon(p->shown==17?13:p->shown):-1;
        w=p->shown<SCENE_WEAPON_SLOTS?s->player_weapon[p->shown]:NULL;p->wait=p->shown==UINT32_MAX?0:.15f;p->phase=SCENE_RAISE_GAP;
        /* The machine pistol changes its magazine by an action of its own. */
        if((p->shown==13 || p->shown==17) && (wanted==13 || wanted==17)){p->phase=SCENE_RAISE_STEADY;p->shown=wanted;*fresh=2;}
        else if(!(p->shown==8 && wanted==9) /* 4a280c: forced */ && w && w->initialized && old>=0 && old<64 && campaign_player_inventory.owned[old] && scene_view_play(w,RF_PLAYER_WEAPON_HOLSTER,&request,0))p->phase=SCENE_RAISE_LOWER;
        scene_view_motion_rest(p);
    }
    if(p->phase==SCENE_RAISE_LOWER) {
        w=s->player_weapon[p->shown];
        status=w?rf_player_weapon_step(w,request,dt):RF_OK;if(status)return status;
        if(w && w->current==RF_PLAYER_WEAPON_HOLSTER){*busy=1;return RF_OK;}
        p->phase=SCENE_RAISE_GAP;
    }
    if(p->phase==SCENE_RAISE_GAP) {
        if(scene_view_fx_shattering())p->wait=.15f; /* 4ab7b8 */
        if((p->wait-=dt)>0){*busy=1;return RF_OK;}
        p->shown=wanted;p->phase=wanted==UINT32_MAX?SCENE_RAISE_STEADY:SCENE_RAISE_DRAW;*fresh=1;
    }
    return RF_OK;
}
/* What plays over the weapon in hand when the game asks for nothing else. */
static void scene_view_motion_actions(const scene_stream *s,rf_player_weapon *w,int *request)
{
    scene_view_motion_player *p=scene_view_motion+scene_pass_human();const rf_visibility_view *view=&s->particle_camera.view;
    uint32_t jumped=rf_scene_player_jump[2]!=p->jumps || rf_scene_player_landing_audio[3]!=p->landings,empty=rf_scene_weapon_empty_audio[1]!=p->empty,i,n=0;
    float moved=0,turned=0;uint8_t found[3];const float *at=scene_actor_body.state.position;
    p->jumps=rf_scene_player_jump[2];p->landings=rf_scene_player_landing_audio[3];p->empty=rf_scene_weapon_empty_audio[1];
    for(i=0;i<3;i++){float d=at[i]-p->position[i];moved+=d*d;turned+=view->basis[6+i]*p->forward[i];p->position[i]=at[i];p->forward[i]=view->basis[6+i];}
    p->idle-=scene_step_seconds;
    if(*request>=0 || w->current || w->loop>0 || moved>.05f*.05f || turned<.9999f || scene_scope.active)scene_view_motion_rest(p);
    if(*request>=0 || w->current==2){p->hit=0;return;}
    if(p->hit){p->hit=0;if(scene_view_play(w,RF_PLAYER_WEAPON_CUSTOM,request,5))return;}
    if(empty && scene_view_play(w,RF_PLAYER_WEAPON_FIRE_FAIL,request,3))return;
    if(jumped && !w->current && w->action!=RF_PLAYER_WEAPON_CUSTOM && scene_view_play(w,RF_PLAYER_WEAPON_JUMP,request,2))return;
    if(p->idle<=0) {
        uint32_t draw;
        for(i=0;i<3;i++)if(w->payloads[RF_PLAYER_WEAPON_IDLE_1+i])found[n++]=(uint8_t)(RF_PLAYER_WEAPON_IDLE_1+i);
        scene_view_motion_rest(p);if(!n)return;
        rf_random_next(&scene_view_fx_random,&draw);(void)scene_view_play(w,found[draw%n],request,4);
    }
}
static rf_player_weapon_motion scene_view_motion_walk(void)
{
    rf_player_weapon_motion m={0};
    m.running=rf_scene_actor_landing[1]==1 || campaign_crouched; /* 429ff0, 40a130 */
    memcpy(m.command,player_input.move,12);return m;
}
#endif
