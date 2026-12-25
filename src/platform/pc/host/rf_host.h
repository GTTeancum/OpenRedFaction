/* Force-included into every game source of the PC build (rf_pc_game).
 *
 * That build runs the Xbox program itself: main.c, renderer.c, audio.c,
 * input.c, the save code and the front end are compiled unchanged. This
 * directory stands in for the console underneath them:
 *   host_system.c  drives (D: = the game folder, R:/S: = its saves folder),
 *                  kernel calls, the 64 MB GPU-visible memory at 0x80000000
 *   host_gpu.c     pbkit: runs the NV2A command stream on Direct3D 9
 *   host_audio.c   nxaudio: APU voices on XAudio2 voices
 *   host_pad.c     SDL controllers: keyboard, mouse and XInput pads
 */
#ifndef RF_HOST_H
#define RF_HOST_H
#define RF_PC_HOST 1
#define RF_HOST_CLOCK 1
#include "../msvc_compat.h"
#include <stdint.h>
#include <stdio.h>
/* Console CPU clock (733.33 MHz), so cycle arithmetic keeps its meaning. */
uint64_t rf_host_cycles(void);
#define __builtin_ia32_rdtsc() rf_host_cycles()
static __inline int rf_host_ffs(uint32_t v){unsigned long i;return _BitScanForward(&i,v)?(int)i+1:0;}
#define __builtin_ffs(v) rf_host_ffs((uint32_t)(v))
/* Xbox drive letters inside file names. */
FILE *rf_host_fopen(const char *path,const char *mode);
int rf_host_remove(const char *path);
int rf_host_rename(const char *from,const char *to);
#ifndef RF_HOST_IMPLEMENTATION
#define fopen rf_host_fopen
#define remove rf_host_remove
#define rename rf_host_rename
#endif
#endif
