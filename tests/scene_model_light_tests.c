/* Light on models: the level's ambient light, a character's floor, a moving
 * light, and the colours a prop gets from the lamps around it. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"model light line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(bytes+at,&v,4);at+=4;}
static float shade(const rf_model_lighting *l,const float n[3]){uint8_t rgb[3];return rf_model_vertex_lighting(n,l->lights,l->ambient,rgb)?-1:(float)rgb[0];}
int main(void)
{
    static const float corner[4][3]={{0,0,0},{0,0,8},{8,0,8},{8,0,0}},identity[9]={1,0,0,0,1,0,0,0,1},middle[3]={4,1,4};
    static scene_stream stream;static rf_level_owned_lights lights;static rf_vfx_light_candidate sources[8];static rf_vfx_light_link links[8];
    uint32_t room_offset,face_offset,i,k,id;rf_geometry g={0};rf_geometry_collision_world world={0};rf_model_lighting lit,dark;
    rf_vfx_light_definition lamp={0};const float up[3]={0,1,0},down[3]={0,-1,0};
    room_offset=at;put(1);for(i=0;i<3;i++)putf(0);for(i=0;i<3;i++)putf(8);at=36;putf(-1);at+=2;
    g.vertices=4;g.vertices_offset=at;for(i=0;i<4;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    face_offset=at;putf(0);putf(1);putf(0);putf(0);put(0);put(UINT32_MAX);put(0);for(i=0;i<6;i++)put(0);put(4);
    for(i=0;i<4;i++){put(i);putf(0);putf(0);}
    g.data=bytes;g.bytes=at;g.rooms=1;g.room_offsets=&room_offset;g.faces=1;g.face_offsets=&face_offset;g.corners=4;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));
    stream.geometry=&g;stream.collision=&world;stream.light_ambient[0]=.25f;stream.light_ambient[1]=.5f;stream.light_ambient[2]=2;
    CHECK(scene_model_ambient(&stream)==0xffff7f3fu);
    /* Ambient colour and light; the fill takes its red from the green, as 52dc53 does. */
    scene_model_light(&stream,0,NULL,identity,middle,0,&dark);
    CHECK(dark.ambient[0]==.25f*255 && dark.ambient[1]==.5f*255 && fabsf(dark.lights[0][3]-1.3f*63)<.01f && dark.lights[0][5]==255 && !dark.lights[2][3]);
    {const float toward[3]={dark.lights[0][0],dark.lights[0][1],dark.lights[0][2]},away[3]={-dark.lights[0][0],-dark.lights[0][1],-dark.lights[0][2]};
     CHECK(fabsf(shade(&dark,toward)-146)<2 && fabsf(shade(&dark,away)-176)<2);}
    /* A lamp of the level leaves it alone, a moving light near it does not. */
    CHECK(!rf_vfx_light_pool_init(&lights.pool,sources,links,8));stream.lights=&lights;
    lamp.type=2;lamp.radius=4;lamp.intensity=1;lamp.color[0]=1;lamp.position[0]=4;lamp.position[1]=3;lamp.position[2]=4;
    CHECK(!rf_vfx_light_pool_create(&lights.pool,&lamp,1,&id) && id==0);lights.count=1;
    scene_model_light(&stream,0,NULL,identity,middle,0,&lit);CHECK(!memcmp(&lit,&dark,sizeof(lit)));
    lamp.light_class=1;CHECK(!rf_vfx_light_pool_create(&lights.pool,&lamp,1,&id) && id==1);
    scene_model_light(&stream,0,NULL,identity,middle,0,&lit);
    CHECK(fabsf(lit.lights[2][1]-1)<1e-6f && fabsf(lit.lights[2][3]-127.5f)<.01f && !lit.lights[2][4] && shade(&lit,up)>shade(&dark,up));
    {const float far_off[3]={0,1,20};scene_model_light(&stream,0,NULL,identity,far_off,0,&lit);CHECK(!memcmp(&lit,&dark,sizeof(lit)));}
    CHECK(!rf_vfx_light_pool_release(&lights.pool,1));
    scene_model_light(&stream,0,NULL,identity,middle,0,&lit);CHECK(!memcmp(&lit,&dark,sizeof(lit)));
    /* The floor's light: taken when standing, kept in the air. */
    {rf_lightmaps maps={0};scene_floor_light floor={0};const float other[3]={5,1,4};
     scene_floor_light_update(&stream,&floor,middle,1);CHECK(!floor.color); /* no lightmaps yet */
     scene_floor_lightmaps=&maps;scene_floor_light_update(&stream,&floor,middle,0);CHECK(!floor.color && !floor.sampled);
     scene_floor_light_update(&stream,&floor,middle,1);CHECK(floor.color==0xffffffffu && floor.sampled && floor.face==0 && fabsf(floor.point[1])<1e-4f);
     scene_floor_light_update(&stream,&floor,other,0);CHECK(floor.at[0]==4);scene_floor_light_update(&stream,&floor,other,1);CHECK(floor.at[0]==5);
     scene_model_light(&stream,floor.color,identity,identity,middle,0,&lit);CHECK(lit.lights[0][3]==255 && lit.ambient[0]==dark.ambient[0]);scene_floor_lightmaps=NULL;}
    /* A prop below the lamp: bright on top, ambient (doubled) underneath,
     * and never under its material's own glow. */
    {rf_model_vertex v[6]={0};rf_model_triangle t[2]={{{0,1,2},0},{{3,4,5},0}};rf_model_draw_batch b[2]={{0,3,0,1,0,0},{3,3,1,1,1,0}};
     int32_t reuse[6]={0};float glow=.75f;rf_model_part_metadata part={0};rf_static_render_lod lod={0};uint8_t materials[2][84]={{0}};
     rf_static_render_resource r={0};uint32_t out[6];const uint8_t (*colors)[3];
     for(i=0;i<6;i++){v[i].position[i%3]=.1f;memcpy(v[i].normal,i<3?up:down,12);}
     t[1].indices[0]=0;t[1].indices[1]=1;t[1].indices[2]=2;memcpy(materials[0],"top.tga",8);memcpy(materials[1],"lamp.tga",9);
     lod.geometry=(rf_model_geometry){b,v,t,reuse,2,6,2,0};part.radius=1;r.parts=&part;r.lods=&lod;r.materials=materials;r.part_count=r.lod_count=1;r.material_count=2;
     stream.light_ambient[2]=.1f;
     CHECK(scene_prop_light_corners(&r)==6 && !scene_prop_light_fill(&stream,&r,middle,identity,out));
     CHECK((out[0]>>16&255)>200 && (out[0]>>8&255)==255 && (out[0]&255)==51);
     CHECK((out[3]>>16&255)==127 && (out[3]>>8&255)==255 && (out[3]&255)==51);
     memcpy(materials[1]+32,&glow,4);CHECK(!scene_prop_light_fill(&stream,&r,middle,identity,out));
     CHECK((out[3]>>16&255)==191 && (out[3]&255)==191 && (out[0]&255)==51);
     colors=scene_prop_light_vertices(&lod.geometry,1,out+3);CHECK(colors && colors[2][0]==191 && colors[2][1]==255);
     memcpy(materials[0],"lamp.tga",9);CHECK(!scene_prop_light_glow(&r,1));} /* 504222: the lowest of the two */
    rf_geometry_collision_world_close(&world);
    printf("PASS scene_model_light\n");return 0;
}
