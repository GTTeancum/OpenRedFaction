#ifndef RF_SCENE_VIEW_FX_INC
#define RF_SCENE_VIEW_FX_INC
/* What the original draws with the player's own weapon (4ab1a0..4ac393):
 *   4abda2  rail driver: RailRifleGlow.VFX at fork_1, always running; for .4 s
 *           after a shot railrifleGlowAlpha.tga there and a light blue screen,
 *           both swelling and shrinking; from .85 to 3.5 s ever fewer puffs of
 *           smokedark.tga out of cart_1. The last two only while the weapon
 *           still moves from the shot (4ab030).
 *   4ac254  riot stick: "$Spark VFX:" at thruster_1 once it is drawn (4aa205),
 *           then every 6 to 8 s, or 1 to 3 s after the taser was last on,
 *           while charged and out of water.
 *   4ab842  its taser: the second flash picture over the steady one for the
 *           50 ms after each pulse.
 *   4ab99b  flamethrower: flmthrow_pilot.v3d at pilot_light_1, not under water.
 *   4aba6c  shoulder cannon: boom01.vbm once at the barrel after a shot.
 *   4ab42a  riot shield: its marks (scene_view_fx_state.inc), 64 of 255 strong.
 *   4ab699  RiotShieldBreak.VFX in its place once it breaks.
 * Every picture is optional. VFX keep the view model's depths, sprites those
 * of the muzzle flash. */
