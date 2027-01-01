/* Lights of projectiles and of the player's shots: read from the weapon table,
 * laid over the level's own, marking the walls they leave and reach. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"moving lights line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(bytes+at,&v,4);at+=4;}
int main(void)
{
    static const float corner[4][3]={{0,0,0},{0,0,8},{8,0,8},{8,0,0}},step=1.f/60;
    static scene_stream stream;static rf_level_owned_lights lights;static rf_vfx_light_candidate sources[8];static rf_vfx_light_link links[8];
    uint32_t room_offset,face_offset,i,k,id;rf_geometry g={0};rf_geometry_collision_world world={0};rf_vfx_light_definition lamp={0};
    rf_weapon_flight *rockets=stream.rockets;float high=0,low=9;
    room_offset=at;put(1);for(i=0;i<3;i++)putf(0);for(i=0;i<3;i++)putf(8);at=36;putf(-1);at+=2;
    g.vertices=4;g.vertices_offset=at;for(i=0;i<4;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    face_offset=at;putf(0);putf(1);putf(0);putf(0);put(0);put(0);put(0);for(i=0;i<6;i++)put(0);put(4);
    for(i=0;i<4;i++){put(i);putf(0);putf(0);}
    g.data=bytes;g.bytes=at;g.rooms=1;g.room_offsets=&room_offset;g.faces=1;g.face_offsets=&face_offset;g.corners=4;g.textures=1;g.mappings=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));
    CHECK(!rf_visibility_light_world_storage_open(&g,&world,1<<20,&stream.light_storage) && stream.light_storage->dirty_count==1);
    stream.geometry=&g;stream.collision=&world;CHECK(!scene_lights_scratch_open(&stream,&world));
    /* The table: a glow, a flash light, the same colour key under each. */
    scene_light_weapons_reset();scene_moving_lights_close();
    CHECK(scene_light_weapon_line(3,"$Glow: true","true") && scene_light_weapon_line(3,"+Inner Radius: 1","1") && scene_light_weapon_line(3,"+Outer Radius: 5.5","5.5"));
    CHECK(scene_light_weapon_line(3,"+Color: <255, 128, 0>","<255, 128, 0>") && !scene_light_weapon_line(3,"$Velocity: 3","3") && !scene_light_weapon_line(3,"+Color: <1,1,1>","<1,1,1>"));
    CHECK(scene_light_weapon_line(4,"$Glow: false","false") && !scene_light_weapon_line(4,"+Outer Radius: 9","9"));
    CHECK(scene_light_weapon_line(4,"$Muzzle Flash Light: true","true") && scene_light_weapon_line(4,"+Outer Radius: 6","6") && scene_light_weapon_line(4,"+Color: <0,0,255>","<0,0,255>"));
    CHECK(scene_lights_moving.weapon[3][0].radius==5.5f && scene_lights_moving.weapon[3][0].color[0]==1 && fabsf(scene_lights_moving.weapon[3][0].color[1]-.50196f)<1e-4f);
    CHECK(!scene_lights_moving.weapon[3][1].lit && !scene_lights_moving.weapon[4][0].lit && scene_lights_moving.weapon[4][1].color[2]==1);
    /* No lights in the level: nothing to do. */
    campaign_rocket_id=3;CHECK(!scene_moving_lights_tick(&stream,step) && !rf_scene_moving_lights[0]);
    CHECK(!rf_vfx_light_pool_init(&lights.pool,sources,links,8));stream.lights=&lights;
    lamp.type=2;lamp.radius=4;lamp.intensity=1;lamp.color[0]=1;CHECK(!rf_vfx_light_pool_create(&lights.pool,&lamp,1,&id) && !id);lights.count=1;
    stream.light_storage->dirty[0]=0;CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1 && !stream.light_storage->dirty[0]);
    /* A rocket near the floor lights it, and dirties it again only by moving. */
    rockets[0].active=1;rockets[0].position[0]=rockets[0].position[2]=4;rockets[0].position[1]=2;
    CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==2 && rf_scene_moving_lights[0]==1);
    CHECK((stream.light_storage->dirty[0]&1u) && sources[1].light_class==1 && sources[1].source.radius==5.5f && sources[1].source.position[1]==2);
    stream.light_storage->dirty[0]=0;CHECK(!scene_moving_lights_tick(&stream,step) && !stream.light_storage->dirty[0]);
    rockets[0].position[1]=40;CHECK(!scene_moving_lights_tick(&stream,step) && (stream.light_storage->dirty[0]&1u) && sources[1].source.position[1]==40);
    stream.light_storage->dirty[0]=0;rockets[0].position[1]=41;CHECK(!scene_moving_lights_tick(&stream,step) && !stream.light_storage->dirty[0]);
    rockets[0].position[1]=2;CHECK(!scene_moving_lights_tick(&stream,step));stream.light_storage->dirty[0]=0;
    rockets[0].active=0;CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1 && (stream.light_storage->dirty[0]&1u) && !rf_scene_moving_lights[0]);
    /* A shot lights its surroundings for the 50 ms of the muzzle timer. */
    {const float here[3]={3,1,3};
     scene_moving_light_shot(0,4,here,1);CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1);
     scene_moving_light_shot(0,3,here,0);CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1);scene_moving_lights_close();
     scene_moving_light_shot(0,4,here,0);for(i=0;i<3;i++){CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==2 && sources[1].source.color[2]==1);}
     CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1);}
    /* The two flicker tables; a fused pool is left out, never an error. */
    for(i=0;i<15;i++){high=fmaxf(high,scene_moving_light_flicker(0x18,(float)i+.5f));low=fminf(low,scene_moving_light_flicker(8,(float)i));}
    CHECK(high==1 && fabsf(low-.664718f)<1e-6f && scene_moving_light_flicker(0x10,3)==1 && !scene_moving_light_flicker(0x18,14.9f));
    for(i=0;i<SCENE_ROCKETS;i++){rockets[i].active=1;rockets[i].position[0]=(float)i;}
    for(i=0;i<12;i++)scene_moving_light_add(bytes+i,corner[0],1,corner[2],0);
    CHECK(!scene_moving_lights_apply(&stream) && lights.pool.count==8 && rf_scene_moving_lights[2]);
    CHECK(!scene_moving_lights_tick(&stream,step));for(i=0;i<SCENE_ROCKETS;i++)rockets[i].active=0;
    CHECK(!scene_moving_lights_tick(&stream,step) && lights.pool.count==1 && sources[0].source.type==2);
    rf_visibility_light_storage_close(&stream.light_storage);free(stream.light_scratch_memory);rf_geometry_collision_world_close(&world);
    puts("moving lights PASS");return 0;
}
