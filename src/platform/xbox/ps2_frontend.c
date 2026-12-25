#include "ps2_frontend.h"
#include "rf/ps2_menu.h"
#include "rf/frontend_load.h"
#include "rf/effect.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <windows.h>

/* PS2-style screens drawn from the user's PS2 menu pack (port-owned).
 * Reconstructed from SLUS-20073 where the code was traced; the rest is laid
 * out with the PS2 art and marked "port layout":
 *  - main menu: six template slots 1e5e60 (positions, d-pad neighbours,
 *    slide direction), slot text tables 28f5e0/28f630 (string, x, y offset),
 *    draw 1e57a0/1e61c0 (template on/off by selection, standard.vf text),
 *    0.3 s slide-in 1e6830 / slide-out 1e6a80, title centred with fade 1e3a70,
 *    animated backdrop (150 frames, cross-faded) 1e2400;
 *  - options frame 1e25d0: blacktop (0,52), blackcorner (598,333), black body
 *    (0,98,626,235)+(0,333,598,24), red edge lines, stripstop (0,48),
 *    stripscorner (598,333), titlebar pieces (270,60)/(568,60);
 *  - colours 2a7b00/2a7c24 (rf/ps2_menu.h).
 *  - options rows, sliders and the button legend (see option_row);
 *  - popups 1ecxxx/1ed110 (see popup).
 * Port layout (not traced): the load list and the pause items in the two
 * empty PS2 slots. The bottom-row template mirroring is inferred from the art.
 * Coordinates are the PS2's 640x448 screen, scaled to the 640x480 HUD space. */
#define Y_SCALE (480.0f/448.0f)
#define NORMAL_MODE (RF_PARTICLE_NORMAL_MODE&~(31u<<20))
#define SOLID_MODE 0x18000u
#define SLIDE_MS 300u
#define CENTER 0x8000
#define RESTART_LABEL 0xffffu /* port label; strings.tbl has none */
/* Port label in place of MULTIPLAYER (string 47): with two-player split
 * screen shelved (docs/SPLIT-SCREEN-2P.md), the entry is Player vs. Bots. */
#define BOT_MATCH_LABEL 0xfffeu
/* Port label in place of EXTRAS (string 44): its items (credits, trailer)
 * are out of scope, so the slot leaves the game (with the quit question). */
#define EXIT_GAME_LABEL 0xfffdu

static rf_ps2_menu *ps2;
static uint32_t ps2_refs,ps2_frontend,ps2_checked,ps2_present;
static uint32_t slide_start,slide_out,last_draw;

/* 1e5e60: x, y, mirror (port: bit0 x, bit1 y), slide direction (+2c),
 * neighbours left/right/up/down (+1c..+28). */
static const struct {int16_t x,y;uint8_t mirror;int8_t dir;uint8_t next[4];} slots[RF_XBOX_PS2_SLOTS]={
    {0,0,0,1,{5,1,3,3}},{161,0,0,0,{0,2,4,4}},{417,0,1,-1,{1,3,5,5}},
    {0,362,2,-1,{2,4,0,0}},{160,362,2,0,{3,5,1,1}},{417,362,3,1,{4,0,2,2}}};
/* 28f5e0 front end: string id, text x, text y. */
static const struct {uint16_t id;uint8_t x,y;} main_text[RF_XBOX_PS2_SLOTS]={
    {42,20,25},{BOT_MATCH_LABEL,0,25},{21,58,25},{48,29,46},{43,116,46},{EXIT_GAME_LABEL,0,46}};
/* 28f630 in game: SAVE GAME, -, LOAD GAME, OPTIONS, -, QUIT. The empty
 * slots carry the port's MESSAGES and restart (centred, port layout). */
static const struct {uint16_t id;uint8_t x,y;uint8_t item;} pause_text[RF_XBOX_PS2_SLOTS]={
    {22,20,25,RF_SCENE_SESSION_SAVE},{210,0,25,RF_SCENE_SESSION_HISTORY},{21,63,25,RF_SCENE_SESSION_LOAD},
    {43,29,46,RF_SCENE_SESSION_OPTIONS},{RESTART_LABEL,0,46,RF_SCENE_SESSION_RESTART},{46,97,46,RF_SCENE_SESSION_EXIT}};

uint32_t rf_xbox_ps2_slot_neighbor(uint32_t slot,uint32_t direction)
{return slot<RF_XBOX_PS2_SLOTS && direction<4?slots[slot].next[direction]:0;}
uint32_t rf_xbox_ps2_pause_item(uint32_t slot)
{return slot<RF_XBOX_PS2_SLOTS?pause_text[slot].item:RF_SCENE_SESSION_RESUME;}
uint32_t rf_xbox_ps2_pause_slot(uint32_t item)
{
    uint32_t i;
    for(i=0;i<RF_XBOX_PS2_SLOTS;i++)if(pause_text[i].item==item)return i;
    return 0;
}

/* ---- multiplayer lists ---- */
/* ps2_multi.tbl #Characters: screen name, picture, $EntityType, $SkinName. */
static const struct {const char *name,*picture,*entity,*skin;} characters[13]={
    {"Miner Parker","multichar01.tga","miner2","parker"},{"Envirosuit Parker","multichar03.tga","miner1","parker"},
    {"Scientist Parker","multichar12.tga","parker_sci","default"},{"Exec Parker","multichar13.tga","parker_suit","default"},
    {"Miner","multichar02.tga","miner2","default"},{"Envirosuit Miner","multichar04.tga","miner1","d"},
    {"Ultor Guard 1","multichar05.tga","guard1","default"},{"Ultor Guard 2","multichar06.tga","guard1","c"},
    {"Envirosuit Guard 1","multichar08.tga","env_guard","default"},{"Envirosuit Guard 2","multichar09.tga","env_guard","b"},
    {"Elite Guard 1","multichar07.tga","elite","default"},{"Elite Guard 2","multichar10.tga","elite","e"},
    {"Riot Guard 1","multichar11.tga","riot_guard","default"}};
const char *rf_xbox_ps2_multi_character(uint32_t value,const char **skin)
{if(skin)*skin=characters[value%13].skin;return characters[value%13].entity;}
/* The PS2 arenas (ps2_multi.tbl) that are PC multiplayer maps with authored
 * bot data (docs/MP-BOTS-PS2.md): PS2 screen name, picture and the PC map the
 * Xbox loads (the menu pack carries each arena's bot paths and bots). */
static const struct {const char *name,*picture,*level;} environments[]={
    {"The Lobby","multienv_m_ps201.tga","dm01.rfl"},
    {"Installation XJ5","multienv01.tga","dm02.rfl"},
    {"Waste Disposal Plant","multienv02.tga","dm03.rfl"},
    {"The Badlands","multienv03.tga","dm04.rfl"},
    {"Hangar 18","multienv04.tga","dm05.rfl"},
    {"Waterlogged","multienv_m_ps207.tga","dm06.rfl"},
    {"Mine Warfare","multienv07.tga","dm07.rfl"},
    {"Warlords","multienv_m_ps210.tga","ctf02.rfl"}};
#define ENVIRONMENT_COUNT (sizeof(environments)/sizeof(environments[0]))
/* MP OPTIONS lists (2a8ca0): strings 290ec0/290f00/290f40/290fa0 and
 * values 290ee0/290f20/290f70/290fc0 (minutes). */
static const uint16_t bot_ids[7]={78,79,80,81,82,83,84};
static const uint16_t skill_ids[5]={78,85,86,87,88};
static const uint16_t kill_ids[11]={89,83,395,90,396,91,397,398,399,400,92};
static const uint16_t time_ids[7]={93,94,401,95,402,96,97};
static const uint8_t skill_values[5]={0,0,1,2,3};
static const uint8_t kill_values[11]={0,5,10,15,20,25,30,35,40,45,50};
static const uint8_t time_values[7]={1,5,10,15,20,25,30};
/* The environment's description (wrapped at 200 pixels by 211cc0 when
 * 26b0e0 reads it) and $Num bots, read from the pack's ps2_multi.tbl. */
