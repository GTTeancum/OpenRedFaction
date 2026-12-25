/* The pbkit calls renderer.c uses. Commands are run when a block ends, so
 * the "GPU" is never busy. Register names come from the NXDK's nv_regs.h. */
#ifndef RF_HOST_PBKIT_H
#define RF_HOST_PBKIT_H
#include <xboxkrnl/xboxkrnl.h>
#include <stdbool.h>
#include <stdint.h>
#include <nv_regs.h>
#define PBKIT_PUSHBUFFER_SIZE (512*1024)
int pb_init(void);
void pb_kill(void);
void pb_reset(void);
int pb_busy(void);
int pb_finished(void);
void pb_show_front_screen(void);
void pb_set_color_format(unsigned format,bool swizzled);
DWORD pb_get_vbl_counter(void);
DWORD pb_wait_for_vbl(void);
void pb_target_back_buffer(void);
void pb_target_buffer(DWORD address,DWORD width,DWORD height,DWORD pitch);
DWORD *pb_back_buffer(void);
DWORD pb_back_buffer_width(void);
DWORD pb_back_buffer_height(void);
DWORD pb_back_buffer_pitch(void);
void pb_fill(int x,int y,int w,int h,DWORD color);
void pb_erase_depth_stencil_buffer(int x,int y,int w,int h);
uint32_t *pb_begin(void);
void pb_end(uint32_t *end);
#define pb_push(p,command,count) (*(p)=((uint32_t)(count)<<18)|(uint32_t)(command))
static __inline uint32_t *pb_push1(uint32_t *p,DWORD command,DWORD a){pb_push(p,command,1);p[1]=a;return p+2;}
static __inline uint32_t *pb_push3f(uint32_t *p,DWORD command,float a,float b,float c)
{float v[3];v[0]=a;v[1]=b;v[2]=c;pb_push(p,command,3);memcpy(p+1,v,12);return p+4;}
static __inline uint32_t *pb_push4f(uint32_t *p,DWORD command,float a,float b,float c,float d)
{float v[4];v[0]=a;v[1]=b;v[2]=c;v[3]=d;pb_push(p,command,4);memcpy(p+1,v,16);return p+5;}
/* The picture on screen (PCRTC_START on the console). read copies it into
 * console memory first; written shows what the CPU drew into it. */
uint32_t rf_host_scanout(void);
void rf_host_front_read(void);
void rf_host_front_written(void);
#endif
