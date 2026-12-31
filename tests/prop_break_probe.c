#include "rf/clutter_damage.h"
#include "rf/entity_assets.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: class flags, killing type, has remains, explosion, particles, now, class timer, splintered, deadline, seed; base 3, forward 3.
 * out: actions, class timer, splintered, deadline, shards, random state */
int main(void)
{
    int32_t h[10];float v[6];
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(h,sizeof(h),1,stdin)==1) {
        rf_prop_break state={(uint32_t)h[7],h[8]};rf_random_state random={(uint32_t)h[9]};uint32_t actions,i;int32_t timer=h[6];
        if(fread(v,sizeof(v),1,stdin)!=1)return 2;
        if(rf_prop_break_step((uint32_t)h[0],h[1],(uint32_t)h[2],h[3],(uint32_t)h[4],h[5],&timer,&state,&actions))return 1;
        fwrite(&actions,4,1,stdout);fwrite(&timer,4,1,stdout);fwrite(&state,8,1,stdout);
        if(actions&RF_PROP_SHARDS)for(i=0;i<16;i++) {
            rf_particle_spawn p;if(rf_prop_glass_shard(v,v+3,&random,&p))return 1;
            fwrite(p.position,44,1,stdout);fwrite(&p.frame_count,16,1,stdout); /* all but the bitmap */
        }
        fwrite(&random,4,1,stdout);
    }
    return 0;
}