static uint32_t width_of(uint32_t font,const char *text);
static char env_description[512];static uint32_t env_loaded=UINT32_MAX,env_bots;
static void env_wrap(char *t)
{
    char *line=t,*space=NULL,*p;
    for(p=t;*p;p++){
        char c=*p,saved;
        if(c=='\n'){line=p+1;space=NULL;continue;}
        if(c==' ')space=p;
        saved=p[1];p[1]=0;
        if(width_of(RF_PS2_FONT_STANDARD,line)>=200u && space){*space='\n';line=space+1;space=NULL;}
        p[1]=saved;
    }
}
static void env_load(uint32_t environment)
{
    environment%=ENVIRONMENT_COUNT;
    if(!ps2 || env_loaded==environment)return;
    if(rf_ps2_menu_multi_environment(ps2,environments[environment].picture,env_description,sizeof(env_description),&env_bots)){
        env_description[0]=0;env_bots=6;
    }
    env_wrap(env_description);env_loaded=environment;
}
uint32_t rf_xbox_ps2_multi_count(const rf_xbox_ps2_multi *m,uint32_t row)
{
    switch(row){
    case RF_XBOX_PS2_MP_CHARACTER:return 13;
    case RF_XBOX_PS2_MP_ENVIRONMENT:return ENVIRONMENT_COUNT;
    case RF_XBOX_PS2_MP_BOTS:
        env_load(m?m->values[RF_XBOX_PS2_MP_ENVIRONMENT]:0);
        return env_bots+1>7?7:env_bots+1;
    case RF_XBOX_PS2_MP_SKILL:return 5;
    case RF_XBOX_PS2_MP_KILLS:return 11;
    case RF_XBOX_PS2_MP_TIME:return 7;
    default:return 1;
    }
}
void rf_xbox_ps2_multi_indices(rf_xbox_ps2_multi *m,uint32_t bots,uint32_t skill,uint32_t kills,uint32_t minutes)
{
    uint32_t i;
    m->values[RF_XBOX_PS2_MP_BOTS]=bots<7?bots:0;
    /* 1ec310: no bots forces skill 0 ("<no bots>"). */
    m->values[RF_XBOX_PS2_MP_SKILL]=0;if(bots)for(i=0;i<5;i++)if(skill_values[i]==skill){m->values[RF_XBOX_PS2_MP_SKILL]=i;break;}
    m->values[RF_XBOX_PS2_MP_KILLS]=0;for(i=0;i<11;i++)if(kill_values[i]==kills){m->values[RF_XBOX_PS2_MP_KILLS]=i;break;}
    m->values[RF_XBOX_PS2_MP_TIME]=0;for(i=0;i<7;i++)if(time_values[i]==minutes){m->values[RF_XBOX_PS2_MP_TIME]=i;break;}
}
uint32_t rf_xbox_ps2_multi_skill(const rf_xbox_ps2_multi *m){return skill_values[m->values[RF_XBOX_PS2_MP_SKILL]%5];}
const char *rf_xbox_ps2_multi_level(uint32_t environment)
{return environments[environment%ENVIRONMENT_COUNT].level;}
void rf_xbox_ps2_multi_rules(const rf_xbox_ps2_multi *m,uint32_t *bots,uint32_t *kills,uint32_t *seconds)
{
    /* 1ecbc0 passes the listed values to 1ddaa0. */
    *bots=m->values[RF_XBOX_PS2_MP_BOTS]%7;
    *kills=kill_values[m->values[RF_XBOX_PS2_MP_KILLS]%11];
    *seconds=time_values[m->values[RF_XBOX_PS2_MP_TIME]%7]*60u;
}

/* ---- owner ---- */
int rf_xbox_ps2_available(void)
{
    if(!ps2_checked){
        DWORD a=GetFileAttributesA("D:\\ps2menu.vpp");
        ps2_present=a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_DIRECTORY);ps2_checked=1;
    }
    return (int)ps2_present;
}
int rf_xbox_ps2_open(uint32_t frontend)
{
    int status;
    if(ps2){++ps2_refs;return RF_OK;}
    status=rf_ps2_menu_open(&ps2,"D:\\ps2menu.vpp",
        frontend?RF_PS2_MENU_FRONTEND|RF_PS2_MENU_BACKDROP:0,frontend?14u*1024u*1024u:3u*1024u*1024u);
    if(status)return status;
    ps2_refs=1;ps2_frontend=frontend;slide_start=GetTickCount();slide_out=0;return RF_OK;
}
int rf_xbox_ps2_close(void)
{
    if(!ps2)return RF_OK;
    if(--ps2_refs)return RF_OK;
    rf_ps2_menu_close(ps2);ps2=NULL;return RF_OK;
}
int rf_xbox_ps2_active(void){return ps2!=NULL;}
uint32_t rf_xbox_ps2_resident_bytes(void){return rf_ps2_menu_resident_bytes(ps2);}
void rf_xbox_ps2_main_enter(void){slide_start=GetTickCount();slide_out=0;}
void rf_xbox_ps2_begin_departure(void){slide_start=GetTickCount();slide_out=1;}
int rf_xbox_ps2_departure_done(void){return !slide_out || GetTickCount()-slide_start>=SLIDE_MS;}
int rf_xbox_ps2_redraw_due(void)
{
    /* The backdrop animates at 30 pictures a second; in game, redraw only
     * while the buttons slide (plus one picture to land them). */
    if(!ps2)return 0;
    if(!ps2_frontend && last_draw-slide_start>SLIDE_MS+33u)return 0;
    return GetTickCount()-last_draw>=33;
}

/* ---- drawing primitives ---- */
static int quad(rf_scene_particle_sink sink,void *context,const rf_hud_sprite *s,
    float x,float y,float w,float h,uint32_t argb,uint32_t mirror)
{
    rf_particle_draw_vertex v[4];uint32_t i;
    memset(v,0,sizeof(v));
    for(i=0;i<4;i++){
        uint32_t right=i==1||i==2,bottom=i>=2,u=right^(mirror&1),t=bottom^((mirror>>1)&1);
        v[i].screen[0]=x+(right?w:0);v[i].screen[1]=(y+(bottom?h:0))*Y_SCALE;
        v[i].reciprocal_w=1;v[i].argb=argb;
        if(s){v[i].uv[0]=s->uv[u?2:0];v[i].uv[1]=s->uv[t?3:1];}
    }
    return sink(context,v,4,s?s->image:NULL,s?NORMAL_MODE:SOLID_MODE);
}
static int picture(rf_scene_particle_sink sink,void *context,uint32_t id,float x,float y,uint32_t argb,uint32_t mirror)
{
    rf_hud_sprite s;int status=rf_ps2_menu_picture(ps2,id,&s);
    if(status==RF_NOT_FOUND)return RF_OK;if(status)return status;
    return quad(sink,context,&s,x,y,(float)s.width,(float)s.height,argb,mirror);
}
static int rect(rf_scene_particle_sink sink,void *context,float x,float y,float w,float h,uint32_t argb)
{return quad(sink,context,NULL,x,y,w,h,argb,0);}
static uint32_t width_of(uint32_t font,const char *text)
{uint32_t w=0;if(rf_ps2_menu_text_width(ps2,font,text,&w))w=0;return w;}
/* 211280: x CENTER centres on the 640-wide screen; '\n' starts a new line. */
static int text(rf_scene_particle_sink sink,void *context,uint32_t font,int32_t x,float y,const char *string,uint32_t argb)
{
    float cx,height=(float)rf_ps2_menu_font_height(ps2,font);
    const char *line=string;int status;
    while(line){
        const char *end=strchr(line,'\n');char buffer[160];size_t n=end?(size_t)(end-line):strlen(line);
        if(n>=sizeof(buffer))n=sizeof(buffer)-1;memcpy(buffer,line,n);buffer[n]=0;
        cx=x==CENTER?(640.0f-(float)width_of(font,buffer))*.5f:(float)x;
        for(size_t i=0;buffer[i];i++){
            rf_hud_glyph g;
            status=rf_ps2_menu_glyph(ps2,font,(unsigned char)buffer[i],&g);if(status)return status;
            if(g.sprite.width){status=quad(sink,context,&g.sprite,cx,y,(float)g.sprite.width,(float)g.sprite.height,argb,0);if(status)return status;}
            cx+=(float)(g.advance+rf_ps2_menu_kern(ps2,font,(unsigned char)buffer[i],(unsigned char)buffer[i+1]));
        }
        y+=height;line=end?end+1:NULL;
    }
    return RF_OK;
}
static const char *str(uint32_t id){return rf_ps2_menu_string(ps2,id);}

