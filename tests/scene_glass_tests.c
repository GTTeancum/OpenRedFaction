/* Breakable panes in a small synthetic room: shots pass and spend life, a
 * broken pane leaves collision, its pieces fall and settle, saves reopen it. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"glass line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char level_bytes[4096];static uint32_t at;
static void put(uint32_t v){memcpy(level_bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(level_bytes+at,&v,4);at+=4;}
static uint32_t room_offsets[3],face_offsets[16];
static void room(uint32_t index,const float lo[3],const float hi[3],uint32_t detail,float life)
{
    uint32_t base=at;room_offsets[index]=at;put(index+100);for(uint32_t i=0;i<3;i++)putf(lo[i]);for(uint32_t i=0;i<3;i++)putf(hi[i]);
    at=base+34;level_bytes[at]=(unsigned char)detail;at=base+36;putf(life);at+=2; /* empty name */
}
static void face(uint32_t index,uint32_t owner,const uint32_t v[4],const float n[3],float d)
{
    static const float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
    face_offsets[index]=at;for(uint32_t i=0;i<3;i++)putf(n[i]);putf(d);put(0);put(UINT32_MAX);put(index);
    put(0);put(0);put(0);put(0);put(0);put(owner);put(4);
    for(uint32_t i=0;i<4;i++){put(v[i]);putf(uv[i][0]);putf(uv[i][1]);}
}
int main(void)
{
    static const float lo[3]={0,0,0},hi[3]={8,4,8},plo[3]={2,0,4},phi[3]={6,4,4},qlo[3]={2,1,6},qhi[3]={6,1,7};
    static const float corner[16][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8},
        {2,0,4},{6,0,4},{6,4,4},{2,4,4},{2,1,6},{6,1,6},{6,1,7},{2,1,7}};
    static const uint32_t quads[10][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7},{8,9,10,11},{11,10,9,8},{12,13,14,15},{15,14,13,12}};
    static const float planes[10][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4},{0,0,1,-4},{0,0,-1,4},{0,1,0,-1},{0,-1,0,1}};
    static scene_stream stream;rf_geometry g={0};rf_geometry_collision_world world={0};rf_geometry_world_hit hit;uint32_t i,k,matched,settled,live;
    const float eye[3]={4,2,1},path[3]={0,0,6.9f};float floor_low=9,floor_high=-9;
    room(0,lo,hi,0,-1);room(1,plo,phi,1,10);room(2,qlo,qhi,1,5);
    g.room_link_records=1;g.room_links_offset=at;put(0);put(2);put(1);put(2);
    g.vertices=16;g.vertices_offset=at;for(i=0;i<16;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<10;i++)face(i,i<6?0:i<8?1:2,quads[i],planes[i],planes[i][3]);
    g.data=level_bytes;g.bytes=at;g.rooms=3;g.room_offsets=room_offsets;g.faces=10;g.face_offsets=face_offsets;g.corners=40;g.textures=1;
    CHECK(rf_geometry_room_life(&g,1)==10 && rf_geometry_room_life(&g,0)==0 && !rf_geometry_room_broken(&g,1));
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));
    stream.geometry=&g;stream.collision=&world;
    CHECK(!rf_physics_gravity_set(&scene_gravity,9.8f));
    CHECK(!scene_glass_open(&stream,&g,&world,NULL,0) && rf_scene_glass[0]==2 && !scene_glass_checkpoint_count());
    /* Two shots: the first spends life and flies on, the second breaks the pane. */
    CHECK(!scene_glass_path(&stream,-1,4,0,0,0,eye,path,0,1,0) && scene_glass->panes[0].life==6 && !rf_scene_glass[1]);
    CHECK(!scene_glass_path(&stream,-1,4,0,0,0,eye,path,0,.3f,0) && scene_glass->panes[0].life==6); /* stops short of it */
    CHECK(!scene_glass_path(&stream,-1,4,0x40,0,0,eye,path,0,1,0) && scene_glass->panes[0].life==6); /* remote charge */
    CHECK(!rf_geometry_collision_world_ray(&world,0x60,eye,path,1,&hit,&matched) && matched && hit.room==1);
    CHECK(!scene_glass_path(&stream,-1,6,0,0,0,eye,path,0,1,0) && rf_scene_glass[1]==1 && scene_glass->broken[1]);
    CHECK(rf_geometry_room_broken(&g,1) && !rf_geometry_room_broken(&g,2) && scene_glass_checkpoint_count()==1 && scene_glass_checkpoint_room(0)==1);
    CHECK(!rf_geometry_collision_world_ray(&world,0x60,eye,path,1,&hit,&matched) && !matched);
    for(live=0,i=0;i<RF_GLASS_SHARDS;i++)live+=scene_glass->used[i];
    CHECK(live==15*15);
    for(k=0;k<60*12;k++)CHECK(!scene_glass_tick(&stream,k+1));
    for(settled=0,i=0;i<RF_GLASS_SHARDS;i++)if(scene_glass->used[i]) {
        const rf_glass_shard *p=scene_glass->shards+i;settled+=p->bounces<=0;
        CHECK(p->position[0]>=-.01f && p->position[0]<=8.01f && p->position[2]>=-.01f && p->position[2]<=8.01f);
        if(p->bounces<=0 && p->rest==UINT32_MAX){floor_low=fminf(floor_low,p->position[1]);floor_high=fmaxf(floor_high,p->position[1]);}
    }
    CHECK(rf_scene_glass[2]==225 && settled==225 && floor_low>-.01f && floor_high<.05f);
    /* A saved list opens panes for the placement checks, then closes or keeps them. */
    {uint32_t saved[2]={2,2};
     CHECK(scene_glass_checkpoint_prepare(saved,2)==RF_FORMAT && !scene_glass->broken[2]);
     CHECK(!scene_glass_checkpoint_prepare(saved,1) && scene_glass->broken[2] && scene_glass->broken[1]);
     scene_glass_checkpoint_close();CHECK(!scene_glass->broken[2] && scene_glass->broken[1]);
     CHECK(!scene_glass_checkpoint_prepare(saved,1));scene_glass_checkpoint_assign();scene_glass_checkpoint_close();
     CHECK(scene_glass->broken[2] && !scene_glass->broken[1] && scene_glass->panes[0].life==10 && rf_scene_glass[1]==1);
     CHECK(!scene_glass_checkpoint_prepare(NULL,0));scene_glass_checkpoint_assign();CHECK(!rf_scene_glass[1]);}
    CHECK(!rf_geometry_collision_world_ray(&world,0x60,eye,path,1,&hit,&matched) && matched && hit.room==1);
    /* The environment record carries the list; without broken glass it stays RFEN9. */
    {unsigned char identity[32]={1};static unsigned char wire[4096];uint32_t bytes,plain;scene_world_environment_stage *stage=NULL;
     campaign_monitor_reset();combat_frame=17;scene_skybox.stream=&stream;scene_skybox.state.version=1;scene_skybox.state.axis='x';
     CHECK(!scene_world_environment_encode(identity,1000,wire,sizeof(wire),&plain) && scene_history_word(wire+4)==9);
     scene_glass_set(&stream,0,1);
     CHECK(!scene_world_environment_encode(identity,1000,wire,sizeof(wire),&bytes) && scene_history_word(wire+4)==10 && bytes==plain+8);
     scene_glass_set(&stream,0,0);
     CHECK(!scene_world_environment_prepare(identity,16,wire,bytes,65536,&stage) && scene_glass->broken[1]);
     scene_world_environment_close(&stage);CHECK(!scene_glass->broken[1]);
     CHECK(!scene_world_environment_prepare(identity,16,wire,bytes,65536,&stage) && !scene_world_environment_validate(stage));
     scene_world_environment_assign(stage);scene_world_environment_close(&stage);CHECK(scene_glass->broken[1] && !scene_glass->broken[2]);
     scene_history_put(wire+bytes-8,0);scene_history_put(wire+12,scene_history_hash(wire,bytes));
     CHECK(scene_world_environment_prepare(identity,16,wire,bytes,65536,&stage)==RF_FORMAT && !stage && scene_glass->broken[1]);}
    /* A blast beside the second pane breaks it; closing gives the level back whole. */
    {const float center[3]={4,2,6.5f};CHECK(!scene_glass_blast(&stream,center,4,50) && scene_glass->broken[2] && rf_scene_glass[2]<=RF_GLASS_SHARDS);}
    CHECK(!scene_glass_tick(&stream,2000) && rf_scene_glass[2]>0);
    scene_glass_close(&stream);
    CHECK(!scene_glass && !rf_geometry_room_broken(&g,1));
    CHECK(!rf_geometry_collision_world_ray(&world,0x60,eye,path,1,&hit,&matched) && matched && hit.room==1);
    rf_geometry_collision_world_close(&world);
    puts("PASS glass: life, pass-through, collision removal, 225 pieces settled, save list and blast");return 0;
}
