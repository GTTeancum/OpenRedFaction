#include "rf/model_file.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: offset 3, vertex 3, plane 4 -> the placed vertex and plane */
int main(void)
{
    float in[10];
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(in,sizeof(in),1,stdin)==1) {
        rf_static_render_lod lod={0};rf_model_vertex vertex={0};float plane[1][4];uint32_t k;
        for(k=0;k<3;k++)vertex.position[k]=in[3+k];
        for(k=0;k<4;k++)plane[0][k]=in[6+k];
        lod.geometry.vertices=&vertex;lod.geometry.vertex_count=1;lod.geometry.triangle_count=1;lod.planes=plane;
        if(rf_static_render_lod_place(&lod,in))return 1;
        fwrite(vertex.position,12,1,stdout);fwrite(plane,16,1,stdout);
    }
    return 0;
}
