/* What a weapon's crater and a cannon's burst set off (scene_weapon_crater.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"weapon crater line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    static scene_stream s;static rf_object_registry registry;static rf_runtime_trigger items[3];static rf_level_owned_trigger authored[3];
    rf_weapon_flight_contact hit={0};const float eye[3]={0,0,0},ahead[3]={0,0,1};float at[3]={0,0,10},distance;uint32_t i,k;
    /* 4c4db3: 32-(int)((1-d/50)*2*dot*-255) */
    CHECK(scene_cannon_flash(at,eye,ahead,&distance)==255 && distance==10);at[2]=45;CHECK(scene_cannon_flash(at,eye,ahead,&distance)==32+51);
    at[2]=-45;CHECK(scene_cannon_flash(at,eye,ahead,&distance)==32);at[2]=50;CHECK(!scene_cannon_flash(at,eye,ahead,&distance) && distance==50);
    at[2]=30;at[0]=30;CHECK(scene_cannon_flash(at,eye,ahead,&distance)==32+(uint32_t)((1-distance*.02f)*2*.70710678*255));
    /* A sphere, a turned box, and one of another kind at the same place. */
    rf_object_registry_init(&registry);campaign_triggers.registry=&registry;campaign_triggers.items=items;campaign_triggers.count=3;
    for(i=0;i<3;i++) {
        items[i].object_kind=5;items[i].authored=authored+i;authored[i].record.value_byte=i==2?0:5;items[i].activation.limit=-1;
        for(k=0;k<3;k++)items[i].volume.matrix[k][k]=1;items[i].volume.radius=2;
        CHECK(!rf_object_registry_insert(&registry,items+i,&items[i].handle));
    }
    items[1].volume.shape=1;items[1].volume.center[0]=10;items[1].volume.size[0]=8;items[1].volume.size[1]=2;items[1].volume.size[2]=2;
    items[1].volume.matrix[0][0]=0;items[1].volume.matrix[0][2]=1;items[1].volume.matrix[2][2]=0;items[1].volume.matrix[2][0]=-1; /* long along z */
    campaign_blackout_now=1000;hit.object=UINT32_MAX;hit.hit.point[0]=10;hit.hit.point[2]=3.5f;
    CHECK(!scene_weapon_terrain(&s,60,&hit,.5f,1) && !rf_scene_weapon_crater[0]); /* too small */
    hit.object=3;CHECK(!scene_weapon_terrain(&s,60,&hit,3,1) && !rf_scene_weapon_crater[0]);hit.object=UINT32_MAX;
    CHECK(!scene_weapon_terrain(&s,60,&hit,3,1) && rf_scene_weapon_crater[0]==1 && rf_scene_weapon_crater[1]==1);
    CHECK((items[1].state.flags&0x10u) && items[1].state.count==1 && !items[0].state.count && !items[2].state.count);
    CHECK(!scene_weapon_terrain(&s,60,&hit,3,1) && rf_scene_weapon_crater[1]==1); /* once */
    hit.hit.point[0]=3.5f;hit.hit.point[2]=0;items[1].state.flags=0;CHECK(!scene_weapon_terrain(&s,60,&hit,3,1) && rf_scene_weapon_crater[1]==1); /* not along x */
    hit.hit.point[0]=1.5f;CHECK(!scene_weapon_terrain(&s,60,&hit,3,1) && items[0].state.count==1 && !items[2].state.count);
    puts("SCENE_WEAPON_CRATER PASS");return 0;
}
