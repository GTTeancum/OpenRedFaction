/* Original-versus-port check for the final bomb's panel (tools/verify_defuse.py). */
#include "rf/defuse.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {uint32_t open,difficulty,seed,pressed,held;float seconds,left;} in; /* left>0 replaces the timer */
    struct {uint32_t events;rf_defuse_state state;uint32_t count;rf_defuse_item items[RF_DEFUSE_ITEMS];} out={0};
    uint32_t sizes[RF_DEFUSE_PICTURES][2],i;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    for(i=0;i<RF_DEFUSE_PICTURES;i++){sizes[i][0]=20+i;sizes[i][1]=60-i;}
    while(fread(&in,sizeof(in),1,stdin)==1) {
        out.events=0;
        if(in.open)rf_defuse_open(&out.state,in.difficulty,in.seed);
        else {if(in.left>0)out.state.seconds=in.left;out.events=rf_defuse_step(&out.state,in.pressed,in.seconds);}
        out.count=rf_defuse_compose(&out.state,in.held,sizes,out.items);
        if(fwrite(&out,sizeof(out),1,stdout)!=1)return 1;
    }
    return 0;
}
