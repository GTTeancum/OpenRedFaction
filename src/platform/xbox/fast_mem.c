/* Word-wide memcpy/memset/memmove for the Xbox build.
 *
 * NXDK's PDCLib implements all three as one-byte-per-iteration C loops
 * (lib/pdclib/functions/string/memcpy.c, memset.c, memmove.c). Every bulk copy
 * in the game goes through them: Driller lighting stage copies (~2 MiB each
 * way per bite measured at ~20 ms each on the console), level loading and
 * movie frame upload. These definitions take precedence over the library
 * archive members at link time. Semantics match the C standard; the x86 string
 * instructions (rep movsl/stosl, fast-string capable on the Pentium III) do the
 * work, and inline assembly keeps the compiler from turning the bodies back
 * into calls to themselves. The direction flag is clear on entry per the
 * Win32/i386 calling convention and is restored before returning. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

void *memcpy(void *restrict destination,const void *restrict source,size_t n)
{
    void *d=destination;const void *s=source;
    if(n>=32) {
        size_t lead=(size_t)(-(uintptr_t)d)&3u,words;
        n-=lead;
        __asm__ volatile("rep movsb":"+D"(d),"+S"(s),"+c"(lead)::"memory");
        words=n>>2;n&=3u;
        __asm__ volatile("rep movsl":"+D"(d),"+S"(s),"+c"(words)::"memory");
    }
    __asm__ volatile("rep movsb":"+D"(d),"+S"(s),"+c"(n)::"memory");
    return destination;
}

void *memset(void *destination,int value,size_t n)
{
    void *d=destination;uint32_t v=(unsigned char)value;
    v|=v<<8;v|=v<<16;
    if(n>=32) {
        size_t lead=(size_t)(-(uintptr_t)d)&3u,words;
        n-=lead;
        __asm__ volatile("rep stosb":"+D"(d),"+c"(lead):"a"(v):"memory");
        words=n>>2;n&=3u;
        __asm__ volatile("rep stosl":"+D"(d),"+c"(words):"a"(v):"memory");
    }
    __asm__ volatile("rep stosb":"+D"(d),"+c"(n):"a"(v):"memory");
    return destination;
}

void *memmove(void *destination,const void *source,size_t n)
{
    unsigned char *d=destination;const unsigned char *s=source;
    if(!n || d==s)return destination;
    if(d<s || d>=s+n)return memcpy(destination,source,n);
    /* Overlapping with the destination above the source: copy backwards. */
    d+=n-1;s+=n-1;
    __asm__ volatile("std\n\trep movsb\n\tcld":"+D"(d),"+S"(s),"+c"(n)::"memory","cc");
    return destination;
}
