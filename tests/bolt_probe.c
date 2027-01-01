/* stdin: the case below. One strand may live before the tick. */
#include "rf/bolt.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {uint32_t seed,strike;float seconds,end[3],basis[9],eye[3];rf_bolt bolt;} in;
    struct {uint32_t seeds[2];rf_bolt bolt;uint32_t pairs;unsigned char color[4];float ribbon[RF_BOLT_PIECES+1][2][3];} out;rf_random_state random;uint32_t i;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        memset(&out,0,sizeof(out));random.value=in.seed;
        rf_bolt_tick(&in.bolt,in.strike?1000:10,in.seconds,in.end,in.basis,&random);out.seeds[0]=random.value;out.bolt=in.bolt;
        for(i=0;i<RF_BOLT_STRANDS && !out.pairs;i++)out.pairs=rf_bolt_ribbon(&in.bolt,i,in.eye,&random,out.ribbon,out.color);
        out.seeds[1]=random.value;fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
