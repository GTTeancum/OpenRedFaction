/* stdin: center[2], edge[2], mirrored (u32), seconds. */
#include "rf/eye.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {float center[2],edge[2];uint32_t mirrored;float seconds;} in;float lines[8][4];
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){rf_switch_brackets(in.center,in.edge,in.mirrored,in.seconds,lines);fwrite(lines,sizeof(lines),1,stdout);}
    return 0;
}
