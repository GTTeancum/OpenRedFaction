/* The SDK header plus Xbox drive names and a 1 ms tick, as on the console. */
#ifndef RF_HOST_WINDOWS_H
#define RF_HOST_WINDOWS_H
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <../um/windows.h>
#ifndef RF_HOST_IMPLEMENTATION
/* The game uses these as ordinary names. */
#undef near
#undef far
#undef NEAR
#undef FAR
#define NEAR
#define FAR
#endif
HANDLE rf_host_CreateFileA(LPCSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
DWORD rf_host_GetFileAttributesA(LPCSTR);
BOOL rf_host_GetFileAttributesExA(LPCSTR,GET_FILEEX_INFO_LEVELS,LPVOID);
DWORD rf_host_ticks(void);
#ifndef RF_HOST_IMPLEMENTATION
#undef CreateFileA
#undef GetFileAttributesA
#undef GetFileAttributesExA
#define CreateFileA rf_host_CreateFileA
#define GetFileAttributesA rf_host_GetFileAttributesA
#define GetFileAttributesExA rf_host_GetFileAttributesExA
#define GetTickCount rf_host_ticks
#endif
#endif
