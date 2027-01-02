/* stdin: a model's corners and mass; stdout: the inverse inertia of its box. */
#include "rf/vehicle_rigid.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    float in[7],out[9];
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(in,sizeof(in),1,stdin)==1){
        if(rf_vehicle_box_inertia(in,in+3,in[6],out))return 1;
        fwrite(out,sizeof(out),1,stdout);
    }
    return 0;
}
