#include <stdio.h>
#include <string.h>
#include "../src/diagnostic/scene.c"
#include "../src/diagnostic/scene_ai_drop_supply.inc"
#include "../src/diagnostic/scene_precision_drop_demand.inc"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"NPC drops line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static rf_physics_sphere touch;
static unsigned char bytes[512];static uint32_t at;
static void put(uint32_t v){memcpy(bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(bytes+at,&v,4);at+=4;}
static int floor_world(rf_geometry_collision_world *world)
{
    static const float corner[4][3]={{-2,0,-2},{-2,0,2},{2,0,2},{2,0,-2}};static rf_geometry g;static uint32_t room,face;uint32_t i,k;
    room=at;put(1);putf(-2);putf(0);putf(-2);putf(2);putf(4);putf(2);at=36;putf(-1);at+=2;
    g.vertices=4;g.vertices_offset=at;for(i=0;i<4;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    face=at;putf(0);putf(1);putf(0);putf(0);put(0);put(UINT32_MAX);put(0);for(i=0;i<6;i++)put(0);put(4);
    for(i=0;i<4;i++){put(i);putf(0);putf(0);}
    g.data=bytes;g.bytes=at;g.rooms=1;g.room_offsets=&room;g.faces=1;g.face_offsets=&face;g.corners=4;g.textures=1;
    return rf_geometry_collision_world_open(&g,1<<20,world);
}
/* kind 0: rounds left, 1: none, 2: on a mover, 3: no hand to hold it, 4: nothing below. */
static int scene_emission(rf_geometry_collision_world *world,uint32_t kind,uint32_t weapon)
{
    campaign_npc_body owner={0};rf_campaign_weapon_drop saved;rf_weapon_inventory before;uint32_t i;scene_stream scene={0};float eye[3]={0,1,0},basis[9];
    uint32_t ammo=weapon==2?5:weapon,drops=!kind && weapon!=5;int32_t clip=weapon==2?100:weapon==8?0:6;
    /* Independent persistence/player stores for each case. */
    memset(&rf_scene_defeated_actors,0,sizeof(rf_scene_defeated_actors));
    memset(&campaign_player_inventory,0,sizeof(campaign_player_inventory));
    memset(&campaign_weapon_supply,0,sizeof(campaign_weapon_supply));
    memset(rf_scene_weapon_drops,0,sizeof(rf_scene_weapon_drops));scene_weapon_drops_close();
    campaign_pistol_id=0;campaign_rifle_id=1;campaign_riot_id=2;campaign_shotgun_id=3;
    campaign_rocket_id=4;campaign_grenade_id=5;campaign_sniper_id=6;campaign_rail_id=7;
    campaign_weapon_supply.names.count=9;
    for(i=0;i<9;i++)strcpy(campaign_weapon_supply.names.names[i],campaign_weapon_names[i]);
    for(i=0;i<9;i++){campaign_weapon_supply.definitions[i].ammo_type=i;campaign_weapon_supply.definitions[i].magazine=6;campaign_weapon_supply.definitions[i].capacity=36;}
    campaign_weapon_supply.definitions[2]=(rf_weapon_acquire_definition){5,900,100};
    campaign_weapon_supply.definitions[5]=(rf_weapon_acquire_definition){5,5,0};campaign_weapon_supply.definitions[8]=(rf_weapon_acquire_definition){8,8,0};
    CHECK(!rf_campaign_actor_register(&rf_scene_defeated_actors,"test.rfl",123+kind,&owner.persistence_slot));
    owner.persistence_registered=1;owner.view.weapons[0]=(int32_t)weapon;owner.inventory.owned[weapon]=1;
    owner.body.state.position[1]=1;owner.death_item_extent_7c4=kind==4?.2f:1;owner.weapon_hand_count=kind!=3;
    if(kind==2)owner.body.state.flags|=0x400000u;
    campaign_npc_bodies=&owner;campaign_npc_body_count=1;campaign_trigger_collision=world;
    if(kind!=1)owner.inventory.reserve[ammo]=1;
    before=owner.inventory;
    CHECK(!campaign_weapon_drop_emit(&owner));
    saved=rf_scene_defeated_actors.drops[owner.persistence_slot];
    CHECK(saved.state==drops && rf_scene_weapon_drops[0]==drops && !memcmp(&before,&owner.inventory,sizeof(before)));
    if(!drops)return 0;
    /* A clip less up to a fifth, whatever its owner had left; four at least. */
    CHECK(saved.weapon==(int32_t)weapon && saved.quantity<=(clip<4?4:clip) && saved.quantity>=(clip<4?4:clip-clip/5));
    CHECK(fabsf(saved.position[1])<.11f);
    scene_weapon_drop_lie(&owner,&saved,basis);CHECK(fabsf(basis[1]+1)<1e-5f && fabsf(basis[4])<1e-5f); /* on its side */
    scene_weapon_drops_close();scene_weapon_drop_lie(&owner,&saved,basis);CHECK(fabsf(basis[1]+1)<1e-5f);   /* and after a restore */
    owner.inventory.loaded[weapon]=6;
    CHECK(!campaign_weapon_drop_emit(&owner));
    CHECK(!memcmp(&saved,&rf_scene_defeated_actors.drops[owner.persistence_slot],sizeof(saved)));
    CHECK(rf_scene_weapon_drops[0]==1);
    /* Collect through the scene, including visibility and persistent retirement. */
    scene.collision=world;
    scene_actor_body.state.position[1]=1;campaign_player_damage.state.effects.health=100;
    /* Taken on contact only: near it is not enough (4278a4). */
    scene_actor_body.spheres.items=&touch;scene_actor_body.spheres.count=1;touch.radius=.6f;
    CHECK(!campaign_weapon_drops_tick(&scene,eye) && !campaign_player_inventory.owned[weapon]);
    touch.radius=1;
    CHECK(!campaign_weapon_drops_tick(&scene,eye));
    CHECK(campaign_player_inventory.owned[weapon]);
    CHECK(campaign_player_inventory.loaded[weapon]+campaign_player_inventory.reserve[ammo]==saved.quantity);
    CHECK(rf_scene_defeated_actors.drops[owner.persistence_slot].state==2);
    CHECK(rf_scene_weapon_drops[1]==1 && rf_scene_weapon_drops[2]==(uint32_t)saved.quantity);
    before=campaign_player_inventory;
    CHECK(!campaign_weapon_drops_tick(&scene,eye));
    CHECK(!memcmp(&before,&campaign_player_inventory,sizeof(before)));
    CHECK(!campaign_weapon_drop_emit(&owner));
    CHECK(rf_scene_defeated_actors.drops[owner.persistence_slot].state==2);
    CHECK(rf_scene_weapon_drops[0]==1);scene_weapon_drops_close();
    return 0;
}
static int precision_demand(void)
{
    campaign_npc_body owners[2]={0};rf_weapon_inventory before;rf_level_owned_entity records[2]={0};
    memset(&campaign_weapon_supply,0,sizeof(campaign_weapon_supply));memset(&rf_scene_defeated_actors,0,sizeof(rf_scene_defeated_actors));
    campaign_weapon_supply.names.count=8;strcpy(campaign_weapon_supply.names.names[2],"Sniper Rifle");
    strcpy(campaign_weapon_supply.names.names[5],"rail_gun");
    /* Deliberately stale global IDs: helper must resolve through catalog names. */
    campaign_sniper_id=campaign_rail_id=-1;campaign_npc_bodies=owners;campaign_npc_body_count=2;
    CHECK(!rf_campaign_actor_register(&rf_scene_defeated_actors,"test.rfl",201,&owners[0].persistence_slot));
    CHECK(!rf_campaign_actor_register(&rf_scene_defeated_actors,"test.rfl",202,&owners[1].persistence_slot));
    owners[0].persistence_registered=owners[1].persistence_registered=1;
    owners[0].view.weapons[0]=2;owners[0].inventory.owned[2]=1;before=owners[0].inventory;
    CHECK(scene_enemy_drop_resource_mask()==(1u<<6)); /* Exhausted held gun. */
    CHECK(!memcmp(&before,&owners[0].inventory,sizeof(before)));
    owners[0].view.weapons[0]=0;
    CHECK(scene_enemy_drop_resource_mask()==(1u<<6)); /* Owned fallback despite different held weapon. */
    owners[0].view.weapons[0]=2;
    owners[0].inventory.owned[2]=0;CHECK(!scene_enemy_drop_resource_mask());
    rf_scene_defeated_actors.drops[owners[1].persistence_slot]=(rf_campaign_weapon_drop){1,5,0,{0,0,0}};
    rf_scene_defeated_actors.items[owners[1].persistence_slot].retired=1;
    CHECK(scene_enemy_drop_resource_mask()==(1u<<7)); /* No living/owned gun required for saved drop. */
    owners[0].inventory.owned[2]=1;CHECK(scene_enemy_drop_resource_mask()==((1u<<6)|(1u<<7)));
    rf_scene_defeated_actors.drops[owners[0].persistence_slot].state=2;
    rf_scene_defeated_actors.drops[owners[1].persistence_slot].state=2;
    CHECK(!scene_enemy_drop_resource_mask()); /* Collected despite retained corpse inventory. */
    /* Real load order: authored records exist but persistence has not bound. */
    owners[0].persistence_registered=owners[1].persistence_registered=0;
    campaign_seeds.records.items=records;campaign_seeds.records.count=2;strcpy(campaign_current_level,"TEST.RFL");
    records[0].record.uid=201;records[1].record.uid=202;
    CHECK(!scene_enemy_drop_resource_mask());
    rf_scene_defeated_actors.drops[1].state=1;CHECK(scene_enemy_drop_resource_mask()==(1u<<7));
    records[0].record.uid=203;CHECK(scene_enemy_drop_resource_mask()==((1u<<6)|(1u<<7)));
    records[0].record.uid=201;rf_scene_defeated_actors.drops[1].state=2;
    campaign_seeds.records.items=NULL;campaign_seeds.records.count=0;
    owners[0].persistence_registered=1;
    owners[0].persistence_slot=RF_CAMPAIGN_ACTOR_SLOTS;CHECK(!scene_enemy_drop_resource_mask());
    campaign_npc_bodies=NULL;campaign_npc_body_count=0;return 0;
}
int main(void)
{
    static rf_geometry_collision_world world;rf_weapon_names names={0};uint32_t i,k;
    names.count=18;for(i=0;i<18;i++)strcpy(names.names[i],campaign_weapon_names[i]);
    for(i=0;i<18;i++)CHECK(scene_enemy_drop_weapon_slot(&names,(int32_t)i)==(i==9 || i==11 || i==17?-1:(int32_t)i));
    CHECK(!floor_world(&world));
    for(k=0;k<5;k++)for(i=0;i<9;i++)CHECK(!scene_emission(&world,k,i));
    CHECK(!precision_demand());rf_geometry_collision_world_close(&world);
    puts("NPC drops: a clip less up to a fifth, on their side on the floor, none from empty hands");return 0;
}
