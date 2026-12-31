/* Private renderer implementation; included once after vertex_program().
 * Distance fog of the 3D view. The scene picks colour and distance
 * (rf_scene_fog: level fog 4318c0, or the liquid the camera is in 431d1c);
 * the original's vertex fog 52fc70 is 1-z/far. The vertex programs put the
 * camera depth in the fog coordinate and the chip's linear fog turns it into
 * that factor per pixel, so wide faces need no clipping at the far distance.
 * The final combiner then blends the finished colour with the fog colour. */
uint32_t rf_xbox_world_fog[4]; /* fogged views, switches, unrecognised combiner, plain final combiner */
static uint32_t fog_final[2],fog_view_active,fog_installed;
/* The final combiner as generated from preview_fragment.ps.cg passes one
 * register through (D alone, or A times one). Find that register in the
 * commands just written, instead of assuming which one cgc chose. */
static void fog_learn(const uint32_t *q,const uint32_t *end)
{
    uint32_t cw,source;
    if(fog_final[0] || rf_xbox_world_fog[2])return;
    for(;q<end;q+=1+(*q>>18&0x7ffu)) {
        uint32_t first=*q&0x1ffcu,count=*q>>18&0x7ffu;
        if(NV097_SET_COMBINER_SPECULAR_FOG_CW0<first || NV097_SET_COMBINER_SPECULAR_FOG_CW0>=first+4*count)continue;
        cw=q[1+(NV097_SET_COMBINER_SPECULAR_FOG_CW0-first)/4];
        source=cw&255u;
        if(cw>>8 && !(source==0 && (cw>>8&255u)==0 && (cw>>16&255u)==0x20u && cw>>24))break;
        if(cw>>8)source=cw>>24;
        if(!source)break;
        rf_xbox_world_fog[3]=cw;fog_final[0]=cw;
        fog_final[1]=0x13000000u|source<<16|0x0300u; /* A fog.a, B colour, C fog.rgb */
        return;
    }
    ++rf_xbox_world_fog[2];
}
/* Switch fog within a block whose fragment program is preview_fragment. */
static uint32_t *fog_push(uint32_t *p,uint32_t on)
{
    on=on && fog_view_active;if(on==fog_installed)return p;
    fog_installed=on;++rf_xbox_world_fog[1];
    p=pb_push1(p,NV097_SET_FOG_ENABLE,on);
    return pb_push1(p,NV097_SET_COMBINER_SPECULAR_FOG_CW0,fog_final[on]);
}
static void fog_begin_view(uint32_t world)
{
    const rf_scene_fog_state *f=&rf_scene_fog;uint32_t *p;
    fog_installed=0;fog_view_active=world && f->active && f->far_distance>0 && fog_final[0];
    if(!fog_view_active)return;
    ++rf_xbox_world_fog[0];
    p=pb_begin();
    p=pb_push1(p,NV097_SET_FOG_MODE,NV097_SET_FOG_MODE_V_LINEAR);
    p=pb_push1(p,NV097_SET_FOG_GEN_MODE,NV097_SET_FOG_GEN_MODE_V_FOG_X);
    p=pb_push1(p,NV097_SET_FOG_COLOR,0xff000000u|(uint32_t)f->color[2]<<16|(uint32_t)f->color[1]<<8|f->color[0]);
    /* factor = bias + depth*scale - 1 */
    {float v[3]={2.0f,-1.0f/f->far_distance,0};pb_push(p++,NV097_SET_FOG_PARAMS,3);memcpy(p,v,12);p+=3;}
    pb_end(p);
}
static uint32_t fog_clear_color(uint32_t otherwise)
{
    const rf_scene_fog_state *f=&rf_scene_fog;
    return f->active && fog_final[0]?0xff000000u|(uint32_t)f->color[0]<<16|(uint32_t)f->color[1]<<8|f->color[2]:otherwise;
}