/* 1e2400: two neighbouring backdrop frames cross-faded at 30 per second. */
static int backdrop(rf_scene_particle_sink sink,void *context,uint32_t dim)
{
    uint32_t count=rf_ps2_menu_backdrop_count(ps2),now=GetTickCount(),frame,alpha;int status;
    rf_hud_sprite s={0};
    if(!count)return rect(sink,context,0,0,640,448,0xff000000u);
    frame=now/33u;alpha=(now%33u)*255u/33u;
    s.uv[2]=s.uv[3]=1;s.width=640;s.height=448;
    s.image=rf_ps2_menu_backdrop(ps2,frame);
    status=quad(sink,context,&s,0,0,640,448,0xff000000u|dim,0);if(status)return status;
    s.image=rf_ps2_menu_backdrop(ps2,frame+1);
    return quad(sink,context,&s,0,0,640,448,(alpha<<24)|dim,0);
}
/* Main-menu style frame of six slots; text and items per table. */
static int slot_frame(rf_scene_particle_sink sink,void *context,uint32_t selection,
    const uint16_t *ids,const uint8_t (*offsets)[2],const uint32_t *enabled)
{
    uint32_t now=GetTickCount(),i,elapsed=now-slide_start;
    float t=elapsed>=SLIDE_MS?1.0f:(float)elapsed/SLIDE_MS;int status;
    /* 1e6830 eases the slide-in (1f4bb0); 1e6a80 slides out linearly. */
    float settle=slide_out?1.0f-t:sinf(t*1.5707964f);
    for(i=0;i<RF_XBOX_PS2_SLOTS;i++){
        uint32_t middle=i==1||i==4,on=i==selection,top=i<3;
        uint32_t id=middle?(on?RF_PS2_MIDDLE_ON:RF_PS2_MIDDLE_OFF):(on?RF_PS2_CORNER_ON:RF_PS2_CORNER_OFF);
        rf_hud_sprite s;float x,y,off;
        if(!ids[i])continue;
        status=rf_ps2_menu_picture(ps2,id,&s);if(status)return status;
        off=(float)s.height-(float)s.height*settle;
        if(slide_out && i==selection)off=0;
        x=slots[i].x+(top?-off:off)*slots[i].dir;y=slots[i].y+(top?-off:off);
        status=quad(sink,context,&s,x,y,(float)s.width,(float)s.height,0xffffffffu,slots[i].mirror);if(status)return status;
        {
            const char *label=ids[i]==RESTART_LABEL?"RESTART":ids[i]==BOT_MATCH_LABEL?"BOT MATCH":ids[i]==EXIT_GAME_LABEL?"EXIT GAME":str(ids[i]);int32_t tx=offsets[i][0];
            if(!tx)tx=(int32_t)((s.width-width_of(RF_PS2_FONT_STANDARD,label))/2);
            status=text(sink,context,RF_PS2_FONT_STANDARD,(int32_t)x+tx,y+offsets[i][1],label,
                enabled && !enabled[i]?RF_PS2_COLOR_DISABLED:on?RF_PS2_COLOR_SELECTED:RF_PS2_COLOR_TEXT);
            if(status)return status;
        }
    }
    return RF_OK;
}
static int popup(rf_scene_particle_sink sink,void *context,const char *title,const char *const *items,
    uint32_t count,uint32_t selection,const uint32_t *enabled,const char *note)
{
    rf_hud_sprite s;float x,y;uint32_t i;int status;
    status=rf_ps2_menu_picture(ps2,RF_PS2_POPUP,&s);if(status)return status;
    /* PS2 1ecxxx/1ed110: popup_strips drawn once, unmirrored, at (149,129)
     * (its single title tab is authentic); title in text colour 2ac5c8,
     * centred on x 244 at y 140 (the tab); item rows 18 apart, centred on
     * y 201 (0xc9 - count*9). */
    x=149;y=129;(void)s;
    status=quad(sink,context,&s,x,y,(float)s.width,(float)s.height,0xffffffffu,0);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,(int32_t)(244-width_of(RF_PS2_FONT_STANDARD,title)/2),
        140,title,RF_PS2_COLOR_TEXT);if(status)return status;
    for(i=0;i<count;i++){
        float row=201.0f-(float)count*9.0f;
        if(row<167)row=167; /* keep clear of the tab's lower edge */
        status=text(sink,context,RF_PS2_FONT_STANDARD,CENTER,row+i*18,items[i],
            enabled && !enabled[i]?RF_PS2_COLOR_DISABLED:i==selection?RF_PS2_COLOR_SELECTED:RF_PS2_COLOR_TEXT);
        if(status)return status;
    }
    if(note){status=text(sink,context,RF_PS2_FONT_STANDARD,CENTER,y+s.height+8,note,RF_PS2_COLOR_TEXT);if(status)return status;}
    return RF_OK;
}
/* 1e25d0 options frame with the page title. */
static int options_frame(rf_scene_particle_sink sink,void *context,const char *title)
{
    static const uint32_t edge[5]={0x6e3c3c,0x5a2222,0x410000,0x350000,0x1e0000};
    static const uint32_t floor_lines[6]={0x453939,0x8c6464,0x551b1b,0x410000,0x2f0000,0x100000};
    uint32_t i;int status;
    status=picture(sink,context,RF_PS2_OPTIONS_BLACKTOP,0,52,0xc8ffffffu,0);if(status)return status;
    status=picture(sink,context,RF_PS2_OPTIONS_BLACKCORNER,598,333,0xc8ffffffu,0);if(status)return status;
    status=rect(sink,context,0,98,626,235,0xc8000000u);if(status)return status;
    status=rect(sink,context,0,333,598,24,0xc8000000u);if(status)return status;
    for(i=0;i<5;i++){status=rect(sink,context,624.0f+i+(i>=3),99,i==2?2.0f:1.0f,234,0xff000000u|edge[i]);if(status)return status;}
    for(i=0;i<6;i++){status=rect(sink,context,0,355.0f+i,598,1,0xff000000u|floor_lines[i]);if(status)return status;}
    status=picture(sink,context,RF_PS2_OPTIONS_STRIPSTOP,0,48,0xffffffffu,0);if(status)return status;
    status=picture(sink,context,RF_PS2_OPTIONS_STRIPSCORNER,598,333,0xffffffffu,0);if(status)return status;
    status=picture(sink,context,RF_PS2_OPTIONS_TITLEBAR1,270,60,0xffffffffu,0);if(status)return status;
    status=picture(sink,context,RF_PS2_OPTIONS_TITLEBAR2,568,60,0xffffffffu,0);if(status)return status;
    /* Every options page (1e9xxx..1f2xxx) draws its title in title.vf at
     * (287,58) in colour 2ac5d0 (230,230,230). */
    return text(sink,context,RF_PS2_FONT_TITLE,287,58,title,0xffe6e6e6u);
}
/* Options rows, traced from the PS2 item classes (vtables 2ab600..2ab630,
 * built at 2a7c00..2a87b4): an item holds x, y, width and flags; flag 1
 * right-aligns the label on x, flag 2 centres it, otherwise it starts at x.
 * Draw 1e32b0 (toggle), 1e2ee0 (slider), 1e3850 (button): when selected the
 * marker 0xab (29dbc8) at (label-14, y-1) in 2ac5cc; label and value in
 * 2ac5c8 (2ac5c4 when disabled); a toggle's value at x+width. GAME SETTINGS
 * and AUDIO / VIDEO rows use x 322, width 36, 20 apart (y 132.., 164..).
 * Port: our pages list their own rows from y 132; rows without a value are
 * buttons centred on 322 (flag 2, as the MP START GAME button). */
#define ROW_X 322
#define ROW_VALUE_X (ROW_X+36)
static float row_y(uint32_t row){return 132.0f+row*20.0f;}
static int option_row(rf_scene_particle_sink sink,void *context,uint32_t row,const char *label,
    const char *value,uint32_t selected)
{
    float y=row_y(row);int status;uint32_t w=width_of(RF_PS2_FONT_STANDARD,label);
    int32_t x=value?ROW_X-(int32_t)w:ROW_X-(int32_t)(w/2);
    if(selected){status=text(sink,context,RF_PS2_FONT_STANDARD,x-14,y-1,"\xab",RF_PS2_COLOR_SELECTED);if(status)return status;}
    status=text(sink,context,RF_PS2_FONT_STANDARD,x,y,label,RF_PS2_COLOR_TEXT);if(status)return status;
    if(value && *value){status=text(sink,context,RF_PS2_FONT_STANDARD,ROW_VALUE_X,y,value,RF_PS2_COLOR_TEXT);if(status)return status;}
    return RF_OK;
}
/* 1e2ee0: the arrows 0xac (29dbd0) at x+width and 0xab at x+width+130, in
 * 2ac5cc when selected; the rail (-7cc4) at x+width+15 centred on the
 * text height; the knob (-7cc0) along the rail by (value-lo)/(hi-lo) over
 * the rail width less 5 (1e3070), also centred. No number is printed. */
