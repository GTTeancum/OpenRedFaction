/* Binary stdin/stdout adapter for tools/verify_glass.py; one record per call. */
#include "rf/glass.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
typedef struct pane {float corners[4][3],uv[4][2],normal[3],point[3],direction[3];uint32_t directed,seed;} pane;
typedef struct blast {float life,minimum[3],maximum[3],center[3],radius,damage;} blast;
typedef struct contact {float velocity[3],point[3],normal[3],dt,gravity;int32_t bounces;uint32_t seed;} contact;
static void put(const void *p,size_t n){fwrite(p,1,n,stdout);}
static void put_shard(const rf_glass_shard *s)
{
    uint32_t k;put(s->position,12);put(s->basis,36);put(s->velocity,12);put(s->axis,12);put(&s->spin,4);put(&s->radius,4);
    put(&s->bounces,4);put(&s->hang,4);for(k=0;k<4;k++){put(s->corners[k],12);put(s->uv[k],8);}
}
int main(int argc,char **argv)
{
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    if(argc<2)return 2;
    if(!strcmp(argv[1],"pane")) {
        pane p;while(fread(&p,sizeof(p),1,stdin)==1) {
            rf_glass_grid g={0};rf_random_state r={p.seed};uint32_t i,j,n;int status=rf_glass_grid_open(p.corners,p.uv,p.normal,&r,&g);
            n=status?0:(g.count[0]-1)*(g.count[1]-1);put(&status,4);put(g.count,8);put(&n,4);
            for(i=0;n && i+1<g.count[0];i++)for(j=0;j+1<g.count[1];j++) {
                rf_glass_shard s={0};if(rf_glass_shard_open(&g,i,j,&r,&s) ||
                    rf_glass_shard_launch(&s,p.point,p.directed?p.direction:NULL,&r))return 1;
                put_shard(&s);
            }
            put(&r.value,4);
        }
    } else if(!strcmp(argv[1],"blast")) {
        blast b;while(fread(&b,sizeof(b),1,stdin)==1) {
            uint32_t broken=9;if(rf_glass_blast(&b.life,b.minimum,b.maximum,b.center,b.radius,b.damage,&broken))return 1;
            put(&b.life,4);put(&broken,4);
        }
    } else {
        contact c;while(fread(&c,sizeof(c),1,stdin)==1) {
            rf_glass_shard s={0};rf_random_state r={c.seed};uint32_t settled=9;s.bounces=c.bounces;memcpy(s.velocity,c.velocity,12);
            if(rf_glass_shard_contact(&s,c.point,c.normal,c.dt,c.gravity,&r,&settled))return 1;
            put_shard(&s);put(&settled,4);put(&r.value,4);
        }
    }
    return 0;
}
