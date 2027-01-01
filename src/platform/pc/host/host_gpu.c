/* PC host: pbkit on Direct3D 9.
 *
 * renderer.c writes NV2A commands into a push buffer as on the console. When
 * a block ends, this file reads those commands and performs them:
 *   - vertex programs: the uploaded microcode is recognised and replaced by
 *     the same program in HLSL (sources: src/platform/xbox/..._vertex.vs.cg)
 *   - register combiners: any setup is translated to a pixel shader
 *   - textures keep the console's formats (1555, 4444, DXT, Y8) and are
 *     re-read only when their memory changed
 *   - the depth buffer is 24-bit, blending and tests map one to one
 * Pictures are drawn at the console's resolution and scaled to the window. */
#include "host.h"
#define COBJMACROS
#include <d3d9.h>
#include <d3dcompiler.h>
#include <pbkit/pbkit.h>
#include <hal/video.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib,"d3d9.lib")
#pragma comment(lib,"d3dcompiler.lib")
extern int host_cpu_picture;extern uint32_t rf_xbox_render_sync;
static CRITICAL_SECTION gpu_lock;static int gpu_lock_ready;
static IDirect3D9 *d3d;static IDirect3DDevice9 *dev;static HWND focus_window;
static UINT back_width,back_height;
static int in_scene,open_state;
/* ---- render surfaces: pbkit's colour buffers and any memory rendered to ---- */
typedef struct surface {uint32_t address,width,height,pitch;IDirect3DTexture9 *texture;IDirect3DSurface9 *top;} surface;
static surface surfaces[8];static uint32_t surface_count,buffer_count=3,buffer_next,front_index;
static surface *target;static IDirect3DSurface9 *depth;static uint32_t depth_width,depth_height;
static uint32_t frame_width=640,frame_height=480,frame_bytes=4,frames;
static unsigned char *buffers[3];
/* ---- chip state ---- */
static uint32_t reg[0x2000/4],program[136*4],program_at,constant_at,constants_dirty=1;
static float constant[192][4],attribute[16][4];
static uint32_t push_buffer[PBKIT_PUSHBUFFER_SIZE/4+4096];
#define R(n) reg[(n)/4]
#define SLOTS 7
static const uint8_t slot_attribute[SLOTS]={0,1,3,4,9,10,2};
typedef struct vertex {float a[SLOTS][4];} vertex;
#define VERTEX_LIMIT 196608u
static vertex *batch;static uint32_t batch_count,primitive;
static IDirect3DVertexBuffer9 *stream;static uint32_t stream_at;static IDirect3DVertexDeclaration9 *declaration;
#define STREAM_VERTICES 65535u*6u
#define CHECK(e) do{HRESULT h_=(e);if(FAILED(h_))gpu_error(__LINE__,h_);}while(0)
static void gpu_error(int line,HRESULT h){static uint32_t said;if(said++<40)host_log("Direct3D error %08lx, host_gpu.c line %d",h,line);}
/* ---- vertex programs ---- */
static const uint32_t code_preview[]={
#include "../../xbox/preview_vertex.inl"
};
static const uint32_t code_particle[]={
#include "../../xbox/particle_vertex.inl"
};
static const uint32_t code_world[]={
#include "../../xbox/world_vertex.inl"
};
static const uint32_t code_rigid[]={
#include "../../xbox/rigid_vertex.inl"
};
static const uint32_t code_skinned[]={
#include "../../xbox/skinned_vertex.inl"
};
static const char shader_head[]=
"float4 viewport:register(c95);float4 target:register(c100);\n"
"struct I{float4 p:POSITION;float4 w:BLENDWEIGHT;float4 c:COLOR0;float4 f:COLOR1;float4 t:TEXCOORD0;float4 l:TEXCOORD1;float4 n:NORMAL;};\n"
"struct O{float4 p:POSITION;float4 c:COLOR0;float4 f:COLOR1;float4 t:TEXCOORD0;float4 l:TEXCOORD1;float fog:TEXCOORD2;};\n"
/* Console output is a screen position with camera depth in w. Direct3D 9
 * samples a pixel at its corner, the NV2A at its centre: hence the half. */
"O finish(O o){o.p.xy=o.p.xy*viewport.xy+viewport.zw;\n"
" float w=o.p.w;o.p=float4(((o.p.x-.5)*target.x-1)*w,(1-(o.p.y-.5)*target.y)*w,o.p.z*target.z*w,w);return o;}\n";
static const char shader_preview[]=
"float4 opacity:register(c1);\n"
"O main(I i){O o;o.p=float4(i.p.xy,min(i.p.z,16777215.),1);o.c=float4(i.c.rgb,opacity.x);o.f=0;o.fog=1/i.t.z;\n"
" o.t=float4(i.t.xy,0,i.t.z);o.l=float4(i.l.xy,0,i.l.z);return finish(o);}";
static const char shader_particle[]=
"O main(I i){O o;o.p=float4(i.p.xy,clamp(i.p.z,0,16777215.),1);o.c=i.c;o.f=i.f;o.fog=0;o.t=i.t;o.l=0;return finish(o);}";
static const char shader_world[]=
"float4 vx:register(c0);float4 vy:register(c1);float4 vz:register(c2);float4 shade:register(c3);float4 proj:register(c4);float4 pan:register(c6);\n"
"O main(I i){O o;float4 p=float4(i.p.xyz,proj.w);float x=dot(p,vx),y=dot(p,vy),z=dot(p,vz),q=proj.w/z;\n"
" o.p=float4(proj.x+x*q*proj.x,proj.y-y*q*proj.x,proj.z*(proj.w-shade.w*q),z);\n"
" o.c=float4((i.c.rgb*shade.x+shade.y)*shade.z,proj.w);o.f=0;o.fog=z;\n"
" o.t=float4(i.t.xy+pan.xy,0,proj.w);o.l=float4(i.l.xy,0,proj.w);return finish(o);}";
#define SHADER_MODEL_TAIL \
" float x=dot(p,vx),y=dot(p,vy),z=dot(p,vz),q=dp.z/z;\n" \
" o.p=float4(proj.z+x*q*proj.x,proj.w+y*q*proj.y,dp.x*(dp.z-dp.y*q)/(dp.z+div.x*q),z);\n" \
" float4 a=float4(max(dot(n,lx.xyz),0),max(dot(n,ly.xyz),0),max(dot(n,lz.xyz),0),1);\n" \
" o.c=float4(min(float3(dot(a,cr),dot(a,cg),dot(a,cb))+i.c.rgb*div.y,1)*tint.rgb,tint.a);o.f=0;o.fog=z;o.t=float4(i.t.xy,dp.w,dp.z);o.l=float4(dp.www,dp.z);return finish(o);}"
#define SHADER_MODEL_HEAD \
"float4 vx:register(c0);float4 vy:register(c1);float4 vz:register(c2);float4 proj:register(c3);float4 dp:register(c4);float4 tint:register(c5);float4 div:register(c7);\n" \
"float4 lx:register(c89);float4 ly:register(c90);float4 lz:register(c91);float4 cr:register(c92);float4 cg:register(c93);float4 cb:register(c94);\n"
static const char shader_rigid[]=SHADER_MODEL_HEAD "O main(I i){O o;float4 p=float4(i.p.xyz,dp.z);float3 n=i.n.xyz;\n" SHADER_MODEL_TAIL;
static const char shader_skinned[]=SHADER_MODEL_HEAD "float4 b[81]:register(c8);\n"
"float3 bone(float4 p,float n){return float3(dot(p,b[(int)n]),dot(p,b[(int)n+1]),dot(p,b[(int)n+2]));}\n"
"O main(I i){O o;float4 p=float4(i.p.xyz,dp.z);\n"
" float4 m=float4(i.n.xyz,dp.z);float3 n=normalize(bone(m,i.l.x)*i.w.x+bone(m,i.l.y)*i.w.y+bone(m,i.l.z)*i.w.z+bone(m,i.l.w)*i.w.w);\n"
" p=float4(bone(p,i.l.x)*i.w.x+bone(p,i.l.y)*i.w.y+bone(p,i.l.z)*i.w.z+bone(p,i.l.w)*i.w.w,dp.z);\n" SHADER_MODEL_TAIL;
static struct {const uint32_t *code;uint32_t bytes;const char *name,*source;IDirect3DVertexShader9 *shader;} programs[]={
    {code_preview,sizeof(code_preview),"preview",shader_preview,NULL},{code_particle,sizeof(code_particle),"particle",shader_particle,NULL},
    {code_world,sizeof(code_world),"world",shader_world,NULL},{code_rigid,sizeof(code_rigid),"rigid",shader_rigid,NULL},
    {code_skinned,sizeof(code_skinned),"skinned",shader_skinned,NULL}};
