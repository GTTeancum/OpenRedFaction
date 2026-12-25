/* Force-included when MSVC compiles the shared game code for the PC builds:
 * maps the few GCC/Clang spellings it uses. */
#ifndef RF_MSVC_COMPAT_H
#define RF_MSVC_COMPAT_H
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#define __attribute__(x)
#define __builtin_return_address(n) ((n),_ReturnAddress())
#ifndef RF_HOST_CLOCK /* the Xbox host (src/platform/pc/host) supplies a 733 MHz clock */
#define __builtin_ia32_rdtsc() __rdtsc()
#endif
#define __builtin_ia32_sfence() ((void)0)
#endif
#endif
