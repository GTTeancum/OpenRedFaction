/* Damage direction arrows: which side lights, how it fades and where it is drawn. */
#include "../src/diagnostic/scene.c"
#undef HUD_WIDTH
#include "../src/core/hud_assets.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"arrows line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static struct {float screen[4][2];uint32_t argb;const rf_image *image;} drawn[4];static uint32_t draws;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i;(void)context;if(count!=4 || mode!=RF_PARTICLE_NORMAL_MODE || draws==4)return RF_RANGE;
    for(i=0;i<4;i++)memcpy(drawn[draws].screen[i],v[i].screen,8);
    drawn[draws].argb=v[0].argb;drawn[draws++].image=image;return RF_OK;
}
int main(void)
{
    /* Facing +x, so right is -z. */
    static const float facing[9]={0,0,-1,0,1,0,1,0,0};static rf_hud_assets hud;static uint8_t pixel[4];uint32_t i;
    const float ahead[3]={-9,1,2},left[3]={1,0,-9},blast[3]={5,0,0},at[3]={8,0,1};
    memcpy(scene_actor_body.state.orientation,facing,36);
    for(i=0;i<4;i++){hud.positions[20+i][0]=(int32_t)(100*(i+1));hud.positions[20+i][1]=50;}
    for(i=0;i<2;i++){scene_damage_arrow_image[i].width=20;scene_damage_arrow_image[i].height=10;scene_damage_arrow_image[i].image.rgba=pixel;scene_damage_arrow_image[i].image.width=scene_damage_arrow_image[i].image.height=32;}
    CHECK(!scene_hurt_spend(facing) && !campaign_player_contact_flags);
    scene_hurt_by_shot(ahead);CHECK(scene_hurt_spend(facing)==1 && rf_scene_damage_arrows[1]==1 && !scene_hurt_spend(facing));
    rf_damage_direction_step(scene_damage_arrow,&campaign_player_contact_flags,.25f);
    CHECK(scene_damage_arrow[0]==1 && !scene_damage_arrow[1] && !campaign_player_contact_flags);
    scene_hurt_by_shot(left);CHECK(scene_hurt_spend(facing)==1 && rf_scene_damage_arrows[1]==2);
    rf_damage_direction_step(scene_damage_arrow,&campaign_player_contact_flags,.25f);CHECK(scene_damage_arrow[0]==.75f && scene_damage_arrow[1]==1);
    CHECK(!scene_damage_arrows_draw(&hud,sink,NULL,0) && draws==2 && drawn[0].image==&scene_damage_arrow_image[0].image && drawn[0].argb==0xbfffffffu && drawn[1].argb==0xffffffffu);
    CHECK(fabsf(drawn[0].screen[0][0]-90)<1e-3f && fabsf(drawn[0].screen[0][1]-45)<1e-3f && fabsf(drawn[0].screen[2][0]-110)<1e-3f);
    /* A quarter turn anticlockwise: the picture's top now faces left. */
    CHECK(fabsf(drawn[1].screen[0][0]-195)<1e-2f && fabsf(drawn[1].screen[0][1]-60)<1e-2f && fabsf(drawn[1].screen[1][0]-195)<1e-2f && fabsf(drawn[1].screen[1][1]-40)<1e-2f);
    draws=0;CHECK(!scene_damage_arrows_draw(&hud,sink,NULL,1) && draws==2 && drawn[0].image==&scene_damage_arrow_image[1].image);
    scene_hurt_by_blast(blast,at);CHECK(scene_hurt_spend(facing)==2 && rf_scene_damage_arrows[1]==4);
    scene_hurt_all_round();CHECK(scene_hurt_spend(facing)==2 && rf_scene_damage_arrows[1]==15);
    rf_damage_direction_step(scene_damage_arrow,&campaign_player_contact_flags,.25f);for(i=0;i<4;i++)CHECK(scene_damage_arrow[i]==1);
    for(i=0;i<4;i++)rf_damage_direction_step(scene_damage_arrow,&campaign_player_contact_flags,.25f);
    draws=0;CHECK(!scene_damage_arrows_draw(&hud,sink,NULL,0) && !draws);
    scene_damage_arrow[2]=1;scene_damage_arrows_reset();CHECK(!scene_damage_arrow[2]);
    puts("damage arrows PASS");return 0;
}