enum {SCENE_VIEW_GLOW,SCENE_VIEW_SPARK,SCENE_VIEW_SHATTER,SCENE_VIEW_VFX};
static struct {
    scene_rocket_visual *vfx[SCENE_VIEW_VFX];float frames[SCENE_VIEW_VFX];
    rf_particle_animation rail,boom,mark;
    rf_static_render_resource pilot;rf_model_materials pilot_materials;uint32_t pilot_base,pilot_textures,pilot_ready;
} scene_view_fx;
static void scene_view_fx_close(void)
{
    uint32_t i;
    for(i=0;i<SCENE_VIEW_VFX;i++)scene_clip_vfx_close(scene_view_fx.vfx+i);
    rf_particle_animation_close(&scene_view_fx.rail);rf_particle_animation_close(&scene_view_fx.boom);rf_particle_animation_close(&scene_view_fx.mark);
    rf_model_materials_close(&scene_view_fx.pilot_materials);rf_static_render_resource_close(&scene_view_fx.pilot);
    for(i=0;i<2;i++){free(scene_view_fx_players[i].marks);scene_view_fx_players[i].marks=NULL;scene_view_fx_reset_player(scene_view_fx_players+i);}
    memset(&scene_view_fx,0,sizeof(scene_view_fx));
}
static void scene_view_fx_image(rf_particle_animation *image,const char *name,uint32_t budget,rf_vpp *maps,uint32_t map_count)
{
    rf_particle_definition named={0};int status;
    strcpy(named.bitmap,name);status=rf_particle_animation_open(image,&named,maps,map_count,budget);
    if(status){memset(image,0,sizeof(*image));rf_scene_view_fx[7]=(uint32_t)status;}
}
static void scene_view_fx_pilot_open(rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    rf_model_file *file=malloc(sizeof(*file));rf_materials *textures=&scene_view_fx.pilot_materials.textures;rf_material *grown;int status;
    if(!file)return;
    status=rf_model_file_open(file,meshes,"flmthrow_pilot.v3m");
    if(!status)status=rf_static_render_resource_open(file,96*1024,&scene_view_fx.pilot);
    if(!status)status=rf_model_materials_open(&scene_view_fx.pilot_materials,file,maps,map_count,96*1024);
    free(file);
    if(!status && materials->count+textures->count>RF_CAMPAIGN_TEXTURE_SLOTS-8u)status=RF_RANGE;
    grown=status?NULL:realloc(materials->items,(materials->count+textures->count+1u)*sizeof(*grown));
    if(!grown) {
        rf_model_materials_close(&scene_view_fx.pilot_materials);rf_static_render_resource_close(&scene_view_fx.pilot);
        rf_scene_view_fx[7]=(uint32_t)status;return;
    }
    materials->items=grown;scene_view_fx.pilot_base=materials->count;scene_view_fx.pilot_textures=textures->count;
    if(textures->count)memcpy(grown+materials->count,textures->items,textures->count*sizeof(*grown));
    materials->count+=textures->count;materials->loaded+=textures->loaded;materials->missing+=textures->missing;materials->allocated_bytes+=textures->allocated_bytes;
    free(textures->items);memset(textures,0,sizeof(*textures));scene_view_fx.pilot_ready=1;
}
/* After the view models and scene_vclips_open. */
static void scene_view_fx_open(const scene_stream *s,rf_vpp *meshes,rf_vpp *maps,uint32_t map_count,rf_materials *materials)
{
    const char *names[SCENE_VIEW_VFX]={"RailRifleGlow.VFX",scene_sounds.spark,"RiotShieldBreak.VFX"};static const uint8_t slots[SCENE_VIEW_VFX]={7,2,11};uint32_t i,x,y;
    scene_view_fx_close();memset(rf_scene_view_fx,0,sizeof(rf_scene_view_fx));scene_view_fx_random.value=1;
    for(i=0;i<SCENE_VIEW_VFX;i++)if(s->player_weapon[slots[i]] && names[i][0])
        scene_clip_vfx_open(names[i],scene_view_fx.vfx+i,scene_view_fx.frames+i,meshes,maps,map_count,materials);
    if(s->player_weapon[7]) {
        scene_view_fx_image(&scene_view_fx.rail,"railrifleGlowAlpha.tga",128*1024,maps,map_count);
        scene_clip_image(&scene_vclips.smoke,"smokedark.tga",maps,map_count);
        /* 7cab48 adds this picture whole; the nearest mode here adds by alpha. */
        for(i=0;i<scene_view_fx.rail.count;i++) {
            rf_image *image=scene_view_fx.rail.images+i;
            if(image->compressed || rf_image_is_packed_1555(image) || rf_image_is_packed_4444(image))continue;
            for(y=0;y<image->height;y++)for(x=0;x<image->width;x++)rf_image_pixel(image,x,y)[3]=255;
        }
    }
    if(s->player_weapon[10])scene_view_fx_pilot_open(meshes,maps,map_count,materials);
    if(s->player_weapon[11])scene_view_fx_image(&scene_view_fx.mark,"RiotShieldHit.tga",32*1024,maps,map_count);
    if(s->player_weapon[12])scene_view_fx_image(&scene_view_fx.boom,"boom01.vbm",512*1024,maps,map_count);
}
static uint32_t scene_view_fx_recoiling(const scene_stream *s) /* 4ab030 */
{const rf_player_weapon *w=s->player_weapon[campaign_view_slot()];return w && w->initialized && w->current>=1 && w->current<=3;}
static float scene_view_fx_between(float low,float high)
{uint32_t draw;rf_random_next(&scene_view_fx_random,&draw);return low+(float)draw/32767.f*(high-low);}
static int scene_view_fx_puff(scene_stream *s,const float eye[3],float strength)
{
    const rf_visibility_view *view=&s->particle_camera.view;rf_particle_spawn p={0};rf_collision_room_location room;uint32_t k,id;int status;
    if(!scene_vclips.smoke.count || !s->particles.state || !s->collision)return RF_OK;
    for(k=0;k<3;k++)p.position[k]=view->origin[k]+view->basis[k]*eye[0]+view->basis[3+k]*eye[1]+view->basis[6+k]*eye[2]+scene_view_fx_between(0,.1f);
    status=rf_geometry_collision_world_locate(s->collision,p.position,&room);if(status || room.room==UINT32_MAX)return status;
    p.velocity[1]=p.growth=.01f;p.radius=strength*.2f;p.gravity_scale=-.2f;p.life=.5f;
    p.bitmap=SCENE_CLIP_TAG+SCENE_CLIPS*2+3;p.frame_count=1;p.color=0x80ffffffu;p.color_destination=0xffffffu;p.flags=0x600220eu;
    status=rf_particle_pool_create(&s->particles.state->particles,0,&p,UINT32_MAX,room.room+1,0,&scene_view_fx_random,&id);
    if(status==RF_NOT_FOUND)return RF_OK;
    ++rf_scene_view_fx[1];return status;
}
/* Once a frame for each player, before the view model moves on. */
static int scene_view_fx_tick(scene_stream *s,uint32_t frame,uint32_t shot)
{
    scene_view_fx_player *p=scene_view_fx_players+scene_pass_human();const float dt=scene_step_seconds;int32_t weapon=campaign_selected_weapon();
    if(p->frame==frame+1)return RF_OK;
    p->frame=frame+1;p->shot_age+=dt;
    if(shot)p->shot_age=0; /* 4a588c */
    if(p->weapon!=weapon) { /* 4ae223, 4aa1de */
        p->weapon=weapon;p->spark_on=p->tags=0;p->spark_armed=campaign_equipped_slot==2 && rf_scene_combat[5];p->spark_wait=.5f;
    }
    if(p->shatter && ((p->shatter_age+=dt)*15>=scene_view_fx.frames[SCENE_VIEW_SHATTER] || !scene_view_fx.vfx[SCENE_VIEW_SHATTER]))p->shatter=0;
    if(scene_view_fx.frames[SCENE_VIEW_GLOW]>0){p->glow_age+=dt;while(p->glow_age*15>=scene_view_fx.frames[SCENE_VIEW_GLOW])p->glow_age-=scene_view_fx.frames[SCENE_VIEW_GLOW]/15;}
    if(campaign_equipped_slot==2 && !rf_scene_player_swim[2]) {
        if(rf_scene_riot[0]){p->spark_armed=1;p->spark_wait=scene_view_fx_between(1,3);}
        else if(!rf_scene_combat[5])p->spark_armed=0;
        else if(p->spark_armed && (p->spark_wait-=dt)<=0 && scene_view_fx.vfx[SCENE_VIEW_SPARK]) {
            p->spark_wait=scene_view_fx_between(6,8);p->spark_on=1;p->spark_age=0;++rf_scene_view_fx[2];
            combat_sound("Riot Spark",rf_scene_gameplay_eye);
        }
    }
    if(p->spark_on && (p->spark_age+=dt)*15>=scene_view_fx.frames[SCENE_VIEW_SPARK])p->spark_on=0;
    if(campaign_equipped_slot==7 && p->tags&2u && p->shot_age>.85f && p->shot_age<3.5f && scene_view_fx_recoiling(s)) {
        float strength=1-(p->shot_age-.85f)*.377358f;
        if(scene_view_fx_between(0,1)<strength)return scene_view_fx_puff(s,p->eye[1],strength);
    }
    return RF_OK;
}
/* A VFX placed in the view model's space: the world is drawn with a wider
 * view, so it is narrowed there to cover the same pixels. */