#define PROGRAMS (sizeof(programs)/sizeof(programs[0]))
static int program_current=-1;
static ID3DBlob *compile(const char *head,const char *body,const char *profile,const char *name)
{
    char *text=malloc(strlen(head)+strlen(body)+1);ID3DBlob *code=NULL,*errors=NULL;HRESULT h;
    strcpy(text,head);strcat(text,body);
    h=D3DCompile(text,strlen(text),name,NULL,NULL,"main",profile,D3DCOMPILE_OPTIMIZATION_LEVEL2|D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY,0,&code,&errors);
    if(FAILED(h))host_log("Shader %s failed:\n%s\n%s",name,errors?(char *)ID3D10Blob_GetBufferPointer(errors):"?",text);
    if(errors)ID3D10Blob_Release(errors);
    free(text);return SUCCEEDED(h)?code:NULL;
}
static void program_find(void)
{
    uint32_t i;
    for(i=0;i<PROGRAMS;i++)if(!memcmp(program,programs[i].code,programs[i].bytes) && program_at*4>=programs[i].bytes) {
        program_current=(int)i;CHECK(IDirect3DDevice9_SetVertexShader(dev,programs[i].shader));return;}
    program_current=-1;{static int said;if(!said++)host_log("Unknown vertex program (%u words)",program_at);}
}
/* ---- register combiners -> pixel shader ---- */
typedef struct combiner {uint32_t key[41];IDirect3DPixelShader9 *shader;} combiner;
static combiner combiners[64];static uint32_t combiner_count;static IDirect3DPixelShader9 *combiner_bound;
static const char *const source_name[16]={"zero","c0_","c1_","fog","v0","v1","u6","u7","t0","t1","t2","t3","r0","r1","sum","ef"};
static void input_text(char *out,uint32_t code,int alpha)
{
    /* code: map(3) alpha(1) register(4) */
    static const char *const map[8]={"saturate(%s)","(1-saturate(%s))","(2*max(%s,0)-1)","(1-2*max(%s,0))",
        "(max(%s,0)-.5)","(.5-max(%s,0))","(%s)","(-(%s))"};
    char name[16];uint32_t use_alpha=code>>4&1;
    if(alpha)sprintf(name,"%s.%s",source_name[code&15],use_alpha?"a":"b");
    else sprintf(name,"%s.%s",source_name[code&15],use_alpha?"aaa":"rgb");
    sprintf(out,map[code>>5&7],name);
}
static void stage_text(char *text,uint32_t icw,uint32_t ocw,int alpha)
{
    char a[64],b[64],c[64],d[64];const char *part=alpha?"a":"rgb",*type=alpha?"float":"float3";
    static const char *const shift[8]={"(%s)","((%s)-.5)","((%s)*2)","(((%s)-.5)*2)","((%s)*4)","(%s)","((%s)*.5)","(%s)"};
    char ab[160],cd[160],sum[400],line[600];uint32_t op=ocw>>15&7;
    input_text(a,icw>>24,alpha);input_text(b,icw>>16&255,alpha);input_text(c,icw>>8&255,alpha);input_text(d,icw&255,alpha);
    if(!alpha && ocw&0x2000)sprintf(ab,"dot(%s,%s).xxx",a,b);else sprintf(ab,"%s*%s",a,b);
    if(!alpha && ocw&0x1000)sprintf(cd,"dot(%s,%s).xxx",c,d);else sprintf(cd,"%s*%s",c,d);
    if(ocw&0x4000)sprintf(sum,"(r0.a>=.5?(%s):(%s))",cd,ab);else sprintf(sum,"%s+%s",ab,cd);
    /* All results are computed before any register is written. */
    sprintf(text+strlen(text)," {%s A=",type);sprintf(line,shift[op],ab);strcat(text,"clamp(");strcat(text,line);
    strcat(text,",-1,1),B=clamp(");sprintf(line,shift[op],cd);strcat(text,line);strcat(text,",-1,1),S=clamp(");sprintf(line,shift[op],sum);strcat(text,line);strcat(text,",-1,1);\n");
    if(ocw>>4&15)sprintf(text+strlen(text),"  n_%s.%s=A;",source_name[ocw>>4&15],part);
    if(ocw&15)sprintf(text+strlen(text),"  n_%s.%s=B;",source_name[ocw&15],part);
    if(ocw>>8&15)sprintf(text+strlen(text),"  n_%s.%s=S;",source_name[ocw>>8&15],part);
    strcat(text,"}\n");
}
static void final_input(char *out,uint32_t code,int alpha)
{
    char name[24];sprintf(name,"%s.%s",source_name[code&15],code>>4&1?(alpha?"a":"aaa"):(alpha?"b":"rgb"));
    sprintf(out,code>>5&1?"(1-saturate(%s))":"saturate(%s)",name);
}
static void combiner_bind(void)
{
    uint32_t key[41]={0},i,stages=R(NV097_SET_COMBINER_CONTROL)&15,stage_programs=R(NV097_SET_SHADER_STAGE_PROGRAM);
    static char text[16384];char a[64],b[64],c[64],d[64];ID3DBlob *code;combiner *entry;
    static const char *const carried[]={"v0","v1","t0","t1","t2","t3","r0","r1"};
    if(stages>8)stages=8;
    key[0]=stages|(stage_programs&0x3ff)<<8;key[1]=R(NV097_SET_COMBINER_SPECULAR_FOG_CW0);key[2]=R(NV097_SET_COMBINER_SPECULAR_FOG_CW1);
    key[3]=R(NV097_SET_COMBINER_CONTROL);
    for(i=0;i<stages;i++) {
        key[4+i*4]=reg[NV097_SET_COMBINER_COLOR_ICW/4+i];key[5+i*4]=reg[NV097_SET_COMBINER_COLOR_OCW/4+i];
        key[6+i*4]=reg[NV097_SET_COMBINER_ALPHA_ICW/4+i];key[7+i*4]=reg[NV097_SET_COMBINER_ALPHA_OCW/4+i];
    }
    {float f[17][4]={0};
     for(i=0;i<8;i++) {uint32_t k,v0=reg[NV097_SET_COMBINER_FACTOR0/4+i],v1=reg[NV097_SET_COMBINER_FACTOR0/4+8+i];
         for(k=0;k<4;k++){static const int s[4]={16,8,0,24};f[i][k]=(float)(v0>>s[k]&255)/255.f;f[8+i][k]=(float)(v1>>s[k]&255)/255.f;}}
     CHECK(IDirect3DDevice9_SetPixelShaderConstantF(dev,8,f[0],16));}
    /* Linear fog, the only mode renderer.c uses: factor = x + depth*y - 1. */
    {float f[2][4]={{0},{2,0,0,0}};uint32_t color=R(NV097_SET_FOG_COLOR);
     if(R(NV097_SET_FOG_ENABLE)){for(i=0;i<3;i++)f[0][i]=(float)(color>>8*i&255)/255.f;memcpy(f[1],&R(NV097_SET_FOG_PARAMS),12);}
     CHECK(IDirect3DDevice9_SetPixelShaderConstantF(dev,6,f[0],2));}
    for(i=0;i<combiner_count;i++)if(!memcmp(combiners[i].key,key,sizeof(key)))break;
    if(i<combiner_count) {
        if(combiner_bound!=combiners[i].shader)CHECK(IDirect3DDevice9_SetPixelShader(dev,combiner_bound=combiners[i].shader));
        return;
    }
    strcpy(text,"float4 F[16]:register(c8);float4 scale[2]:register(c4);float4 fog_color:register(c6);float4 fog_line:register(c7);sampler2D s0:register(s0);sampler2D s1:register(s1);\n"
        "float4 main(float4 c:COLOR0,float4 g:COLOR1,float4 x0:TEXCOORD0,float4 x1:TEXCOORD1,float depth:TEXCOORD2):COLOR{\n"
        " float4 zero=0,fog=float4(fog_color.rgb,saturate(fog_line.x+depth*fog_line.y-1)),u6=0,u7=0,v0=saturate(c),v1=saturate(g),t2=0,t3=0,r1=0,sum=0,ef=0,c0_,c1_;\n");
    strcat(text,(stage_programs&31)==1?" float4 t0=tex2Dproj(s0,float4(x0.xy*scale[0].xy,x0.zw));\n":" float4 t0=0;\n");
    strcat(text,(stage_programs>>5&31)==1?" float4 t1=tex2Dproj(s1,float4(x1.xy*scale[1].xy,x1.zw));\n":" float4 t1=0;\n");
    strcat(text," float4 r0=float4(0,0,0,t0.a);\n");
    for(i=0;i<8;i++)sprintf(text+strlen(text)," float4 n_%s=%s;",carried[i],carried[i]);
    for(i=0;i<stages;i++) {
        uint32_t k;
        sprintf(text+strlen(text),"\n c0_=F[%u];c1_=F[%u];\n",key[3]&0x1000?i:0u,8u+(key[3]&0x10000?i:0u));
        stage_text(text,key[4+i*4],key[5+i*4],0);stage_text(text,key[6+i*4],key[7+i*4],1);
        for(k=0;k<8;k++)sprintf(text+strlen(text)," %s=n_%s;",carried[k],carried[k]);
    }
    final_input(a,key[2]>>24,0);final_input(b,key[2]>>16&255,0);
    sprintf(text+strlen(text),"\n ef.rgb=%s*%s;sum.rgb=saturate(v1.rgb+r0.rgb);\n",a,b);
    final_input(a,key[1]>>24,0);final_input(b,key[1]>>16&255,0);final_input(c,key[1]>>8&255,0);final_input(d,key[1]&255,0);
    sprintf(text+strlen(text)," float3 rgb=saturate(%s*%s+(1-%s)*%s+%s);\n",a,b,a,c,d);
    final_input(a,key[2]>>8&255,1);
    sprintf(text+strlen(text)," return float4(rgb,%s);}\n",a);
    if(combiner_count==64){host_log("Too many combiner setups");return;}
    entry=combiners+combiner_count++;memcpy(entry->key,key,sizeof(key));
    code=compile("",text,"ps_3_0","combiner");
    if(code){CHECK(IDirect3DDevice9_CreatePixelShader(dev,(const DWORD *)ID3D10Blob_GetBufferPointer(code),&entry->shader));ID3D10Blob_Release(code);}
    CHECK(IDirect3DDevice9_SetPixelShader(dev,combiner_bound=entry->shader));
}
/* ---- textures ---- */
typedef struct texture {uint32_t offset,format,rect,pitch,version,frame,bytes;IDirect3DTexture9 *tex;struct texture *next;} texture;
#define TEXTURE_HASH 1024
static texture *texture_table[TEXTURE_HASH];static uint32_t texture_count;
static uint32_t level_bytes(uint32_t color,uint32_t w,uint32_t h)
{
    if(color==NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT1_A1R5G5B5)return ((w+3)/4)*((h+3)/4)*8;
    if(color==NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT45_A8R8G8B8)return ((w+3)/4)*((h+3)/4)*16;
    if(color==NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8B8G8R8)return w*h*4;
    return w*h*2;
}
static void unswizzle(const unsigned char *in,uint32_t color,uint32_t w,uint32_t h,D3DLOCKED_RECT *out)
{
    uint32_t mx=0,my=0,b=1,m=1,x,y,u,v;
    while(m<w || m<h){if(m<w){mx|=b;b<<=1;}if(m<h){my|=b;b<<=1;}m<<=1;}
    for(y=0,v=0;y<h;y++,v=(v-my)&my) {
        unsigned char *row=(unsigned char *)out->pBits+y*(uint32_t)out->Pitch;
        if(color==NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8B8G8R8)
            for(x=0,u=0;x<w;x++,u=(u-mx)&mx){uint32_t p=((const uint32_t *)in)[u|v];((uint32_t *)row)[x]=(p&0xff00ff00u)|(p>>16&255)|(p&255)<<16;}
        else for(x=0,u=0;x<w;x++,u=(u-mx)&mx)((uint16_t *)row)[x]=((const uint16_t *)in)[u|v];
    }
}
static void texture_bind(uint32_t stage)
{
    uint32_t s=stage*0x40,format=R(NV097_SET_TEXTURE_FORMAT+s),offset=R(NV097_SET_TEXTURE_OFFSET+s)&0x03ffffffu,color=format>>8&255;
    uint32_t w=1u<<(format>>20&15),h=1u<<(format>>24&15),levels=format>>16&15,rect=0,pitch=0,hash,i,version,filter,address,lod;
    float scale[4]={1,1,0,0};int linear=0,rendered=0;D3DFORMAT d;IDirect3DTexture9 *tex=NULL;texture *t;
    if(!(R(NV097_SET_TEXTURE_CONTROL0+s)&NV097_SET_TEXTURE_CONTROL0_ENABLE)){IDirect3DDevice9_SetTexture(dev,stage,NULL);return;}
    if(color==NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_Y8 || color==NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8Y8 || color==NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8R8G8B8) {
        rect=R(NV097_SET_TEXTURE_IMAGE_RECT+s);pitch=R(NV097_SET_TEXTURE_CONTROL1+s)>>16;w=rect>>16;h=rect&0xffff;linear=1;levels=1;
        if(!w || !h)return;
        scale[0]=1.f/(float)w;scale[1]=1.f/(float)h; /* rectangle images are addressed in texels */
    }
    if(!levels)levels=1;
    for(i=0;i<surface_count;i++)if((surfaces[i].address&0x03ffffffu)==offset && surfaces[i].texture && linear) {
        tex=surfaces[i].texture;rendered=1;scale[0]=1.f/(float)surfaces[i].width;scale[1]=1.f/(float)surfaces[i].height;
    }
    if(!rendered) {
        hash=(offset>>7^format>>8^offset>>17)%TEXTURE_HASH;
        for(t=texture_table[hash];t;t=t->next)if(t->offset==offset && t->format==format && t->rect==rect && t->pitch==pitch)break;
        if(!t) {
            uint32_t n;
            t=calloc(1,sizeof(*t));t->offset=offset;t->format=format;t->rect=rect;t->pitch=pitch;t->next=texture_table[hash];texture_table[hash]=t;++texture_count;
            if(linear)t->bytes=pitch*h;else for(n=0;n<levels;n++)t->bytes+=level_bytes(color,w>>n?w>>n:1,h>>n?h>>n:1);
            switch(color) {
            case NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT1_A1R5G5B5:d=D3DFMT_DXT1;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT45_A8R8G8B8:d=D3DFMT_DXT5;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A1R5G5B5:d=D3DFMT_A1R5G5B5;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A4R4G4B4:d=D3DFMT_A4R4G4B4;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_Y8:d=D3DFMT_L8;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8Y8:d=D3DFMT_A8L8;break;
            case NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8B8G8R8:case NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8R8G8B8:d=D3DFMT_A8R8G8B8;break;
            default:host_log("Unknown texture format %02x",color);d=D3DFMT_A8R8G8B8;
            }
            CHECK(IDirect3DDevice9_CreateTexture(dev,w,h,levels,0,d,D3DPOOL_MANAGED,&t->tex,NULL));
        }
        t->frame=frames;version=host_page_version(HOST_MEMORY_BASE|offset,t->bytes);
        if(t->tex && t->version!=version) {
            const unsigned char *in=(const unsigned char *)(HOST_MEMORY_BASE|offset);uint32_t n;t->version=version;
            for(n=0;n<levels;n++) {
                uint32_t lw=w>>n?w>>n:1,lh=h>>n?h>>n:1,y;D3DLOCKED_RECT r;
                if(FAILED(IDirect3DTexture9_LockRect(t->tex,n,&r,NULL,0)))break;
                if(linear) {
                    uint32_t unit=color==NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_Y8?1:color==NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8Y8?2:4;
                    for(y=0;y<lh;y++)memcpy((char *)r.pBits+y*(uint32_t)r.Pitch,in+y*pitch,lw*unit);
                } else if(color==NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT1_A1R5G5B5 || color==NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT45_A8R8G8B8) {
                    uint32_t rows=(lh+3)/4,bytes=level_bytes(color,lw,lh)/rows;
                    for(y=0;y<rows;y++)memcpy((char *)r.pBits+y*(uint32_t)r.Pitch,in+y*bytes,bytes);
                } else unswizzle(in,color,lw,lh,&r);
                IDirect3DTexture9_UnlockRect(t->tex,n);in+=level_bytes(color,lw,lh);
            }
        }
        tex=t->tex;
    }
    CHECK(IDirect3DDevice9_SetTexture(dev,stage,(IDirect3DBaseTexture9 *)tex));
    CHECK(IDirect3DDevice9_SetPixelShaderConstantF(dev,4+stage,scale,1));
    filter=R(NV097_SET_TEXTURE_FILTER+s);address=R(NV097_SET_TEXTURE_ADDRESS+s);lod=R(NV097_SET_TEXTURE_CONTROL0+s)>>6&0xfff;
    {static const D3DTEXTUREFILTERTYPE min_map[8]={2,1,2,1,2,1,2,2},mip_map[8]={0,0,0,1,1,2,2,0};
     static const D3DTEXTUREADDRESS wrap[8]={1,D3DTADDRESS_WRAP,D3DTADDRESS_MIRROR,D3DTADDRESS_CLAMP,D3DTADDRESS_BORDER,D3DTADDRESS_CLAMP,1,1};
     uint32_t m=filter>>16&7;int bias=(int)(filter<<19)>>19;float bias_value=(float)bias/256.f;
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_MINFILTER,min_map[m]);
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_MAGFILTER,(filter>>24&15)==1?D3DTEXF_POINT:D3DTEXF_LINEAR);
     /* A zero level clamp (every single-level texture) means no mipmapping. */
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_MIPFILTER,levels>1 && lod?mip_map[m]:D3DTEXF_NONE);
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_MIPMAPLODBIAS,*(DWORD *)&bias_value);
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_ADDRESSU,wrap[address&7]);
     IDirect3DDevice9_SetSamplerState(dev,stage,D3DSAMP_ADDRESSV,wrap[address>>8&7]);}
}
static void textures_age(void)
{
    uint32_t i;
    if(frames%240)return;
    for(i=0;i<TEXTURE_HASH;i++) {
        texture **at=texture_table+i;
        while(*at){texture *t=*at;if(frames-t->frame>600){*at=t->next;if(t->tex)IDirect3DTexture9_Release(t->tex);free(t);--texture_count;}else at=&t->next;}
    }
}
/* ---- drawing ---- */
static void scene_begin(void){if(!in_scene){CHECK(IDirect3DDevice9_BeginScene(dev));in_scene=1;}}
static void scene_end(void){if(in_scene){CHECK(IDirect3DDevice9_EndScene(dev));in_scene=0;}}
static DWORD blend_factor(uint32_t v)
{
    static const DWORD m[9]={D3DBLEND_SRCCOLOR,D3DBLEND_INVSRCCOLOR,D3DBLEND_SRCALPHA,D3DBLEND_INVSRCALPHA,D3DBLEND_DESTALPHA,
        D3DBLEND_INVDESTALPHA,D3DBLEND_DESTCOLOR,D3DBLEND_INVDESTCOLOR,D3DBLEND_SRCALPHASAT};
    return v==0?D3DBLEND_ZERO:v==1?D3DBLEND_ONE:v>=0x300 && v<=0x308?m[v-0x300]:D3DBLEND_ONE;
}
static void states_set(void)
{
    RECT clip;uint32_t h=R(NV097_SET_WINDOW_CLIP_HORIZONTAL),v=R(NV097_SET_WINDOW_CLIP_VERTICAL);
#define STATE(n,x) IDirect3DDevice9_SetRenderState(dev,n,(DWORD)(x))
    STATE(D3DRS_ZENABLE,R(NV097_SET_DEPTH_TEST_ENABLE)?D3DZB_TRUE:D3DZB_FALSE);
    STATE(D3DRS_ZWRITEENABLE,R(NV097_SET_DEPTH_MASK)!=0);STATE(D3DRS_ZFUNC,(R(NV097_SET_DEPTH_FUNC)&7)+1);
    STATE(D3DRS_ALPHATESTENABLE,R(NV097_SET_ALPHA_TEST_ENABLE)!=0);STATE(D3DRS_ALPHAFUNC,(R(NV097_SET_ALPHA_FUNC)&7)+1);
    STATE(D3DRS_ALPHAREF,R(NV097_SET_ALPHA_REF)&255);
    STATE(D3DRS_ALPHABLENDENABLE,R(NV097_SET_BLEND_ENABLE)!=0);
    STATE(D3DRS_SRCBLEND,blend_factor(R(NV097_SET_BLEND_FUNC_SFACTOR)));STATE(D3DRS_DESTBLEND,blend_factor(R(NV097_SET_BLEND_FUNC_DFACTOR)));
    STATE(D3DRS_DITHERENABLE,R(NV097_SET_DITHER_ENABLE)!=0);
    if(!R(NV097_SET_CULL_FACE_ENABLE))STATE(D3DRS_CULLMODE,D3DCULL_NONE);
    else STATE(D3DRS_CULLMODE,(R(NV097_SET_FRONT_FACE)==NV097_SET_FRONT_FACE_V_CW)==(R(NV097_SET_CULL_FACE)==NV097_SET_CULL_FACE_V_BACK)?D3DCULL_CCW:D3DCULL_CW);
    clip.left=(LONG)(h&0xffff);clip.right=(LONG)(h>>16)+1;clip.top=(LONG)(v&0xffff);clip.bottom=(LONG)(v>>16)+1;
    if(target) {
        if(clip.right>(LONG)target->width)clip.right=(LONG)target->width;
        if(clip.bottom>(LONG)target->height)clip.bottom=(LONG)target->height;
    }
    CHECK(IDirect3DDevice9_SetScissorRect(dev,&clip));STATE(D3DRS_SCISSORTESTENABLE,1);
}
static void draw_flush(void)
{
    uint32_t bytes=batch_count*(uint32_t)sizeof(vertex),count,done;void *at;D3DPRIMITIVETYPE type;
    if(batch_count<3 || !target || program_current<0){batch_count=0;return;}
    scene_begin();states_set();texture_bind(0);texture_bind(1);combiner_bind();
    if(constants_dirty){CHECK(IDirect3DDevice9_SetVertexShaderConstantF(dev,0,constant[96],96));constants_dirty=0;}
    {float t[4];t[0]=2.f/(float)target->width;t[1]=2.f/(float)target->height;t[2]=1.f/16777215.f;t[3]=0;CHECK(IDirect3DDevice9_SetVertexShaderConstantF(dev,100,t,1));}
    type=primitive==NV097_SET_BEGIN_END_OP_TRIANGLE_FAN?D3DPT_TRIANGLEFAN:D3DPT_TRIANGLELIST;
    if(stream_at+batch_count>STREAM_VERTICES)stream_at=0;
    if(FAILED(IDirect3DVertexBuffer9_Lock(stream,stream_at*(uint32_t)sizeof(vertex),bytes,&at,stream_at?D3DLOCK_NOOVERWRITE:D3DLOCK_DISCARD))){batch_count=0;return;}
    memcpy(at,batch,bytes);IDirect3DVertexBuffer9_Unlock(stream);
    count=type==D3DPT_TRIANGLEFAN?batch_count-2:batch_count/3;
    (void)done;CHECK(IDirect3DDevice9_DrawPrimitive(dev,type,stream_at,count));
    stream_at+=batch_count;batch_count=0;
}
/* Array formats decoded once per begin; memory is read as the chip would. */
static struct {const unsigned char *base;uint32_t stride,size,type;} arrays[SLOTS];
static void arrays_open(void)
{
    uint32_t i;
    for(i=0;i<SLOTS;i++) {
        uint32_t f=reg[NV097_SET_VERTEX_DATA_ARRAY_FORMAT/4+slot_attribute[i]];
        arrays[i].type=f&15;arrays[i].size=arrays[i].type==NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F || arrays[i].type==NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_CMP ||
            arrays[i].type==NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D?f>>4&15:0;if(arrays[i].size>4)arrays[i].size=0;
        arrays[i].stride=f>>8;arrays[i].base=(const unsigned char *)(HOST_MEMORY_BASE|(reg[NV097_SET_VERTEX_DATA_ARRAY_OFFSET/4+slot_attribute[i]]&0x03ffffffu));
    }
}
static vertex *vertex_next(void)
{
    if(batch_count>=VERTEX_LIMIT){if(primitive!=NV097_SET_BEGIN_END_OP_TRIANGLES){batch_count=VERTEX_LIMIT-1;}else draw_flush();}
    return batch+batch_count++;
}
static void vertex_array(uint32_t index)
{
    vertex *v=vertex_next();uint32_t i;
    for(i=0;i<SLOTS;i++) {
        if(!arrays[i].size){memcpy(v->a[i],attribute[slot_attribute[i]],16);continue;}
        if(arrays[i].type!=NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F) {
            uint32_t word;memcpy(&word,arrays[i].base+index*arrays[i].stride,4);v->a[i][3]=1;
            if(arrays[i].type==NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_CMP) { /* 11/11/10 signed */
                v->a[i][0]=(float)((int32_t)(word<<21)>>21)/1023.f;v->a[i][1]=(float)((int32_t)(word<<10)>>21)/1023.f;v->a[i][2]=(float)((int32_t)word>>22)/511.f;
            } else { /* 0xAARRGGBB */
                v->a[i][0]=(float)(word>>16&255u)/255.f;v->a[i][1]=(float)(word>>8&255u)/255.f;v->a[i][2]=(float)(word&255u)/255.f;v->a[i][3]=(float)(word>>24)/255.f;
            }
            continue;
        }
        v->a[i][1]=v->a[i][2]=0;v->a[i][3]=1;memcpy(v->a[i],arrays[i].base+index*arrays[i].stride,arrays[i].size*4);
    }
}
static void vertex_immediate(void){vertex *v=vertex_next();uint32_t i;for(i=0;i<SLOTS;i++)memcpy(v->a[i],attribute[slot_attribute[i]],16);}
static void method(uint32_t m,uint32_t v)
{
    if(m>=NV097_SET_TRANSFORM_CONSTANT && m<NV097_SET_TRANSFORM_CONSTANT+0x80) {
        if(constant_at<192*4)((uint32_t *)constant)[constant_at++]=v;
        constants_dirty=1;return;
    }
    if(m>=NV097_SET_TRANSFORM_PROGRAM && m<NV097_SET_TRANSFORM_PROGRAM+0x80) {
        if(program_at<136*4)program[program_at++]=v;
        program_current=-2;return;
    }
    if(m>=NV097_SET_VERTEX_DATA4F_M && m<NV097_SET_VERTEX_DATA4F_M+0x100) {
        uint32_t i=(m-NV097_SET_VERTEX_DATA4F_M)/4;
        ((uint32_t *)attribute)[i]=v;if(i==3)vertex_immediate();
        return;
    }
    if(m>=NV097_SET_VERTEX3F && m<NV097_SET_VERTEX3F+12) {
        uint32_t i=(m-NV097_SET_VERTEX3F)/4;
        ((uint32_t *)attribute)[i]=v;if(i==2){attribute[0][3]=1;vertex_immediate();}
        return;
    }
    if(m<0x2000)R(m)=v;
    switch(m) {
    case NV097_SET_TRANSFORM_CONSTANT_LOAD:constant_at=v*4;break;
    case NV097_SET_TRANSFORM_PROGRAM_LOAD:program_at=v*4;break;
    case NV097_SET_BEGIN_END:
        if(v){primitive=v;batch_count=0;arrays_open();if(program_current==-2)program_find();}else draw_flush();
        break;
    case NV097_DRAW_ARRAYS:{uint32_t i,first=v&0x00ffffffu,n=(v>>24)+1;for(i=0;i<n;i++)vertex_array(first+i);break;}
    case NV097_ARRAY_ELEMENT16:vertex_array(v&0xffff);vertex_array(v>>16);break;
    case NV097_ARRAY_ELEMENT32:vertex_array(v);break;
    default:break;
    }
}
uint32_t *pb_begin(void){return push_buffer;}
void pb_end(uint32_t *end)
{
    uint32_t *p=push_buffer;
    if(!open_state || end<p || end>push_buffer+sizeof(push_buffer)/4)return;
    EnterCriticalSection(&gpu_lock);
    while(p<end) {
        uint32_t head=*p++,count=head>>18&0x7ff,m=head&0x1ffc,step=head&0x40000000u?0:4;
        while(count-- && p<end){method(m,*p++);m+=step;}
    }
    LeaveCriticalSection(&gpu_lock);
}
int pb_busy(void){host_pages_changed();return 0;}
void pb_reset(void){host_pages_changed();}
/* ---- frame buffers ---- */
static surface *surface_find(uint32_t address,uint32_t w,uint32_t h,uint32_t pitch)
{
    uint32_t i;surface *s;
    for(i=0;i<surface_count;i++)if(surfaces[i].address==address)break;
    if(i==surface_count){if(surface_count==8)return surfaces;++surface_count;memset(surfaces+i,0,sizeof(surface));}
    s=surfaces+i;
    if(s->texture && (s->width!=w || s->height!=h)){IDirect3DSurface9_Release(s->top);IDirect3DTexture9_Release(s->texture);s->texture=NULL;s->top=NULL;}
    s->address=address;s->width=w;s->height=h;s->pitch=pitch;
    if(!s->texture) {
        CHECK(IDirect3DDevice9_CreateTexture(dev,w,h,1,D3DUSAGE_RENDERTARGET,frame_bytes==2?D3DFMT_R5G6B5:D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&s->texture,NULL));
        if(s->texture)IDirect3DTexture9_GetSurfaceLevel(s->texture,0,&s->top);
    }
    return s;
}
static void surface_target(surface *s)
{
    D3DVIEWPORT9 v={0};
    target=s;v.Width=s->width;v.Height=s->height;v.MaxZ=1;
    CHECK(IDirect3DDevice9_SetRenderTarget(dev,0,s->top));CHECK(IDirect3DDevice9_SetViewport(dev,&v));
    R(NV097_SET_WINDOW_CLIP_HORIZONTAL)=(s->width-1)<<16;R(NV097_SET_WINDOW_CLIP_VERTICAL)=(s->height-1)<<16;
}
DWORD *pb_back_buffer(void){return (DWORD *)buffers[buffer_next];}
DWORD pb_back_buffer_width(void){return frame_width;}
DWORD pb_back_buffer_height(void){return frame_height;}
DWORD pb_back_buffer_pitch(void){return frame_width*frame_bytes;}
uint32_t rf_host_scanout(void){return ((uint32_t)buffers[front_index])&0x03ffffffu;}
void pb_set_back_buffers(int count){buffer_count=(uint32_t)count+1;}
int pb_flips_pending(void){return 0;}
unsigned pb_deferred_swaps(void){return 0;}
void pb_set_color_format(unsigned format,bool swizzled){(void)swizzled;(void)format;}
void pb_show_front_screen(void){}
void pb_target_back_buffer(void){surface_target(surface_find((uint32_t)buffers[buffer_next],frame_width,frame_height,frame_width*frame_bytes));}
void pb_target_buffer(DWORD address,DWORD w,DWORD h,DWORD pitch){surface_target(surface_find(address,w,h,pitch));}
static void clear(int x,int y,int w,int h,DWORD flags,DWORD color)
{
    D3DRECT r;r.x1=x;r.y1=y;r.x2=x+w;r.y2=y+h;
    if(!target)return;
    IDirect3DDevice9_SetRenderState(dev,D3DRS_SCISSORTESTENABLE,0);
    CHECK(IDirect3DDevice9_Clear(dev,1,&r,flags,color,1.f,0));
}
void pb_fill(int x,int y,int w,int h,DWORD color)
{
    if(frame_bytes==2 && color<0x10000){color=(color>>11&31)*255/31<<16|(color>>5&63)*255/63<<8|(color&31)*255/31;}
    clear(x,y,w,h,D3DCLEAR_TARGET,color);
}
void pb_erase_depth_stencil_buffer(int x,int y,int w,int h){clear(x,y,w,h,D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0);}
/* ---- showing a picture ---- */
static void present(void)
{
    RECT client,to;uint32_t w,h;IDirect3DSurface9 *back;surface *s=NULL;uint32_t i;HRESULT r;
    for(i=0;i<surface_count;i++)if(surfaces[i].address==(uint32_t)buffers[front_index])s=surfaces+i;
    if(!s || !s->top || !dev)return;
    GetClientRect(host_window,&client);if(client.right<1 || client.bottom<1)return;
    if(client.right>(LONG)back_width)client.right=(LONG)back_width;if(client.bottom>(LONG)back_height)client.bottom=(LONG)back_height;
    w=(uint32_t)client.right;h=w*frame_height/frame_width;if(h>(uint32_t)client.bottom){h=(uint32_t)client.bottom;w=h*frame_width/frame_height;}
    to.left=(client.right-(LONG)w)/2;to.top=(client.bottom-(LONG)h)/2;to.right=to.left+(LONG)w;to.bottom=to.top+(LONG)h;
    if(FAILED(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back)))return;
    CHECK(IDirect3DDevice9_ColorFill(dev,back,&client,0));
    CHECK(IDirect3DDevice9_StretchRect(dev,s->top,NULL,back,&to,w==frame_width?D3DTEXF_POINT:D3DTEXF_LINEAR));
    IDirect3DSurface9_Release(back);
    r=IDirect3DDevice9_Present(dev,&client,&client,NULL,NULL);
    if(FAILED(r) && r!=D3DERR_DEVICELOST)gpu_error(__LINE__,r);
}
void host_gpu_repaint(void)
{
    if(!gpu_lock_ready || !TryEnterCriticalSection(&gpu_lock))return;
    if(dev && open_state && !in_scene)present();
    LeaveCriticalSection(&gpu_lock);
}
/* Console memory <- shown picture. */
static int front_copy(unsigned char *out,uint32_t pitch)
{
    IDirect3DSurface9 *copy=NULL;D3DLOCKED_RECT r;uint32_t y,i;surface *s=NULL;int ok=0;
    for(i=0;i<surface_count;i++)if(surfaces[i].address==(uint32_t)buffers[front_index])s=surfaces+i;
    if(!s || !s->top)return 0;
    if(FAILED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,s->width,s->height,frame_bytes==2?D3DFMT_R5G6B5:D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL)))return 0;
    if(SUCCEEDED(IDirect3DDevice9_GetRenderTargetData(dev,s->top,copy)) && SUCCEEDED(IDirect3DSurface9_LockRect(copy,&r,NULL,D3DLOCK_READONLY))) {
        for(y=0;y<s->height;y++)memcpy(out+y*pitch,(char *)r.pBits+y*(uint32_t)r.Pitch,s->width*frame_bytes);
        IDirect3DSurface9_UnlockRect(copy);ok=1;
    }
    IDirect3DSurface9_Release(copy);return ok;
}
void rf_host_front_read(void)
{
    if(!open_state)return;
    EnterCriticalSection(&gpu_lock);scene_end();(void)front_copy(buffers[front_index],frame_width*frame_bytes);LeaveCriticalSection(&gpu_lock);
}
void rf_host_front_written(void)
{
    IDirect3DSurface9 *copy=NULL;uint32_t i,y;D3DLOCKED_RECT r;surface *s=NULL;
    if(!open_state)return;
    EnterCriticalSection(&gpu_lock);scene_end();
    for(i=0;i<surface_count;i++)if(surfaces[i].address==(uint32_t)buffers[front_index])s=surfaces+i;
    if(s && s->top && SUCCEEDED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev,s->width,s->height,frame_bytes==2?D3DFMT_R5G6B5:D3DFMT_X8R8G8B8,D3DPOOL_SYSTEMMEM,&copy,NULL))) {
        if(SUCCEEDED(IDirect3DSurface9_LockRect(copy,&r,NULL,0))) {
            for(y=0;y<s->height;y++)memcpy((char *)r.pBits+y*(uint32_t)r.Pitch,buffers[front_index]+y*frame_width*frame_bytes,s->width*frame_bytes);
            IDirect3DSurface9_UnlockRect(copy);CHECK(IDirect3DDevice9_UpdateSurface(dev,copy,NULL,s->top,NULL));
        }
        IDirect3DSurface9_Release(copy);present();
    }
    LeaveCriticalSection(&gpu_lock);
}
static void shot_save(void)
{
    BITMAPFILEHEADER f={0};BITMAPINFOHEADER b={0};char path[MAX_PATH];static uint32_t saved;uint32_t bytes=frame_width*frame_height*4;unsigned char *p;FILE *o;
    if(!host_shot_every || frames%host_shot_every || saved>=host_shot_limit || frame_bytes!=4)return;
    p=malloc(bytes);
    if(p && front_copy(p,frame_width*4)) {
        snprintf(path,sizeof(path),"%s\\shot%04u_f%06u.bmp",host_shot_folder,saved,frames);o=fopen(path,"wb");
        if(o){f.bfType=0x4d42;f.bfOffBits=sizeof(f)+sizeof(b);f.bfSize=f.bfOffBits+bytes;b.biSize=sizeof(b);b.biWidth=(LONG)frame_width;b.biHeight=-(LONG)frame_height;b.biPlanes=1;b.biBitCount=32;
            fwrite(&f,sizeof(f),1,o);fwrite(&b,sizeof(b),1,o);fwrite(p,1,bytes,o);fclose(o);++saved;
            host_log("Picture %s at %.1f s",path,host_seconds());}
    }
    free(p);
    if(host_window_test) { /* what the window itself shows */
        RECT r;HDC screen=GetDC(host_window),dc=CreateCompatibleDC(screen);HBITMAP bits;BITMAPINFO info={0};void *at=NULL;
        GetClientRect(host_window,&r);info.bmiHeader.biSize=sizeof(info.bmiHeader);info.bmiHeader.biWidth=r.right;info.bmiHeader.biHeight=-r.bottom;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        bits=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&at,NULL,0);SelectObject(dc,bits);PrintWindow(host_window,dc,PW_CLIENTONLY|2);
        snprintf(path,sizeof(path),"%s\\window%04u.bmp",host_shot_folder,saved);o=fopen(path,"wb");
        if(o){f.bfSize=f.bfOffBits+r.right*r.bottom*4;b=info.bmiHeader;f.bfType=0x4d42;f.bfOffBits=sizeof(f)+sizeof(b);fwrite(&f,sizeof(f),1,o);fwrite(&b,sizeof(b),1,o);fwrite(at,4,r.right*r.bottom,o);fclose(o);}
        DeleteDC(dc);DeleteObject(bits);ReleaseDC(host_window,screen);
    }
}
int pb_finished(void)
{
    if(!open_state)return 0;
    EnterCriticalSection(&gpu_lock);
    scene_end();front_index=buffer_next;buffer_next=(buffer_next+1)%buffer_count;++frames;
    present();shot_save();textures_age();host_pages_changed();
    LeaveCriticalSection(&gpu_lock);return 0;
}
DWORD pb_get_vbl_counter(void){return (DWORD)(host_seconds()*60000.0/1001.0);}
DWORD pb_wait_for_vbl(void)
{
    DWORD start=pb_get_vbl_counter();
    while(pb_get_vbl_counter()==start)Sleep(1);
    return start+1;
}
/* ---- opening ---- */
static int device_create(void)
{
    D3DPRESENT_PARAMETERS p={0};HRESULT h;uint32_t i;D3DADAPTER_IDENTIFIER9 id;
    static const D3DVERTEXELEMENT9 layout[]={{0,0,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_POSITION,0},{0,16,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_BLENDWEIGHT,0},
        {0,32,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_COLOR,0},{0,48,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_COLOR,1},
        {0,64,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,0},{0,80,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_TEXCOORD,1},
        {0,96,D3DDECLTYPE_FLOAT4,0,D3DDECLUSAGE_NORMAL,0},D3DDECL_END()};
    d3d=Direct3DCreate9(D3D_SDK_VERSION);if(!d3d)return 0;
    /* A hidden plain window owns the device; the picture goes to the game window. */
    back_width=(UINT)GetSystemMetrics(SM_CXVIRTUALSCREEN);back_height=(UINT)GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if(back_width<1280)back_width=1280;if(back_height<720)back_height=720;if(back_width>7680)back_width=7680;if(back_height>4320)back_height=4320;
    p.Windowed=TRUE;p.SwapEffect=D3DSWAPEFFECT_COPY;p.BackBufferFormat=D3DFMT_X8R8G8B8;p.BackBufferWidth=back_width;p.BackBufferHeight=back_height;
    p.BackBufferCount=1;p.hDeviceWindow=host_window;p.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
    h=IDirect3D9_CreateDevice(d3d,D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,host_window,
        D3DCREATE_HARDWARE_VERTEXPROCESSING|D3DCREATE_MULTITHREADED|D3DCREATE_FPU_PRESERVE|D3DCREATE_NOWINDOWCHANGES,&p,&dev);
    if(FAILED(h)){host_log("Direct3D 9 device failed: %08lx",h);dev=NULL;return 0;}
    if(SUCCEEDED(IDirect3D9_GetAdapterIdentifier(d3d,0,0,&id)))host_log("Direct3D 9 on %s",id.Description);
    CHECK(IDirect3DDevice9_CreateVertexDeclaration(dev,layout,&declaration));CHECK(IDirect3DDevice9_SetVertexDeclaration(dev,declaration));
    CHECK(IDirect3DDevice9_CreateVertexBuffer(dev,STREAM_VERTICES*sizeof(vertex),D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&stream,NULL));
    CHECK(IDirect3DDevice9_SetStreamSource(dev,0,stream,0,sizeof(vertex)));
    for(i=0;i<PROGRAMS;i++) {
        ID3DBlob *code=compile(shader_head,programs[i].source,"vs_3_0",programs[i].name);if(!code)return 0;
        CHECK(IDirect3DDevice9_CreateVertexShader(dev,(const DWORD *)ID3D10Blob_GetBufferPointer(code),&programs[i].shader));ID3D10Blob_Release(code);
    }
    batch=malloc(VERTEX_LIMIT*sizeof(vertex));return batch!=NULL && stream!=NULL;
}
int pb_init(void)
{
    VIDEO_MODE m=XVideoGetMode();uint32_t i;
    if(!gpu_lock_ready){InitializeCriticalSection(&gpu_lock);gpu_lock_ready=1;}
    EnterCriticalSection(&gpu_lock);
    if(!dev && !device_create()){LeaveCriticalSection(&gpu_lock);return 1;}
    rf_xbox_render_sync|=1; /* commands run at once: the console's overlap ring has nothing to do */
    frame_width=(uint32_t)m.width;frame_height=(uint32_t)m.height;frame_bytes=(uint32_t)m.bpp/8;
    for(i=0;i<buffer_count;i++) {
        buffers[i]=MmAllocateContiguousMemory(frame_width*frame_height*frame_bytes);if(!buffers[i]){LeaveCriticalSection(&gpu_lock);return 1;}
        memset(buffers[i],0,frame_width*frame_height*frame_bytes);
    }
    if(depth && (depth_width!=frame_width || depth_height!=frame_height)){IDirect3DDevice9_SetDepthStencilSurface(dev,NULL);IDirect3DSurface9_Release(depth);depth=NULL;}
    if(!depth)CHECK(IDirect3DDevice9_CreateDepthStencilSurface(dev,frame_width,frame_height,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,FALSE,&depth,NULL));
    depth_width=frame_width;depth_height=frame_height;
    memset(reg,0,sizeof(reg));
    R(NV097_SET_DEPTH_TEST_ENABLE)=1;R(NV097_SET_DEPTH_MASK)=1;R(NV097_SET_DEPTH_FUNC)=0x203;R(NV097_SET_ALPHA_FUNC)=0x207;
    R(NV097_SET_BLEND_FUNC_SFACTOR)=1;R(NV097_SET_CULL_FACE)=NV097_SET_CULL_FACE_V_BACK;R(NV097_SET_FRONT_FACE)=NV097_SET_FRONT_FACE_V_CCW;
    for(i=0;i<16;i++){attribute[i][0]=attribute[i][1]=attribute[i][2]=0;attribute[i][3]=1;}
    buffer_next=0;front_index=buffer_count-1;open_state=1;
    pb_target_back_buffer();CHECK(IDirect3DDevice9_SetDepthStencilSurface(dev,depth));
    for(i=0;i<buffer_count;i++){surface_target(surface_find((uint32_t)buffers[i],frame_width,frame_height,frame_width*frame_bytes));clear(0,0,(int)frame_width,(int)frame_height,D3DCLEAR_TARGET,0);}
    pb_target_back_buffer();host_cpu_picture=0;
    LeaveCriticalSection(&gpu_lock);return 0;
}
void pb_kill(void)
{
    uint32_t i;
    if(!open_state)return;
    EnterCriticalSection(&gpu_lock);scene_end();open_state=0;target=NULL;
    {IDirect3DSurface9 *back;if(SUCCEEDED(IDirect3DDevice9_GetBackBuffer(dev,0,0,D3DBACKBUFFER_TYPE_MONO,&back))){IDirect3DDevice9_SetRenderTarget(dev,0,back);IDirect3DSurface9_Release(back);}}
    for(i=0;i<2;i++)IDirect3DDevice9_SetTexture(dev,i,NULL);
    for(i=0;i<surface_count;i++){if(surfaces[i].top)IDirect3DSurface9_Release(surfaces[i].top);if(surfaces[i].texture)IDirect3DTexture9_Release(surfaces[i].texture);}
    memset(surfaces,0,sizeof(surfaces));surface_count=0;
    for(i=0;i<3;i++){if(buffers[i])MmFreeContiguousMemory(buffers[i]);buffers[i]=NULL;}
    LeaveCriticalSection(&gpu_lock);
}