static int slider_row(rf_scene_particle_sink sink,void *context,uint32_t row,const char *label,
    uint32_t value,uint32_t lo,uint32_t hi,uint32_t selected)
{
    float y=row_y(row),h=(float)rf_ps2_menu_font_height(ps2,RF_PS2_FONT_STANDARD),t;
    uint32_t arrow=selected?RF_PS2_COLOR_SELECTED:RF_PS2_COLOR_TEXT;
    rf_hud_sprite rail,knob;int status;
    status=option_row(sink,context,row,label,"",selected);if(status)return status;
    t=hi>lo?(float)((value<lo?lo:value>hi?hi:value)-lo)/(float)(hi-lo):0.0f;
    status=rf_ps2_menu_picture(ps2,RF_PS2_SLIDER_RAIL,&rail);
    if(status==RF_OK){
        status=quad(sink,context,&rail,ROW_VALUE_X+15,y+(h-(float)rail.height)*.5f,(float)rail.width,(float)rail.height,0xffffffffu,0);if(status)return status;
        status=rf_ps2_menu_picture(ps2,RF_PS2_SLIDER_CONTROL,&knob);
        if(status==RF_OK){
            float travel=(float)rail.width-5.0f;
            status=quad(sink,context,&knob,ROW_VALUE_X+15+t*(travel>0?travel:0),y+(h-(float)knob.height)*.5f,(float)knob.width,(float)knob.height,0xffffffffu,0);if(status)return status;
        }else if(status!=RF_NOT_FOUND)return status;
    }else if(status!=RF_NOT_FOUND)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,ROW_VALUE_X,y,"\xac",arrow);if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,ROW_VALUE_X+130,y,"\xab",arrow);
}
/* Button legend of the options pages (1e8b10, 1e91a0, 1e9a00): the cross
 * 0xad at (163,377) with "Modify" (144) at (189,379); "Done" (140) at
 * (407,379) with the triangle 0xaf at (481,377); all 2ac5c8. Port: the Xbox
 * A and B buttons in place of the PS2 glyphs. */
static int legend(rf_scene_particle_sink sink,void *context)
{
    int status=text(sink,context,RF_PS2_FONT_STANDARD,163,377,"A",RF_PS2_COLOR_TEXT);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,189,379,str(144),RF_PS2_COLOR_TEXT);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,407,379,str(140),RF_PS2_COLOR_TEXT);if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,481,377,"B",RF_PS2_COLOR_TEXT);
}
/* Port: status lines centred above the legend, inside the options body. */
static int footer(rf_scene_particle_sink sink,void *context,const char *hint)
{return text(sink,context,RF_PS2_FONT_STANDARD,CENTER,312,hint,RF_PS2_COLOR_TEXT);}
/* 1e3a70 prints its two prompt lines centred at y 320 and 338. */
static int disconnected(rf_scene_particle_sink sink,void *context)
{
    int status=text(sink,context,RF_PS2_FONT_STANDARD,CENTER,320,str(204),RF_PS2_COLOR_HIGHLIGHT);
    if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,CENTER,338,"Connect a controller.",RF_PS2_COLOR_TEXT);
}
static void drawn(void){last_draw=GetTickCount();}

