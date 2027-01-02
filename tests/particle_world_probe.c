/* stdin: one particle, a push region and what its path and its slide run into.
 * stdout: its update, with the pieces it breaks into. */
#include "rf/particle_pool.h"
#include "rf/physics.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
static struct {float seconds;uint32_t seed,windy,hits[2],liquid;float part,normal[2][3];rf_physics_force_region region;rf_particle particle;} in;
static uint32_t asked,splashes;static float splash_at[3];
static int query(void *context,const float from[3],const float to[3],rf_particle_collision_hit *out)
{
    const uint32_t at=asked++;uint32_t i;(void)context;if(at>1 || !in.hits[at]){out->liquid=0;return RF_OK;}
    out->liquid=!at && out->liquid && in.liquid;out->hit=1;memcpy(out->normal,in.normal[at],12);
    for(i=0;i<3;i++){volatile float d=to[i]-from[i];d=d*in.part;out->point[i]=from[i]+d;}
    return RF_OK;
}
static int splash(void *context,const rf_particle *p,const float at[3]){(void)context;(void)p;++splashes;memcpy(splash_at,at,12);return RF_OK;}
int main(void)
{
    static rf_particle records[RF_PARTICLE_CAPACITY];static rf_particle_list lists[5];
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        struct {int32_t status;uint32_t seed,splashes,count;float at[3];rf_particle p[5];} out;rf_particle_pool pool={0};rf_random_state random={in.seed};
        rf_particle_surroundings around={query,NULL,&in.region,in.windy,splash,NULL};uint32_t index,at;rf_particle_spawn spawn={0};
        memset(&out,0,sizeof(out));asked=splashes=0;memset(splash_at,0,sizeof(splash_at));
        rf_particle_pool_init(&pool,records,lists,5);{rf_random_state none={0};rf_particle_pool_create(&pool,0,&spawn,UINT32_MAX,1,0,&none,&index);}
        {rf_particle *p=records+index;const uint32_t next=p->next,previous=p->previous;*p=in.particle;p->next=next;p->previous=previous;}
        out.status=rf_particle_pool_step_among(&pool,index,in.seconds,NULL,NULL,&around,&random);out.seed=random.value;out.splashes=splashes;memcpy(out.at,splash_at,12);
        for(at=lists[2].next;at<RF_PARTICLE_CAPACITY && out.count<5;at=records[at].next)out.p[out.count++]=records[at];
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
