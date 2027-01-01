#ifndef RF_SCENE_RAIL_TRAIL_INC
#define RF_SCENE_RAIL_TRAIL_INC
/* Rail Driver shot visuals. The trail (4c7cd2, 4c2570..4c2916) is two long
 * crossed triangles from the barrel to a tip that runs off with the slug. The
 * slug itself (4c72c0) is the weapon's own bitmap: with a +Length: a streak that
 * long behind it with a red glow in the middle, else a glow as large as its
 * $Head Radius:. */
#define SCENE_RAIL_TRAILS 16u
static struct {rf_rail_trail trail;uint32_t active,slot,serial;} scene_rail_trails[SCENE_RAIL_TRAILS];
static struct {char bitmap[64];float head,length,tail;} scene_slug;static int32_t scene_slug_weapon=-1;
static scene_picture scene_slug_picture,scene_slug_glow;
/* Whether this precision round (scene_precision_gameplay.inc) still flies, where, and its path; slot UINT32_MAX never does. */
static uint32_t scene_precision_round_at(uint32_t slot,uint32_t serial,int32_t *weapon,float position[3],float path[3]);
static uint32_t scene_precision_round_serial(uint32_t slot);
/* 4c33a3..4c34bb, for the one weapon that the port shoots as a slug. */
static int scene_slug_weapon_line(int32_t weapon,const char *line,const char *value)
{
    if(weapon!=rf_weapon_name_find(&campaign_weapon_supply.names,"rail_gun"))return 0;
    if(!strncmp(line,"$Bitmap Filename:",17)) {
        uint32_t n=0;if(*value=='"')++value;
        while(value[n] && value[n]!='"' && n+1<sizeof(scene_slug.bitmap)){scene_slug.bitmap[n]=value[n];++n;}
        scene_slug.bitmap[n]=0;scene_slug_weapon=weapon;return 1;
    }
    if(!strncmp(line,"$Head Radius:",13)){scene_slug.head=scene_tracer_number(value);return 1;}
    if(!strncmp(line,"+Length:",8)){scene_slug.length=scene_tracer_number(value);return 1;}
    if(!strncmp(line,"+Tail Radius:",13)){scene_slug.tail=scene_tracer_number(value);return 1;}
    return 0;
}
/* Rail world hits: weapons.tbl rail_gun "$Impact Vclips: rail_rifle_hit",
 * vclip.tbl rail_rifle_hit = railriflehit.VFX (radius 10). Drawn through the
 * shared VFX emitter (scene_rail_hits_draw) facing back along the shot; the
 * effect retires when its animation ends or after 2 s. */
#define SCENE_RAIL_HITS 4u
#define SCENE_RAIL_HIT_SECONDS 2.f
static struct {float position[3],basis[9],age;uint32_t active;} scene_rail_hits[SCENE_RAIL_HITS];
uint32_t rf_scene_rail_hit[4]; /* hits recorded, effects drawn, effect loaded, retired */
uint32_t rf_scene_rail_object_hit[2]; /* flesh, other-object rail_rifle_hit effects */
static rf_image scene_rail_trail_image;static uint32_t scene_rail_trail_ready;
/* tracer01.tga (maps2.vpp, 64x64, black background): the player's tracer streak
 * drawn camera-facing (scene_player_rounds.inc), since Tracer01.VFX's planes lie
 * along the flight line and are edge-on from the shooter's eye. */