/* ---- screens ---- */
int rf_xbox_ps2_draw_frontend(rf_scene_particle_sink sink,void *context,uint32_t flags,int session_status,
    uint32_t page,uint32_t selection,uint32_t difficulty,uint32_t load_outcome,int load_status)
{
    static const uint16_t ids[RF_XBOX_PS2_SLOTS]={42,BOT_MATCH_LABEL,21,48,43,EXIT_GAME_LABEL};
    static const uint32_t enabled[RF_XBOX_PS2_SLOTS]={1,1,1,1,1,1}; /* TRAINING: the PC training levels */
    uint8_t offsets[RF_XBOX_PS2_SLOTS][2];uint32_t i,title_alpha;int status;
    (void)load_status;
    if(!ps2 || !sink)return RF_RANGE;
    drawn();
    status=backdrop(sink,context,0xffffffu);if(status)return status;
    if(session_status){
        char message[64];snprintf(message,sizeof(message),"Error %d - reboot required.",session_status);
        status=text(sink,context,RF_PS2_FONT_STANDARD,CENTER,200,str(6),RF_PS2_COLOR_HIGHLIGHT);if(status)return status;
        return text(sink,context,RF_PS2_FONT_STANDARD,CENTER,222,message,RF_PS2_COLOR_TEXT);
    }
    for(i=0;i<RF_XBOX_PS2_SLOTS;i++){offsets[i][0]=main_text[i].x;offsets[i][1]=main_text[i].y;}
    /* 1e3a70: the title fades in over the backdrop, centred. */
    title_alpha=GetTickCount()-slide_start>=1000u?255u:(GetTickCount()-slide_start)*255u/1000u;
    status=picture(sink,context,RF_PS2_TITLE,16,200,(title_alpha<<24)|0xffffffu,0);if(status)return status;
    status=slot_frame(sink,context,page==RF_SCENE_FRONTEND_MAIN?selection:
        page==RF_SCENE_FRONTEND_DIFFICULTY?0u:page==RF_SCENE_FRONTEND_LOAD?2u:
        page==RF_XBOX_PS2_PAGE_MULTI?1u:5u,ids,(const uint8_t (*)[2])offsets,enabled);
    if(status)return status;
    if(flags&RF_SCENE_FRONTEND_DISCONNECTED)return disconnected(sink,context);
    if(flags&RF_SCENE_FRONTEND_LOADING){
        const char *what=page==RF_SCENE_FRONTEND_EXIT?"Returning to the Xbox Dashboard":str(1);
        return popup(sink,context,what,NULL,0,0,NULL,NULL);
    }
    if(page==RF_SCENE_FRONTEND_DIFFICULTY){
        const char *items[5]={str(85),str(86),str(87),str(88),str(202)};
        (void)difficulty;
        return popup(sink,context,str(123),items,5,selection,NULL,NULL);
    }
    if(page==RF_SCENE_FRONTEND_LOAD){
        const char *items[3]={"Quick Save","Autosave",str(202)};
        const char *note=NULL;
        if(flags&RF_SCENE_FRONTEND_LOAD_NOTICE)
            note=load_outcome==RF_SCENE_FRONTEND_LOAD_MISSING?str(391):
                load_outcome==RF_SCENE_FRONTEND_LOAD_INCOMPATIBLE?"This save is from another version.":str(55);
        return popup(sink,context,str(21),items,3,selection,NULL,note);
    }
    if(page==RF_XBOX_PS2_PAGE_EXTRAS){
        const char *items[3]={str(49),str(45),str(46)};static const uint32_t extras[3]={0,0,1};
        return popup(sink,context,str(44),items,3,selection,extras,NULL);
    }
    if(page==RF_SCENE_FRONTEND_EXIT){
        const char *items[2]={str(77),str(76)};
        return popup(sink,context,str(50),items,2,selection,NULL,str(51));
    }
    return RF_OK;
}
static int name_box(rf_scene_particle_sink sink,void *context,int32_t x,int32_t y,int32_t w,uint32_t level);
static int draw_mp_character(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m);
static int draw_mp_environment(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m);
static int draw_mp_options(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m);
int rf_xbox_ps2_draw_multi(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m)
{
    static const uint16_t ids[RF_XBOX_PS2_SLOTS]={42,BOT_MATCH_LABEL,21,48,43,EXIT_GAME_LABEL};
    static const uint32_t enabled[RF_XBOX_PS2_SLOTS]={1,1,1,1,1,1}; /* TRAINING: the PC training levels */
    uint8_t offsets[RF_XBOX_PS2_SLOTS][2];uint32_t i;int status;
    if(!ps2 || !sink || !m)return RF_RANGE;
    drawn();
    status=backdrop(sink,context,0x606060u);if(status)return status;
    if(m->step==RF_XBOX_PS2_MP_MODE){
        /* Port: the two routes (PS2: Player vs. Player, Player vs. Bots). */
        static const char *const items[2]={"One Player vs. Bots","Two Players vs. Bots"};uint32_t modes[2]={1,m->second_ready};
        for(i=0;i<RF_XBOX_PS2_SLOTS;i++){offsets[i][0]=main_text[i].x;offsets[i][1]=main_text[i].y;}
        status=slot_frame(sink,context,1,ids,(const uint8_t (*)[2])offsets,enabled);if(status)return status;
        return popup(sink,context,str(52),items,2,m->selection,modes,m->second_ready?NULL:"Two players need a second controller");
    }
    {
        const char *title=str(m->step==RF_XBOX_PS2_MP_CHARACTER_STEP?62:m->step==RF_XBOX_PS2_MP_ENVIRONMENT_STEP?63:105);char whose[64];
        if(m->players==2 && m->step==RF_XBOX_PS2_MP_CHARACTER_STEP){snprintf(whose,sizeof(whose),"P%u %s",(unsigned)m->player+1,title);title=whose;}
        status=options_frame(sink,context,title);if(status)return status;
        status=m->step==RF_XBOX_PS2_MP_CHARACTER_STEP?draw_mp_character(sink,context,m):
            m->step==RF_XBOX_PS2_MP_ENVIRONMENT_STEP?draw_mp_environment(sink,context,m):draw_mp_options(sink,context,m);
        if(status)return status;
        if(m->loading)return popup(sink,context,str(1),NULL,0,0,NULL,NULL);
        if(m->level<255)status=rect(sink,context,0,0,640,448,(255u-m->level)<<24);
        return status;
    }
}
int rf_xbox_ps2_draw_session(rf_scene_particle_sink sink,void *context,uint32_t selection,uint32_t flags)
{
    uint16_t ids[RF_XBOX_PS2_SLOTS];uint8_t offsets[RF_XBOX_PS2_SLOTS][2];uint32_t i;int status;
    if(!ps2 || !sink || selection>=RF_SCENE_SESSION_COUNT)return RF_RANGE;
    drawn();
    if(flags&RF_SCENE_SESSION_ENDED)
        return text(sink,context,RF_PS2_FONT_STANDARD,CENTER,200,str(11),RF_PS2_COLOR_TEXT);
    for(i=0;i<RF_XBOX_PS2_SLOTS;i++){
        /* Multiplayer pause is OPTIONS and QUIT only (PS2 table 28f680). */
        ids[i]=rf_scene_mp[0] && i!=3 && i!=5?0:pause_text[i].id;offsets[i][0]=pause_text[i].x;offsets[i][1]=pause_text[i].y;
    }
    status=picture(sink,context,RF_PS2_PAUSED,192,208,0xffffffffu,0);if(status)return status;
    {
        /* Slot 4's label is the port's restart; strings.tbl has none. */
        static const uint32_t all[RF_XBOX_PS2_SLOTS]={1,1,1,1,1,1};
        status=slot_frame(sink,context,rf_xbox_ps2_pause_slot(selection),ids,(const uint8_t (*)[2])offsets,all);
        if(status)return status;
    }
    if(flags&RF_SCENE_SESSION_DISCONNECTED)return disconnected(sink,context);
    if(flags&RF_SCENE_SESSION_CONFIRM){
        const char *items[2]={str(77),str(76)};
        const char *question=selection==RF_SCENE_SESSION_LOAD?str(19):
            selection==RF_SCENE_SESSION_RESTART?"Restart this section?":str(51);
        return popup(sink,context,str(18),items,2,1,NULL,question);
    }
    if(flags&RF_SCENE_SESSION_UNAVAILABLE)return footer(sink,context,"Restart is unavailable here.");
    if(flags&RF_SCENE_SESSION_OPTIONS_UNAVAILABLE)return footer(sink,context,"Options could not be loaded.");
    return RF_OK;
}
int rf_xbox_ps2_draw_options(rf_scene_particle_sink sink,void *context,uint32_t page,uint32_t selection,
    uint32_t flags,uint32_t sensitivity,uint32_t invert,uint32_t deadzone)
{
    char value[32];int status;
    if(!ps2 || !sink)return RF_RANGE;
    drawn();
    if(ps2_frontend){status=backdrop(sink,context,0x606060u);if(status)return status;}
    if(page==RF_SCENE_OPTIONS_PAGE_ROOT){
        static const uint16_t ids[RF_SCENE_OPTIONS_CATEGORY_COUNT]={177,128,129,124,140};
        uint32_t i;
        status=options_frame(sink,context,str(43));if(status)return status;
        for(i=0;i<RF_SCENE_OPTIONS_CATEGORY_COUNT;i++){
            const char *label=str(ids[i]);
            if(i==RF_SCENE_OPTIONS_CATEGORY_VIDEO){snprintf(value,sizeof(value),"%s (Fixed)",label);label=value;}
            status=option_row(sink,context,i,label,NULL,i==selection);
            if(status)return status;
        }
    }else if(page==RF_SCENE_OPTIONS_PAGE_CONTROLS){
        static const uint32_t rows[6]={RF_SCENE_OPTIONS_SENSITIVITY,RF_SCENE_OPTIONS_INVERT,RF_SCENE_OPTIONS_DEADZONE,
            RF_SCENE_OPTIONS_STICK_LAYOUT,RF_SCENE_OPTIONS_BUTTONS,RF_SCENE_OPTIONS_BACK};
        status=options_frame(sink,context,str(124));if(status)return status;
        status=slider_row(sink,context,0,str(143),sensitivity,25,200,selection==rows[0]);if(status)return status;
        status=option_row(sink,context,1,str(135),invert?str(169):str(170),selection==rows[1]);if(status)return status;
        snprintf(value,sizeof(value),"%u%%",deadzone);
        status=option_row(sink,context,2,"Stick Deadzone:",value,selection==rows[2]);if(status)return status;
        status=option_row(sink,context,3,str(134),(flags&RF_SCENE_OPTIONS_SOUTHPAW)?"Southpaw":"Standard",selection==rows[3]);if(status)return status;
        status=option_row(sink,context,4,str(125),NULL,selection==rows[4]);if(status)return status;
        status=option_row(sink,context,5,str(140),NULL,selection==rows[5]);if(status)return status;
    }else{
        status=options_frame(sink,context,str(177));if(status)return status;
        status=option_row(sink,context,0,"Text Language:",rf_scene_text_language_name_public(),selection==RF_SCENE_OPTIONS_LANGUAGE);if(status)return status;
        status=option_row(sink,context,1,str(141),NULL,selection==RF_SCENE_OPTIONS_DEFAULTS);if(status)return status;
        status=option_row(sink,context,2,"Save Settings",NULL,selection==RF_SCENE_OPTIONS_SAVE);if(status)return status;
        status=option_row(sink,context,3,str(140),NULL,selection==RF_SCENE_OPTIONS_BACK);if(status)return status;
    }
    status=legend(sink,context);if(status)return status;
    if(flags&RF_SCENE_OPTIONS_DISCONNECTED)return disconnected(sink,context);
    if(flags&RF_SCENE_OPTIONS_AUDIO_ERROR)return footer(sink,context,"Audio settings could not be applied.");
    return RF_OK;
}
int rf_xbox_ps2_draw_audio(rf_scene_particle_sink sink,void *context,uint32_t selection,uint32_t flags,
    uint32_t master,uint32_t effects,uint32_t music)
{
    int status;
    if(!ps2 || !sink)return RF_RANGE;
    drawn();
    if(ps2_frontend){status=backdrop(sink,context,0x606060u);if(status)return status;}
    status=options_frame(sink,context,str(129));if(status)return status;
    status=slider_row(sink,context,0,"Master Volume:",master,0,100,selection==RF_SCENE_AUDIO_MASTER);if(status)return status;
    status=slider_row(sink,context,1,str(179),effects,0,100,selection==RF_SCENE_AUDIO_EFFECTS);if(status)return status;
    status=slider_row(sink,context,2,str(180),music,0,100,selection==RF_SCENE_AUDIO_MUSIC);if(status)return status;
    status=option_row(sink,context,3,str(141),NULL,selection==RF_SCENE_AUDIO_DEFAULTS);if(status)return status;
    status=option_row(sink,context,4,"Save Settings",NULL,selection==RF_SCENE_AUDIO_SAVE);if(status)return status;
    status=option_row(sink,context,5,str(140),NULL,selection==RF_SCENE_AUDIO_BACK);if(status)return status;
    status=legend(sink,context);if(status)return status;
    if(flags&RF_SCENE_OPTIONS_DISCONNECTED)return disconnected(sink,context);
    if(flags&RF_SCENE_OPTIONS_AUDIO_ERROR)return footer(sink,context,"Audio settings could not be applied.");
    return RF_OK;
}
int rf_xbox_ps2_draw_buttons(rf_scene_particle_sink sink,void *context,uint32_t selection,uint32_t flags,
    const char *const *actions,const char *const *controls)
{
    static const uint16_t action_ids[RF_SCENE_BUTTON_ACTION_COUNT]={145,146,148,147,151,149,152,153,154,150};
    uint32_t first=selection>=8?RF_SCENE_BUTTON_COUNT-8:0,i;int status;
    if(!ps2 || !sink || !actions || !controls)return RF_RANGE;
    drawn();
    if(ps2_frontend){status=backdrop(sink,context,0x606060u);if(status)return status;}
    status=options_frame(sink,context,str(142));if(status)return status;
    for(i=first;i<first+8 && i<RF_SCENE_BUTTON_COUNT;i++){
        const char *label=i<RF_SCENE_BUTTON_ACTION_COUNT?str(action_ids[i]):
            i==RF_SCENE_BUTTON_DEFAULTS?str(141):str(140);
        status=option_row(sink,context,i-first,label,i<RF_SCENE_BUTTON_ACTION_COUNT?controls[i]:NULL,i==selection);
        if(status)return status;
    }
    status=legend(sink,context);if(status)return status;
    if(flags&RF_SCENE_OPTIONS_DISCONNECTED)return disconnected(sink,context);
    return RF_OK;
}

