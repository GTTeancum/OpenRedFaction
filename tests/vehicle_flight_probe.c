/* stdin: a submarine or a fighter and its pilot's hand; stdout: its next velocity and position. */
#include "rf/vehicle_submersible.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
static int open_way(void *c,const rf_vehicle_rigid_state *s,const rf_vehicle_rigid_proposal *p,uint32_t *allowed)
{(void)c;(void)s;(void)p;*allowed=1;return RF_OK;}
static int free_way(void *c,const rf_vehicle_rigid_state *s,const rf_vehicle_rigid_proposal *p,rf_vehicle_rigid_proposal *out)
{(void)c;(void)s;*out=*p;return RF_OK;}
int main(void)
{
    struct {rf_vehicle_rigid_state s;rf_vehicle_submersible_parameters p;rf_vehicle_submersible_command c;float dt;} in;
    const rf_vehicle_submersible_backend ways={0,open_way,free_way};rf_vehicle_submersible_result result;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){
        if(rf_vehicle_submersible_step(&in.s,&in.p,&in.c,in.dt,&ways,&result))return 1;
        fwrite(in.s.velocity,12,1,stdout);fwrite(in.s.position,12,1,stdout);
    }
    return 0;
}
