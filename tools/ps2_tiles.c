/* rf_ps2_tiles <in> <out>: decodes the MPEG-2 pictures inside a PS2 menu
 * sheet (tools/ps2_peg.py, format 2) with the project's own intra decoder.
 * in: count, then per tile a byte length and its sequence. out: per tile
 * width, height and RGB rows. Numbers are little-endian 32-bit. Colours:
 * ITU-R BT.601 studio range, each chroma sample covering 2x2 pixels. */
#include "rf/mpeg2_intra.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t get32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void put32(FILE *f,uint32_t v){uint8_t b[4]={(uint8_t)v,(uint8_t)(v>>8),(uint8_t)(v>>16),(uint8_t)(v>>24)};fwrite(b,1,4,f);}
static uint8_t clamp(int32_t v){v=(v+(1<<15))>>16;return (uint8_t)(v<0?0:v>255?255:v);}
int main(int argc,char **argv)
{
    static uint8_t row[4096*3];FILE *f;uint8_t *data;long size;uint32_t count,i,at=4,x,y;int failed=0;
    if(argc!=3)return 2;
    f=fopen(argv[1],"rb");if(!f)return 3;
    fseek(f,0,SEEK_END);size=ftell(f);rewind(f);
    data=size>=4?malloc((size_t)size):NULL;if(!data || fread(data,1,(size_t)size,f)!=(size_t)size){fclose(f);free(data);return 3;}
    fclose(f);f=fopen(argv[2],"wb");if(!f){free(data);return 4;}
    count=get32(data);
    for(i=0;i<count && !failed;i++) {
        rf_mpeg2_intra d;uint32_t bytes,done=0;
        if(at+4>(uint32_t)size || (bytes=get32(data+at))>(uint32_t)size-at-4){failed=5;break;}
        at+=4;if(rf_mpeg2_intra_open(&d,1024,1024)){failed=6;break;}
        if(rf_mpeg2_intra_decode(&d,data+at,bytes,&done) || !done || d.errors)failed=7;
        at+=bytes;
        if(!failed) {
            put32(f,d.width);put32(f,d.height);
            for(y=0;y<d.height;y++) {
                for(x=0;x<d.width;x++) {
                    int32_t l=(d.planes[0][y*d.stride[0]+x]-16)*76309,u=d.planes[1][y/2*d.stride[1]+x/2]-128,v=d.planes[2][y/2*d.stride[2]+x/2]-128;
                    row[x*3]=clamp(l+104597*v);row[x*3+1]=clamp(l-25675*u-53279*v);row[x*3+2]=clamp(l+132201*u);
                }
                fwrite(row,3,d.width,f);
            }
        }
        rf_mpeg2_intra_close(&d);
    }
    if(failed)fprintf(stderr,"tile %u: error %d\n",i,failed);
    free(data);if(fclose(f) && !failed)failed=4;
    return failed;
}
