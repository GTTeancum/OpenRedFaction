#include "rf/weapon.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: kind, seed; velocity 3, normal 3, cosine  |  plane 4, start 3, delta 3  |  power, depth (padded to 10) */
int main(void)
{
    struct {uint32_t kind,seed;float v[10];} c;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(&c,sizeof(c),1,stdin)==1) {
        struct {uint32_t done;float out[3];uint32_t seed;} r;rf_random_state random={c.seed};
        memset(&r,0,sizeof(r));
        if(!c.kind){if(rf_round_ricochet(c.v,c.v+3,c.v[6],&random,r.out,&r.done))return 1;}
        else if(c.kind==1)r.done=rf_collision_exit_plane(c.v,c.v+4,c.v+7,r.out);
        else {r.out[0]=c.v[0];r.done=rf_round_pierce(r.out,c.v[1]);}
        r.seed=random.value;fwrite(&r,sizeof(r),1,stdout);
    }
    return 0;
}
