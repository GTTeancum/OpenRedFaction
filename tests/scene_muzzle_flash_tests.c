/* Muzzle flash timing, table reading rules and drawn size on a synthetic view. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"flash line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static struct {uint32_t calls;float center[2],width;uint32_t alpha;const rf_image *image;} drawn[8];static uint32_t draws;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    float low[2]={1e9f,1e9f},high[2]={-1e9f,-1e9f};uint32_t i,k;(void)context;
    if(mode!=RF_PARTICLE_GLOW_MODE || draws==8)return RF_RANGE;
    for(i=0;i<count;i++)for(k=0;k<2;k++){low[k]=fminf(low[k],v[i].screen[k]);high[k]=fmaxf(high[k],v[i].screen[k]);}
    for(k=0;k<2;k++)drawn[draws].center[k]=(low[k]+high[k])*.5f;
    drawn[draws].width=high[0]-low[0];drawn[draws].alpha=v[0].argb>>24;drawn[draws++].image=image;return RF_OK;
}
int main(void)
{
    static scene_stream stream;static rf_image sheet[3];static rf_level_particle_texture textures[2];
    static uint32_t bindings[1][3]={{0,1,UINT32_MAX}};static rf_glare_definition glare;static rf_player_weapon weapon;
    rf_visibility_camera_parameters p={{640,480,0,0,1,1,1000,1},{5,2,-3},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};
    scene_corona_context c={0};rf_model_projection view;rf_model_clip_projection clip;uint32_t i;char text[64];const float at[3]={5,2,7},toward[3]={0,0,-1};
    CHECK(!rf_visibility_camera_setup(&p,&stream.particle_camera));
    for(i=0;i<3;i++){static uint8_t pixel[3][4];sheet[i].width=sheet[i].height=1;sheet[i].rgba=pixel[i];sheet[i].bytes=4;}
    textures[0].animation.images=sheet;textures[0].animation.count=1;textures[1].animation.images=sheet+1;textures[1].animation.count=1;
    strcpy(glare.name,"Flash");glare.cone_degrees=40;glare.intensity=1;glare.radius_distance=.5f;glare.height=.2f;glare.length=1;
    campaign_glare_classes.definitions=&glare;campaign_glare_classes.count=1;
    campaign_glare_materials.bindings=bindings;campaign_glare_materials.textures=textures;campaign_glare_materials.count=1;campaign_glare_materials.texture_count=2;
    CHECK(scene_flash_text("$3rd Person Muzzle Flash Glare:\t\"Flash\" // note","$3rd Person Muzzle Flash Glare:",text,sizeof(text)) && !strcmp(text,"Flash"));
    CHECK(!scene_flash_text("$Muzzle Flash Light: true","$3rd Person Muzzle Flash Glare:",text,sizeof(text)) && scene_flash_glare("Flash")==0 && scene_flash_glare("flash")<0);
    memset(scene_flash.image,-1,sizeof(scene_flash.image));memset(scene_flash.weapon_glare,-1,sizeof(scene_flash.weapon_glare));memset(scene_flash.class_glare,-1,sizeof(scene_flash.class_glare));
    scene_flash.weapon_glare[3]=0;scene_flash.class_glare[2]=0;scene_flash.image[3][0]=0;scene_flash.radius[3][0]=.4f;scene_flash.images[0].images=sheet+2;scene_flash.images[0].count=1;scene_flash.ready=1;
    c.stream=&stream;c.sink=sink;
    /* No glare named: nothing; a turret shows its class's, a vehicle its gun's too. */
    scene_muzzle_flash_shot(70,4,1,UINT32_MAX,0,at,toward);CHECK(!rf_scene_muzzle_flash[1]);
    scene_muzzle_flash_shot(71,3,2,UINT32_MAX,0,at,toward);scene_muzzle_flash_shot(71,3,2,UINT32_MAX,0,at,toward);CHECK(rf_scene_muzzle_flash[1]==1);
    CHECK(!scene_muzzle_flash_draw(&c) && draws==2 && drawn[0].image==sheet+1 && drawn[1].image==sheet);
    /* The barrel points at the camera 10 units off, inside the cone. */
    CHECK(fabsf(drawn[1].center[0]-320)<1 && fabsf(drawn[1].center[1]-240)<1 && drawn[1].width>0);
    draws=0;scene_muzzle_flash_shot(72,3,-1,UINT32_MAX,1,at,toward);CHECK(!scene_muzzle_flash_draw(&c) && draws==4);
    /* 50 ms: on for three 60 Hz frames, then a new shot starts it again. */
    scene_muzzle_flash_tick();scene_muzzle_flash_tick();CHECK(scene_flash_sources[0].left>0);
    scene_muzzle_flash_tick();CHECK(!(scene_flash_sources[0].left>0));draws=0;CHECK(!scene_muzzle_flash_draw(&c) && !draws);
    scene_muzzle_flash_shot(71,3,2,UINT32_MAX,0,at,toward);CHECK(rf_scene_muzzle_flash[1]==3);scene_muzzle_flash_reset();
    /* First person: the quad sits on the drawn barrel with the drawn size,
     * although the weapon is drawn with a 70 degree view of its own. */
    weapon.has_muzzle=1;weapon.bone_count=1;weapon.fov=70;weapon.muzzle_tag.rotation[3]=1;
    weapon.pose[0][0]=weapon.pose[0][4]=weapon.pose[0][8]=1;weapon.pose[0][9]=.2f;weapon.pose[0][10]=-.15f;weapon.pose[0][11]=1;rf_scene_view_squeeze=1;
    CHECK(!scene_player_weapon_view_prepare(&weapon,&view,&clip));
    campaign_equipped_slot=0;scene_player_muzzle_update(&stream,&weapon,&view,0);CHECK(scene_player_muzzle_slot==0);
    scene_muzzle_flash_pose(1);scene_flash_player[0].left=.05f;scene_flash_player[0].weapon=3;
    draws=0;scene_flash_random.value=1;CHECK(!scene_muzzle_flash_draw(&c) && draws==1 && drawn[0].image==sheet+2);
    CHECK(fabsf(drawn[0].center[0]-rf_scene_player_muzzle_point[3])<.75f && fabsf(drawn[0].center[1]-rf_scene_player_muzzle_point[4])<.75f);
    {float turned=drawn[0].width,upright=.4f*view.rotation[4]*240; /* .4 wide, one unit away, in the weapon's view */
     CHECK(turned>=upright*.99f && turned<=upright*1.42f);}
    scene_muzzle_flash_pose(0);draws=0;CHECK(!scene_muzzle_flash_draw(&c) && !draws);
    puts("PASS muzzle flash: names, 50 ms timer, glare choice, barrel position and size");return 0;
}
