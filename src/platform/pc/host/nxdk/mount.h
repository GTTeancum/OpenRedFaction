#ifndef RF_HOST_NXDK_MOUNT_H
#define RF_HOST_NXDK_MOUNT_H
#include <windows.h>
#include <stdbool.h>
bool nxMountDrive(char letter,const char *path);
bool nxUnmountDrive(char letter);
#endif
