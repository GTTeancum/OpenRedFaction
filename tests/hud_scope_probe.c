/* The sights' overlay with stand-in bitmaps, for tools/verify_hud_scope.py. */
#include "../src/core/hud_scope.c"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    static unsigned char pixel[4];static rf_image strip={.width=40,.height=128,.rgba=pixel};
    struct {uint32_t kind,width,height;float zoom;} in;rf_hud_scope_assets a={0};rf_hud_scope_quad q[RF_HUD_SCOPE_QUADS];uint32_t count;
    a.images[0]=a.images[1]=(rf_image){.width=128,.height=128,.rgba=pixel};
    a.marks[0]=a.marks[1]=a.marks[2]=(rf_particle_animation){.images=&strip,.count=1};
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        uint32_t i;if(rf_hud_scope_compose(&a,in.kind,in.width,in.height,in.zoom,0,1,q,RF_HUD_SCOPE_QUADS,&count))return 1;
        fwrite(&count,4,1,stdout);
        for(i=0;i<count;i++){uint32_t image=q[i].image!=NULL;fwrite(q[i].xywh,16,1,stdout);fwrite(q[i].uv,16,1,stdout);fwrite(&q[i].argb,4,1,stdout);fwrite(&image,4,1,stdout);}
    }
    return 0;
}
