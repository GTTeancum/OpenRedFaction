#include "rf/weapon_scope.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* in: restart, alternate, blocked, seconds; out: zoom, fov, look, active, sound */
int main(void)
{
    struct {uint32_t restart,alternate,blocked;float seconds;} in;rf_weapon_scope s={0};rf_weapon_scope_result r;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        struct {float zoom,fov,look;uint32_t active,sound;} out;
        if(in.restart)s=(rf_weapon_scope){0};
        if(rf_weapon_scope_step(&s,in.alternate,1,1,in.blocked,in.seconds,90,&r))return 1;
        out.zoom=s.zoom;out.fov=r.horizontal_fov;out.look=r.look_scale;out.active=r.active;out.sound=r.sound;
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