static rf_image scene_tracer_beam_image;static uint32_t scene_tracer_beam_ready;
/* shots, beams drawn, image loaded, world contacts */
uint32_t rf_scene_rail_trail[4];
static int scene_rail_trail_open(rf_vpp *maps,uint32_t map_count)
{
    uint32_t i;
    memset(scene_rail_trails,0,sizeof(scene_rail_trails));memset(rf_scene_rail_trail,0,sizeof(rf_scene_rail_trail));
    memset(scene_rail_hits,0,sizeof(scene_rail_hits));memset(rf_scene_rail_hit,0,sizeof(rf_scene_rail_hit));
    if(!scene_tracer_beam_ready)for(i=0;i<map_count;i++){rf_vpp_entry entry;
        if(rf_vpp_find(maps+i,"tracer01.tga",&entry)!=RF_OK)continue;
        if(!rf_image_open(&scene_tracer_beam_image,maps+i,&entry,64*1024))scene_tracer_beam_ready=1;
        break;}
    if(map_count && scene_slug.bitmap[0] && !scene_slug_picture.image.rgba) {
        (void)scene_picture_open(&scene_slug_picture,maps,maps+1,map_count-1,scene_slug.bitmap,128u*128u*4u);
        if(scene_slug.length!=0)(void)scene_picture_open(&scene_slug_glow,maps,maps+1,map_count-1,"glow01.tga",128u*128u*4u);
    }
    if(scene_rail_trail_ready){rf_scene_rail_trail[2]=1;return RF_OK;}
    for(i=0;i<map_count;i++){rf_vpp_entry entry;
        if(rf_vpp_find(maps+i,"railrifle1TrailAlpha.tga",&entry)!=RF_OK)continue; /* 4c23c4 */
        if(!rf_image_open(&scene_rail_trail_image,maps+i,&entry,256*1024))scene_rail_trail_ready=rf_scene_rail_trail[2]=1;
        break;}
    return RF_OK; /* Optional: a missing bitmap only drops the beam. */
}
static void scene_rail_trail_close(void)
{
    if(scene_rail_trail_ready)rf_image_close(&scene_rail_trail_image);
    if(scene_tracer_beam_ready)rf_image_close(&scene_tracer_beam_image);
    scene_picture_close(&scene_slug_picture);scene_picture_close(&scene_slug_glow);
    scene_rail_trail_ready=scene_tracer_beam_ready=0;memset(scene_rail_trails,0,sizeof(scene_rail_trails));
}
/* Record one rail_rifle_hit effect at a contact, facing back along the shot. */
static void scene_rail_hit_record(const float point[3],const float path[3])
{
    float back[3],m[3][3];uint32_t h,k,slot=0;
    for(k=0;k<3;k++)back[k]=-path[k];
    if(rf_entity_navigation_basis(back,m))return;
    for(h=0;h<SCENE_RAIL_HITS;h++){if(!scene_rail_hits[h].active){slot=h;break;}
        if(scene_rail_hits[h].age>scene_rail_hits[slot].age)slot=h;}
    memcpy(scene_rail_hits[slot].position,point,12);memcpy(scene_rail_hits[slot].basis,m,36);
    scene_rail_hits[slot].age=0;scene_rail_hits[slot].active=1;++rf_scene_rail_hit[0];
}
/* Object hits (4c59f0 -> 4c8a10, the weapon's $Impact Vclips at the contact):
 * a flesh target (object +1fc == 3) gets them when the weapon's damage
 * (+0x14c) exceeds 1.0 (DAT_5893f8); any other object (vehicles, robots)
 * gets them unless it is the local player (48aa30). Weapon flag +0x264 bit
 * 0x40 suppresses both; rail_gun does not set it. */
