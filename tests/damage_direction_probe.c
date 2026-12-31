/* Original-versus-port check for the damage direction arrows (tools/verify_damage_direction.py). */
#include "rf/eye.h"
#include "rf/player.h"
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {float basis[9],travel[3],level[4],seconds,centre[2],size[2],radians;uint32_t sides;} in;
    struct {uint32_t side;float level[4];uint32_t sides;float corner[4][2];} out;uint32_t i;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1){
        if(rf_player_contact_direction(in.travel,in.basis,&out.side))return 1;
        {uint32_t flags=0;rf_player_contact_mark(&flags,in.sides);in.sides=flags;}
        rf_damage_direction_step(in.level,&in.sides,in.seconds);
        for(i=0;i<4;i++)out.level[i]=in.level[i];
        out.sides=in.sides;
        for(i=0;i<4;i++)rf_damage_direction_corner(in.centre,in.size[0],in.size[1],in.radians,i,out.corner[i]);
        if(fwrite(&out,sizeof(out),1,stdout)!=1)return 1;
    }
    return 0;
}
