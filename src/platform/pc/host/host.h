/* Shared between the host_*.c files only. */
#ifndef RF_HOST_INTERNAL_H
#define RF_HOST_INTERNAL_H
#include "rf_host.h"
#include <xboxkrnl/xboxkrnl.h>
#define HOST_MEMORY_BASE 0x80000000u /* physical memory as the console maps it */
#define HOST_MEMORY_BYTES 0x04000000u
extern HWND host_window;
extern char host_root[MAX_PATH]; /* game folder, no trailing separator */
extern uint32_t host_shot_every,host_shot_limit; /* --shots: saved pictures */
extern char host_shot_folder[MAX_PATH];
extern char host_sound_file[MAX_PATH]; /* --sound: record the mix, play nothing */
extern int host_window_test;
void host_log(const char *format,...);
double host_seconds(void);
uint32_t host_page_version(uint32_t address,uint32_t bytes);
void host_pages_changed(void); /* CPU may have written since the last draw */
void host_window_open(int hidden);
/* Window thread: shows the current picture again (resize, uncover). */
void host_gpu_repaint(void);
/* Host pad (window thread feeds it). */
void host_pad_key(uint32_t key,int down);
void host_pad_mouse(long dx,long dy);
/* Pointer position, 0..65535 across the screen (remote control, tablets). */
void host_pad_absolute(long x,long y,int whole_desktop);
void host_pad_pointer_reset(void); /* the next position only sets the start */
void host_pad_button(uint32_t button,int down);
void host_pad_wheel(int steps);
void host_pad_focus(int focused);
int host_pad_wants_mouse(void);
void host_pad_script(const char *path);
#endif
