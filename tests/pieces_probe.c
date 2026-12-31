#include "rf/pieces.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* case: kind, seed, flag, material; floats: point 3, basis 9, axis 3, carrier 3, a, b, c */
int main(void)
{
    uint32_t head[4];float v[21];
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(head,sizeof(head),1,stdin)==1) {
        rf_random_state random={head[1]};rf_piece_spawn out;int status;
        if(head[0]==4) { /* a contact: mass, coefficients 0 and 2, surface pair, body 21, point, normal, gravity */
            rf_physics_body_state s={0};rf_physics_solid_response response;float c[35];
            if(fread(c,sizeof(c),1,stdin)!=1)return 2;
            s.flags=0x80000111u;s.state_124=0x1000;s.mass=c[0];s.coefficients[0]=c[1];s.coefficients[2]=c[2];
            memcpy(s.position,c+5,12);memcpy(s.velocity,c+8,12);memcpy(s.vector_c8,c+11,12);memcpy(s.mass_vector_d4,c+14,12);
            memcpy(s.world_tensor,c+17,36);
            if(rf_physics_piece_contact(&s,c+26,c+29,c+32,c[3],c[4],&random,&response))return 3;
            fwrite(s.coefficients,4,1,stdout);fwrite(s.velocity,12,1,stdout);fwrite(s.vector_c8,12,1,stdout);
            fwrite(s.mass_vector_d4,12,1,stdout);fwrite(&s.flags,4,1,stdout);fwrite(&random,4,1,stdout);continue;
        }
        if(fread(v,sizeof(v),1,stdin)!=1)return 2;
        if(head[0]==0)status=rf_piece_shell(v,v+12,v[18],v+3,v+15,head[2],&random,&out);
        else if(head[0]==1)status=rf_piece_clip(v,v+3,v+15,&out);
        else if(head[0]==2)status=rf_piece_helmet(v,v+3,v+12,v+15,&random,&out);
        else status=rf_piece_wreck(v,v+3,head[3],head[2]&1,v+12,v[18],v[19],v[20],head[2]>>1,&random,&out);
        if(status)return 1;
        fwrite(&out,sizeof(out),1,stdout);fwrite(&random,4,1,stdout);
    }
    return 0;
}