static void scene_rail_object_hit(const float point[3],const float path[3],uint32_t flesh,float damage)
{
    if(flesh && !(damage>1.f))return;
    ++rf_scene_rail_object_hit[flesh?0:1];
    scene_rail_hit_record(point,path);
}
/* Fire: the world contact along the shot path gets its impact. slot: the precision round's, or UINT32_MAX when it hit at once. */
static void scene_rail_trail_fire(scene_stream *stream,int32_t weapon,const float eye[3],const float path[3],uint32_t slot)
{
    float end[3],muzzle[3],direction[3],far_square=0,near_square=0,length=0;rf_collision_solid_hit hit;uint32_t matched=0,i,k,pick=0;
    ++rf_scene_rail_trail[0];
    for(k=0;k<3;k++){end[k]=eye[k]+path[k];length+=path[k]*path[k];}
    if(stream->collision && !rf_geometry_collision_ray(stream->collision,&campaign_movers,eye,end,0x26,&hit,&matched) && matched) {
        memcpy(end,hit.hit.point,12);++rf_scene_rail_trail[3];
        scene_weapon_impact_world(stream,weapon,eye,path,hit.hit.fraction);
        scene_rail_hit_record(hit.hit.point,path);
    }
    if(!((length=sqrtf(length))>0))return;
    scene_player_muzzle_world(eye,muzzle); /* drawn barrel (scene_player_muzzle.inc) */
    /* 4c7db2: toward a wall within 50 units, unless the barrel is past it. */
    for(k=0;k<3;k++){direction[k]=path[k]/length;end[k]=eye[k]+direction[k]*50.f;}
    matched=0;
    if(stream->collision && !rf_geometry_collision_ray(stream->collision,&campaign_movers,eye,end,4,&hit,&matched) && matched) {
        for(k=0;k<3;k++){float a=hit.hit.point[k]-eye[k],b=muzzle[k]-eye[k];far_square+=a*a;near_square+=b*b;}
        if(near_square<far_square) {
            length=0;for(k=0;k<3;k++){direction[k]=hit.hit.point[k]-muzzle[k];length+=direction[k]*direction[k];}
            length=sqrtf(length);for(k=0;k<3;k++)direction[k]=length>0?direction[k]/length:path[k];
        }
    }
    for(i=0;i<SCENE_RAIL_TRAILS;i++){if(!scene_rail_trails[i].active){pick=i;break;}
        if(scene_rail_trails[i].trail.age>scene_rail_trails[pick].trail.age)pick=i;}
    if(rf_rail_trail_start(muzzle,direction,weapon>=0 && weapon<64?scene_tracer_weapons[weapon].velocity:0,&scene_rail_trails[pick].trail))return;
    if(slot==UINT32_MAX)memcpy(scene_rail_trails[pick].trail.tip,end,12);
    scene_rail_trails[pick].slot=slot;scene_rail_trails[pick].serial=scene_precision_round_serial(slot);scene_rail_trails[pick].active=1;
}
static void scene_rail_trail_tick(void)
{
    uint32_t i,k;float at[3],path[3];int32_t weapon;
    for(i=0;i<SCENE_RAIL_TRAILS;i++)for(k=0;k<rf_tick_frames && scene_rail_trails[i].active;k++)
        scene_rail_trails[i].active=rf_rail_trail_step(&scene_rail_trails[i].trail,1.f/60.f,scene_precision_round_at(scene_rail_trails[i].slot,scene_rail_trails[i].serial,&weapon,at,path));
    for(i=0;i<SCENE_RAIL_HITS;i++)if(scene_rail_hits[i].active && (scene_rail_hits[i].age+=scene_step_seconds)>=SCENE_RAIL_HIT_SECONDS)
        {scene_rail_hits[i].active=0;++rf_scene_rail_hit[3];}
}
/* beam calls, projected polygons submitted, last polygon vertex count, last status */
uint32_t rf_scene_beam_draws[4];
/* Four world corners as one textured, vertex-coloured polygon. */
static int scene_world_quad_draw(scene_stream *stream,rf_scene_particle_sink sink,void *context,const rf_image *image,
    const rf_particle_billboard_vertex q[4],uint32_t rgba,uint32_t mode)
{
    rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
    rf_particle_vertex_environment e={0};rf_particle_render_environment re={1,1,0,2};rf_particle_render_states states={0};
    uint32_t k;int status=rf_particle_world_quad(&stream->particle_camera,q,&polygon);
    rf_scene_beam_draws[2]=polygon.count;rf_scene_beam_draws[3]=(uint32_t)status;
    if(status || !polygon.count)return status;
    ++rf_scene_beam_draws[1];
    status=rf_particle_render_decode(mode,&re,&states);if(status)return status;
    e.rgba=rgba;e.vertex_color=states.vertex_color;e.vertex_alpha=states.vertex_alpha;
    e.depth_scale=e.reciprocal_scale=stream->particle_camera.view.scale[2];e.uv_scale[0]=e.uv_scale[1]=1;
    for(k=0;k<polygon.count;k++){status=rf_particle_vertex_encode(&e,polygon.vertices+k,vertices+k);if(status)return status;}
    return sink(context,vertices,polygon.count,image,mode);
}
/* One camera-facing textured streak from start to end. Port geometry: the
 * volume-light beam (555b80) and stretched particles (558e30) both collapse
 * when the axis runs along the view, as a shot leaving the player's gun does. */
