/* The SDL controller calls input.c uses, provided by host_pad.c: the first
 * pad is the keyboard and mouse merged with an XInput pad. */
#ifndef RF_HOST_SDL_H
#define RF_HOST_SDL_H
#include <stdint.h>
typedef int16_t Sint16;typedef uint16_t Uint16;typedef uint32_t Uint32;
typedef struct SDL_GameController SDL_GameController;
typedef struct SDL_GameController SDL_Joystick;
typedef enum {SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_GUIDE,SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_LEFTSTICK,SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_RIGHT} SDL_GameControllerButton;
typedef enum {SDL_CONTROLLER_AXIS_LEFTX,SDL_CONTROLLER_AXIS_LEFTY,SDL_CONTROLLER_AXIS_RIGHTX,SDL_CONTROLLER_AXIS_RIGHTY,
    SDL_CONTROLLER_AXIS_TRIGGERLEFT,SDL_CONTROLLER_AXIS_TRIGGERRIGHT} SDL_GameControllerAxis;
#define SDL_INIT_GAMECONTROLLER 0x2000u
#define SDL_FIRSTEVENT 0u
#define SDL_LASTEVENT 0xffffu
int SDL_InitSubSystem(Uint32 flags);
void SDL_QuitSubSystem(Uint32 flags);
Uint32 SDL_WasInit(Uint32 flags);
void SDL_PumpEvents(void);
void SDL_FlushEvents(Uint32 first,Uint32 last);
int SDL_NumJoysticks(void);
int SDL_IsGameController(int index);
int SDL_JoystickGetDeviceInstanceID(int index);
int SDL_JoystickInstanceID(SDL_Joystick *pad);
Sint16 SDL_JoystickGetAxis(SDL_Joystick *pad,int axis);
int SDL_JoystickGetButton(SDL_Joystick *pad,int button);
SDL_GameController *SDL_GameControllerOpen(int index);
void SDL_GameControllerClose(SDL_GameController *pad);
int SDL_GameControllerGetAttached(SDL_GameController *pad);
SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *pad);
void SDL_GameControllerUpdate(void);
Sint16 SDL_GameControllerGetAxis(SDL_GameController *pad,SDL_GameControllerAxis axis);
int SDL_GameControllerGetButton(SDL_GameController *pad,SDL_GameControllerButton button);
int SDL_GameControllerRumble(SDL_GameController *pad,Uint16 low,Uint16 high,Uint32 milliseconds);
Uint32 SDL_GetTicks(void);
#define SDL_TICKS_PASSED(a,b) ((int32_t)((b)-(a))<=0)
#endif
