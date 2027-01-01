/* Taking out, putting away and carrying the player's own weapon (scene_view_motion.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"view motion line %d: %s\n",__LINE__,#x);return 1;}}while(0)
/* One bone that rises by height over the clip's length and stays. */
static void clip(rf_player_weapon *w,uint32_t slot,float seconds,float height,uint32_t looping)
{
    static const int16_t whole[4]={0,0,0,16383};uint32_t h[20]={0x46564d56,8},i,offset=84,keys[2]={0,(uint32_t)(seconds*4800)};float weight=1;
    uint8_t *p=calloc(1,84+8+2*16+2*40);rf_motion_track track;
    h[4]=0;h[5]=keys[1];h[6]=1;h[9]=h[10]=looping?0:1;h[18]=h[19]=84+8+32+80;memcpy(p,h,80);memcpy(p+80,&offset,4);
    memcpy(p+84,&weight,4);p[88]=2;p[90]=2;
    for(i=0;i<2;i++) {
        float at[9]={0};uint32_t k;for(k=0;k<9;k+=3)at[k+1]=i?height:0;
        memcpy(p+92+i*16,keys+i,4);memcpy(p+96+i*16,whole,8);memcpy(p+124+i*40,keys+i,4);memcpy(p+128+i*40,at,36);
    }
    memcpy(w->clips[slot].header,h,80);w->clips[slot].entry.size=h[19];w->clips[slot].resident=p;w->payloads[slot]=p;
    if(rf_motion_file_track(w->clips+slot,0,&track))abort();
    w->resources[slot].comparison=track.envelope;w->resources[slot].looping=looping;
}
static rf_player_weapon *view(float draw,float holster)
{
    rf_player_weapon *w=calloc(1,sizeof(*w));w->bone_count=1;w->bones[0].parent=-1;w->bones[0].rotation[3]=1;w->fov=65;w->clip_count=3;
    w->stored[0][0]=w->stored[0][4]=w->stored[0][8]=1;
    clip(w,0,1,0,1);clip(w,1,.2f,.5f,0);clip(w,2,1,.5f,0);
    if(draw>0)clip(w,RF_PLAYER_WEAPON_DRAW,draw,.25f,0);if(holster>0)clip(w,RF_PLAYER_WEAPON_HOLSTER,holster,.25f,0);
    return w;
}
static scene_stream s;static uint32_t frame;
static int step(void){return scene_player_weapon_advance(&s,frame++);}
int main(void)
{
    const scene_view_motion_player *p=scene_view_motion;uint32_t i,n,seen;rf_player_weapon *a,*b;float low=9,high=-9;
    campaign_weapon_supply.names.count=4;for(i=0;i<4;i++)snprintf(campaign_weapon_supply.names.names[i],32,"%s",campaign_weapon_names[i]);
    campaign_pistol_id=0;campaign_rifle_id=1;campaign_riot_id=2;campaign_shotgun_id=3;for(i=0;i<4;i++)campaign_player_inventory.owned[i]=1;
    s.player_weapon[0]=a=view(.4f,.3f);s.player_weapon[3]=b=view(.5f,0);rf_scene_actor_landing[1]=1;scene_view_motion_reset();
    for(i=0;i<3;i++)s.particle_camera.view.basis[i*4]=1;
    /* Taken out at the start; nothing fires until it is up. */
    CHECK(scene_view_shown()==UINT32_MAX);CHECK(!step());CHECK(a->current==RF_PLAYER_WEAPON_DRAW && scene_view_shown()==0 && scene_view_changing(&s));
    for(n=1;n<60 && scene_view_changing(&s);n++)CHECK(!step());
    CHECK(n>=23 && n<=25 && !a->current && rf_scene_view_motion[1]==1);
    /* Another weapon: .3 s down, .15 s empty, .5 s up. Changing one's mind costs the rest of it. */
    campaign_equipped_slot=3;CHECK(scene_view_changing(&s));CHECK(!step());CHECK(scene_view_shown()==0 && a->current==RF_PLAYER_WEAPON_HOLSTER);
    for(n=1;scene_view_shown()==0 && n<60;n++)CHECK(!step());CHECK(n>=18 && n<=19 && scene_view_shown()==UINT32_MAX);
    for(n=1;scene_view_shown()==UINT32_MAX && n<60;n++)CHECK(!step());CHECK(n>=8 && n<=10 && scene_view_shown()==3 && b->current==RF_PLAYER_WEAPON_DRAW);
    for(n=1;scene_view_changing(&s) && n<60;n++)CHECK(!step());CHECK(n>=29 && n<=31);
    /* This one has no holster clip: only the empty time. */
    campaign_equipped_slot=0;CHECK(!step() && scene_view_shown()==UINT32_MAX);for(n=1;scene_view_shown()==UINT32_MAX && n<60;n++)CHECK(!step());CHECK(n>=8 && n<=10);
    while(scene_view_changing(&s))CHECK(!step());
    /* A shot plays at once over the state and returns to it. */
    ++rf_scene_combat[0];CHECK(!step() && a->current==1);for(n=1;a->current && n<60;n++)CHECK(!step());CHECK(n>=12 && n<=13);
    /* Running: the clip comes and goes every .4 s. Standing still: back to rest. */
    clip(a,RF_PLAYER_WEAPON_RUN,1,0,1);{rf_motion_file *run=a->clips+RF_PLAYER_WEAPON_RUN;uint8_t *bytes=(uint8_t*)run->resident;uint32_t k;float up=1;for(i=0;i<2;i++)for(k=0;k<9;k+=3)memcpy(bytes+128+i*40+k*4+4,&up,4);}
    player_input.move[2]=1;for(i=0,seen=0;i<120;i++){float y;CHECK(!step());y=a->pose[0][10];low=fminf(low,y);high=fmaxf(high,y);seen+=i>30 && y>.5f;}
    CHECK(low<.01f && high>.9f && seen>30 && seen<60 && !a->current);
    player_input.move[2]=0;for(i=0;i<30;i++)CHECK(!step());CHECK(fabsf(a->pose[0][10])<1e-4f);
    /* Jumping and landing move it, without holding anything up; not during a shot. */
    clip(a,RF_PLAYER_WEAPON_JUMP,.3f,.2f,0);++rf_scene_player_jump[2];CHECK(!step() && !a->current && a->action==RF_PLAYER_WEAPON_JUMP && rf_scene_view_motion[2]==1);
    for(i=0;i<20;i++)CHECK(!step());CHECK(!a->action);++rf_scene_player_landing_audio[3];CHECK(!step() && a->action==RF_PLAYER_WEAPON_JUMP);
    ++rf_scene_combat[0];CHECK(!step() && a->action==1);++rf_scene_player_jump[2];CHECK(!step() && a->action==1 && rf_scene_view_motion[2]==2);
    /* An empty weapon. */
    clip(a,RF_PLAYER_WEAPON_FIRE_FAIL,.2f,.1f,0);for(i=0;i<20;i++)CHECK(!step());++rf_scene_weapon_empty_audio[1];CHECK(!step() && a->current==RF_PLAYER_WEAPON_FIRE_FAIL);
    /* Left alone for 20 to 40 s it is fidgeted with; looking around starts that again. */
    clip(a,RF_PLAYER_WEAPON_IDLE_1+1,.5f,.1f,0);for(i=0;i<20;i++)CHECK(!step());
    for(n=0;n<2500 && a->action!=RF_PLAYER_WEAPON_IDLE_1+1;n++)CHECK(!step());CHECK(n>=1190 && n<=2410 && !a->current);
    for(i=0;i<40;i++)CHECK(!step());for(i=0;i<1100;i++)CHECK(!step());
    s.particle_camera.view.basis[6]=.02f;s.particle_camera.view.basis[8]=.9998f;CHECK(!step());CHECK(p->idle>=20);s.particle_camera.view.basis[6]=0;s.particle_camera.view.basis[8]=1;
    /* Put away by the button, and a weapon that is gone is not put away first. */
    while(a->action)CHECK(!step());
    scene_player_holster_set(1);CHECK(!step() && a->current==RF_PLAYER_WEAPON_HOLSTER);while(scene_view_shown()!=UINT32_MAX)CHECK(!step());
    for(i=0;i<12;i++)CHECK(!step());CHECK(!scene_view_changing(&s));scene_player_holster_set(0);CHECK(scene_view_changing(&s));while(scene_view_changing(&s))CHECK(!step());
    campaign_equipped_slot=3;campaign_player_inventory.owned[0]=0;CHECK(!step() && scene_view_shown()==UINT32_MAX);
    puts("SCENE_VIEW_MOTION PASS");return 0;
}
