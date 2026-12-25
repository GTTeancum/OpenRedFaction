/* PC host: keyboard and mouse as the first controller, XInput pads behind it.
 * Keys press the button their action is bound to, so input.c's menus,
 * release rules, chords and button mapping all apply unchanged. Mouse
 * movement goes to the scene as an angle (the engine's own pointer path). */
#include "host.h"
#include "SDL.h"
#include "../../xbox/input.h"
#include "rf/scene_preview.h"
#include <xinput.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define POINTER_RADIANS .0022f /* per mouse count at 100% sensitivity */
struct SDL_GameController {int index;};
static SDL_GameController pads[2]={{0},{1}};
static uint32_t opened,initialized;
static volatile unsigned char key_down[260],key_hit[260];static volatile LONG mouse_x,mouse_y,wheel;
static unsigned char key_now[260]; /* 256.. = mouse buttons */
static int pointer_mode,wheel_phase,wheel_now,pad_split;
static float look_stick[2],look_carry[2];
static XINPUT_STATE pad_state[2];static int pad_live[2];
static uint32_t pad_buttons[2];static Sint16 pad_axes[2][6];
/* --keys: "<ms> <key> <hold ms>", "<ms> mouse <dx> <dy>" (dx,dy spread over a second). */
static struct {uint32_t at,hold,key;int dx,dy,state;} script[256];static uint32_t script_count;static int pad_second_test;
void host_pad_key(uint32_t key,int down)
{
    if(key==VK_F3 && down){pad_split=!pad_split;SetWindowTextA(host_window,pad_split?
        "OpenRedFaction (PC test build) - controller is player 2":"OpenRedFaction (PC test build)");}
    if(key<256){key_down[key]=(unsigned char)down;if(down)key_hit[key]=1;}
}
void host_pad_button(uint32_t b,int down){key_down[256+b]=(unsigned char)down;if(down)key_hit[256+b]=1;}
void host_pad_mouse(long dx,long dy){InterlockedExchangeAdd(&mouse_x,dx);InterlockedExchangeAdd(&mouse_y,dy);}
/* Remote-control programs send where the pointer is, not how it moved. The
 * difference is the movement; a pointer stopped by the edge of the screen
 * keeps turning that way, since it can go no further. */
