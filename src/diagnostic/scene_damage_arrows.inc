/* Damage direction arrows. A hit's travel vector marks one of four sides on the
 * player (4a5a20, 4a5af0), 43a1c0 turns the marks into fading levels and 439ca0
 * draws them. The damage calls carry no direction, so the site that knows it
 * names it just before the call and the player's or the vehicle's damage owner
 * spends it. */
static float scene_damage_arrow[4]; /* player 11e0: front, left, back, right */
static rf_image scene_damage_arrow_image[2]; /* 5974bc on foot, 5974c0 in a vehicle */
static float scene_hurt_travel[3];
static uint32_t scene_hurt_named; /* 1 shot, 2 anything else */
uint32_t rf_scene_damage_arrows[6]; /* marks, last sides, frames drawn, foot art, vehicle art, status */
static void scene_hurt_by(uint32_t named,const float travel[3])
{
    uint32_t k;for(k=0;k<3;k++)scene_hurt_travel[k]=travel?travel[k]:0;
    scene_hurt_named=named;
}
static void scene_hurt_by_shot(const float travel[3]){scene_hurt_by(1,travel);}
static void scene_hurt_by_blast(const float centre[3],const float at[3])
{
    float travel[3];uint32_t k;for(k=0;k<3;k++)travel[k]=at[k]-centre[k];
    scene_hurt_by(2,travel);
}
/* 421224 (outside air) and 49cef0 (falls) pass no direction: all four sides. */
static void scene_hurt_all_round(void){scene_hurt_by(2,NULL);}
static uint32_t scene_hurt_spend(const float orientation[9])
{
    uint32_t sides=0,named=scene_hurt_named;
    scene_hurt_named=0;
    if(!named || rf_player_contact_direction(scene_hurt_travel,orientation,&sides))return named;
    rf_player_contact_mark(&campaign_player_contact_flags,sides);
    ++rf_scene_damage_arrows[0];rf_scene_damage_arrows[1]=sides;
    return named;
}
static void scene_damage_arrows_reset(void)
{memset(scene_damage_arrow,0,sizeof(scene_damage_arrow));campaign_player_contact_flags=0;scene_hurt_named=0;}
static void scene_damage_arrows_close(void)
{rf_image_close(scene_damage_arrow_image);rf_image_close(scene_damage_arrow_image+1);}
/* Optional like the other HUD art: a missing picture only leaves the arrows out. */
static void scene_damage_arrows_open(rf_vpp *ui,rf_vpp *maps,uint32_t map_count)
{
    static const char *const names[2]={"damage_indicator.tga","vdamage_indicator.tga"};uint32_t i,j;
    scene_damage_arrows_close();scene_damage_arrows_reset();memset(rf_scene_damage_arrows,0,sizeof(rf_scene_damage_arrows));
    for(i=0;i<2;i++) {
        rf_vpp_entry entry;rf_vpp *archive=ui;int status=rf_vpp_find(ui,names[i],&entry);
        for(j=0;status==RF_NOT_FOUND && j<map_count;j++){archive=maps+j;status=rf_vpp_find(archive,names[i],&entry);}
        if(!status)status=rf_image_tga(scene_damage_arrow_image+i,archive,&entry,256u*256u*4u);
        rf_scene_damage_arrows[3+i]=!status;if(status)rf_scene_damage_arrows[5]=(uint32_t)status;
    }
}
/* 439ca0: hud.tbl rows 20..23 hold the four centres. */
static int scene_damage_arrows_draw(const rf_hud_assets *assets,rf_scene_particle_sink sink,void *context,uint32_t vehicle)
{
    static const float turn[4]={0,4.71239f,3.14159f,1.5708f};
    const rf_image *image=scene_damage_arrow_image+(vehicle?1:0);uint32_t i,k,drawn=0;int status;
    if(!image->rgba)return RF_OK;
    for(i=0;i<4;i++) {
        int32_t at[2],alpha=(int32_t)(scene_damage_arrow[i]*255.f);rf_particle_draw_vertex v[4]={{0}};float centre[2];
        if(alpha<=0)continue;
        status=rf_hud_assets_position(assets,20+i,at);if(status)return status;
        centre[0]=(float)at[0];centre[1]=(float)at[1];
        for(k=0;k<4;k++) {
            rf_damage_direction_corner(centre,(float)image->width,(float)image->height,turn[i],k,v[k].screen);
            v[k].uv[0]=k==1 || k==2;v[k].uv[1]=k>=2;
            v[k].reciprocal_w=1;v[k].argb=(uint32_t)alpha<<24|0xffffffu;
        }
        status=sink(context,v,4,image,RF_PARTICLE_NORMAL_MODE);if(status)return status;
        drawn=1;
    }
    rf_scene_damage_arrows[2]+=drawn;return RF_OK;
}
