/* Private renderer implementation; included once after vertex_program(). */
/* Cached geometry batches, queued draws per frame, and skinned draws per
 * frame (each needs a 150-row bone palette). A whole-map view (ctf06 from
 * the fighter) queues well over 128 prop/pickup draws; overflow used to fall
 * back to the CPU transform path at ~0.2 ms per batch on hardware. Rigid
 * draws carry no palette, so the draw list stays small. */
#define RETAINED_MODEL_LIMIT 384u
#define RETAINED_DRAW_LIMIT 768u
#define RETAINED_PALETTE_LIMIT 128u
#define RETAINED_MODEL_BUDGET (4u*1024u*1024u)
/* Normals are the chip's packed 11/11/10-bit signed vectors. */
typedef struct retained_skin_vertex {float position[3],weights[4],bones[4],uv[2];uint32_t normal;} retained_skin_vertex;
_Static_assert(sizeof(retained_skin_vertex)==56,"Retained skin attribute stride");
typedef struct retained_rigid_vertex {float position[3],uv[2];uint32_t normal;} retained_rigid_vertex;
_Static_assert(sizeof(retained_rigid_vertex)==24,"Retained rigid attribute stride");
#define RETAINED_SKIN_BONES 27u /* c8..c88; the lights follow. */
typedef struct retained_skin_part {uint32_t start,count,bones,two_sided;uint8_t ids[RETAINED_SKIN_BONES];} retained_skin_part;
typedef struct retained_model_entry {
    const rf_model_geometry *geometry;uint32_t batch,bones,vertices,part_count,bytes,stride;
    void *gpu;retained_skin_part *parts;rf_model_bounds *bounds;
    rf_model_box posed_bounds;uint32_t posed_valid;
} retained_model_entry;
typedef struct retained_model_draw {
    uint32_t entry,at_vertex,material,front_face,view_model,glow,palette;const uint32_t *corners;float rows[3][4],screen[4],lights[6][4];
} retained_model_draw;
static retained_model_entry retained_models[RETAINED_MODEL_LIMIT];
static retained_model_draw *retained_draws;
static float (*retained_palettes)[150][4];
static uint32_t retained_model_count,retained_model_bytes,retained_palette_count;
/* queued, rendered, cached batches, resident bytes, submitted vertices,
 * submitted draw parts, frame fallbacks, cache misses. */
uint32_t rf_xbox_retained_models[8];
/* Frame pairs: queued skeletal/rigid, submitted skeletal/rigid, vertices. */
uint32_t rf_xbox_retained_model_kinds[6];
/* tested skin/rigid, rejected skin/rigid, rejected vertices, bound bytes,
 * uncullable requests, culling-disabled fixture. */
uint32_t rf_xbox_model_visibility[8],rf_xbox_model_culling_disabled;
uint32_t rf_xbox_bounds_poses[2]; /* Full bounds evaluations, reused poses this frame. */
static uint32_t retained_normal(const float normal[3])
{
    uint32_t packed=0,i;
    for(i=0;i<3;i++) {
        float value=normal[i],scale=i<2?1023.f:511.f;int32_t whole;
        value=value>=-1?value<=1?value:1:-1;whole=(int32_t)(value*scale+(value<0?-.5f:.5f)); /* NaN packs as -1. */
        packed|=((uint32_t)whole&(i<2?0x7ffu:0x3ffu))<<(i*11);
    }
    return packed;
}
/* c89..c94: directions, then red, green and blue of the three lights with
 * the ambient light last (52fcf0). Without lights all of it is plain. */