/* MP STATS (2399a0, one human): options frame titled "MP STATS" (66);
 * headers in message.vf, colour 2ac5c8, at y 147: "Player" (67) x 44,
 * "Kills" (68) x 268, "Deaths" (69) x 330, "Longest" / "Killing Spree"
 * (415/416) at (418,130) / (403,147), "Accuracy" (71) x 522. Rows from
 * y 174, 18 apart, standard font: the first in 2ac5cc, the rest 2ac5c8;
 * name x 44, kills centred 281, deaths 354, longest 446, accuracy
 * "%5.1f %%" centred 558; with more than two rows every other row sits on
 * a black bar (34, y-1, 581x17) alpha 32. White: "Elapsed time: %s:%s:%s"
 * (419; hours, minutes, seconds, each "0%1d" under 10 else "%2d") centred
 * at y 320, and the choices 72/73/74 at (135,372), (355,372), (190,397)
 * with the PS2 cross/circle/square glyphs (0xad/0xb0/0xae), here the Xbox
 * A/B/X buttons. Fade-in (239950 -> 1e2230(700)): level 0 -> 1 over 0.7 s;
 * the title row and rows take alpha * level, the bars 32 * level, the
 * white lines level * 255, then black over all at 255 - level*255; no
 * input until it ends. message.vf kerns "ll", "ul" and "up" (+1). */
static void mp_stats_field(char *out,size_t size,uint32_t v){snprintf(out,size,v<10?"0%1u":"%2u",v);}
/* Colour with its alpha scaled by the fade level (0-255). */
static uint32_t mp_stats_fade(uint32_t argb,uint32_t level){return (((argb>>24)*level/255u)<<24)|(argb&0xffffffu);}
int rf_xbox_ps2_draw_mp_stats(rf_scene_particle_sink sink,void *context,const rf_scene_mp_stats_row *rows,uint32_t count,uint32_t elapsed,uint32_t level)
{
    char line[96],h[8],m[8],s[8];uint32_t i;int status;
    if(!ps2 || !sink || (!rows && count))return RF_RANGE;
    drawn();
    status=backdrop(sink,context,0x606060u);if(status)return status;
    status=options_frame(sink,context,str(66));if(status)return status;
    {static const struct {uint16_t id,x,y;} heads[]={{67,44,147},{71,522,147},{68,268,147},{69,330,147},{415,418,130},{416,403,147}};
     for(i=0;i<6;i++){status=text(sink,context,RF_PS2_FONT_MESSAGE,heads[i].x,heads[i].y,str(heads[i].id),mp_stats_fade(RF_PS2_COLOR_TEXT,level));if(status)return status;}}
    for(i=0;i<count;i++){
        float y=174.0f+18.0f*i;uint32_t c=mp_stats_fade(i?RF_PS2_COLOR_TEXT:RF_PS2_COLOR_SELECTED,level),tenths;
        if(count>2 && !(i&1)){status=rect(sink,context,34,y-1,581,17,(32u*level/255u)<<24);if(status)return status;}
        status=text(sink,context,RF_PS2_FONT_STANDARD,44,y,rows[i].name,c);if(status)return status;
        snprintf(line,sizeof(line),"%d",(int)rows[i].kills);
        status=text(sink,context,RF_PS2_FONT_STANDARD,281-(int32_t)(width_of(RF_PS2_FONT_STANDARD,line)>>1),y,line,c);if(status)return status;
        snprintf(line,sizeof(line),"%d",(int)rows[i].deaths);
        status=text(sink,context,RF_PS2_FONT_STANDARD,354-(int32_t)(width_of(RF_PS2_FONT_STANDARD,line)>>1),y,line,c);if(status)return status;
        snprintf(line,sizeof(line),"%u",rows[i].longest);
        status=text(sink,context,RF_PS2_FONT_STANDARD,446-(int32_t)(width_of(RF_PS2_FONT_STANDARD,line)>>1),y,line,c);if(status)return status;
        /* "%5.1f %%" without float printf: width 5, one decimal. */
        tenths=(uint32_t)(rows[i].accuracy*1000.0f+.5f);snprintf(line,sizeof(line),"%3u.%u %%",tenths/10,tenths%10);
        status=text(sink,context,RF_PS2_FONT_STANDARD,558-(int32_t)(width_of(RF_PS2_FONT_STANDARD,line)>>1),y,line,c);if(status)return status;
    }
    mp_stats_field(h,sizeof(h),elapsed/3600);mp_stats_field(m,sizeof(m),elapsed/60%60);mp_stats_field(s,sizeof(s),elapsed%60);
    snprintf(line,sizeof(line),str(419),h,m,s);
    status=text(sink,context,RF_PS2_FONT_STANDARD,CENTER,320,line,(level<<24)|0xffffffu);if(status)return status;
    snprintf(line,sizeof(line),str(72),"A");status=text(sink,context,RF_PS2_FONT_STANDARD,135,372,line,(level<<24)|0xffffffu);if(status)return status;
    snprintf(line,sizeof(line),str(73),"B");status=text(sink,context,RF_PS2_FONT_STANDARD,355,372,line,(level<<24)|0xffffffu);if(status)return status;
    snprintf(line,sizeof(line),str(74),"X");status=text(sink,context,RF_PS2_FONT_STANDARD,190,397,line,(level<<24)|0xffffffu);if(status)return status;
    /* 2399a0 while fading in (acbd8): black over everything at 255 - level. */
    if(level<255)status=rect(sink,context,0,0,640,448,(255u-level)<<24);
    return status;
}
/* PLAYER NAME (state 0x17): enter 26c2a0, draw 26c4d0 -> 26bdc0(player,
 * x0) with x0 = 0x90 for one human, input 26b870. Letter grid 293b50:
 * five rows of 13 and a bottom row of 5 Space ('#') and 8 Accept ('$');
 * 0xac is backspace. Title "PLAYER NAME" (111) at (287,58); name box
 * 1e2c30 at (x0+30, 153) width 274 (edges 86/58/58, 5f/22/22, 46/0/0,
 * 3c/0/0, 27/0/0); the name centred on x0+164 at y 154 in 2ac5c8; while
 * typing: multi_letterstrips at (x0+30, 187), the cursor cell
 * (x0+32+21*col, 189+20*row, 19x18) in (138,118,19) (bottom row: Space
 * (x0+32, 288, 103x18), Accept (x0+137, 288, 166x18)), the grid centred on
 * x0+41+21*col at y 191+20*row, "Space"/"Accept" (106/107) centred on x0+83
 * and x0+219 at y 291, and at x0+71 "%s Enter Name" (108, cross) y 365,
 * "%s Backspace" (109, circle) y 387, "%s Back to Main Menu" (triangle)
 * y 409; once accepted, "%s Modify Name" (110, triangle) at y 387. Fade
 * in/out 120 ms (1e2230/1e2270). Port: A/B/Y for cross/circle/triangle. */
static const char mp_name_grid[6][14]={"ABCDEFGHIJKLM","NOPQRSTUVWXYZ","abcdefghijklm","nopqrstuvwxyz","1234567890-!\xac","#####$$$$$$$$"};
unsigned char rf_xbox_ps2_mp_name_char(uint32_t row,uint32_t col){return row<6 && col<13?(unsigned char)mp_name_grid[row][col]:0;}
uint32_t rf_xbox_ps2_mp_name_width(const char *name){return ps2 && name?width_of(RF_PS2_FONT_STANDARD,name):0;}
int rf_xbox_ps2_draw_mp_name(rf_scene_particle_sink sink,void *context,uint32_t player,const char *name,uint32_t row,uint32_t col,uint32_t done,uint32_t level)
{
    const int32_t x0=0x90;char line[64],cell[2]={0,0};uint32_t r,c;int status;
    uint32_t text_color=mp_stats_fade(RF_PS2_COLOR_TEXT,level),highlight=(level<<24)|0x8a7613u;
    if(!ps2 || !sink || !name)return RF_RANGE;
    drawn();
    status=backdrop(sink,context,0x606060u);if(status)return status;
    if(player)snprintf(line,sizeof(line),"PLAYER %u NAME",(unsigned)player);
    status=options_frame(sink,context,player?line:str(111));if(status)return status;
    status=name_box(sink,context,x0+30,153,274,level);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0xa4-(int32_t)(width_of(RF_PS2_FONT_STANDARD,name)>>1),0x9a,name,text_color);if(status)return status;
    if(!done){
        status=picture(sink,context,RF_PS2_MULTI_LETTERSTRIPS,(float)(x0+30),0xbb,(level<<24)|0xffffffu,0);if(status)return status;
        if(row==5)status=mp_name_grid[5][col%13]=='$'?rect(sink,context,(float)(x0+0x89),0x120,0xa6,0x12,highlight):rect(sink,context,(float)(x0+0x20),0x120,0x67,0x12,highlight);
        else status=rect(sink,context,(float)(x0+0x20+(int32_t)col*0x15),(float)(row*0x14+0xbd),0x13,0x12,highlight);
        if(status)return status;
        for(r=0;r<5;r++)for(c=0;c<13;c++){
            cell[0]=mp_name_grid[r][c];
            if((unsigned char)cell[0]==0xacu){status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x29+(int32_t)c*0x15-(int32_t)(width_of(RF_PS2_FONT_STANDARD,"\xac")>>1),(float)(0xbf+r*0x14),"\xac",text_color);}
            else status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x29+(int32_t)c*0x15-(int32_t)(width_of(RF_PS2_FONT_STANDARD,cell)>>1),(float)(0xbf+r*0x14),cell,text_color);
            if(status)return status;
        }
        status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x53-(int32_t)(width_of(RF_PS2_FONT_STANDARD,str(106))>>1),0x123,str(106),text_color);if(status)return status;
        status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0xdb-(int32_t)(width_of(RF_PS2_FONT_STANDARD,str(107))>>1),0x123,str(107),text_color);if(status)return status;
        snprintf(line,sizeof(line),player==2?"%s Back to Player 1 Name":"%s Back to Choose Mode","Y");status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x47,0x199,line,text_color);if(status)return status;
        snprintf(line,sizeof(line),str(108),"A");status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x47,0x16d,line,text_color);if(status)return status;
        snprintf(line,sizeof(line),str(109),"B");status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x47,0x183,line,text_color);if(status)return status;
    }else{
        snprintf(line,sizeof(line),str(110),"Y");status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x47,0x183,line,text_color);if(status)return status;
    }
    if(level<255)status=rect(sink,context,0,0,640,448,(255u-level)<<24);
    return status;
}
/* 1e2c30 (alpha, x, y, w): the 17-pixel name box, edges 86/58/58,
 * 5f/22/22, 46/0/0, 3c/0/0, 27/0/0. */
