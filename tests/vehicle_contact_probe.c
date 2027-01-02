/* stdin: a hull and what it meets; stdout: its velocity and momentum after the contact. */
#include "rf/vehicle_rigid.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {rf_vehicle_rigid_state s;rf_vehicle_rigid_parameters p;rf_vehicle_rigid_hit h;} in;struct {float velocity[3],momentum[3],speed;} out;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){
        if(rf_vehicle_rigid_contact(&in.s,&in.p,&in.h,&out.speed))return 1;
        memcpy(out.velocity,in.s.velocity,12);memcpy(out.momentum,in.s.momentum,12);fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
