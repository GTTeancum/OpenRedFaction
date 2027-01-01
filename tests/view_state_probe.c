/* rf_player_weapon_choose and the blend of the states, for tools/verify_view_state.py. */
#include "rf/player_weapon.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {uint32_t fresh,clips,firing,running;float command[3],elapsed;} in;
    rf_motion_controller c={0};rf_motion_playback_state state;rf_motion_playback_resource r[3]={{{0}}};uint32_t i,k;
#ifdef _WIN32
    _setmode(0,_O_BINARY);_setmode(1,_O_BINARY);
#endif
    for(i=0;i<3;i++){r[i].looping=1;r[i].comparison=(rf_motion_weight_envelope){1,0,4800,1,1};}
    while(fread(&in,sizeof(in),1,stdin)==1) {
        int32_t motions[23];rf_player_weapon_motion m={in.firing,in.running,{in.command[0],in.command[1],in.command[2]}};
        struct {int32_t current,next;float duration,elapsed,weight[3];} out={0};
        for(i=0;i<23;i++)motions[i]=i<3 && in.clips>>i&1?(int32_t)i:-1;
        if(in.fresh){c=(rf_motion_controller){.next=-1};rf_motion_playback_initialize(&state);for(i=0;i<3;i++)r[i].references=0;}
        if(rf_player_weapon_choose(&c,motions,&m) || rf_motion_apply_controller(&c,motions,in.elapsed,&state,r,3))return 1;
        out.current=c.current;out.next=c.next;out.duration=c.duration;out.elapsed=c.elapsed;
        for(i=0;i<state.completion.active.count;i++){k=(uint32_t)state.completion.active.slots[i].motion;out.weight[k]=state.completion.active.slots[i].weight;}
        fwrite(&out,sizeof(out),1,stdout);
    }
    return 0;
}
