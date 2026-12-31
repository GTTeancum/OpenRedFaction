/* Props at the end of their health in a synthetic room: a monitor that leaves
 * its broken version, a lamp that splinters, and what a save keeps of them. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"prop remains line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char level_bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(level_bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(level_bytes+at,&v,4);at+=4;}
enum {MONITOR,LAMP,CRATE,BROKEN_MONITOR=3,LEVEL=3};
static int hurt(uint32_t slot,int32_t type)
{
    scene_clutter_damage_live_result r;const rf_clutter_base_owner *o=campaign_clutter_bodies[slot];
    return scene_clutter_damage_receive_live(&campaign_registry,campaign_clutter_bodies[slot],campaign_clutter_damage_profiles+o->state.class_index,campaign_clutter_damage_bindings+slot,500,type,0,&r);
}
#define FLAGS(n) (campaign_clutter_bodies[n]->state.flags)
int main(void)
{
    static scene_stream stream;static rf_surface_materials palette;static rf_level_particle_state particles;static rf_image image;
    static rf_clutter_class classes[4]={{.name="Monitor",.model="mon.v3m",.corpse="monitor broken",.model_kind=1,.life=20,.radius=-1,.flags=2,.explosion=-1,.sound=-1,.glare=-1,.rod=-1},
        {.name="Monitor Broken",.model="monb.v3m",.corpse="",.model_kind=1,.life=40,.radius=-1,.flags=2,.explosion=-1,.sound=-1,.glare=-1,.rod=-1},
        {.name="Lamp",.model="mon.v3m",.corpse="",.model_kind=1,.life=5,.radius=-1,.flags=0x12,.explosion=-1,.sound=-1,.glare=-1,.rod=-1},
        {.name="Crate",.model="mon.v3m",.corpse="",.model_kind=1,.life=5,.radius=-1,.flags=2,.explosion=-1,.sound=-1,.glare=-1,.rod=-1}};
    static scene_clutter_damage_profile profiles[4];static rf_level_clutter rows[LEVEL];static campaign_clutter_model models[2];static rf_model_collision_sphere spheres[2];
    static uint32_t slots[8],skins[8];static const char *const names[LEVEL]={"Monitor","Lamp","Crate"};
    static const float corner[8][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8}};
    static const uint32_t quads[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7}};
    static const float planes[6][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4}};
    static const unsigned char source[32]={1};unsigned char blob[RF_CLUTTER_CHECKPOINT_HEADER+LEVEL*RF_CLUTTER_CHECKPOINT_ROW],identity[32],again[32];
    rf_geometry g={0};rf_geometry_collision_world world={0};uint32_t i,k,room_at[1],face_at[6],bytes=0,count=0;scene_clutter_restore_stage *stage=NULL;rf_clutter_checkpoint_record saved[LEVEL];
    room_at[0]=at;put(100);for(i=0;i<3;i++)putf(0);putf(8);putf(4);putf(8);at=36;putf(-1);at+=2;
    g.room_links_offset=at;g.vertices=8;g.vertices_offset=at;for(i=0;i<8;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<6;i++) {
        face_at[i]=at;for(k=0;k<4;k++)putf(planes[i][k]);put(0);put(UINT32_MAX);put(i);for(k=0;k<5;k++)put(0);put(0);put(4);
        for(k=0;k<4;k++){put(quads[i][k]);putf(0);putf(0);}
    }
    g.data=level_bytes;g.bytes=at;g.rooms=1;g.room_offsets=room_at;g.faces=6;g.face_offsets=face_at;g.corners=24;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));stream.geometry=&g;stream.collision=&world;
    campaign_alpha_world=&world;
    palette.count=10;for(i=0;i<10;i++){palette.materials[i].index=i;palette.materials[i].elasticity=.5f;palette.materials[i].friction=.4f;palette.materials[i].density=.5f;}
    campaign_surface_palette=&palette;rf_object_registry_init(&campaign_registry);
    for(i=0;i<4;i++){classes[i].timer=-1;profiles[i].ordinary=1;profiles[i].life=classes[i].life;for(k=0;k<11;k++)profiles[i].damage_factors[k]=1;}
    for(i=0;i<LEVEL;i++){rows[i].uid=100+i;rows[i].class_name=names[i];rows[i].name=rows[i].resource_name="";rows[i].position[0]=2+(float)i*2;rows[i].position[1]=rows[i].position[2]=2;for(k=0;k<3;k++)rows[i].matrix[k][k]=1;}
    campaign_clutter_classes.items=classes;campaign_clutter_classes.count=4;campaign_clutter_damage_profiles=profiles;campaign_clutter_records.items=rows;campaign_clutter_records.count=LEVEL;
    /* One row more, for the monitor; the level's own stay as they are. */
    scene_prop_remains_open();
    CHECK(campaign_clutter_records.count==LEVEL+1 && campaign_clutter_authored()==LEVEL && !strcmp(campaign_clutter_records.items[BROKEN_MONITOR].class_name,"Monitor Broken"));
    CHECK(scene_prop_remains.slots[MONITOR]==BROKEN_MONITOR && scene_prop_remains.slots[LAMP]==UINT32_MAX && !scene_prop_uid_used(campaign_clutter_records.items[BROKEN_MONITOR].uid+1));
    campaign_clutter_models=models;campaign_clutter_model_count=2;campaign_clutter_model_slots=slots;campaign_clutter_appearance_slots=skins;slots[BROKEN_MONITOR]=1;
    for(i=0;i<2;i++){strcpy(models[i].name,i?"monb.v3m":"mon.v3m");models[i].resource.sphere_count=1;models[i].resource.spheres=spheres+i;spheres[i].radius=.5f;models[i].resource.bound[3]=.6f;}
    CHECK(!campaign_clutter_bodies_open(&world));
    CHECK(campaign_clutter_bodies[MONITOR] && !campaign_clutter_bodies[BROKEN_MONITOR] && slots[BROKEN_MONITOR]==UINT32_MAX && scene_prop_remains_model(BROKEN_MONITOR)==1);
    CHECK(!scene_clutter_checkpoint_identity(source,identity));
    stream.particles.state=&particles;rf_particle_pool_init(&particles.particles,particles.records,particles.lists,133);
    scene_vclips.random.value=3;scene_vclips.shard.count=1;scene_vclips.shard.images=&image;
    /* Shot: the monitor stands, unhurt by more, until 75 ms are over. */
    CHECK(!hurt(MONITOR,0) && (FLAGS(MONITOR)&2) && !scene_clutter_break_tick(&stream,60) && !(FLAGS(MONITOR)&2) && campaign_clutter_damage_bindings[MONITOR].replacing);
    CHECK(!hurt(MONITOR,0) && !(FLAGS(MONITOR)&2));
    CHECK(!scene_clutter_checkpoint_capture(source,1000,blob,sizeof(blob),&bytes) && !rf_clutter_checkpoint_decode(blob,bytes,identity,saved,LEVEL,&count) && count==LEVEL && saved[0].uid==100 && (saved[0].flags&15)==2);
    for(i=61;i<64;i++)CHECK(!scene_clutter_break_tick(&stream,i) && !(FLAGS(MONITOR)&2) && !campaign_clutter_bodies[BROKEN_MONITOR]);
    for(;i<66;i++)CHECK(!scene_clutter_break_tick(&stream,i));
    CHECK((FLAGS(MONITOR)&2) && campaign_clutter_bodies[BROKEN_MONITOR] && !(FLAGS(BROKEN_MONITOR)&(2|0x4000)) && slots[BROKEN_MONITOR]==1 && campaign_clutter_bodies[BROKEN_MONITOR]->state.health==40);
    CHECK(!memcmp(campaign_clutter_bodies[BROKEN_MONITOR]->state.position,rows[MONITOR].position,12) && campaign_clutter_bodies[BROKEN_MONITOR]->state.first_word==1 && rf_scene_prop_remains[4]==1);
    CHECK(rf_object_registry_lookup(&campaign_registry,campaign_clutter_bodies[BROKEN_MONITOR]->state.handle)==campaign_clutter_bodies[BROKEN_MONITOR]);
    CHECK(!scene_clutter_checkpoint_identity(source,again) && !memcmp(identity,again,32));
    /* What it carries: smoke for half a second, at its place and in its room, until it is gone. */
    {
        static const int32_t smoke[1]={3};static int32_t since[8];rf_particle_emitter_template *t=scene_trail_templates;uint32_t seen=0;
        t->flags=0x12;t->direction[1]=1;t->min_velocity=t->max_velocity=1;t->min_spawn_delay=t->max_spawn_delay=.05f;t->min_life=t->max_life=9;t->min_radius=t->max_radius=.1f;t->position[1]=.25f;t->frame_count=1;t->bitmap=SCENE_ROCKET_TRAIL_TAG;
        CHECK(!rf_emitter_pool_init(&particles.emitters,particles.slots,&particles.particles));
        scene_rocket_trail_ready=scene_trail_type_count=1;scene_carried.ready=1;scene_carried.names[3]=1;scene_carried.since=since;scene_carried.prop_count=LEVEL+1;
        classes[1].emitters=smoke;classes[1].emitter_count=1;classes[1].emitter_lifetime=.5f;k=particles.particles.live[0]+particles.particles.live[1];
        for(i=200;i<290;i++)CHECK(!scene_object_emitters_tick(&stream,i));
        CHECK(rf_scene_object_emitters[0]==1 && rf_scene_object_emitters[3]>=7 && rf_scene_object_emitters[3]<=11 && !rf_scene_object_emitters[4]);
        for(i=0;i<RF_PARTICLE_CAPACITY;i++)if(particles.records[i].bitmap==SCENE_ROCKET_TRAIL_TAG && particles.records[i].radius>0){++seen;CHECK(particles.records[i].position[0]==2 && particles.records[i].position[1]==2.25f && particles.records[i].position[2]==2);}
        CHECK(seen==rf_scene_object_emitters[3]+1); /* and the one it began with */
        FLAGS(BROKEN_MONITOR)|=2u;CHECK(!scene_object_emitters_tick(&stream,290) && rf_scene_object_emitters[4]==1 && !since[BROKEN_MONITOR]);FLAGS(BROKEN_MONITOR)&=~2u;
        scene_carried.since=NULL;scene_carried.ready=0;
    }
    /* The lamp splinters under a shot, not under a blast, and is gone at once. */
    CHECK(!hurt(LAMP,1) && !scene_clutter_break_tick(&stream,70) && (FLAGS(LAMP)&2) && !campaign_clutter_damage_bindings[LAMP].replacing && rf_scene_vclips[5]==16);
    CHECK(!hurt(CRATE,3) && !scene_clutter_break_tick(&stream,71) && (FLAGS(CRATE)&2) && rf_scene_vclips[5]==16);
    /* The broken version breaks too; a save keeps that. */
    CHECK(!hurt(BROKEN_MONITOR,3) && !scene_clutter_break_tick(&stream,72) && (FLAGS(BROKEN_MONITOR)&2) && scene_prop_remains_gone(MONITOR));
    CHECK(!scene_clutter_checkpoint_capture(source,1200,blob,sizeof(blob),&bytes) && !rf_clutter_checkpoint_decode(blob,bytes,identity,saved,LEVEL,&count) && (saved[0].flags&15)==(2|SCENE_PROP_REMAINS_GONE));
    CHECK(!scene_clutter_checkpoint_prepare(source,blob,bytes,1300,0,&stage) && stage->entries[0].gone && stage->entries[0].row.flags==(saved[0].flags&~8u) && !scene_clutter_checkpoint_publish(stage));free(stage);stage=NULL;
    CHECK((FLAGS(MONITOR)&2) && (FLAGS(BROKEN_MONITOR)&2) && rf_scene_prop_remains[4]==2);
    /* Without that bit the broken version is there again; an undamaged save hides it. */
    saved[0].flags=2;CHECK(!rf_clutter_checkpoint_encode(identity,saved,LEVEL,blob,sizeof(blob),&bytes) && !scene_clutter_checkpoint_prepare(source,blob,bytes,1300,0,&stage) && !scene_clutter_checkpoint_publish(stage));free(stage);stage=NULL;
    CHECK(!(FLAGS(BROKEN_MONITOR)&2) && campaign_clutter_bodies[BROKEN_MONITOR]->state.health==40);
    saved[0].flags=0;saved[0].health=20;CHECK(!rf_clutter_checkpoint_encode(identity,saved,LEVEL,blob,sizeof(blob),&bytes) && !scene_clutter_checkpoint_prepare(source,blob,bytes,1300,0,&stage) && !scene_clutter_checkpoint_publish(stage));free(stage);
    CHECK(!(FLAGS(MONITOR)&2) && (FLAGS(BROKEN_MONITOR)&2) && !scene_prop_remains_gone(MONITOR));
    CHECK(!hurt(MONITOR,3));for(i=100;i<106;i++)CHECK(!scene_clutter_break_tick(&stream,i));
    CHECK((FLAGS(MONITOR)&2) && !(FLAGS(BROKEN_MONITOR)&2));
    CHECK(!campaign_clutter_bodies_close() && campaign_registry.count==RF_OBJECT_CAPACITY);scene_prop_remains_close();
    printf("SCENE_PROP_REMAINS PASS\n");return 0;
}
