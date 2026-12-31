/* A metal plate .3 thick across a room: which rounds come out behind it, which
 * glance off, and what the depth costs them. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"round walls line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char level_bytes[2048];static uint32_t at;
static void put(uint32_t v){memcpy(level_bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(level_bytes+at,&v,4);at+=4;}
int main(void)
{
    static const float corner[16][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8},
        {0,0,4},{8,0,4},{8,4,4},{0,4,4},{0,0,4.3f},{8,0,4.3f},{8,4,4.3f},{0,4,4.3f}};
    static const uint32_t quads[8][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7},{9,8,11,10},{12,13,14,15}};
    static const float planes[8][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4},{0,0,-1,4},{0,0,1,-4.3f}};
    static scene_stream s;rf_geometry g={0};rf_geometry_collision_world world={0};rf_collision_solid_hit hit={0};scene_wall_round r;scene_sniper_penetration state={0};
    uint32_t i,k,room_at[1],face_at[8],object,stopped;float power,depth,normal[3],origin[3]={4,2,1},path[3]={0,0,100},to;
    room_at[0]=at;put(100);for(i=0;i<3;i++)putf(0);putf(8);putf(4);putf(8);at=36;putf(-1);at+=2;
    g.room_links_offset=at;g.vertices=16;g.vertices_offset=at;for(i=0;i<16;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<8;i++) {
        face_at[i]=at;for(k=0;k<4;k++)putf(planes[i][k]);put(0);put(UINT32_MAX);put(i);for(k=0;k<5;k++)put(0);put(0);put(4);
        for(k=0;k<4;k++){put(quads[i][k]);putf(0);putf(0);}
    }
    g.data=level_bytes;g.bytes=at;g.rooms=1;g.room_offsets=room_at;g.faces=8;g.face_offsets=face_at;g.corners=32;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));s.geometry=&g;s.collision=&world;
    hit.solid_index=UINT32_MAX;hit.face_index=6;hit.hit.point[0]=4;hit.hit.point[1]=2;hit.hit.point[2]=4;hit.hit.normal[2]=-1;
    {static const float way[3]={0,0,1};
     CHECK(!scene_round_exit(&s,hit.hit.point,way,2,&depth,normal,&object) && fabsf(depth-.32f)<1e-4f && normal[2]==1 && object==UINT32_MAX);
     CHECK(!scene_round_exit(&s,hit.hit.point,way,.5f,&depth,normal,&object) && depth==.52f);} /* half a metre looks a quarter ahead (4987b0) */
    scene_tracer_weapons[1].pierces=1;scene_tracer_weapons[1].ricochet=.7071f;scene_tracer_weapons[1].power=1;scene_tracer_weapons[2].pierces=scene_tracer_weapons[2].pierces_all=1;
    /* Straight on: through, .32 of the power gone, the rest of the range kept. */
    power=1;scene_round_wall_begin(&r,1,&power,path);CHECK(!scene_round_wall_meet(&s,1,&hit,2) && r.onward && fabsf(power-.68f)<1e-4f);
    CHECK(scene_round_wall_onward(&r,origin,path,&state) && fabsf(origin[2]-4.32f)<1e-4f && fabsf(path[2]-96.68f)<1e-3f && !scene_wall_round_now && state.start[2]==origin[2] && !state.cursor);
    /* Rock stops it, too little power stops it, another weapon is no concern. */
    origin[2]=1;path[2]=100;power=1;scene_round_wall_begin(&r,1,&power,path);scene_round_wall_meet(&s,1,&hit,1);CHECK(!r.onward && !power && !scene_round_wall_onward(&r,origin,path,&state));
    power=.3f;scene_round_wall_begin(&r,1,&power,path);scene_round_wall_meet(&s,1,&hit,2);CHECK(!r.onward && !power);
    power=1;scene_round_wall_begin(&r,1,&power,path);scene_round_wall_meet(&s,3,&hit,2);CHECK(!r.onward && power==1);scene_wall_round_now=NULL;
    /* Flat along the plate: it glances off, back into the room. */
    path[0]=80;path[2]=60;power=1;scene_round_wall_begin(&r,1,&power,path);CHECK(scene_round_wall_meet(&s,1,&hit,2)==1 && r.onward && power==1);
    CHECK(scene_round_wall_onward(&r,origin,path,NULL) && path[2]<-35 && path[0]>60 && origin[2]<4);
    /* Rail passes any material on its stretch, while the power lasts. */
    origin[0]=4;origin[1]=2;origin[2]=1;path[0]=path[1]=0;path[2]=10;power=2;to=.6f;CHECK(!scene_round_rail_walls(&s,2,&power,origin,path,0,&to,&stopped) && !stopped && to==.6f && fabsf(power-1.68f)<1e-4f);
    power=.3f;CHECK(!scene_round_rail_walls(&s,2,&power,origin,path,0,&to,&stopped) && stopped && fabsf(to-.3f)<1e-5f);
    printf("SCENE_ROUND_WALLS PASS\n");return 0;
}