static long absolute_x,absolute_y;static int absolute_known;static volatile LONG edge_x,edge_y;
void host_pad_pointer_reset(void){absolute_known=0;edge_x=edge_y=0;}
void host_pad_absolute(long x,long y,int whole_desktop)
{
    long w=GetSystemMetrics(whole_desktop?SM_CXVIRTUALSCREEN:SM_CXSCREEN),h=GetSystemMetrics(whole_desktop?SM_CYVIRTUALSCREEN:SM_CYSCREEN);
    long px=MulDiv(x,w,65535),py=MulDiv(y,h,65535);
    if(absolute_known)host_pad_mouse(px-absolute_x,py-absolute_y);
    absolute_x=px;absolute_y=py;absolute_known=1;
    edge_x=px<=w/200?-1:px>=w-1-w/200?1:0;edge_y=py<=h/200?-1:py>=h-1-h/200?1:0;
}
static void edge_turn(void)
{
    static double last;static float carry[2];double now=host_seconds(),dt=now-last;long x,y;
    last=now;if(dt>.1)dt=.1;
    if(!edge_x)carry[0]=0;if(!edge_y)carry[1]=0;
    carry[0]+=(float)(edge_x*900*dt);carry[1]+=(float)(edge_y*500*dt);
    x=(long)carry[0];y=(long)carry[1];carry[0]-=(float)x;carry[1]-=(float)y;
    if(x || y)host_pad_mouse(x,y);
}
void host_pad_wheel(int steps){InterlockedExchangeAdd(&wheel,steps);}
void host_pad_focus(int focused){int i;if(!focused){for(i=0;i<260;i++)key_down[i]=key_hit[i]=0;host_pad_pointer_reset();}}
int host_pad_wants_mouse(void){return initialized && !rf_xbox_input_paused();}
void host_pad_script(const char *path)
{
    FILE *f=fopen(path,"r");char line[128],name[32];
    if(!f)return;
    while(script_count<256 && fgets(line,sizeof(line),f)) {
        uint32_t at;int a=0,b=0;
        if(sscanf(line,"%u %31s %d %d",&at,name,&a,&b)<3)continue;
        if(!strcmp(name,"pad2")){pad_second_test=1;continue;} /* a second, idle controller */
        script[script_count].at=at;
        if(!strcmp(name,"wheel")){script[script_count].key=258;script[script_count].hold=(uint32_t)a;}
        else if(!strcmp(name,"abs")){script[script_count].key=259;script[script_count].dx=a;script[script_count].dy=b;} /* pointer position reached after a second */
        else if(!strcmp(name,"mouse")){script[script_count].dx=a;script[script_count].dy=b;}
        else {script[script_count].hold=(uint32_t)a;
            script[script_count].key=!strcmp(name,"fire")?256u:!strcmp(name,"alt")?257u:name[1]?(uint32_t)strtoul(name,NULL,0):(unsigned char)name[0];}
        ++script_count;
    }
    fclose(f);
}
static void script_step(void)
{
    uint32_t i,now=(uint32_t)(host_seconds()*1000);static uint32_t last;
    for(i=0;i<script_count;i++) {
        if(now<script[i].at)continue;
        if(script[i].key==258){if(!script[i].state){script[i].state=2;host_pad_wheel((int)script[i].hold);}}
        else if(script[i].key==259) {
            static int from[2],at[2]={32768,32768};float t=(float)(now-script[i].at)/1000.f;
            if(script[i].state==2)continue;
            if(!script[i].state){from[0]=at[0];from[1]=at[1];script[i].state=1;}
            if(t>=1){t=1;script[i].state=2;}
            at[0]=from[0]+(int)((float)(script[i].dx-from[0])*t);at[1]=from[1]+(int)((float)(script[i].dy-from[1])*t);
            host_pad_absolute(at[0],at[1],0);
        }
        else if(script[i].key) {
            int want=now<script[i].at+script[i].hold;
            if(!script[i].state || (script[i].state==1 && !want)) {
                if(script[i].key<256)host_pad_key(script[i].key,want);else host_pad_button(script[i].key-256,want);
                if(!script[i].state && !want){if(script[i].key<256)key_hit[script[i].key]=1;else key_hit[script[i].key]=1;}
                script[i].state=want?1:2;
            }
        } else if(now<script[i].at+1000)host_pad_mouse((long)(script[i].dx*(int)(now-last)/1000),(long)(script[i].dy*(int)(now-last)/1000));
    }
    last=now;
}
static int bit(const int *keys){int i;for(i=0;keys[i]>=0;i++)if(key_now[keys[i]])return 1;return 0;}
#define KEYS(...) bit((const int[]){__VA_ARGS__,-1})
static void press(int pad,uint32_t action) /* the physical control this action is bound to */
{
    static const signed char button[RF_XBOX_BUTTON_COUNT]={-1,-1,SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_X,
        SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
        SDL_CONTROLLER_BUTTON_RIGHTSTICK,SDL_CONTROLLER_BUTTON_LEFTSTICK};
    uint32_t c=rf_xbox_input_binding_control(action);
    if(c==RF_XBOX_BUTTON_RT)pad_axes[pad][SDL_CONTROLLER_AXIS_TRIGGERRIGHT]=32767;
    else if(c==RF_XBOX_BUTTON_LT)pad_axes[pad][SDL_CONTROLLER_AXIS_TRIGGERLEFT]=32767;
    else if(c<RF_XBOX_BUTTON_COUNT)pad_buttons[pad]|=1u<<button[c];
}
static void read_xinput(int pad,const XINPUT_GAMEPAD *g)
{
    static const struct {WORD x;unsigned char s;} map[]={{XINPUT_GAMEPAD_A,SDL_CONTROLLER_BUTTON_A},{XINPUT_GAMEPAD_B,SDL_CONTROLLER_BUTTON_B},
        {XINPUT_GAMEPAD_X,SDL_CONTROLLER_BUTTON_X},{XINPUT_GAMEPAD_Y,SDL_CONTROLLER_BUTTON_Y},{XINPUT_GAMEPAD_BACK,SDL_CONTROLLER_BUTTON_BACK},
        {XINPUT_GAMEPAD_START,SDL_CONTROLLER_BUTTON_START},{XINPUT_GAMEPAD_LEFT_THUMB,SDL_CONTROLLER_BUTTON_LEFTSTICK},
        {XINPUT_GAMEPAD_RIGHT_THUMB,SDL_CONTROLLER_BUTTON_RIGHTSTICK},{XINPUT_GAMEPAD_LEFT_SHOULDER,SDL_CONTROLLER_BUTTON_LEFTSHOULDER},
        {XINPUT_GAMEPAD_RIGHT_SHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},{XINPUT_GAMEPAD_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_UP},
        {XINPUT_GAMEPAD_DPAD_DOWN,SDL_CONTROLLER_BUTTON_DPAD_DOWN},{XINPUT_GAMEPAD_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_LEFT},
        {XINPUT_GAMEPAD_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT}};
    uint32_t i;Sint16 *a=pad_axes[pad];
    for(i=0;i<sizeof(map)/sizeof(map[0]);i++)if(g->wButtons&map[i].x)pad_buttons[pad]|=1u<<map[i].s;
    a[0]=g->sThumbLX;a[1]=(Sint16)(g->sThumbLY==-32768?32767:-g->sThumbLY);
    a[2]=g->sThumbRX;a[3]=(Sint16)(g->sThumbRY==-32768?32767:-g->sThumbRY);
    a[4]=(Sint16)(g->bLeftTrigger*128);a[5]=(Sint16)(g->bRightTrigger*128);
}
static void read_keyboard(void)
{
    rf_xbox_input_options o;int move=0,look=2,i,n;float yaw,pitch,scale;
    uint32_t menu=rf_xbox_input_paused();
    /* These keys mean different things in play and in menus. One held across
     * the change is finished until released, or Esc would pause and resume on
     * every sample and a menu click would also fire. */
    static const int shared[]={VK_ESCAPE,VK_BACK,VK_RETURN,VK_SPACE,'P','E','X','Y',256,257};
    static unsigned char spent[260];static uint32_t was_menu;
    for(i=0;i<(int)(sizeof(shared)/sizeof(shared[0]));i++) {
        int k=shared[i];
        if(!key_now[k])spent[k]=0;else if(menu!=was_menu)spent[k]=1;
        if(spent[k])key_now[k]=0;
    }
    was_menu=menu;
    rf_xbox_input_get_options(&o);
    if(o.stick_layout==RF_XBOX_STICK_LAYOUT_SOUTHPAW){move=2;look=0;}
    if(KEYS(VK_UP))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_UP;
    if(KEYS(VK_DOWN))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    if(KEYS(VK_LEFT))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_LEFT;
    if(KEYS(VK_RIGHT))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
    if(KEYS(VK_RETURN))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_A;
    n=InterlockedExchange(&wheel,0);
    if(menu) {
        /* Menus: arrows or WASD, Enter/Space/left click accept, Esc/right click back. */
        if(KEYS('W') || n>0)pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_UP;
        if(KEYS('S') || n<0)pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_DOWN;
        if(KEYS('A'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_LEFT;
        if(KEYS('D'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
        if(KEYS(VK_SPACE,256))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_A;
        if(KEYS(VK_ESCAPE,VK_BACK,257))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_B;
        if(KEYS('X','E'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_X;
        if(KEYS('Y'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_Y;
        if(KEYS('P'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_START;
        InterlockedExchange(&mouse_x,0);InterlockedExchange(&mouse_y,0);
        rf_scene_pointer_look[0]=rf_scene_pointer_look[1]=look_carry[0]=look_carry[1]=0;wheel_now=0;return;
    }
    if(KEYS(VK_ESCAPE,'P'))pad_buttons[0]|=1u<<SDL_CONTROLLER_BUTTON_START;
    if(KEYS('A'))pad_axes[0][move]=-32767;if(KEYS('D'))pad_axes[0][move]=KEYS('A')?0:32767;
    if(KEYS('W'))pad_axes[0][move+1]=-32767;if(KEYS('S'))pad_axes[0][move+1]=KEYS('W')?0:32767;
    if(KEYS(256))press(0,RF_XBOX_BIND_FIRE);
    if(KEYS(257))press(0,RF_XBOX_BIND_ALT);
    if(KEYS(VK_SPACE))press(0,RF_XBOX_BIND_JUMP);
    if(KEYS('E','F'))press(0,RF_XBOX_BIND_USE);
    if(KEYS('R'))press(0,RF_XBOX_BIND_RELOAD);
    if(KEYS('C',VK_CONTROL))press(0,RF_XBOX_BIND_CROUCH);
    if(KEYS(VK_SHIFT))press(0,RF_XBOX_BIND_FINE_AIM);
    if(KEYS('H'))press(0,RF_XBOX_BIND_HOLSTER);
    /* The wheel gives one press per notch, each released for one sample. */
    wheel_now+=n;if(wheel_now>4)wheel_now=4;if(wheel_now<-4)wheel_now=-4;
    if(wheel_phase)wheel_phase=0;
    else if(wheel_now){press(0,wheel_now<0?RF_XBOX_BIND_NEXT:RF_XBOX_BIND_PREVIOUS);wheel_now+=wheel_now<0?1:-1;wheel_phase=1;}
    if(KEYS('Q'))press(0,RF_XBOX_BIND_PREVIOUS);
    if(KEYS(VK_TAB))press(0,RF_XBOX_BIND_NEXT);
    for(i=0;i<10;i++)if(key_now['0'+i] && key_hit['0'+i])rf_scene_weapon_request=(uint32_t)(i?i:10);
    /* Fixed pad chords: quick save, quick load, location marker. */
    if(KEYS(VK_F5))pad_buttons[0]|=(1u<<SDL_CONTROLLER_BUTTON_BACK)|(1u<<SDL_CONTROLLER_BUTTON_Y);
    if(KEYS(VK_F9))pad_buttons[0]|=(1u<<SDL_CONTROLLER_BUTTON_BACK)|(1u<<SDL_CONTROLLER_BUTTON_X);
    if(KEYS('M')){pad_buttons[0]|=(1u<<SDL_CONTROLLER_BUTTON_BACK)|(1u<<SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        pad_axes[0][SDL_CONTROLLER_AXIS_TRIGGERRIGHT]=32767;}
    scale=POINTER_RADIANS*(float)o.look_sensitivity_percent/100.f*(KEYS(VK_SHIFT)?.5f:1.f);
    yaw=(float)InterlockedExchange(&mouse_x,0)*scale;pitch=-(float)InterlockedExchange(&mouse_y,0)*scale;if(o.invert_y)pitch=-pitch;
    /* On foot the scene takes the angle whole. What it left untouched
     * (vehicles, turrets, cutscenes) becomes look-stick deflection. */
    if(rf_scene_pointer_look[0]!=0 || rf_scene_pointer_look[1]!=0) {
        look_carry[0]+=rf_scene_pointer_look[0];look_carry[1]+=rf_scene_pointer_look[1];pointer_mode=1;
    } else {pointer_mode=0;look_carry[0]=look_carry[1]=0;}
    rf_scene_pointer_look[0]=pitch;rf_scene_pointer_look[1]=yaw;
    if(pointer_mode)for(i=0;i<2;i++) {
        float s=look_carry[i]*16.f;if(s>1)s=1;if(s<-1)s=-1;
        look_carry[i]-=s/16.f;if(fabsf(look_carry[i])>.4f)look_carry[i]=look_carry[i]<0?-.4f:.4f;
        if(fabsf(s)>.002f) {
            /* Undo the pad dead zone, sensitivity and inversion input.c applies next. */
            float d=(float)o.deadzone_percent/100.f,v=(fabsf(s)*(1-d)/((float)o.look_sensitivity_percent/100.f))+d;
            if(v>1)v=1;if(s<0)v=-v;
            if(!i)v=o.invert_y?v:-v;
            pad_axes[0][look+(i?0:1)]=(Sint16)(v*32767.f);
        }
    }
    (void)look_stick;
}
void SDL_PumpEvents(void)
{
    int i,live[2]={0,0},found=0;static uint32_t probe;XINPUT_STATE s;
    if(script_count)script_step();
    for(i=0;i<260;i++)key_now[i]=key_down[i]|key_hit[i];
    memset(pad_buttons,0,sizeof(pad_buttons));memset(pad_axes,0,sizeof(pad_axes));
    /* Asking for absent pads is slow: look for new ones once a second. */
    if(!pad_live[0] || !pad_live[1] || !(probe%60)) {
        if(!(probe%60))for(i=0;i<4 && found<2;i++)if(!XInputGetState((DWORD)i,&s)){pad_state[found].dwPacketNumber=(DWORD)i;live[found++]=1;}
        if(!(probe%60)){pad_live[0]=live[0];pad_live[1]=live[1];}
    }
    ++probe;
    {static DWORD slot[2];
     if(probe%60==1)for(i=0;i<2;i++)slot[i]=pad_state[i].dwPacketNumber;
     for(i=0;i<2;i++)if(pad_live[i]) {
         int player=i+(pad_split?1:0);
         if(XInputGetState(slot[i],&s)){pad_live[i]=0;continue;}
         /* A pad in use for another window must not steer this one. */
         if(player<2 && host_window && GetForegroundWindow()==host_window)read_xinput(player,&s.Gamepad);
     }}
    edge_turn();read_keyboard();
    for(i=0;i<260;i++)key_hit[i]=0;
}
int SDL_InitSubSystem(Uint32 flags){(void)flags;initialized=1;return 0;}
void SDL_QuitSubSystem(Uint32 flags){(void)flags;initialized=0;}
Uint32 SDL_WasInit(Uint32 flags){return initialized?flags:0;}
void SDL_FlushEvents(Uint32 first,Uint32 last){(void)first;(void)last;}
int SDL_NumJoysticks(void){if(pad_second_test)return 2;return pad_split?1+pad_live[0]:1+pad_live[1];}
int SDL_IsGameController(int index){return index<2;}
int SDL_JoystickGetDeviceInstanceID(int index){return index;}
int SDL_JoystickInstanceID(SDL_Joystick *pad){return pad->index;}
int SDL_GameControllerGetAttached(SDL_GameController *pad){return pad->index<SDL_NumJoysticks();}
SDL_GameController *SDL_GameControllerOpen(int index){opened|=1u<<index;return pads+index;}
void SDL_GameControllerClose(SDL_GameController *pad){opened&=~(1u<<pad->index);}
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *pad){return pad;}
void SDL_GameControllerUpdate(void){}
Sint16 SDL_GameControllerGetAxis(SDL_GameController *pad,SDL_GameControllerAxis axis){return pad_axes[pad->index][axis];}
int SDL_GameControllerGetButton(SDL_GameController *pad,SDL_GameControllerButton b){return (int)(pad_buttons[pad->index]>>b&1u);}
/* Raw layout used by the in-game reset: triggers are axes 2 and 5. */
Sint16 SDL_JoystickGetAxis(SDL_Joystick *pad,int axis)
{return axis==2?pad_axes[pad->index][4]:axis==5?pad_axes[pad->index][5]:0;}
int SDL_JoystickGetButton(SDL_Joystick *pad,int b)
{return b==6?SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_BACK):b==5?SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER):0;}
int SDL_GameControllerRumble(SDL_GameController *pad,Uint16 low,Uint16 high,Uint32 ms)
{XINPUT_VIBRATION v;(void)ms;(void)pad;if(!pad_live[0] || pad_split)return 0;v.wLeftMotorSpeed=low;v.wRightMotorSpeed=high;XInputSetState(pad_state[0].dwPacketNumber<4?pad_state[0].dwPacketNumber:0,&v);return 0;}
Uint32 SDL_GetTicks(void){return rf_host_ticks();}
