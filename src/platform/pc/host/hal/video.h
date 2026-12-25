#ifndef RF_HOST_HAL_VIDEO_H
#define RF_HOST_HAL_VIDEO_H
#include <xboxkrnl/xboxkrnl.h>
#define VIDEO_MODE_720P 0x20000
#define VIDEO_MODE_480P 0x80000
#define VIDEO_ADAPTER_MASK 0xFF
#define AV_PACK_HDTV 0x04
#define REFRESH_DEFAULT 0
typedef struct _VIDEO_MODE {int width,height,bpp,refresh;} VIDEO_MODE;
DWORD XVideoGetEncoderSettings(void);
unsigned char *XVideoGetFB(void);
VIDEO_MODE XVideoGetMode(void);
BOOL XVideoSetMode(int width,int height,int bpp,int refresh);
void XVideoSetFlickerFilter(int level);
void XVideoSetSoftenFilter(BOOL enable);
#endif
