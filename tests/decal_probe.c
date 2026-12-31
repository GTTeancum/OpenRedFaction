#include "rf/decal.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
/* face cases: position, basis, extent, tiling, flags, plane, bounds, face
 * flags, portal, count, 8 vertices -> count, 25 points, 25 uv.
 * orient cases: position, basis, extent, tiling, flags, turn, faces[4]. */
typedef struct face_in {float plane[4],minimum[3],maximum[3];uint32_t flags;int32_t portal;uint32_t count;float v[8][3];} face_in;
typedef struct decal_in {float position[3],basis[9],extent[3],tiling;uint32_t flags;} decal_in;
static rf_decal make(const decal_in *in)
{
    rf_decal d={0};memcpy(d.position,in->position,12);memcpy(d.basis,in->basis,36);memcpy(d.extent,in->extent,12);
    d.tiling=in->tiling;d.flags=in->flags;return d;
}
int main(void)
{
    uint32_t kind,i,k;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(&kind,4,1,stdin)==1) {
        decal_in in;rf_decal d;if(fread(&in,sizeof(in),1,stdin)!=1)return 1;
        d=make(&in);
        if(!kind) {
            face_in f;struct {uint32_t count;float p[25][3],uv[25][2];} out={0};if(fread(&f,sizeof(f),1,stdin)!=1)return 1;
            rf_decal_prepare(&d);
            out.count=rf_decal_clip(&d,f.plane,f.minimum,f.maximum,f.flags,f.portal,(const float (*)[3])f.v,f.count,out.p);
            if(out.count && !(d.flags&RF_DECAL_LEVEL))rf_decal_uv(&d,(const float (*)[3])out.p,out.count,out.uv);
            else if(out.count)rf_decal_uv(&d,(const float (*)[3])f.v,f.count,out.uv);
            fwrite(&out,sizeof(out),1,stdout);
        } else {
            face_in f[4];float turn[3],sum[3]={0};if(fread(turn,12,1,stdin)!=1 || fread(f,sizeof(f),1,stdin)!=1)return 1;
            for(i=0;i<4;i++)if(rf_decal_near(&d,f[i].plane,f[i].minimum,f[i].maximum,f[i].flags,f[i].portal,(const float (*)[3])f[i].v,f[i].count))
                for(k=0;k<3;k++)sum[k]+=f[i].plane[k];
            rf_decal_orient(&d,sum,turn);rf_decal_prepare(&d);
            fwrite(d.basis,36,1,stdout);fwrite(d.planes,96,1,stdout);fwrite(d.minimum,24,1,stdout);
        }
    }
    return 0;
}