static uint32_t scene_view_fx_place(const scene_stream *s,const rf_model_projection *view,const float pose[12],float position[3],float basis[9])
{
    const rf_visibility_view *world=&s->particle_camera.view;const float (*eye)[3]=(const float (*)[3])s->rocket_camera.player_orientation;
    float at[3],wide[2];uint32_t i,k;
    if(!scene_view_point_eye(s,view,pose+9,at,NULL))return 0;
    wide[0]=view->rotation[0]*world->scale[2]/world->scale[0];wide[1]=view->rotation[4]*world->scale[2]/world->scale[1];
    for(k=0;k<3;k++) {
        position[k]=s->rocket_camera.player_position[k]+eye[0][k]*at[0]+eye[1][k]*at[1]+eye[2][k]*at[2];
        for(i=0;i<3;i++)basis[i*3+k]=eye[0][k]*pose[i*3]*wide[0]+eye[1][k]*pose[i*3+1]*wide[1]+eye[2][k]*pose[i*3+2];
    }
    return 1;
}
static int scene_view_fx_vfx(scene_stream *s,uint32_t which,const rf_model_projection *view,const float pose[12],float age)
{
    float position[3],basis[9];uint32_t i,first=s->mesh->count;int status;
    if(!scene_view_fx.vfx[which] || !scene_view_fx_place(s,view,pose,position,basis))return RF_OK;
    status=scene_vfx_emit(s,scene_view_fx.vfx[which],position,basis,age*15);if(status)return status;
    for(i=first;i<s->mesh->count;i++)s->mesh->vertices[i].position[2]=16384.0f/(1.0f+s->mesh->vertices[i].texture[2]);
    return RF_OK;
}
/* 4ab699: fixed in front of the eye, .35 right, .15 up and .25 ahead of where
 * the shield is held. */
static int scene_view_fx_shatter_draw(scene_stream *s)
{
    static const float pose[12]={1,0,0,0,1,0,0,0,1,.35f,.15f,.25f};rf_model_projection view;rf_model_clip_projection clip;int status;
    if(!s->player_weapon[11])return RF_OK;
    status=scene_player_weapon_view_prepare(s->player_weapon[11],&view,&clip);if(status)return status;
    return scene_view_fx_vfx(s,SCENE_VIEW_SHATTER,&view,pose,scene_view_fx_players[scene_pass_human()].shatter_age);
}
/* After the weapon itself: its tags, and the models at them. */
static int scene_view_fx_draw(scene_stream *s,const rf_player_weapon *w,const rf_model_projection *view)
{
    scene_view_fx_player *p=scene_view_fx_players+scene_pass_human();float pose[2][12],tag[12];uint32_t i,k;int status;
    p->tags=0;
    for(i=0;i<2;i++)if(w->has_effect_tag[i]) {
        status=rf_model_attachment_transform(w->effect_tag[i].rotation,w->effect_tag[i].position,tag);if(status)return status;
        status=rf_model_compose_transform(tag,w->pose[w->effect_tag[i].parent],pose[i]);if(status)return status;
        if(scene_view_point_eye(s,view,pose[i]+9,p->eye[i],i?NULL:&p->scale))p->tags|=1u<<i;
    }
    if(!(p->tags&1u))return RF_OK;
    if(campaign_equipped_slot==7){++rf_scene_view_fx[0];return scene_view_fx_vfx(s,SCENE_VIEW_GLOW,view,pose[0],p->glow_age);}
    if(campaign_equipped_slot==2 && p->spark_on && !rf_scene_player_swim[2])return scene_view_fx_vfx(s,SCENE_VIEW_SPARK,view,pose[0],p->spark_age);
    if(campaign_equipped_slot==10 && scene_view_fx.pilot_ready) {
        const rf_visibility_view *world=&s->particle_camera.view;float point[3];double surface;
        for(k=0;k<3;k++)point[k]=world->origin[k]+world->basis[k]*p->eye[0][0]+world->basis[3+k]*p->eye[0][1]+world->basis[6+k]*p->eye[0][2];
        if(s->collision && scene_water_surface(s,point,&surface) && point[1]<surface)return RF_OK;
        ++rf_scene_view_fx[3];return scene_view_static_draw(s,w,&scene_view_fx.pilot,&scene_view_fx.pilot_materials,scene_view_fx.pilot_base,scene_view_fx.pilot_textures,pose[0]);
    }
    return RF_OK;
}
#endif
