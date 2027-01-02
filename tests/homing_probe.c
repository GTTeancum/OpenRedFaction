/* stdin: a missile, its turn time and target; stdout: its velocity and whether it bursts. */
#include "../src/diagnostic/scene_submarine_homing.inc"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
static int seen(void *c,const float *a,const float *b,uint32_t t,uint32_t s,uint32_t d,uint32_t *clear)
{(void)c;(void)a;(void)b;(void)t;(void)s;(void)d;*clear=1;return RF_OK;}
int main(void)
{
    struct {float position[3],velocity[3],target[3],turn,dt;} in;struct {float velocity[3];uint32_t bursts;} out;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){
        scene_submarine_weapon_definition d={0};scene_submarine_weapon_round r={0};scene_submarine_homing_candidate c={9,1,1,1,{0}};uint32_t target;
        d.turn_seconds=in.turn;d.view_degrees=90;d.scan_range=50;d.lifetime=10;r.flight.active=1;r.flight.remaining=5;r.target=9;
        memcpy(r.flight.position,in.position,12);memcpy(r.flight.velocity,in.velocity,12);memcpy(c.position,in.target,12);
        if(scene_submarine_homing_step(&r,&d,in.dt,&c,1,seen,NULL,&target))return 1;
        memcpy(out.velocity,r.flight.velocity,12);out.bursts=r.flight.remaining<1;fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