static int scene_beam_draw(scene_stream *stream,rf_scene_particle_sink sink,void *context,const rf_image *image,
    const float start[3],const float end[3],float width,uint32_t rgba,uint32_t mode)
{
    ++rf_scene_beam_draws[0];
    {   /* Corners offset by half the width along cross(axis, view ray): the quad
         * faces the camera whatever the axis. u runs across, v along the streak. */
        rf_particle_billboard_vertex q[4];const float *eye=stream->particle_camera.view.origin;
        float axis[3],ray[3],side[3],length=0;uint32_t j;
        for(j=0;j<3;j++){axis[j]=end[j]-start[j];ray[j]=(start[j]+end[j])*.5f-eye[j];}
        side[0]=axis[1]*ray[2]-axis[2]*ray[1];side[1]=axis[2]*ray[0]-axis[0]*ray[2];side[2]=axis[0]*ray[1]-axis[1]*ray[0];
        for(j=0;j<3;j++)length+=side[j]*side[j];length=sqrtf(length);
        if(!(length>1e-6f) || !isfinite(length))return RF_OK;
        for(j=0;j<3;j++)side[j]*=width*.5f/length;
        for(j=0;j<3;j++){q[0].position[j]=start[j]-side[j];q[1].position[j]=start[j]+side[j];q[2].position[j]=end[j]+side[j];q[3].position[j]=end[j]-side[j];}
        q[0].uv[0]=0;q[0].uv[1]=1;q[1].uv[0]=1;q[1].uv[1]=1;q[2].uv[0]=1;q[2].uv[1]=0;q[3].uv[0]=0;q[3].uv[1]=0;
        return scene_world_quad_draw(stream,sink,context,image,q,rgba,mode);
    }
}
static int scene_slug_polygon(scene_stream *stream,rf_scene_particle_sink sink,void *context,const scene_picture *picture,
    const rf_particle_screen_polygon *polygon,uint32_t rgba)
{
    const uint32_t mode=0x06010c41u; /* 1775b08 is the coronas' mode but for its fog */
    rf_particle_draw_vertex vertices[12];rf_particle_vertex_environment e={0};rf_particle_render_environment re={1,1,0,2};rf_particle_render_states states={0};uint32_t k;int status;
    if(!polygon->count || !picture->image.rgba)return RF_OK;
    status=rf_particle_render_decode(mode,&re,&states);if(status)return status;
    e.rgba=rgba;e.vertex_color=states.vertex_color;e.vertex_alpha=states.vertex_alpha;e.depth_scale=e.reciprocal_scale=stream->particle_camera.view.scale[2];
    e.uv_scale[0]=(float)picture->width/(float)picture->image.width;e.uv_scale[1]=(float)picture->height/(float)picture->image.height;
    for(k=0;k<polygon->count;k++){status=rf_particle_vertex_encode(&e,polygon->vertices+k,vertices+k);if(status)return status;}
    return sink(context,vertices,polygon->count,&picture->image,mode);
}
/* 4c7398..4c7496 and 4c74a0..4c753c. */
static int scene_slugs_draw(scene_stream *stream,rf_scene_particle_sink sink,void *context)
{
    uint32_t slot,k;int status;
    if(!scene_slug_picture.image.rgba)return RF_OK;
    for(slot=0;slot<8;slot++) {
        float at[3],path[3],tail[3],middle[3],length=0;int32_t weapon;rf_particle_screen_polygon polygon={0};
        if(!scene_precision_round_at(slot,scene_precision_round_serial(slot),&weapon,at,path) || weapon!=scene_slug_weapon)continue;
        if(scene_slug.length==0) {
            status=rf_particle_world_billboard(&stream->particle_camera,at,0,scene_slug.head,1,1,&polygon);
            if(!status)status=scene_slug_polygon(stream,sink,context,&scene_slug_picture,&polygon,0xffffffffu);if(status)return status;
            continue;
        }
        for(k=0;k<3;k++)length+=path[k]*path[k];length=sqrtf(length);if(!(length>0))continue;
        for(k=0;k<3;k++){tail[k]=at[k]-path[k]/length*scene_slug.length;middle[k]=(at[k]+tail[k])*.5f;}
        status=rf_particle_laser(&stream->particle_camera,at,scene_slug.head,tail,scene_slug.tail,&polygon);
        if(!status)status=scene_slug_polygon(stream,sink,context,&scene_slug_picture,&polygon,0xffffffffu);if(status)return status;
        status=rf_particle_world_billboard(&stream->particle_camera,middle,0,scene_slug.head*1.5f,1,1,&polygon);
        if(!status)status=scene_slug_polygon(stream,sink,context,&scene_slug_glow,&polygon,0x643232ffu);if(status)return status; /* 255,50,50,100 */
    }
    return RF_OK;
}
static int scene_rail_trail_draw(scene_stream *stream,rf_scene_particle_sink sink,void *context)
{
    uint32_t i,k;int status;
    if(!sink)return RF_OK;
    status=scene_slugs_draw(stream,sink,context);if(status)return status;
    if(!scene_rail_trail_ready)return RF_OK;
    for(i=0;i<SCENE_RAIL_TRAILS;i++) {
        float c[2][3][3];unsigned char color[4];uint32_t rgba;
        if(!scene_rail_trails[i].active)continue;
        rf_rail_trail_shape(&scene_rail_trails[i].trail,c,color);memcpy(&rgba,color,4);
        for(k=0;k<2;k++) {
            rf_particle_billboard_vertex q[4]={{{c[k][0][0],c[k][0][1],c[k][0][2]},{.5f,1}},{{c[k][1][0],c[k][1][1],c[k][1][2]},{1,0}},
                {{c[k][2][0],c[k][2][1],c[k][2][2]},{0,0}},{{c[k][2][0],c[k][2][1],c[k][2][2]},{0,0}}};
            status=scene_world_quad_draw(stream,sink,context,&scene_rail_trail_image,q,rgba,RF_PARTICLE_GLOW_MODE);if(status)return status;
        }
        ++rf_scene_rail_trail[1];
    }
    return RF_OK;
}
#endif
