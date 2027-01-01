/* stdin: a look, where it is from, its target and a draw; stdout: the throw. */
#include "rf/weapon.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {float look[9],from[3],target[3];uint32_t draw;} in;float out[3];
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){rf_grenade_character_aim(in.look,in.from,in.target,in.draw,out);fwrite(out,sizeof(out),1,stdout);}
    return 0;
}
