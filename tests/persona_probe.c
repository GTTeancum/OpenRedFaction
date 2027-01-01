/* stdin: fade, target, seconds (float), top, lowered, width (i32), three colors (u32). */
#include "rf/eye.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {float fade,target,seconds;int32_t top,lowered,width;uint32_t colors[3];} in;rf_persona_box box;float fade;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        fade=rf_persona_fade(in.fade,in.target,in.seconds);
        rf_persona_box_layout(fade,in.top,in.lowered,in.width,in.colors[0],in.colors[1],in.colors[2],&box);fwrite(&fade,4,1,stdout);fwrite(&box,sizeof(box),1,stdout);
    }
    return 0;
}
