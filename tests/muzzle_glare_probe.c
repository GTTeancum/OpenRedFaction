#include "rf/glare.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: cone,intensity,radius,length, position, direction, camera, forward, fov */
int main(void)
{
    float in[17];
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(in,sizeof(in),1,stdin)==1) {
        rf_glare_definition d={{0}};rf_glare_muzzle out;
        d.cone_degrees=in[0];d.intensity=in[1];d.radius_distance=in[2];d.length=in[3];
        if(rf_glare_muzzle_prepare(&d,in+4,in+7,in+10,in+13,in[16],&out))return 1;
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
