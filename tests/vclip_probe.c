#include "rf/entity_assets.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: seed, count, clip flags, emitter flags, directed; floats: offset 3, authored
 * direction 3, spread, speeds 2, spawn radius, lives 2, radii 2, position 3, direction 3, scale */
/* case: seed; origin, start, end */
static int bubbles(void)
{
    uint32_t seed;float v[9];
    while(fread(&seed,4,1,stdin)==1) {
        rf_random_state random={seed};rf_particle_spawn p;float count;uint32_t i,n;
        if(fread(v,sizeof(v),1,stdin)!=1)return 2;
        count=rf_bullet_bubbles(v,v+3,v+6);n=(uint32_t)count;fwrite(&n,4,1,stdout);
        for(i=0;i<n;i++) {
            if(rf_bullet_bubble(v+3,v+6,count,i,&random,&p))return 1;
            fwrite(p.position,44,1,stdout);fwrite(&p.frame_count,16,1,stdout); /* all but the bitmap */
        }
        fwrite(&random,4,1,stdout);
    }
    return 0;
}
/* case: seed; muzzle */
static int muzzle(void)
{
    uint32_t seed;float v[3];
    while(fread(&seed,4,1,stdin)==1) {
        rf_random_state random={seed};rf_particle_spawn p;uint32_t i;
        if(fread(v,sizeof(v),1,stdin)!=1)return 2;
        for(i=0;i<30;i++) {
            if(rf_muzzle_bubble(v,&random,&p))return 1;
            fwrite(p.position,44,1,stdout);fwrite(&p.frame_count,16,1,stdout);
        }
        fwrite(&random,4,1,stdout);
    }
    return 0;
}
int main(int count,char **arguments)
{
    uint32_t head[5];float v[21];
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    if(count>1 && !strcmp(arguments[1],"bubbles"))return bubbles();
    if(count>1 && !strcmp(arguments[1],"muzzle"))return muzzle();
    while(fread(head,sizeof(head),1,stdin)==1) {
        static rf_vclip_definition clip;rf_random_state random={head[0]};rf_particle_spawn p;uint32_t n,i;
        if(fread(v,sizeof(v),1,stdin)!=1)return 2;
        memset(&clip,0,sizeof(clip));clip.has_particle=1;clip.particle_count=(int32_t)head[1];clip.flags=head[2];clip.particle.flags.emitter=head[3];
        memcpy(clip.particle.position,v,12);memcpy(clip.particle.direction,v+3,12);clip.particle.direction_random=v[6];
        clip.particle.min_velocity=v[7];clip.particle.max_velocity=v[8];clip.particle.spawn_radius=v[9];
        clip.particle.min_life=v[10];clip.particle.max_life=v[11];clip.particle.min_radius=v[12];clip.particle.max_radius=v[13];
        n=rf_vclip_particle_births(&clip,v[20]);fwrite(&n,4,1,stdout);
        for(i=0;i<n;i++) {
            if(rf_vclip_particle(&clip,v+14,head[4]?v+17:NULL,v[20],&random,&p))return 1;
            fwrite(p.position,12,1,stdout);fwrite(p.velocity,12,1,stdout);fwrite(&p.radius,4,1,stdout);fwrite(&p.life,4,1,stdout);
        }
        fwrite(&random,4,1,stdout);
    }
    return 0;
}
