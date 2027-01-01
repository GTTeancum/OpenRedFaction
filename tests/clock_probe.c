/* stdin: position[3], basis[9], radius, seconds. */
#include "rf/clutter.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    float in[14],points[4][3],uv[4][2];uint32_t hand;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(in,4,14,stdin)==14)for(hand=0;hand<3;hand++) {
        if(rf_clutter_clock_hand(in,in+3,in[12],in[13],hand,points,uv))return 1;
        fwrite(points,48,1,stdout);fwrite(uv,32,1,stdout);
    }
    return 0;
}