static int name_box(rf_scene_particle_sink sink,void *context,int32_t x,int32_t y,int32_t w,uint32_t level)
{
    static const struct {int16_t dx,dy,dw,h;uint32_t rgb;} edges[]={
        {0,0,0,1,0x865858},{0,1,-273,17,0x865858},{1,1,-1,1,0x5f2222},{1,2,-273,15,0x5f2222},
        {2,2,-2,14,0x460000},{2,16,-2,1,0x3c0000},{1,17,-1,1,0x270000}};
    uint32_t k;int status;
    for(k=0;k<7;k++){float ew=(float)(edges[k].dw<=-273?1:w+edges[k].dw);
        status=rect(sink,context,(float)(x+edges[k].dx),(float)(y+edges[k].dy),ew,(float)edges[k].h,(level<<24)|edges[k].rgb);if(status)return status;}
    return RF_OK;
}
/* Text centred on x (211050 width >> 1). */
static int centred(rf_scene_particle_sink sink,void *context,int32_t x,float y,const char *string,uint32_t argb)
{return text(sink,context,RF_PS2_FONT_STANDARD,x-(int32_t)(width_of(RF_PS2_FONT_STANDARD,string)>>1),y,string,argb);}
/* Picture frames: three nested outlines in a5/85/85, 4e/10/10 and 2a/0/0. */
typedef struct {int16_t x,y,w,h;} mp_line;
static int mp_frame(rf_scene_particle_sink sink,void *context,const mp_line lines[12],int32_t x0,uint32_t level)
{
    static const uint32_t rgb[3]={0xa58585,0x4e1010,0x2a0000};
    uint32_t k;int status;
    for(k=0;k<12;k++){status=rect(sink,context,(float)(x0+lines[k].x),(float)lines[k].y,(float)lines[k].w,(float)lines[k].h,(level<<24)|rgb[k/4]);if(status)return status;}
    return RF_OK;
}
/* CHARACTER (state 0x18): 26d150 -> 26ca40(player, x0), x0 = 0x90 for one
 * human. Title "CHARACTER" (62); the human's name centred on x0+169 at
 * y 97 in 2ac5c8; the character picture (record 0x24 at 1eae570) at
 * (x0+48, 121) in its frame; while not chosen the name box (x0+45, 330,
 * 249), the character name centred on x0+169 at y 331, the arrows 0xac
 * (x0+51) and 0xab (x0+275) at y 331 in 2ac5cc, "%s Select" (32, cross)
 * at (x0+103, 377), and the triangle with "Back to Player Name" at x0+103
 * and x0+132, y 399. One human never reaches the chosen state (26c880:
 * cross goes on to ENVIRONMENT). */
static int draw_mp_character(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m)
{
    static const mp_line lines[12]={
        {0x2d,0x76,0xf9,1},{0x2d,0x77,1,0xca},{0x30,0x13e,0xf3,1},{0x123,0x7a,1,0xc5},
        {0x2e,0x77,0xf7,1},{0x2e,0x78,1,200},{0x2f,0x13f,0xf6,1},{0x124,0x78,1,199},
        {0x2f,0x78,0xf5,1},{0x2f,0x79,1,0xc5},{0x2d,0x140,0xf9,1},{0x125,0x77,1,0xc9}};
    const int32_t x0=0x90;uint32_t level=m->level,c=(m->player?m->second_character:m->values[RF_XBOX_PS2_MP_CHARACTER])%13;const char *name=m->player?m->second_name:m->name;
    uint32_t text_color=mp_stats_fade(RF_PS2_COLOR_TEXT,level),arrow=mp_stats_fade(RF_PS2_COLOR_SELECTED,level);
    rf_hud_sprite s;char line[64];int status;
    status=centred(sink,context,x0+0xa9,0x61,name?name:"",text_color);if(status)return status;
    status=rf_ps2_menu_feature(ps2,characters[c].picture,&s);if(status)return status;
    status=quad(sink,context,&s,(float)(x0+0x30),0x79,(float)s.width,(float)s.height,(level<<24)|0xffffffu,0);if(status)return status;
    status=mp_frame(sink,context,lines,x0,level);if(status)return status;
    status=name_box(sink,context,x0+0x2d,0x14a,0xf9,level);if(status)return status;
    status=centred(sink,context,x0+0xa9,0x14b,characters[c].name,text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x33,0x14b,"\xac",arrow);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x113,0x14b,"\xab",arrow);if(status)return status;
    snprintf(line,sizeof(line),str(32),"A");status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x67,0x179,line,text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,x0+0x67,399,"Y",text_color);if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,x0+0x84,399,m->player?"Back to Player 1 Character":"Back to Player Name",text_color);
}
/* ENVIRONMENT (state 0x16, 26ac00): title 63; the picture (record 0x40 at
 * 1eae110) at (45, 107) in its frame; the name box (42, 326, 364), the
 * screen name centred on 224 at y 328, "%s Select" (cross) at (150, 377),
 * the triangle at (291, 377) and "Back to Character Selection" at (320,
 * 377), the description at (415, 109), all 2ac5c8; arrows 0xac (53) and
 * 0xab (386) at y 328 in 2ac5cc. */
static int draw_mp_environment(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m)
{
    static const mp_line lines[12]={
        {0x2a,0x67,0x16c,1},{0x2a,0x68,1,0xd3},{0x2d,0x139,0x166,1},{0x193,0x6b,1,0xce},
        {0x2b,0x68,0x16a,1},{0x2b,0x69,1,0xd1},{0x2c,0x13a,0x169,1},{0x194,0x69,1,0xd0},
        {0x2c,0x69,0x168,1},{0x2c,0x6a,1,0xce},{0x2a,0x13b,0x16c,1},{0x195,0x68,1,0xd2}};
    uint32_t level=m->level,e=m->values[RF_XBOX_PS2_MP_ENVIRONMENT]%ENVIRONMENT_COUNT;
    uint32_t text_color=mp_stats_fade(RF_PS2_COLOR_TEXT,level),arrow=mp_stats_fade(RF_PS2_COLOR_SELECTED,level);
    rf_hud_sprite s;char line[64];int status;
    env_load(e);
    status=rf_ps2_menu_feature(ps2,environments[e].picture,&s);if(status)return status;
    status=quad(sink,context,&s,0x2d,0x6b,(float)s.width,(float)s.height,(level<<24)|0xffffffu,0);if(status)return status;
    status=mp_frame(sink,context,lines,0,level);if(status)return status;
    status=name_box(sink,context,0x2a,0x146,0x16c,level);if(status)return status;
    status=centred(sink,context,0xe0,0x148,environments[e].name,text_color);if(status)return status;
    snprintf(line,sizeof(line),str(32),"A");status=text(sink,context,RF_PS2_FONT_STANDARD,0x96,0x179,line,text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x123,0x179,"Y",text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x140,0x179,"Back to Character Selection",text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x19f,0x6d,env_description,text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x35,0x148,"\xac",arrow);if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,0x182,0x148,"\xab",arrow);
}
/* MP OPTIONS (state 0x15, 1ec530), one human (list 290fe0): rows 1e8740
 * (label right-aligned on 286, value at 345) Number of Bots (y 112),
 * Skill Level (132), Kill Limit (162), Time Limit (182) in 2ac5c8, Skill
 * in 2ac5c4 with no bots; buttons 1e8810 centred on 300: Player 1 Options
 * (y 272) and START GAME (312). The selected row gets the name box (324,
 * y-1, 164) and the arrows 0xac (328) and 0xab (472) in 2ac5cc; a selected
 * button the box (200, y-1, 200). "%s Select" on a button, else "%s
 * Modify" (cross), at (150, 377); the triangle (291, 377) and "Back to
 * Environment Selection" (320, 377). */
