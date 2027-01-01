/* stdin: an rf_visibility_camera, head, its width, tail, its width. */
#include "rf/visibility.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {rf_visibility_camera camera;float head[3],head_width,tail[3],tail_width;} in;rf_particle_screen_polygon out;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        if(rf_particle_laser(&in.camera,in.head,in.head_width,in.tail,in.tail_width,&out))return 1;
        fwrite(&out,4+4*sizeof(out.vertices[0]),1,stdout);
    }
    return 0;
}
