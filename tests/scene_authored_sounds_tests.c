/* Sounds named in weapons.tbl and entity.tbl (scene_authored_sounds.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"authored sounds line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    static rf_foley_group groups[5]={{.name="Glock Launch",.first=0,.count=1},{.name="Wet Shot",.first=1,.count=1},{.name="Get In",.first=2,.count=1},
        {.name="Get Out",.first=3,.count=1},{.name="Pull Off",.first=4,.count=1}};
    static int32_t samples[5]={0,1,2,3,4};float at[3]={0},still[3]={0},along[3]={0,0,1},back[3]={0,0,-1},forward[3]={0,0,1},far[3]={9,0,0};uint32_t i;
    campaign_foley.groups=groups;campaign_foley.group_count=5;campaign_foley.samples=samples;campaign_foley.sample_count=5;
    scene_sounds_reset();
    CHECK(scene_sound_weapon_line(0,"$Launch:","\"Glock Launch\"") && scene_sound_weapon_line(0,"$Underwater Launch:","\"Wet Shot\""));
    CHECK(!scene_sound_weapon_line(0,"$Launch Fail:","\"Glock Launch\"") && !scene_sound_weapon_line(0,"$Damage:","30"));
    CHECK(scene_sounds.weapon[0].launch==0 && scene_sounds.weapon[0].wet==1 && scene_sounds.weapon[0].alternate==-1);
    /* Under water the shot changes its sound, other sounds do not. */
    campaign_weapon_supply.names.count=1;strcpy(campaign_weapon_supply.names.names[0],"12mm handgun");campaign_pistol_id=0;campaign_equipped_slot=0;
    campaign_player_inventory.owned[0]=1;CHECK(campaign_selected_weapon()==0);
    CHECK(scene_sound_launch(0,at)==0);rf_scene_player_swim[2]=1;
    CHECK(scene_sound_launch(0,at)==1 && scene_sound_launch(2,at)==2 && scene_sound_launch(0,far)==0);
    scene_sounds.weapon[0].wet=-1;CHECK(scene_sound_launch(0,at)==-1);
    /* Getting in, moving off once after each halt, getting out. */
    scene_sounds.vehicle[3][0]=2;scene_sounds.vehicle[3][1]=3;scene_sounds.vehicle[3][2]=scene_sounds.vehicle[3][3]=4;
    scene_sound_vehicle(50,3,0,1,at,still,forward);CHECK(!rf_scene_authored_sounds[4]);
    scene_sound_vehicle(50,3,1,1,at,still,forward);scene_sound_vehicle(50,3,1,1,at,still,forward);CHECK(rf_scene_authored_sounds[4]==1);
    for(i=0;i<5;i++)scene_sound_vehicle(50,3,1,1,at,along,forward);
    CHECK(rf_scene_authored_sounds[6]==1);
    scene_sound_vehicle(50,3,1,1,at,still,forward);scene_sound_vehicle(50,3,1,1,at,back,forward);CHECK(rf_scene_authored_sounds[6]==2);
    scene_sound_vehicle(50,3,0,1,at,along,forward);CHECK(rf_scene_authored_sounds[5]==1);
    scene_sound_vehicle(51,3,1,1,at,still,forward);CHECK(rf_scene_authored_sounds[4]==1); /* already manned at the start */
    CHECK(!scene_sound_stick(0,2,at));scene_sound_zoom(RF_WEAPON_SCOPE_START);CHECK(!rf_scene_authored_sounds[2]);
    puts("SCENE_AUTHORED_SOUNDS PASS");return 0;
}
