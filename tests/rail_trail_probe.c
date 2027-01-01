/* stdin: muzzle, direction, speed, seconds (float), steps, steps in flight (u32). */
#include "rf/bolt.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {float muzzle[3],direction[3],speed,seconds;uint32_t steps,flying;} in;struct {uint32_t alive;float corners[2][3][3];unsigned char color[4];} out;rf_rail_trail t;uint32_t i;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        if(rf_rail_trail_start(in.muzzle,in.direction,in.speed,&t))return 1;
        for(i=0,out.alive=1;i<in.steps && out.alive;i++)out.alive=rf_rail_trail_step(&t,in.seconds,i<in.flying);
        rf_rail_trail_shape(&t,out.corners,out.color);fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
