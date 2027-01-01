/* stdin: one case, an update of a list of particles among up to four characters. */
#include "rf/effect.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {uint32_t particles,targets;rf_particle particle[40];rf_particle_burn_target target[4];} in;uint32_t i,k;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        struct {uint32_t hit[40];float amount[40];} out;uint32_t turn=0;memset(&out,0,sizeof(out));
        for(i=0;i<in.particles && i<40;i++) {
            if(!rf_particle_burn_turn(in.particle+i,&turn,out.amount+i))continue;
            out.hit[i]=0x100;for(k=0;k<in.targets && k<4;k++)out.hit[i]|=rf_particle_burns(in.particle+i,out.amount[i],in.target+k)<<k;
        }
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