static void retained_model_lights(float rows[6][4],const rf_model_lighting *lights,float plain)
{
    uint32_t i,j;memset(rows,0,6*sizeof(rows[0]));
    for(i=0;i<3;i++) {
        if(!lights){rows[3+i][3]=plain;continue;}
        for(j=0;j<3;j++){rows[i][j]=lights->lights[i][j];rows[3+i][j]=lights->lights[j][3+i]/255.f;}
        rows[3+i][3]=lights->ambient[i]/255.f;
    }
}
/* Memory for the props' own vertex colours (attribute 3). */
static void *retained_prop_light_memory(void *old,uint32_t bytes)
{
    if(old){if(stream_device_ready)while(pb_busy()){}MmFreeContiguousMemory(old);}
    return bytes?MmAllocateContiguousMemoryEx(bytes,0,0x03ffb000,0,PAGE_READWRITE|PAGE_WRITECOMBINE):NULL;
}
static void retained_models_begin(void)
{
    retained_draw_count=retained_palette_count=0;memset(rf_xbox_texture_reuse,0,sizeof(rf_xbox_texture_reuse));
    memset(rf_xbox_bounds_poses,0,sizeof(rf_xbox_bounds_poses));
    memset(rf_xbox_model_visibility,0,5*sizeof(uint32_t));rf_xbox_model_visibility[6]=0;
    rf_xbox_model_visibility[7]=rf_xbox_model_culling_disabled;
    rf_xbox_retained_models[0]=rf_xbox_retained_models[1]=rf_xbox_retained_models[4]=rf_xbox_retained_models[5]=rf_xbox_retained_models[6]=0;
    memset(rf_xbox_retained_model_kinds,0,sizeof(rf_xbox_retained_model_kinds));
}
static void retained_models_close(void)
{
    uint32_t i;if(stream_device_ready)while(pb_busy()){}
    for(i=0;i<retained_model_count;i++) {
        if(retained_models[i].gpu)MmFreeContiguousMemory(retained_models[i].gpu);
        free(retained_models[i].parts);free(retained_models[i].bounds);
    }
    free(retained_draws);retained_draws=NULL;free(retained_palettes);retained_palettes=NULL;memset(retained_models,0,sizeof(retained_models));
    retained_model_count=retained_draw_count=retained_model_bytes=retained_palette_count=0;
    memset(rf_xbox_retained_models,0,sizeof(rf_xbox_retained_models));
    memset(rf_xbox_model_visibility,0,sizeof(rf_xbox_model_visibility));
    memset(rf_xbox_retained_model_kinds,0,sizeof(rf_xbox_retained_model_kinds));
}
static int retained_skin_source(const rf_model_geometry *geometry,const rf_model_draw_batch *draw,
    uint32_t index,uint32_t bones,retained_skin_vertex *v)
{
    const rf_model_vertex *original,*source;uint32_t j;
    if(index>=draw->vertices)return RF_FORMAT;original=geometry->vertices+draw->first_vertex+index;
    while(geometry->reuse[draw->first_vertex+index]>0) {
        uint32_t distance=(uint32_t)geometry->reuse[draw->first_vertex+index];
        if(distance>index)return RF_FORMAT;index-=distance;
    }
    source=geometry->vertices+draw->first_vertex+index;memset(v,0,sizeof(*v));
    memcpy(v->position,source->position,12);memcpy(v->uv,original->uv,8);v->normal=retained_normal(source->normal);
    for(j=0;j<3;j++)if(!isfinite(v->position[j]))return RF_FORMAT;
    for(j=0;j<2;j++)if(!isfinite(v->uv[j]))return RF_FORMAT;
    for(j=0;bones && j<4 && source->weights[j];j++) {
        if(source->bones[j]>=bones)return RF_FORMAT;
        v->weights[j]=(float)source->weights[j]*(1.0f/256.0f);v->bones[j]=(float)source->bones[j];
    }
    return RF_OK;
}
static int retained_skin_add(retained_skin_part *part,const retained_skin_vertex vertices[3])
{
    uint32_t i,j,k;retained_skin_part next=*part;
    for(i=0;i<3;i++)for(j=0;j<4 && vertices[i].weights[j];j++) {
        uint32_t bone=(uint32_t)vertices[i].bones[j];
        for(k=0;k<next.bones;k++)if(next.ids[k]==bone)break;
        if(k==next.bones){if(k==RETAINED_SKIN_BONES)return 0;next.ids[next.bones++]=(uint8_t)bone;}
    }
    *part=next;return 1;
}
static int retained_model_cache(const rf_model_geometry *geometry,uint32_t batch,uint32_t bones,uint32_t *slot)
{
    const rf_model_draw_batch *draw;retained_model_entry entry={0};uint32_t pass,i,j,k;uint64_t bytes;int status;
    if(!geometry || !geometry->batches || batch>=geometry->batch_count || !geometry->vertices || !geometry->triangles || !geometry->reuse)return RF_RANGE;
    for(i=0;i<retained_model_count;i++)if(retained_models[i].geometry==geometry && retained_models[i].batch==batch && retained_models[i].bones==bones) {
        if(!retained_models[i].gpu)return RF_NOT_FOUND;*slot=i;return RF_OK;
    }
    if(retained_model_count==RETAINED_MODEL_LIMIT)return RF_NOT_FOUND;
    draw=geometry->batches+batch;
    if(draw->first_vertex>geometry->vertex_count || draw->vertices>geometry->vertex_count-draw->first_vertex ||
       draw->first_triangle>geometry->triangle_count || draw->triangles>geometry->triangle_count-draw->first_triangle)return RF_RANGE;
    entry.geometry=geometry;entry.batch=batch;entry.bones=bones;
    entry.stride=bones?sizeof(retained_skin_vertex):sizeof(retained_rigid_vertex);
    *slot=retained_model_count;retained_models[retained_model_count++]=entry;++rf_xbox_retained_models[7];
    bytes=((uint64_t)draw->triangles*3*entry.stride+4095u)&~4095ull;
    if(!draw->vertices || !draw->triangles || bytes>RETAINED_MODEL_BUDGET-retained_model_bytes)return RF_NOT_FOUND;
    entry.vertices=draw->triangles*3;
    for(pass=0;pass<2;pass++) {
        retained_skin_part part={0};uint32_t parts=0;
        part.bones=bones?1:0; /* Bone0 makes zero-weight skinning fetches valid. */
        for(i=0;i<draw->triangles;i++) {
            retained_skin_vertex v[3];
            uint32_t two_sided=(geometry->triangles[draw->first_triangle+i].flags&0x20u)!=0;
            for(j=0;j<3;j++) {
                status=retained_skin_source(geometry,draw,geometry->triangles[draw->first_triangle+i].indices[j],bones,v+j);
                if(status)goto failed;
            }
            if((part.count && part.two_sided!=two_sided) || !retained_skin_add(&part,v)) {
                if(pass)entry.parts[parts]=part;
                ++parts;memset(&part,0,sizeof(part));part.start=i*3;part.bones=bones?1:0;
                if(!retained_skin_add(&part,v)){status=RF_FORMAT;goto failed;}
            }
            part.two_sided=two_sided;
            if(pass)for(j=0;j<3;j++) {
                uint32_t influence;
                for(influence=0;bones && influence<4;influence++) {
                    for(k=0;k<part.bones;k++)if(part.ids[k]==(uint32_t)v[j].bones[influence])break;
                    if(k==part.bones){status=RF_FORMAT;goto failed;}v[j].bones[influence]=(float)(k*3);
                }
                if(bones)((retained_skin_vertex*)entry.gpu)[i*3+j]=v[j];
                else {
                    retained_rigid_vertex rigid;
                    memcpy(rigid.position,v[j].position,12);memcpy(rigid.uv,v[j].uv,8);rigid.normal=v[j].normal;
                    ((retained_rigid_vertex*)entry.gpu)[i*3+j]=rigid;
                }
            }
            part.count+=3;
        }
        if(pass)entry.parts[parts]=part;
        ++parts;
        if(!pass) {
            entry.part_count=parts;
            uint32_t bounds_bytes=rf_xbox_model_culling_disabled?0:sizeof(rf_model_bounds)+bones*48;
            bytes=(((uint64_t)entry.vertices*entry.stride+4095u)&~4095ull)+(uint64_t)parts*sizeof(retained_skin_part)+bounds_bytes;
            if(bytes>RETAINED_MODEL_BUDGET-retained_model_bytes)return RF_NOT_FOUND;entry.bytes=(uint32_t)bytes;
            entry.gpu=MmAllocateContiguousMemoryEx(entry.vertices*entry.stride,0,0x03ffb000,0,PAGE_READWRITE|PAGE_WRITECOMBINE);
            entry.parts=calloc(parts,sizeof(retained_skin_part));entry.bounds=bounds_bytes?malloc(bounds_bytes):NULL;
            if(!entry.gpu || !entry.parts || (bounds_bytes && !entry.bounds)){status=RF_NOT_FOUND;goto failed;}
            if(entry.bounds) {
                status=rf_model_bounds_build(geometry,batch,bones,entry.bounds);
                if(status==RF_NOT_FOUND){free(entry.bounds);entry.bounds=NULL;entry.bytes-=bounds_bytes;}
                else if(status)goto failed;
            }
        } else if(parts!=entry.part_count){status=RF_FORMAT;goto failed;}
    }
    __builtin_ia32_sfence();retained_models[*slot]=entry;retained_model_bytes+=entry.bytes;
    if(entry.bounds)rf_xbox_model_visibility[5]+=sizeof(rf_model_bounds)+bones*48;
    ++rf_xbox_retained_models[2];rf_xbox_retained_models[3]=retained_model_bytes;return RF_OK;
failed:
    if(entry.gpu)MmFreeContiguousMemory(entry.gpu);free(entry.parts);free(entry.bounds);return status;
}
/* view_model: first-person request. Its CPU path draws after the scope
 * magnification of the world prefix and writes Z=16384/(1+q), so it keeps
 * the unscaled projection and selects the view-model depth constants. */
