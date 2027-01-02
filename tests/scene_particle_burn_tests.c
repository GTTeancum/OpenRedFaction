/* The flamethrower's stream in a synthetic room: its particles burn who they
 * touch (scene_particle_burn.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"particle burn line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(bytes+at,&v,4);at+=4;}
enum {PEOPLE=3};
static scene_stream stream;static const float muzzle[3]={.5f,1,2},along[3]={1,0,0};
static float burn(uint32_t *frame,uint32_t owner,uint32_t held,uint32_t victim)
{
    const float health=campaign_npc_bodies[victim].damage.effects.health;uint32_t until=*frame+30;rf_level_particle_tick_result out;
    for(;*frame<until;++*frame) {
        if(scene_flame_visual_tick(&stream,*frame,0,owner,muzzle,along,5,held) ||
           rf_level_particles_simulate_world(&stream.particles,&stream.visibility.state,1,scene_step_seconds,scene_rocket_trail_lookup,&stream,&out,stream.collision)){fprintf(stderr,"burn %u\n",*frame);return -1;}
    }
    return health-campaign_npc_bodies[victim].damage.effects.health;
}
int main(void)
{
    static const float corner[8][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8}};
    static const uint32_t quads[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7}};
    static const float planes[6][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4}},stand[PEOPLE][3]={{2,1,2},{3.2f,1,2},{7,1,7}};
    static rf_room_visibility seen;static rf_level_particle_state particles;static rf_image image;static campaign_npc_body people[PEOPLE];static campaign_model_owner models[PEOPLE];
    static rf_entity_pose poses[PEOPLE];static float matrices[PEOPLE][4][12];static uint16_t generations[4];static rf_model_bone bones[4];static rf_entity_skeleton skeleton;
    static rf_entity_seed_class cls;static rf_entity_seed seeds[PEOPLE];static rf_level_owned_entity records[PEOPLE];static rf_physics_sphere sphere;
    static const char *const names[4]={"park-lowerleg-l","park-lowerleg-r","park-spine01","park-head"};static const float bone[4][3]={{-.2f,-.7f,0},{.2f,-.7f,0},{0,.2f,0},{0,.8f,0}};
    rf_geometry g={0};rf_geometry_collision_world world={0};uint32_t i,k,room_at[1],face_at[6],frame;
    room_at[0]=at;put(100);for(i=0;i<3;i++)putf(0);putf(8);putf(4);putf(8);at=36;putf(-1);at+=2;
    g.room_links_offset=at;g.vertices=8;g.vertices_offset=at;for(i=0;i<8;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<6;i++) {
        face_at[i]=at;for(k=0;k<4;k++)putf(planes[i][k]);put(0);put(UINT32_MAX);put(i);for(k=0;k<5;k++)put(0);put(0);put(4);
        for(k=0;k<4;k++){put(quads[i][k]);putf(0);putf(0);}
    }
    g.data=bytes;g.bytes=at;g.rooms=1;g.room_offsets=room_at;g.faces=6;g.face_offsets=face_at;g.corners=24;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));stream.geometry=&g;stream.collision=&world;rf_tick_frames=1;
    rf_object_registry_init(&campaign_registry);skeleton.bones=bones;skeleton.count=4;campaign_skeletons.items=&skeleton;campaign_skeletons.count=1;
    campaign_npc_bodies=people;campaign_npc_body_count=campaign_model_owner_count=PEOPLE;campaign_model_owners=models;
    for(i=0;i<11;i++)cls.damage_factors[i]=1;
    campaign_seeds.classes=&cls;campaign_seeds.class_count=1;campaign_seeds.items=seeds;campaign_seeds.records.items=records;campaign_seeds.records.count=PEOPLE;
    for(i=0;i<PEOPLE;i++) {
        campaign_npc_body *p=people+i;records[i].record.uid=10+(int32_t)i;
        p->view.linked_handle=-1;CHECK(!rf_entity_view_register(&campaign_registry,&campaign_entities,&p->view,&p->registration));
        p->damage.effects.handle=p->registration.handle;p->damage.effects.class_health=p->damage.effects.health=100;p->damage.effects.affiliation=1;p->damage.effects.voice=UINT32_MAX;
        p->damage.responsible_handle=p->damage.burn_source=UINT32_MAX;p->death.action_824=-1;p->view.weapons[0]=-1;
        memcpy(p->body.state.position,stand[i],12);p->body.allocated_bytes=1;p->body.spheres.items=&sphere;p->body.spheres.count=1;
        memcpy(models[i].position,stand[i],12);models[i].basis[0]=models[i].basis[4]=models[i].basis[8]=1;
        for(k=0;k<4;k++){matrices[i][k][0]=matrices[i][k][4]=matrices[i][k][8]=1;memcpy(matrices[i][k]+9,bone[k],12);}
        poses[i].bone_count=4;poses[i].matrices=matrices[i];poses[i].generations=generations;models[i].pose=poses+i;
        models[i].registration.loaded=1;models[i].registration.next=models[i].registration.previous=&models[i].registration;models[i].registration.active=&poses[i].playback.completion.active;
    }
    stream.particles.state=&particles;rf_particle_pool_init(&particles.particles,particles.records,particles.lists,133);
    CHECK(!rf_emitter_pool_init(&particles.emitters,particles.slots,&particles.particles));
    for(i=0;i<2;i++) {
        rf_particle_emitter_template *t=scene_trail_templates+i;
        t->flags=0x12;t->direction[1]=1;t->min_velocity=t->max_velocity=1;t->min_spawn_delay=t->max_spawn_delay=.1f;t->min_life=t->max_life=.5f;t->min_radius=t->max_radius=.1f;t->frame_count=1;memset(&t->color,200,4);
        scene_carried.fire[i]=(uint8_t)(i+1);scene_trail_images[i].count=1;scene_trail_images[i].images=&image;
    }
    {static int32_t quiet[1][2]={{-1,-1}};campaign_pain_groups=quiet;}
    for(i=0;i<2;i++) {
        scene_trail_templates[i].min_velocity=scene_trail_templates[i].max_velocity=9;scene_trail_templates[i].direction[1]=0;scene_trail_templates[i].direction[0]=1;
        scene_trail_templates[i].flags=0x52;scene_trail_templates[i].direction_random=1;scene_trail_templates[i].min_spawn_delay=scene_trail_templates[i].max_spawn_delay=.02f;scene_trail_templates[i].secondary=1u|8u|4u<<12;scene_flame_stream_type[i]=i;
    }
    for(i=0;i<PEOPLE;i++){people[i].collision_material=3;people[i].body.state.bounds.radius=.5f;people[i].body.state.orientation[0]=people[i].body.state.orientation[4]=people[i].body.state.orientation[8]=1;}
    for(i=0;i<4;i++)strcpy(bones[i].name,names[i]);
    scene_rocket_trail_ready=1;scene_trail_type_count=2;stream.visibility.state.rooms=&seen;stream.visibility.state.count=1;seen.visible=1;combat_frame=0;
    stream.particles.burn=scene_particle_burn;stream.particles.burn_context=&stream;campaign_player_object.handle=12345;campaign_shield_id=-1;scene_npc_shields.weapon=-1;
    CHECK(scene_flame_stream_ready());frame=1;
    /* The first in the way is burned and catches fire, and keeps it off who stands behind; nor does it reach who stands aside. */
    {const float hurt=burn(&frame,12345,1,0);CHECK(hurt>10 && people[2].damage.effects.health==100);CHECK(people[0].damage.effects.burn && rf_scene_particle_burn[2]>10 && rf_scene_particle_burn[5]==12345);}
    /* It isn't its own shooter's harm; metal doesn't burn, nor who is in a room that isn't drawn. */
    CHECK(burn(&frame,0,0,0)>=0);for(i=0;i<PEOPLE;i++)people[i].damage.effects.health=100; /* off: the last particles fly out */
    CHECK(burn(&frame,people[0].registration.handle,1,0)==0 && people[1].damage.effects.health<100 && rf_scene_particle_burn[5]==people[0].registration.handle);
    CHECK(burn(&frame,0,0,0)==0);people[0].collision_material=2;CHECK(burn(&frame,12345,1,0)==0);people[0].collision_material=3;CHECK(burn(&frame,0,0,0)>=0);
    seen.visible=0;CHECK(burn(&frame,12345,1,0)==0);CHECK(burn(&frame,0,0,0)==0);seen.visible=1;
    /* A nano shield wears down wherever it stands, and its owner isn't hurt. */
    cls.physics.flags=0x2000000u;for(i=0;i<PEOPLE;i++)people[i].damage.effects.armor=500;
    CHECK(burn(&frame,12345,1,2)==0 && people[2].damage.effects.armor<500 && people[2].damage.effects.armor==people[0].damage.effects.armor && rf_scene_particle_burn[3]>10);
    /* A drop falls into the water with a splash, once; wind carries it (495700). */
    {rf_particle_spawn drop={0};static rf_liquid_room pool[1]={{0,1,1}};static rf_physics_force_region wind;rf_level_particle_tick_result out;uint32_t id;const uint32_t before=rf_scene_vclips[0];rf_particle *p;
     scene_particle_surroundings(&stream);cls.physics.flags=0;stream.liquid_rooms=pool;stream.swim_room_count=1;for(i=0;i<PEOPLE;i++)people[i].object_flags=2;
     drop.position[0]=drop.position[2]=6;drop.position[1]=1.2f;drop.velocity[1]=-6;drop.life=5;drop.radius=.05f;drop.flags=0xf0000410u;(void)before;
     wind.shape=1;wind.radius_squared=1e6f;wind.matrix[6]=1;wind.strength=3;wind.active=1;stream.particles.regions=&wind;stream.particles.region_count=1;
     CHECK(!rf_particle_pool_create(&particles.particles,0,&drop,UINT32_MAX,1,0,&particles.random,&id));p=particles.records+id;
     for(i=0;i<3;i++)CHECK(!rf_level_particles_simulate_world(&stream.particles,&stream.visibility.state,1,scene_step_seconds,scene_rocket_trail_lookup,&stream,&out,stream.collision));
     CHECK(!(p->flags&0x400u) && p->position[1]>=.99f && p->position[1]<1.05f && p->velocity[0]>.14f && p->velocity[0]<.16f);}
    puts("SCENE_PARTICLE_BURN PASS");return 0;
}
