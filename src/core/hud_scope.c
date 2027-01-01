#include "rf/hud_scope.h"
#include "rf/material.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct rf_hud_scope_assets {rf_image images[RF_HUD_SCOPE_COUNT];rf_particle_animation marks[3];uint32_t resident,peak;};
void rf_hud_scope_assets_close(rf_hud_scope_assets *a)
{
    uint32_t i;if(!a)return;
    for(i=0;i<RF_HUD_SCOPE_COUNT;i++)rf_image_close(a->images+i);
    for(i=0;i<3;i++)rf_particle_animation_close(a->marks+i);
    free(a);
}
int rf_hud_scope_assets_open(rf_hud_scope_assets **out,rf_vpp *maps,uint32_t map_count,uint32_t budget)
{
    static const char *const names[]={"scope_zoom_corner256_red.tga","ass2_scope_circle.tga"};
    rf_hud_scope_assets *a;uint32_t i,j;uint64_t required=sizeof(*a)+8192u+2u*128u*128u*4u;int status=RF_RANGE;
    if(!out || *out || !maps || !map_count || map_count>16 || required>budget)return RF_RANGE;
    a=calloc(1,sizeof(*a));if(!a)return RF_IO;a->resident=sizeof(*a);
    for(i=0;i<RF_HUD_SCOPE_COUNT;i++){
        rf_vpp_entry entry;unsigned char header[18];status=RF_NOT_FOUND;
        for(j=0;j<map_count;j++){status=rf_vpp_find(maps+j,names[i],&entry);if(status!=RF_NOT_FOUND)break;}
        if(status)goto fail;
        status=rf_vpp_read(maps+j,&entry,0,header,sizeof(header));if(status)goto fail;
        /* Bound this owner to the inspected original scope-quarter assets. */
        if(header[12]!=128 || header[13] || header[14]!=128 || header[15] || header[16]!=32){status=RF_FORMAT;goto fail;}
        status=rf_image_tga(a->images+i,maps+j,&entry,budget-a->resident-8192u);if(status)goto fail;
        a->resident+=a->images[i].bytes;
    }
    a->peak=a->resident+8192u;
    for(i=0,j=0;i<3;i++){
        static const char *const marks[3]={"scope_numbers.vbm","scope_light.vbm","ass2_scope_numbers.tga"};
        rf_particle_definition named={0};strcpy(named.bitmap,marks[i]);
        if(!rf_particle_animation_open(a->marks+i,&named,maps,map_count,RF_HUD_SCOPE_MARKS_BUDGET-j)){j+=a->marks[i].resident_bytes;a->resident+=a->marks[i].resident_bytes;a->peak+=a->marks[i].resident_bytes;}
        else memset(a->marks+i,0,sizeof(a->marks[i]));
    }
    *out=a;return RF_OK;
 fail:rf_hud_scope_assets_close(a);return status;
}
uint32_t rf_hud_scope_resident_bytes(const rf_hud_scope_assets *a){return a?a->resident:0;}
uint32_t rf_hud_scope_peak_bytes(const rf_hud_scope_assets *a){return a?a->peak:0;}
static void solid(rf_hud_scope_quad *q,float x,float y,float w,float h,uint32_t argb)
{q->xywh[0]=x;q->xywh[1]=y;q->xywh[2]=w;q->xywh[3]=h;q->argb=argb;}
/* A bitmap at its own size; a film plays by the clock (50f440). */
static uint32_t mark(rf_hud_scope_quad *q,const rf_particle_animation *m,float x,float y,uint32_t milliseconds)
{
    const rf_image *image;if(!m->count || !m->images)return 0;
    image=m->images+(m->count>1?(uint32_t)((uint64_t)milliseconds*m->rate/1000%m->count):0);if(!image->rgba)return 0;
    solid(q,x,y,(float)image->width,(float)image->height,0xffffffffu);q->image=image;q->uv[0]=q->uv[1]=0;q->uv[2]=q->uv[3]=1;return 1;
}
int rf_hud_scope_compose(const rf_hud_scope_assets *a,uint32_t kind,uint32_t width,uint32_t height,
    float zoom,uint32_t milliseconds,uint32_t alone,rf_hud_scope_quad *out,uint32_t capacity,uint32_t *count)
{
    rf_hud_scope_quad q[RF_HUD_SCOPE_QUADS]={{0}};uint32_t i,n=9;float cx,cy,left;
    if(!a || !out || !count || kind>=RF_HUD_SCOPE_COUNT || capacity<RF_HUD_SCOPE_QUADS ||
       !isfinite(zoom) || zoom<1 || zoom>12 || !width || !height || width>4096 || height>4096 || width<height || ((width|height)&1u) ||
       !a->images[kind].rgba || a->images[kind].width!=128 || a->images[kind].height!=128)return RF_RANGE;
    cx=(float)(width/2);cy=(float)(height/2);left=cx-cy;
    /* 4ac447/4ac83f: original tint RGB180 on the selected channel, alpha90. */
    solid(q,0,0,(float)width,(float)height,kind==RF_HUD_SCOPE_SNIPER?0x5ab40000u:0x5a00b400u);
    for(i=0;i<4;i++){
        uint32_t right=i&1u,bottom=i>>1;rf_hud_scope_quad *r=q+1+i;
        r->image=a->images+kind;
        solid(r,right?cx:left,bottom?cy:0,cy,cy,kind==RF_HUD_SCOPE_SNIPER?0xffffffffu:0xff00ff00u);
        r->uv[0]=right?1.f:0.f;r->uv[1]=bottom?1.f:0.f;
        r->uv[2]=right?0.f:1.f;r->uv[3]=bottom?0.f:1.f;
    }
    /* 4ac562..4ac599 and4ac94e onward mask the unused horizontal margins. */
    solid(q+5,0,0,left,(float)height,0xff000000u);
    solid(q+6,cx+cy,0,left,(float)height,0xff000000u);
    if(kind==RF_HUD_SCOPE_SNIPER){
        /* 4ac5dc..4ac615: two-pixel aiming axes, black alpha64. */
        solid(q+7,cx-1,0,2,(float)height,0x40000000u);
        solid(q+8,0,cy-1,(float)width,2,0x40000000u);
        /* 4ac59e..4ac702: bars up to .5625 of the radius; thinner ones grow
         * inward from them, a twelfth for each step of magnification. */
        {float r=(float)(int32_t)((double)cy*.5625f),g=(float)(int32_t)((double)zoom*.0833333358168602f*r),b=cy-r,side=cx-r;
         solid(q+9,cx-2,0,4,b,0x96000000u);solid(q+10,cx-2,(float)height-b,4,b,0x96000000u);
         solid(q+11,0,cy-2,side,4,0x96000000u);solid(q+12,(float)width-side,cy-2,side,4,0x96000000u);
         solid(q+13,cx-1,b,2,g,0x96000000u);solid(q+14,cx-1,(float)height-b-g,2,g,0x96000000u);
         solid(q+15,side,cy-1,g,2,0x96000000u);solid(q+16,(float)width-side-g,cy-1,g,2,0x96000000u);n=17;}
        if(alone){ /* 4ac714..4ac779 */
            n+=mark(q+n,a->marks+0,(float)(int32_t)((double)width*.71f),cy+4,milliseconds);
            n+=mark(q+n,a->marks+1,(float)(int32_t)((double)width*.26f),cy-3,milliseconds);
        }
    } else {
        /* 4ac98a..4aca17: source viewport-scaled one-pixel axes. The
         * decimal constants are binary32 operands in the original x87 path. */
        float y=(float)(int32_t)((double)cy-(double)height*0.35f);
        float h=(float)(int32_t)((double)height*0.7f);
        float x=(float)(int32_t)((double)cx-(double)width*0.1f);
        float w=(float)(int32_t)((double)width*0.2f);
        solid(q+7,cx,y,1,h,0x80000000u);
        solid(q+8,x,cy,w,1,0x80000000u);
        /* 4aca1c..4acb6b */
        for(i=0;i<4;i++)solid(q+9+i,cx-6+(float)i,(float)(int32_t)((double)height*(i==0?.01f:i==1?.02f:i==2?.03f:.04f)+cy),13-2*(float)i,1,0x80000000u);
        solid(q+13,cx-1,(float)(int32_t)((double)height*.05f+cy),3,(float)(int32_t)((double)height*.3f),0xff000000u);
        w=(float)(int32_t)((double)width*.07f);
        solid(q+14,x,cy-1,w,3,0xff000000u);solid(q+15,(float)(int32_t)((double)width*.03f+cx),cy-1,w,3,0xff000000u);
        solid(q+16,cx-7,(float)(int32_t)((double)height*.67f),15,3,0xff000000u);n=17;
        if(a->marks[2].count && a->marks[2].images[0].height>=40){ /* 4acb8c..4acc39: forty rows of the strip */
            const rf_image *strip=a->marks[2].images;float tall=(float)strip->height;
            float row=(float)(int32_t)(((double)zoom-1)*((double)tall-40)*.09090909361839294);
            solid(q+17,(float)(int32_t)((double)width*.52f),(float)(int32_t)((double)height*.67f-20),(float)strip->width,40,0xffffffffu);
            q[17].image=strip;q[17].uv[0]=0;q[17].uv[1]=row/tall;q[17].uv[2]=1;q[17].uv[3]=(row+40)/tall;n=18;
        }
    }
    memcpy(out,q,sizeof(q));*count=n;return RF_OK;
}