static int retained_model_queue(const rf_model_geometry *geometry,uint32_t batch,const float (*matrices)[12],uint32_t bones,
    const rf_model_projection *view,uint32_t material,uint32_t at_vertex,uint32_t view_model)
{
    retained_model_draw *draw;uint32_t slot,i,j;float determinant;int status;rf_model_projection scoped;
    if(!view || (bones && !matrices))return RF_RANGE;
    if(!isfinite(rf_scene_scope_projection) || rf_scene_scope_projection<1)return RF_RANGE;
    /* World requests are scope-magnified like the CPU world prefix; view
     * models are not. Copy so fallback callers keep the original projection. */
    scoped=*view;
    if(!view_model){scoped.screen[0]*=rf_scene_scope_projection;scoped.screen[1]*=rf_scene_scope_projection;}
    view=&scoped;
    if((!bones && matrices) || bones>50 || !view->perspective)goto fallback;
    for(i=0;i<9;i++)if(!isfinite(view->rotation[i]))return RF_RANGE;
    for(i=0;i<3;i++)if(!isfinite(view->camera[i]))return RF_RANGE;
    for(i=0;i<4;i++)if(!isfinite(view->screen[i]))return RF_RANGE;
    {const float *m=view->rotation;
     determinant=m[0]*(m[4]*m[8]-m[5]*m[7])-m[1]*(m[3]*m[8]-m[5]*m[6])+m[2]*(m[3]*m[7]-m[4]*m[6]);}
    determinant*=view->screen[0]*view->screen[1];
    if(!isfinite(determinant) || determinant==0)goto fallback;
    if(!retained_draws) {
        retained_draws=calloc(RETAINED_DRAW_LIMIT,sizeof(*retained_draws));if(!retained_draws)goto fallback;
        retained_palettes=calloc(RETAINED_PALETTE_LIMIT,sizeof(*retained_palettes));
        if(!retained_palettes){free(retained_draws);retained_draws=NULL;goto fallback;}
        retained_model_bytes=RETAINED_DRAW_LIMIT*sizeof(*retained_draws)+RETAINED_PALETTE_LIMIT*sizeof(*retained_palettes)+sizeof(retained_models);
        rf_xbox_retained_models[3]=retained_model_bytes;
    }
    status=retained_model_cache(geometry,batch,bones,&slot);
    if(status==RF_NOT_FOUND)goto fallback;if(status)return status;
    if(!rf_xbox_model_culling_disabled && retained_models[slot].bounds) {
        uint32_t visible=1;
        {retained_model_entry *entry=retained_models+slot;
         void *stored=(void *)(entry->bounds+1);
         if(!entry->posed_valid || (bones && memcmp(stored,matrices,bones*48))) {
            status=rf_model_bounds_pose(entry->bounds,matrices,&entry->posed_bounds);if(status)return status;
            if(bones)memcpy(stored,matrices,bones*48);entry->posed_valid=1;++rf_xbox_bounds_poses[0];
         } else ++rf_xbox_bounds_poses[1];
         status=rf_model_box_visible(&entry->posed_bounds,view,640,480,&visible);if(status)return status;}
        ++rf_xbox_model_visibility[bones?0:1];
        if(!visible) {
            ++rf_xbox_model_visibility[bones?2:3];rf_xbox_model_visibility[4]+=retained_models[slot].vertices;
            return RF_OK;
        }
    } else ++rf_xbox_model_visibility[6];
    /* Culled requests consume no draw slot; only visible overflow falls back. */
    if(retained_draw_count==RETAINED_DRAW_LIMIT || (bones && retained_palette_count==RETAINED_PALETTE_LIMIT))goto fallback;
    if(retained_draw_count && retained_draws[retained_draw_count-1].at_vertex>at_vertex)return RF_RANGE;
    draw=retained_draws+retained_draw_count;draw->entry=slot;draw->at_vertex=at_vertex;draw->material=material;
    draw->glow=batch<geometry->batch_count && geometry->batches[batch].render_mode==RF_MODEL_RENDER_GLOW;
    draw->view_model=view_model!=0;draw->corners=bones || draw->glow?NULL:rf_scene_model_shading.corners;
    retained_model_lights(draw->lights,draw->glow || draw->corners?NULL:rf_scene_model_shading.lights,draw->corners?0.f:1.f);
    draw->palette=bones?retained_palette_count:UINT32_MAX;
    /* Original accepts dot(camera-a, cross(b-a,c-b)) > 0. Screen Y is
     * downward: a positive signed screen area is clockwise on NV2A. */
    draw->front_face=determinant<0?NV097_SET_FRONT_FACE_V_CW:NV097_SET_FRONT_FACE_V_CCW;
    for(i=0;i<3;i++) {
        memcpy(draw->rows[i],view->rotation+i*3,12);draw->rows[i][3]=0;
        for(j=0;j<3;j++)draw->rows[i][3]-=draw->rows[i][j]*view->camera[j];
    }
    memcpy(draw->screen,view->screen,16);
    for(i=0;i<bones;i++)for(j=0;j<3;j++) {
        float *row=retained_palettes[draw->palette][i*3+j];uint32_t k;
        row[0]=matrices[i][j];row[1]=matrices[i][3+j];row[2]=matrices[i][6+j];row[3]=matrices[i][9+j];
        for(k=0;k<4;k++)if(!isfinite(row[k]))return RF_RANGE;
    }
    if(bones)++retained_palette_count;
    ++retained_draw_count;rf_xbox_retained_models[0]=retained_draw_count;
    ++rf_xbox_retained_model_kinds[bones?0:1];return RF_OK;
fallback:
    ++rf_xbox_retained_models[6];return RF_NOT_FOUND;
}
static int retained_model_prepare(const rf_model_geometry *geometry,uint32_t batch,const float (*matrices)[12],uint32_t bones,
    const rf_model_projection *view,uint32_t material,uint32_t at_vertex)
{return retained_model_queue(geometry,batch,matrices,bones,view,material,at_vertex,0);}
static int retained_view_model_prepare(const rf_model_geometry *geometry,uint32_t batch,const float (*matrices)[12],uint32_t bones,
    const rf_model_projection *view,uint32_t material,uint32_t at_vertex)
{return retained_model_queue(geometry,batch,matrices,bones,view,material,at_vertex,1);}
/* Retained models bind a known 1x1 0xffffffff fallback on unit1 and emit
 * lightmap coordinates (0,0,0,1). Preserve both register-combiner iterations,
 * including their intermediate clamp and stage1 x2 operation, but replace
 * that texture operand with exact ONE = ZERO | UNSIGNED_INVERT. */
