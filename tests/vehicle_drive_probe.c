/* stdin: a hull on its springs and what its driver asks; stdout: its next step. */
#include "rf/vehicle_rigid.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {rf_vehicle_rigid_state s;rf_vehicle_rigid_parameters p;rf_vehicle_rigid_command c;rf_vehicle_rigid_support g;float dt;} in;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){
        rf_vehicle_rigid_proposal out;if(rf_vehicle_rigid_propose(&in.s,&in.p,&in.c,&in.g,in.dt,&out))return 1;
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
