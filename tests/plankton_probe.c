/* stdin: the case below. */
#include "rf/effect.h"
#include "rf/physics.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {uint32_t seed,start,turn,wet;float eye[3],forward[3],surface,seconds,drift[3];rf_physics_force_region region;rf_plankton_mote motes[16];} in;
    struct {uint32_t seed,milliseconds,drawn;float drift[3];rf_plankton_mote motes[16];} out;uint32_t i;rf_random_state random;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        random.value=in.seed;out.milliseconds=out.drawn=0;
        if(in.start)rf_plankton_start(in.motes,16,&random);
        else {
            if(in.turn && rf_plankton_drift(&random,in.drift,&out.milliseconds))return 1;
            for(i=0;i<16;i++)out.drawn|=rf_plankton_step(in.motes+i,in.eye,in.forward,in.surface,in.drift,&in.region,in.wet,in.seconds,&random)<<i;
        }
        out.seed=random.value;
        for(i=0;i<3;i++)out.drift[i]=in.drift[i];for(i=0;i<16;i++)out.motes[i]=in.motes[i];
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