static void retained_model_lightmap_mode(uint32_t white)
{
    uint32_t *p=pb_begin();
    p=pb_push1(p,NV097_SET_SHADER_STAGE_PROGRAM,
        field(NV097_SET_SHADER_STAGE_PROGRAM_STAGE0,NV097_SET_SHADER_STAGE_PROGRAM_STAGE0_2D_PROJECTIVE)|
        field(NV097_SET_SHADER_STAGE_PROGRAM_STAGE1,white?
            NV097_SET_SHADER_STAGE_PROGRAM_STAGE1_PROGRAM_NONE:NV097_SET_SHADER_STAGE_PROGRAM_STAGE1_2D_PROJECTIVE));
    p=pb_push1(p,NV097_SET_TEXTURE_CONTROL0+0x40,white?0:NV097_SET_TEXTURE_CONTROL0_ENABLE);
    p=pb_push1(p,NV097_SET_COMBINER_COLOR_ICW+4,
        field(NV097_SET_COMBINER_COLOR_ICW_A_SOURCE,4)|
        field(NV097_SET_COMBINER_COLOR_ICW_A_MAP,6)|
        field(NV097_SET_COMBINER_COLOR_ICW_B_SOURCE,white?0:9)|
        field(NV097_SET_COMBINER_COLOR_ICW_B_MAP,white?1:6));
    pb_end(p);
}
static int retained_model_render(uint32_t request,uint32_t previous,const rf_materials *materials,const gpu_texture *textures,uint32_t install_program)
{
    static const uint32_t skinned_program[]={
#include "skinned_vertex.inl"
    };
    static const uint32_t rigid_program[]={
#include "rigid_vertex.inl"
    };
    const retained_model_draw *draw=retained_draws+request;const retained_model_entry *entry=retained_models+draw->entry;
    const gpu_texture *texture=draw->material<materials->count && textures[draw->material].pixels?textures+draw->material:textures+materials->count;
    const gpu_texture *white=textures+materials->count,*previous_texture=NULL;uint32_t i,part_index,*p;
    renderer_command_batch commands={NULL,NULL,rf_xbox_command_blocks+4};
    if(rf_xbox_experiment&1)return RF_OK; /* null-draw bottleneck experiment */
    /* install_program starts each CPU-boundary/same-shader run. Within that
     * run, the immediately preceding request proves the last unit0 binding;
     * no cross-pass/frame pointer cache or caller-owned mutation is needed. */
    if(!install_program && previous!=UINT32_MAX) {
        uint32_t previous_material=retained_draws[previous].material;
        previous_texture=previous_material<materials->count && textures[previous_material].pixels?
            textures+previous_material:white;
    }
    if(install_program) {
        if(entry->bones)vertex_program(skinned_program,sizeof(skinned_program)/4);
        else vertex_program(rigid_program,sizeof(rigid_program)/4);
        retained_model_lightmap_mode(1);
    }
    p=pb_begin();p=pb_push1(p,NV097_SET_TRANSFORM_CONSTANT_LOAD,96);
    pb_push(p++,NV097_SET_TRANSFORM_CONSTANT,12);memcpy(p,draw->rows,48);p+=12;
    p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,draw->screen[0],draw->screen[1],draw->screen[2],draw->screen[3]);
    /* The caller resets install_program at every CPU-mesh boundary and
     * shader-kind change. Intervening same-kind draws only alter c0..c3 and
     * the bone palette at c8+, so these constants remain identical. */
    if(install_program) {
        /* c4 depth: world Z=K*(1-.1q); view model Z=16384*(1-0q)/(1+1q),
         * the CPU first-person band (scene.c position[2]=16384/(1+q)).
         * c7.x=0 leaves world models dividing by exactly depth.z=1. The
         * caller reinstalls on every view_model change (shader kind bit1). */
        if(draw->view_model)p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,16384.0f,0,1,0);
        else p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,(1000.0f/999.9f)*16777215.0f,.1f,1,0);
        p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,.5f,.5f,.5f,1);
        p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,0,1,0,0); /* Cg literal c6. */
    }
    /* c7: depth divisor, then how much of the vertex colour to add. */
    p=pb_push1(p,NV097_SET_TRANSFORM_CONSTANT_LOAD,96+7);
    p=pb_push4f(p,NV097_SET_TRANSFORM_CONSTANT,draw->view_model?1.0f:0.0f,draw->corners?1.0f:0.0f,0,0);
    p=pb_push1(p,NV097_SET_TRANSFORM_CONSTANT_LOAD,96+89);
    pb_push(p++,NV097_SET_TRANSFORM_CONSTANT,24);memcpy(p,draw->lights,96);p+=24;
    pb_end(p);p=pb_begin(); /* A block holds 128 words. */
    /* One command block per draw: constants and state share it. */
    p=pb_push1(p,NV097_SET_FRONT_FACE,draw->front_face);
    if(install_program)p=pb_push1(p,NV097_SET_CULL_FACE,NV097_SET_CULL_FACE_V_BACK);
    /* Glow batches (RF_MODEL_RENDER_GLOW): additive, depth read only. */
    p=pb_push1(p,NV097_SET_BLEND_FUNC_DFACTOR,draw->glow?NV097_SET_BLEND_FUNC_DFACTOR_V_ONE:NV097_SET_BLEND_FUNC_DFACTOR_V_ONE_MINUS_SRC_ALPHA);
    p=fog_push(p,!draw->glow);
    p=pb_push1(p,NV097_SET_BLEND_ENABLE,texture->transparent||draw->glow);p=pb_push1(p,NV097_SET_DEPTH_MASK,!texture->transparent&&!draw->glow);
    if(!previous_texture ||
       (((uint32_t)previous_texture->pixels^(uint32_t)texture->pixels)&0x03ffffffu) ||
       previous_texture->format!=texture->format) {
        p=pb_push1(p,NV097_SET_TEXTURE_OFFSET,(uint32_t)texture->pixels&0x03ffffff);
        p=pb_push1(p,NV097_SET_TEXTURE_FORMAT,texture->format);p=pb_push1(p,NV097_SET_TEXTURE_CONTROL0,TEXTURE_CONTROL(texture));++rf_xbox_texture_reuse[2];
    } else ++rf_xbox_texture_reuse[3];
    if(install_program) {
        /* Unit1 is disabled for this exact constant-white specialization. */
        for(i=0;i<16;i++)p=pb_push1(p,NV097_SET_VERTEX_DATA_ARRAY_FORMAT+4*i,NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F);
    }
    {const uint32_t skinned_attribute[5]={0,1,10,9,2},skinned_offset[5]={0,12,28,44,52},skinned_size[5]={3,4,4,2,1};
     const uint32_t rigid_attribute[3]={0,9,2},rigid_offset[3]={0,12,20},rigid_size[3]={3,2,1};
     const uint32_t *attribute=entry->bones?skinned_attribute:rigid_attribute;
     const uint32_t *offset=entry->bones?skinned_offset:rigid_offset;
     const uint32_t *size=entry->bones?skinned_size:rigid_size;
     uint32_t count=entry->bones?5:3;
     for(i=0;i<count;i++) {
        /* Stride/layout depend only on the unchanged rigid/skinned kind;
         * GPU source addresses still change with every geometry entry. */
        if(install_program)p=pb_push1(p,NV097_SET_VERTEX_DATA_ARRAY_FORMAT+attribute[i]*4,
            field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE,attribute[i]==2?NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_CMP:NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F)|
            field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_SIZE,size[i])|field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_STRIDE,entry->stride));
        p=pb_push1(p,NV097_SET_VERTEX_DATA_ARRAY_OFFSET+attribute[i]*4,((uint32_t)entry->gpu+offset[i])&0x03ffffff);
     }
     /* The colour array changes from prop to prop within a run. */
     if(!entry->bones) {
        p=pb_push1(p,NV097_SET_VERTEX_DATA_ARRAY_FORMAT+3*4,draw->corners?
            field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE,NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D)|
            field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_SIZE,4)|field(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_STRIDE,4):
            NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F);
        if(draw->corners)p=pb_push1(p,NV097_SET_VERTEX_DATA_ARRAY_OFFSET+3*4,(uint32_t)draw->corners&0x03ffffff);
     }}
    pb_end(p);
    for(part_index=0;part_index<entry->part_count;part_index++) {
        const retained_skin_part *part=entry->parts+part_index;float palette[RETAINED_SKIN_BONES*3][4];uint32_t start=part->start,remaining=part->count;
        for(i=0;i<part->bones;i++)memcpy(palette+i*3,retained_palettes[draw->palette]+part->ids[i]*3,48);
        for(i=0;i<part->bones*3;) {
            /* The constant method window is 32 dwords (eight float4 rows). */
            uint32_t count=part->bones*3-i;if(count>8)count=8;
            p=renderer_reserve(&commands,3+count*4);p=pb_push1(p,NV097_SET_TRANSFORM_CONSTANT_LOAD,104+i);
            pb_push(p++,NV097_SET_TRANSFORM_CONSTANT,count*4);memcpy(p,palette+i,count*16);p+=count*4;commands.p=p;i+=count;++rf_xbox_command_blocks[5];
        }
        p=renderer_reserve(&commands,4);p=pb_push1(p,NV097_SET_CULL_FACE_ENABLE,!part->two_sided);
        p=pb_push1(p,NV097_SET_BEGIN_END,NV097_SET_BEGIN_END_OP_TRIANGLES);commands.p=p;++rf_xbox_command_blocks[5];
        while(remaining) {
            uint32_t count=remaining>252?252:remaining;p=renderer_reserve(&commands,2);
            p=pb_push1(p,0x40000000|NV097_DRAW_ARRAYS,field(NV097_DRAW_ARRAYS_COUNT,count-1)|field(NV097_DRAW_ARRAYS_START_INDEX,start));
            commands.p=p;start+=count;remaining-=count;++rf_xbox_command_blocks[5];
        }
        p=renderer_reserve(&commands,2);p=pb_push1(p,NV097_SET_BEGIN_END,NV097_SET_BEGIN_END_OP_END);commands.p=p;++rf_xbox_command_blocks[5];
    }
    renderer_flush(&commands);
    ++rf_xbox_retained_models[1];rf_xbox_retained_models[4]+=entry->vertices;rf_xbox_retained_models[5]+=entry->part_count;
    ++rf_xbox_retained_model_kinds[entry->bones?2:3];rf_xbox_retained_model_kinds[entry->bones?4:5]+=entry->vertices;return RF_OK;
}
