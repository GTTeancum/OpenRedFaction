/* stdin: center[3], right[3], radius, alpha, normal y, flags, portal, count, points. */
#include "rf/shadow.h"
#include <stdio.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#endif
int main(void)
{
    float in[9],points[32][3],out[RF_SHADOW_VERTICES][3],uv[RF_SHADOW_VERTICES][2];uint32_t word[3],n;rf_shadow s;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(in,4,9,stdin)==9) {
        if(fread(word,4,3,stdin)!=3 || word[2]>32 || fread(points,12,word[2],stdin)!=word[2])return 1;
        if(rf_shadow_build(&s,in,in+3,in[6],in[7]))return 2;
        n=rf_shadow_face(&s,in[8],word[0],(int32_t)word[1],(const float(*)[3])points,word[2],out,uv);
        fwrite(s.planes,4,24,stdout);fwrite(s.light,4,3,stdout);fwrite(&s.tangent,4,2,stdout);fwrite(s.minimum,4,6,stdout);
        fwrite(&n,4,1,stdout);fwrite(out,12,n,stdout);fwrite(uv,8,n,stdout);
    }
    return 0;
}
