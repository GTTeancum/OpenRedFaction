/* A pool in a synthetic room: rounds, pieces and characters that enter it, the
 * splash each makes, and the bubbles a bullet leaves below. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"vclips line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char level_bytes[2048];static uint32_t at;
static void put(uint32_t v){memcpy(level_bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(level_bytes+at,&v,4);at+=4;}
int main(void)
{
    /* 8 by 8 by 8, water 3 deep. */
    static const float corner[12][3]={{0,0,0},{8,0,0},{8,8,0},{0,8,0},{0,0,8},{8,0,8},{8,8,8},{0,8,8},{0,3,0},{0,3,8},{8,3,8},{8,3,0}};
    static const uint32_t quads[7][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7},{8,9,10,11}};
    static const float planes[7][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,8},{0,1,0,-3}};
    static const float gun[3]={4,6,4},down[3]={0,-6,0},under[3]={4,1,4},up[3]={0,6,0},stand[3]={2,3.8f,2};
    static scene_stream stream;static rf_level_particle_state particles;static rf_liquid_room water={0,3,1};static rf_image image;
    rf_geometry g={0};rf_geometry_collision_world world={0};uint32_t i,k,room_at[1],face_at[7],live;double surface;
    room_at[0]=at;put(100);for(i=0;i<3;i++)putf(0);for(i=0;i<3;i++)putf(8);at=32;level_bytes[32]=1;at=36;putf(3);at+=2;
    g.room_links_offset=at;g.vertices=12;g.vertices_offset=at;for(i=0;i<12;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<7;i++) {
        face_at[i]=at;for(k=0;k<4;k++)putf(planes[i][k]);put(0);put(UINT32_MAX);put(i);for(k=0;k<5;k++)put(0);put(0);put(4);
        if(i==6){uint16_t flags=4;memcpy(level_bytes+face_at[i]+40,&flags,2);}
        for(k=0;k<4;k++){put(quads[i][k]);putf(0);putf(0);}
    }
    g.data=level_bytes;g.bytes=at;g.rooms=1;g.room_offsets=room_at;g.faces=7;g.face_offsets=face_at;g.corners=28;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));stream.geometry=&g;stream.collision=&world;stream.liquid_rooms=&water;stream.swim_room_count=1;
    CHECK(world.contains_liquid[0]==1);stream.particles.state=&particles;
    rf_particle_pool_init(&particles.particles,particles.records,particles.lists,133);live=particles.particles.live[0];
    /* Three clips as the table has them: a sprite, a burst, a bullet's. */
    scene_vclips.items=calloc(SCENE_CLIPS,sizeof(*scene_vclips.items));scene_vclips.count=3;scene_vclips.random.value=1;image.width=image.height=1;
    memset(scene_vclips.splash,-1,sizeof(scene_vclips.splash));
    for(i=0;i<3;i++) {
        scene_clip *c=scene_vclips.items+i;rf_particle_definition *d=&c->definition.particle;c->index=(int32_t)i+7;
        c->definition.has_particle=1;c->definition.particle_count=8;d->direction[1]=1;d->min_velocity=1;d->max_velocity=2;d->min_life=.5f;d->max_life=1;d->min_radius=.1f;d->max_radius=.2f;
        c->particle.count=1;c->particle.images=&image;
        if(!i){c->sprite.count=10;c->sprite.rate=20;c->sprite.images=&image;}
    }
    scene_vclips.splash[SCENE_SPLASH_MEDIUM]=0;scene_vclips.splash[SCENE_SPLASH_LARGE]=1;scene_vclips.splash[SCENE_SPLASH_BULLET]=2;
    scene_vclips.bubble.count=1;scene_vclips.bubble.images=&image;
    CHECK(scene_clip_find(9)==2 && scene_clip_find(3)==-1 && scene_vclips_image(0)==&scene_vclips.items[0].sprite && scene_vclips_image(5)==&scene_vclips.items[2].particle);
    CHECK(!scene_vclips_image(2) && scene_vclips_image(SCENE_CLIPS*2)==&scene_vclips.bubble && !scene_vclips_image(SCENE_CLIPS*2+1));
    CHECK(scene_water_surface(&stream,gun,&surface) && surface==3);
    /* A rocket's splash is half a metre at least: one sprite a metre wide and four drops. */
    CHECK(!scene_water_flight(&stream,1,gun,under));
    CHECK(rf_scene_vclips[3]==1 && rf_scene_vclips[4]==1 && rf_scene_vclips[5]==4 && particles.particles.live[0]==live+5);
    /* A bullet: its own splash, and bubbles only below the surface. */
    scene_tracer_weapons[2].bullet=1;scene_tracer_weapons[2].velocity=300;memset(rf_scene_vclips,0,sizeof(rf_scene_vclips));
    CHECK(!scene_water_shot(&stream,2,gun,down,0,1,0));CHECK(rf_scene_vclips[3]==1 && !rf_scene_vclips[4] && rf_scene_vclips[5]>4+3);
    for(i=k=0;i<RF_PARTICLE_CAPACITY;i++)if(particles.records[i].bitmap==SCENE_CLIP_TAG+SCENE_CLIPS*2){++k;CHECK(particles.records[i].position[1]<3.03f && particles.records[i].position[1]>-.03f);}
    CHECK(k==rf_scene_vclips[5]-4);
    /* Not from a place unknown, not twice for the part below, and from below up to the surface. */
    memset(rf_scene_vclips,0,sizeof(rf_scene_vclips));CHECK(!scene_water_shot(&stream,2,gun,down,0,.4f,0) && !rf_scene_vclips[3] && !rf_scene_vclips[5]);
    CHECK(!scene_water_shot(&stream,2,gun,down,.6f,1,0) && !rf_scene_vclips[3] && rf_scene_vclips[5]);
    k=rf_scene_vclips[5];CHECK(!scene_water_flight(&stream,2,under,down) && rf_scene_vclips[5]==k);
    CHECK(!scene_water_shot(&stream,2,under,up,0,1,0) && rf_scene_vclips[5]>k && rf_scene_vclips[5]<k+9);
    for(i=0;i<RF_PARTICLE_CAPACITY;i++)if(particles.records[i].bitmap==SCENE_CLIP_TAG+SCENE_CLIPS*2)CHECK(particles.records[i].position[1]<3.03f);
    /* A character steps in, once in two seconds; the first look at it and rising out make none. */
    memset(rf_scene_vclips,0,sizeof(rf_scene_vclips));
    CHECK(!scene_water_actor(&stream,0,stand,1,2.8f,0) && !rf_scene_vclips[3]);CHECK(!scene_water_actor(&stream,0,stand,1,3.1f,0) && !rf_scene_vclips[3]);
    CHECK(!scene_water_actor(&stream,0,stand,1,2.9f,0) && rf_scene_vclips[3]==1 && rf_scene_vclips[5]==8);
    CHECK(!scene_water_actor(&stream,0,stand,1,3.1f,0) && !scene_water_actor(&stream,0,stand,1,2.9f,0) && rf_scene_vclips[3]==1);
    for(i=0;i<130;i++)CHECK(!scene_water_actor(&stream,0,stand,1,3.1f,0));
    CHECK(!scene_water_actor(&stream,0,stand,1,2.9f,0) && rf_scene_vclips[3]==2);
    /* Pieces choose by size; with no such clip nothing is drawn and nothing fails. */
    CHECK(!scene_water_splash_piece(&stream,under,.05f,0) && rf_scene_vclips[3]==2 && !scene_water_splash_piece(&stream,under,.3f,0) && rf_scene_vclips[3]==3 && rf_scene_vclips[4]==1);
    printf("SCENE_VCLIPS PASS\n");return 0;
}