static int draw_mp_options(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_multi *m)
{
    static const uint16_t row_y[4]={0x70,0x84,0xa2,0xb6};
    uint32_t level=m->level,i,no_bots=m->values[RF_XBOX_PS2_MP_BOTS]%7==0;
    uint32_t text_color=mp_stats_fade(RF_PS2_COLOR_TEXT,level),arrow=mp_stats_fade(RF_PS2_COLOR_SELECTED,level);
    char line[64];int status;
    for(i=0;i<6;i++){
        uint32_t row=RF_XBOX_PS2_MP_BOTS+i,x=m->values[row];int32_t y=i<4?row_y[i]:i==4?0x110:0x138;
        if(row==m->selection){
            status=i<4?name_box(sink,context,0x144,y-1,0xa4,level):name_box(sink,context,200,y-1,200,level);if(status)return status;
            if(i<4){
                status=text(sink,context,RF_PS2_FONT_STANDARD,0x148,(float)y,"\xac",arrow);if(status)return status;
                status=text(sink,context,RF_PS2_FONT_STANDARD,0x1d8,(float)y,"\xab",arrow);if(status)return status;
            }
        }
        if(i<4){
            static const uint16_t labels[4]={98,99,100,101};
            const char *v=i==0?str(bot_ids[x%7]):i==1?str(skill_ids[x%5]):i==2?str(kill_ids[x%11]):str(time_ids[x%7]);
            uint32_t c=i==1 && no_bots?mp_stats_fade(RF_PS2_COLOR_DISABLED,level):text_color;
            status=text(sink,context,RF_PS2_FONT_STANDARD,286-(int32_t)width_of(RF_PS2_FONT_STANDARD,str(labels[i])),(float)y,str(labels[i]),c);if(status)return status;
            status=text(sink,context,RF_PS2_FONT_STANDARD,345,(float)y,v,c);if(status)return status;
        }else{status=centred(sink,context,300,(float)y,str(i==4?102:103),text_color);if(status)return status;}
    }
    snprintf(line,sizeof(line),m->selection>=RF_XBOX_PS2_MP_OPTIONS?str(32):"%s Modify","A");
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x96,0x179,line,text_color);if(status)return status;
    status=text(sink,context,RF_PS2_FONT_STANDARD,0x123,0x179,"Y",text_color);if(status)return status;
    return text(sink,context,RF_PS2_FONT_STANDARD,0x140,0x179,"Back to Environment Selection",text_color);
}
/* Multiplayer HUD (PS2 1691a0 in place of the single-player health display,
 * and the clock of 1dc1a0), in the PS2's 640x448 coordinates. A separate
 * small picture set stays loaded for the match. */
static rf_ps2_menu *ps2_hud;static int ps2_hud_failed;
int rf_xbox_ps2_mp_hud_open(void)
{
    if(ps2_hud)return RF_OK;
    if(ps2_hud_failed)return ps2_hud_failed; /* tried once this match */
    if(!rf_xbox_ps2_available())return ps2_hud_failed=RF_NOT_FOUND;
    ps2_hud_failed=rf_ps2_menu_open(&ps2_hud,"D:\\ps2menu.vpp",RF_PS2_MENU_MP_HUD,1024u*1024u);
    return ps2_hud_failed;
}
void rf_xbox_ps2_mp_hud_close(void){if(ps2_hud){rf_ps2_menu_close(ps2_hud);ps2_hud=NULL;}ps2_hud_failed=0;}
int rf_xbox_ps2_draw_mp_winner(rf_scene_particle_sink sink,void *context,uint32_t alpha)
{
    rf_ps2_menu *menu=ps2;int status;
    if(!ps2_hud || !alpha)return RF_OK;
    ps2=ps2_hud;
    /* The trim's mode 0x10c41 has blend field (bits 15-19) 2, additive, as
     * the glow mode. winner_win: 15 frames at fps 0 (PEG entry byte 8;
     * 1f1d60 picks floor(ms * fps / 1000) % frames), so always frame 0. */
    {rf_hud_sprite s;status=rf_ps2_menu_picture(ps2,RF_PS2_WINNER_TRIM,&s);
     if(!status){
        rf_particle_draw_vertex v[4];uint32_t i;memset(v,0,sizeof(v));
        for(i=0;i<4;i++){uint32_t right=i==1||i==2,bottom=i>=2;
            v[i].screen[0]=264.0f+(right?(float)s.width:0);v[i].screen[1]=(123.0f+(bottom?(float)s.height:0))*Y_SCALE;
            v[i].reciprocal_w=1;v[i].argb=(alpha<<24)|0xffffffu;v[i].uv[0]=s.uv[right?2:0];v[i].uv[1]=s.uv[bottom?3:1];}
        status=sink(context,v,4,s.image,RF_PARTICLE_GLOW_MODE&~(31u<<20));
     }else if(status==RF_NOT_FOUND)status=RF_OK;}
    if(!status)status=picture(sink,context,RF_PS2_WINNER_WIN,285,113,(alpha<<24)|0xffffffu,0);
    ps2=menu;return status;
}
int rf_xbox_ps2_draw_mp_hud(rf_scene_particle_sink sink,void *context,const rf_xbox_ps2_mp_hud *h)
{
    rf_ps2_menu *menu=ps2;char line[32];int status=RF_OK;uint32_t w;
    if(!ps2_hud || !h)return RF_OK;
    ps2=ps2_hud; /* the helpers draw from the current set */
    /* 1691a0: icon at (17,21); health (at least 1) and armour centred on x 34
     * at y 22 / 43 in the small font, colour 2ac114. */
    status=picture(sink,context,RF_PS2_MULTI_HUD_HEALTH,17,21,0xffffffffu,0);
    if(!status){snprintf(line,sizeof(line),"%d",h->health<2?1:h->health);w=width_of(RF_PS2_FONT_SMALL,line);
        status=text(sink,context,RF_PS2_FONT_SMALL,34-(int32_t)(w>>1),22,line,RF_PS2_COLOR_MP_HUD);}
    if(!status){snprintf(line,sizeof(line),"%d",h->armor);w=width_of(RF_PS2_FONT_SMALL,line);
        status=text(sink,context,RF_PS2_FONT_SMALL,34-(int32_t)(w>>1),43,line,RF_PS2_COLOR_MP_HUD);}
    /* Name, "Kills:" (384) and kills, "Rank:" (385) and rank/total in the
     * standard font, colour (220,220,220). */
    if(!status)status=text(sink,context,RF_PS2_FONT_STANDARD,17,97,h->name,RF_PS2_COLOR_TEXT);
    if(!status)status=text(sink,context,RF_PS2_FONT_STANDARD,17,116,str(384),RF_PS2_COLOR_TEXT);
    if(!status){snprintf(line,sizeof(line),"%d",h->kills);status=text(sink,context,RF_PS2_FONT_STANDARD,88,116,line,RF_PS2_COLOR_TEXT);}
    if(!status){snprintf(line,sizeof(line),"%u/%u",h->rank,h->total);status=text(sink,context,RF_PS2_FONT_STANDARD,88,135,line,RF_PS2_COLOR_TEXT);}
    if(!status)status=text(sink,context,RF_PS2_FONT_STANDARD,17,135,str(385),RF_PS2_COLOR_TEXT);
    /* 1dc1a0 clock with a time limit: frame at (17,400) alpha 0x78, colon dots
     * (43,408) and (43,413), seconds "%02d" at (47,402), minutes right-aligned
     * at x 41, small font, colour 2ac114. */
    if(!status && h->seconds_left!=UINT32_MAX){
        uint32_t minutes=h->seconds_left/60,seconds=h->seconds_left%60;
        status=picture(sink,context,RF_PS2_MULTI_HUD_TIME,17,400,0x78ffffffu,0);
        if(!status)status=rect(sink,context,43,408,2,2,RF_PS2_COLOR_MP_HUD);
        if(!status)status=rect(sink,context,43,413,2,2,RF_PS2_COLOR_MP_HUD);
        if(!status){snprintf(line,sizeof(line),"%02u",seconds);status=text(sink,context,RF_PS2_FONT_SMALL,47,402,line,RF_PS2_COLOR_MP_HUD);}
        if(!status){snprintf(line,sizeof(line),"%02u",minutes);w=width_of(RF_PS2_FONT_SMALL,line);
            status=text(sink,context,RF_PS2_FONT_SMALL,41-(int32_t)w,402,line,RF_PS2_COLOR_MP_HUD);}
    }
    ps2=menu;return status;
}
