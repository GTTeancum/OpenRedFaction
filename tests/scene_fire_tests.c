/* A character on fire in a synthetic room: its flames, whom it burns, and the
 * body that burns on. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"fire line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(bytes+at,&v,4);at+=4;}
enum {PEOPLE=3};
int main(void)
{
    static const float corner[8][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8}};
    static const uint32_t quads[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7}};
    static const float planes[6][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4}},stand[PEOPLE][3]={{2,1,2},{3.2f,1,2},{7,1,7}};
    static scene_stream stream;static rf_level_particle_state particles;static rf_image image;static campaign_npc_body people[PEOPLE];static campaign_model_owner models[PEOPLE];
    static rf_entity_pose poses[PEOPLE];static float matrices[PEOPLE][4][12];static uint16_t generations[4];static rf_model_bone bones[4];static rf_entity_skeleton skeleton;
    static rf_entity_seed_class cls;static rf_entity_seed seeds[PEOPLE];static rf_level_owned_entity records[PEOPLE];static rf_physics_sphere sphere;
    static const char *const names[4]={"park-lowerleg-l","park-lowerleg-r","park-spine01","park-head"};static const float bone[4][3]={{-.2f,-.7f,0},{.2f,-.7f,0},{0,.2f,0},{0,.8f,0}};
    rf_geometry g={0};rf_geometry_collision_world world={0};uint32_t i,k,room_at[1],face_at[6],frame,slot,live;rf_corpse *body;int32_t action;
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
    scene_rocket_trail_ready=1;scene_trail_type_count=2;live=particles.emitters.live;
    /* Without the bones of a person nothing catches fire (42e9c4). */
    CHECK(!scene_burning_create(people[0].registration.handle,UINT32_MAX) && !scene_burning_save_pending());
    for(i=0;i<4;i++)strcpy(bones[i].name,names[i]);
    slot=scene_burning_create(people[0].registration.handle,UINT32_MAX);CHECK(slot==1);people[0].damage.effects.burn=slot;
    for(frame=1;frame<=60;frame++){CHECK(!scene_burning_tick(&stream,frame));CHECK(!scene_burning_visual_tick(&stream,frame));}
    CHECK(people[0].damage.effects.health<88 && people[0].damage.effects.health>79);
    CHECK(particles.emitters.live==live+4 && rf_scene_burning_visual[0]==1 && rf_scene_burning_visual[1]==60 && rf_scene_burning_visual[4]==1);
    {const rf_burn_record *b=&scene_fire.fires[0].burn;const float *low=particles.slots[b->emitters[0]-1].runtime.emitter.position,*top=particles.slots[b->emitters[2]-1].runtime.emitter.position;
     CHECK(fabsf(low[0])<1e-5f && fabsf(low[1]+.7f)<1e-5f && fabsf(top[1]-.8f)<1e-5f);}
    /* Whoever stands close is hurt, four times a second; a friend does not catch fire. */
    CHECK(rf_scene_fire_spread[0]>=4 && rf_scene_fire_spread[0]<=5 && rf_scene_fire_spread[1]==rf_scene_fire_spread[0]);
    CHECK(people[1].damage.effects.health<90 && !people[1].damage.effects.burn && people[2].damage.effects.health==100 && !(people[1].damage.effects.flags_814&0x2000u));
    /* It dies: the fire stays, at full strength until the body lies still. */
    action=scene_burning_death(people[0].registration.handle);CHECK((action==5 || action==14 || action==15) && !scene_burning_save_pending() && !people[0].damage.effects.burn && scene_fire_busy(0));
    people[0].damage.effects.health=0;people[0].view.flags_810|=1u;
    campaign_live_corpses.pool.active_mask=4;body=&campaign_live_corpses.slots[2].corpse;body->update.model=1;body->deletion.handle=0x7777;memcpy(body->update.position,stand[0],12);
    for(;frame<=90;frame++)CHECK(!scene_burning_visual_tick(&stream,frame));
    CHECK(scene_fire.fires[0].stage==SCENE_FIRE_DYING && !(body->update.fade.flags_29c&0x300u));
    poses[0].playback.completion.frozen=1;CHECK(!scene_burning_visual_tick(&stream,frame));
    CHECK(scene_fire.fires[0].stage==SCENE_FIRE_BODY && (body->update.fade.flags_29c&0x200u));
    /* A body's fire has no side: it sets others alight. */
    people[1].damage.effects.health=100;for(k=frame+20;frame<k;frame++)CHECK(!scene_burning_visual_tick(&stream,frame));
    CHECK(people[1].damage.effects.burn==2 && scene_fire.fires[1].stage==SCENE_FIRE_ALIVE);scene_burning_extinguish(people[1].registration.handle);people[1].object_flags|=0x4000u;
    CHECK(!scene_fire_busy(1) && particles.emitters.live==live+4);
    for(k=frame+12*60+5;frame<k;frame++)CHECK(!scene_burning_visual_tick(&stream,frame));
    CHECK((body->update.fade.flags_29c&0x300u)==0x100u && scene_fire_busy(0) && !(particles.slots[scene_fire.fires[0].burn.emitters[1]-1].runtime.enabled&255u));
    CHECK(scene_fire.fires[0].burn.volume<.1f && particles.slots[scene_fire.fires[0].burn.emitters[3]-1].runtime.emitter.max_radius<.001f);
    for(k=frame+5*60;frame<k;frame++)CHECK(!scene_burning_visual_tick(&stream,frame));
    CHECK(!scene_fire_busy(0) && particles.emitters.live==live && rf_scene_burning_visual[2]==2);
    /* A body that is taken away takes its fire along. */
    people[0].damage.effects.health=100;people[0].view.flags_810&=~1u;CHECK(scene_burning_create(people[0].registration.handle,UINT32_MAX)==1);people[0].damage.effects.burn=1;
    CHECK(!scene_burning_visual_tick(&stream,frame) && particles.emitters.live==live+4);(void)scene_burning_death(people[0].registration.handle);
    CHECK(!scene_burning_visual_tick(&stream,frame) && scene_fire.fires[0].stage==SCENE_FIRE_BODY);campaign_live_corpses.pool.active_mask=0;
    CHECK(!scene_burning_visual_tick(&stream,frame) && !scene_fire_busy(0) && particles.emitters.live==live);
    scene_fire_close();rf_geometry_collision_world_close(&world);puts("fire PASS");return 0;
}
