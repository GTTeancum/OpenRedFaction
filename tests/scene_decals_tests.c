/* Marks in a small synthetic room: bullet marks on a wall and in a corner,
 * their limits and removal, a pane that breaks, an authored mark with its
 * light, tiling and drawing, a crater burn on a wall that is cut away, and
 * the blood that spreads under a body, and the shadow under it. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"decals line%d: %s\n",__LINE__,#x);return 1;}}while(0)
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
static uint32_t drawn,glow,over;static float low_u,high_u;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i;(void)context;if(!image->rgba || count<3 || count>12)return RF_RANGE;
    if(mode==RF_PARTICLE_GLOW_MODE)++glow;else if(mode==RF_PARTICLE_NORMAL_MODE)++drawn;else return RF_FORMAT;
    for(i=0;i<count;i++){low_u=fminf(low_u,v[i].uv[0]);high_u=fmaxf(high_u,v[i].uv[0]);
        if(!over && !(v[i].uv[0]>=-1e-3f && v[i].uv[0]<=1.001f && v[i].uv[1]>=-1e-3f && v[i].uv[1]<=1.001f))return RF_RANGE;}
    return RF_OK;
}
static unsigned char section[1024];static uint32_t used;
static void word(uint32_t v){memcpy(section+used,&v,4);used+=4;}
static void real(float v){memcpy(section+used,&v,4);used+=4;}
static void text(const char *s){uint16_t n=(uint16_t)strlen(s);memcpy(section+used,&n,2);memcpy(section+used+2,s,n);used+=2u+n;}
static void authored(uint32_t uid,const float p[3],const float right[3],const float up[3],const float in[3],float w,float h,uint32_t lit,uint32_t tile,float tiling)
{
    uint32_t i;word(uid);text("Decal");for(i=0;i<3;i++)real(p[i]);
    for(i=0;i<3;i++)real(in[i]);for(i=0;i<3;i++)real(right[i]);for(i=0;i<3;i++)real(up[i]);
    text("");section[used++]=0;real(w);real(h);real(.5f);text("sign.tga");word(200);section[used++]=(unsigned char)lit;word(tile);real(tiling);
}
int main(void)
{
    static const float lo[3]={0,0,0},hi[3]={8,4,8},plo[3]={2,0,4},phi[3]={6,4,4},qlo[3]={2,1,6},qhi[3]={6,1,7};
    static const float corner[16][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8},
        {2,0,4},{6,0,4},{6,4,4},{2,4,4},{2,1,6},{6,1,6},{6,1,7},{2,1,7}};
    static const uint32_t quads[10][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7},{8,9,10,11},{11,10,9,8},{12,13,14,15},{15,14,13,12}};
    static const float planes[10][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4},{0,0,1,-4},{0,0,-1,4},{0,1,0,-1},{0,-1,0,1}};
    static scene_stream stream;static rf_level level;rf_geometry g={0};rf_geometry_collision_world world={0};uint32_t i,k,slot;
    static unsigned char pixels[3][64*4];const scene_decal *d;rf_level_decal_reader reader;static rf_level_decal record;
    room(0,lo,hi,0,-1);room(1,plo,phi,1,10);room(2,qlo,qhi,1,5);
    g.room_link_records=1;g.room_links_offset=at;put(0);put(2);put(1);put(2);
    g.vertices=16;g.vertices_offset=at;for(i=0;i<16;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<10;i++)face(i,i<6?0:i<8?1:2,quads[i],planes[i],planes[i][3]);
    g.data=level_bytes;g.bytes=at;g.rooms=3;g.room_offsets=room_offsets;g.faces=10;g.face_offsets=face_offsets;g.corners=40;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));stream.geometry=&g;stream.collision=&world;
    /* The record's fields and order (463210). */
    {static const float p[3]={4,2,.1f},x[3]={-1,0,0},y[3]={0,1,0},z[3]={0,0,-1},far_away[3]={90,90,90};
     word(3);authored(7,p,x,y,z,2,1,0,0,1);authored(8,p,x,y,z,1,.5f,1,1,2);authored(9,far_away,x,y,z,1,1,0,2,1);}
    level.version=180;level.section_count=1;level.sections[0].type=0x1000;level.sections[0].size=used;
    level.archive=(rf_vpp *)&level;level.overrides[0].type=0x1000;level.overrides[0].data=section;level.overrides[0].size=used;
    CHECK(!rf_level_decals_begin(&level,&reader) && reader.count==3 && !rf_level_decal_next(&reader,&record));
    CHECK(record.uid==7 && !strcmp(record.bitmap,"sign.tga") && record.alpha==200 && record.flags==0xb && record.extent[0]==2 && record.extent[1]==1);
    CHECK(record.basis[0]==-1 && record.basis[4]==1 && record.basis[8]==-1 && record.tiling==1);
    CHECK(!rf_level_decal_next(&reader,&record) && record.flags==0x6b && record.tiling==2 && !rf_level_decal_next(&reader,&record) && record.flags==0x8b);
    CHECK(rf_level_decal_next(&reader,&record)==RF_NOT_FOUND);
    /* weapons.tbl lines */
    scene_decal_weapons_reset();
    CHECK(scene_decal_weapon_line(3,"$Scorch Bitmap: \"hole.tga\"","\"hole.tga\"") && scene_decal_weapon_line(3,"$Scorch Size: <.2, 0.3, .25>","<.2, 0.3, .25>"));
    CHECK(!strcmp(scene_decal_weapons[3].bitmap[0],"hole.tga") && scene_decal_weapons[3].size[0][1]>.299f && scene_decal_weapons[3].size[0][2]==.25f);
    CHECK(!scene_decal_weapon_line(3,"$Damage: 4","4") && scene_decal_weapon_line(3,"$Glass Decal Size: <.4, .4, .4>","<.4, .4, .4>"));
    CHECK(!scene_decals_open(&stream,&g,&level,NULL,0) && scene_decals && !scene_decals->count); /* no pictures, no marks */
    scene_decals->images=calloc(8,sizeof(rf_image));scene_decals->names=calloc(8,64);scene_decals->image_count=3;
    for(i=0;i<3;i++){for(k=0;k<64;k++){uint32_t x=k%8,y=k/8;pixels[i][k*4+3]=x && y && x<7 && y<7?255:0;}
        scene_decals->images[i]=(rf_image){8,8,256,0,malloc(256),0,0,0};memcpy(scene_decals->images[i].rgba,pixels[i],256);}
    scene_decal_weapons[3].image[0]=1;scene_decal_weapons[3].image[2]=2;scene_decal_crater_image=3;
    /* One bullet on the middle of a wall: one square piece, .001 off, facing in. */
    {const float shot[3]={0,0,-3},point[3]={4,2,0},normal[3]={0,0,1};
     scene_decal_weapon_mark(&stream,3,shot,point,normal,SCENE_DECAL_WORLD,0);
     CHECK(scene_decals->count==1 && rf_scene_decals[2]==1);d=scene_decals->slots+scene_decals->order[0];
     CHECK(d->polygon_count==1 && d->polygons[0].face==0 && d->polygons[0].count==4 && d->rooms[0]==0 && d->shape.basis[8]<-.999f);
     for(i=0;i<4;i++)CHECK(d->vertices[i].position[2]==0 && fabsf(d->vertices[i].position[0]-4)<.2f);
     CHECK(rf_scene_decals[7]==0);}
    /* In the corner of two walls and the floor it wraps onto all three. */
    {const float shot[3]={-1,-1,-1},point[3]={.05f,.05f,0},normal[3]={0,0,1};
     scene_decal_weapon_mark(&stream,3,shot,point,normal,SCENE_DECAL_WORLD,0);
     d=scene_decals->slots+scene_decals->order[1];CHECK(d->used && d->polygon_count==3);}
    /* 16 weapon marks at most; from the fourteenth on the oldest fades, for a second. */
    for(i=0;i<30;i++){const float shot[3]={0,0,-1},point[3]={1+.2f*(float)i,1,0},normal[3]={0,0,1};scene_decal_weapon_mark(&stream,3,shot,point,normal,SCENE_DECAL_WORLD,0);}
    CHECK(scene_decals->count==16);for(k=i=0;i<16;i++)k+=(scene_decals->slots[scene_decals->order[i]].shape.flags&RF_DECAL_FADING)!=0;
    CHECK(k>=1);for(i=0;i<70;i++)CHECK(!scene_decals_tick(&stream));
    CHECK(scene_decals->count==16-k && !(scene_decals->slots[scene_decals->order[0]].shape.flags&RF_DECAL_FADING));
    /* A mark on a pane goes when the pane breaks. */
    CHECK(!scene_glass_open(&stream,&g,&world,NULL,0));scene_decals_clear();CHECK(!scene_decals->count);
    {const float shot[3]={0,0,5},point[3]={4,2,4},normal[3]={0,0,-1};
     scene_decal_glass(&stream,3,shot,point,normal,0x10);CHECK(scene_decals->count==2 && scene_decals->slots[scene_decals->order[0]].polygons[0].face==7 && scene_decals->slots[scene_decals->order[1]].polygons[0].face==6);
     scene_glass_set(&stream,0,1);CHECK(!scene_decals_tick(&stream) && !scene_decals->count);scene_glass_set(&stream,0,0);}
    scene_glass_close(&stream);
    /* Authored marks: whole, lit, over the lightmap's doubling, and tiled. */
    {rf_decal shape={{4,2,.1f},{-1,0,0,0,1,0,0,0,-1},{2,1,.5f},1,0xb,{{0}},{0},{0}};rf_visibility_camera_parameters camera={{640,480,0,0,1,1,1000,1},{4,2,3},{-1,0,0,0,1,0,0,0,-1},.1f,1,1,1,0};
     CHECK(!scene_decal_create(&stream,&shape,0,200,SCENE_DECAL_WORLD,0,&slot) && slot<SCENE_DECALS);d=scene_decals->slots+slot;
     CHECK(d->polygon_count>=2 && scene_decals->authored==1);
     for(i=0;i<d->vertex_count;i++)CHECK(fabsf(d->vertices[i].position[0]-4)<1.001f && fabsf(d->vertices[i].position[1]-2)<.501f);
     CHECK(!rf_visibility_camera_setup(&camera,&stream.particle_camera));
     drawn=glow=0;low_u=9;high_u=-9;CHECK(!scene_decals_draw(&stream,0,1,sink,NULL) && drawn && glow==drawn && low_u<.01f && high_u>.99f); /* white light: both passes */
     drawn=0;CHECK(!scene_decals_draw(&stream,0,1,sink,NULL) && !drawn && !scene_decals_draw(&stream,1,2,sink,NULL) && !drawn);
     for(i=0;i<d->vertex_count;i++)d->colors[i]=0xff404040u;
     drawn=glow=0;CHECK(!scene_decals_draw(&stream,0,3,sink,NULL) && drawn && !glow);
     camera.origin[2]=-3;CHECK(!rf_visibility_camera_setup(&camera,&stream.particle_camera));drawn=0;CHECK(!scene_decals_draw(&stream,0,4,sink,NULL) && !drawn); /* from behind */
     scene_decal_remove(slot);shape.flags=0x6b;shape.tiling=2;shape.extent[0]=1;shape.extent[1]=.5f;
     CHECK(!scene_decal_create(&stream,&shape,0,200,SCENE_DECAL_WORLD,0,&slot) && slot<SCENE_DECALS);d=scene_decals->slots+slot;
     CHECK(d->polygon_count>=32); /* .25 units a picture along the whole 8 unit wall */
     camera.origin[2]=3;CHECK(!rf_visibility_camera_setup(&camera,&stream.particle_camera));CHECK(!scene_decals_draw(&stream,0,5,sink,NULL));
     for(i=0;i<40;i++){const float shot[3]={0,0,-1},point[3]={1+.1f*(float)i,1,0},normal[3]={0,0,1};scene_decal_weapon_mark(&stream,3,shot,point,normal,SCENE_DECAL_WORLD,0);}
     CHECK(scene_decals->slots[slot].used && scene_decals->authored==1);scene_decals_clear();CHECK(scene_decals->count==1);}
    /* Crater: laid first, then kept on what is left of its faces, dropped with a refused cut. */
    {const float point[3]={4,2,0},normal[3]={0,0,1};uint32_t burn=scene_decal_crater(&stream,point,normal,1);
     CHECK(burn<SCENE_DECALS && scene_decals->slots[burn].shape.extent[0]==2.5f && rf_scene_decals[3]==1);
     scene_decal_crater_end(burn,.55f);CHECK(!scene_decals_tick(&stream) && rf_scene_decals[4]);
     CHECK(scene_decals->slots[burn].used && scene_decals->slots[burn].polygon_count==1 && fabsf(scene_decals->slots[burn].vertices[0].position[0]-4)<=.8001f*1.5f);
     world.rooms[0].tree.faces[0].filter.face_flags|=0x2000u;for(i=0;i<world.rooms[0].tree.face_count;i++)if(world.rooms[0].tree.source_indices[i]==0)world.rooms[0].tree.faces[i].filter.face_flags|=0x2000u;
     scene_decals->slots[burn].signature^=1u;CHECK(!scene_decals_tick(&stream) && !scene_decals->slots[burn].used);
     burn=scene_decal_crater(&stream,(const float[3]){0,2,4},(const float[3]){1,0,0},1);CHECK(burn<SCENE_DECALS);scene_decal_crater_end(burn,0);CHECK(!scene_decals->slots[burn].used && rf_scene_decals[3]==1);}
    /* Blood under a body killed by the chest: grows from the spine onto the floor, and a crater takes it. */
    {static campaign_model_owner owner[1];static rf_entity_pose pose;static rf_entity_skeleton skeleton;static rf_entity_render_model model;
     static campaign_npc_body body[1];float bone[1][12]={{1,0,0,0,1,0,0,0,1,0,.5f,0}};const float at[3]={3.5f,.2f,3},upright[9]={1,0,0,0,1,0,0,0,1};
     rf_visibility_camera_parameters camera={{640,480,0,0,1,1,1000,1},{3,3,3},{1,0,0,0,0,1,0,-1,0},.1f,1,1,1,0};
     skeleton.count=1;skeleton.bones=calloc(1,sizeof(*skeleton.bones));strcpy(skeleton.bones[0].name,"spine");
     campaign_skeletons.items=&skeleton;campaign_skeletons.count=1;campaign_render_models.items=&model;campaign_render_models.count=1;
     pose.matrices=bone;pose.bone_count=1;owner[0].pose=&pose;owner[0].registration.loaded=1;owner[0].registration.active=&pose.playback.completion.active;
     owner[0].registration.next=owner[0].registration.previous=&owner[0].registration;campaign_model_owners=owner;campaign_model_owner_count=1;
     scene_actor_collision_owner=&stream;scene_blood_open(NULL,0);CHECK(!scene_blood_image);scene_blood_image=1;
     campaign_npc_bodies=body;campaign_npc_body_count=1;body[0].collision_material=3;body[0].damage.effects.health=5;
     scene_blood_hit(0,1,1);CHECK(!body[0].view.flags_810);body[0].damage.effects.health=0;
     scene_blood_hit(0,3,1);scene_blood_hit(0,1,0);CHECK(!body[0].view.flags_810);
     scene_blood_hit(0,2,1);CHECK(body[0].view.flags_810==0x10000000u);
     scene_blood_corpse(1,at,upright,0);CHECK(!scene_blood_pools.active);
     scene_blood_corpse(1,at,upright,body[0].view.flags_810);
     CHECK(scene_blood_pools.active && !rf_scene_blood_pools[4] && rf_scene_blood_pools[1]==1 && scene_blood_pools.active->descriptor==1);
     CHECK(fabsf(scene_blood_pools.active->position[0]-3.5f)<1e-4f && fabsf(scene_blood_pools.active->position[1]-.01f)<1e-4f);
     CHECK(!rf_visibility_camera_setup(&camera,&stream.particle_camera));drawn=0;
     for(i=0;i<240;i++)scene_blood_tick();
     CHECK(!scene_blood_draw(&stream,0,sink,NULL) && drawn==1 && fabsf(scene_blood_pools.active->extent-.5f*sinf(3.14159265f*.25f))<1e-3f);
     for(i=0;i<300;i++)scene_blood_tick();
     CHECK(!scene_blood_draw(&stream,0,sink,NULL) && drawn==2 && scene_blood_pools.active->extent==.5f && !scene_blood_draw(&stream,1,sink,NULL) && drawn==2);
     for(i=0;i<11;i++)scene_blood_corpse(1,at,upright,0x10000000u);
     for(k=1,i=0;i<8 && scene_blood_pools.active->next;i++){const rf_corpse_surface_effect *e=scene_blood_pools.active;for(k=1;e->next!=scene_blood_pools.active;k++)e=e->next;}
     CHECK(k==8);scene_blood_carve((const float[3]){3,0,6},1);CHECK(scene_blood_pools.active);
     scene_blood_carve((const float[3]){3,0,4},1);CHECK(!scene_blood_pools.active && scene_blood_pools.free && rf_scene_blood_pools[3]==8);
     /* The shadow under the same body: on the floor around its root bone, for humans, near the eye, where it can be seen. */
     {static rf_entity_seed_class cls[1];static rf_entity_seed item[1];static uint32_t order[1];rf_entity_view view={0};
      float low=9,high=-9;
      campaign_seeds.classes=cls;campaign_seeds.class_count=1;campaign_seeds.items=item;campaign_seeds.records.count=1;
      skeleton.bones[0].parent=-1;memcpy(owner[0].basis,upright,36);owner[0].position[0]=3.5f;owner[0].position[1]=.9f;owner[0].position[2]=3;
      body[0].registration.view=&view;body[0].model_radius_78=.8f;stream.visibility.state.order=order;stream.visibility.state.visible_count=1;
      scene_shadows_open(NULL,0);CHECK(!scene_shadows.image);scene_shadows.image=1;drawn=0;over=1; /* its edge may pass the picture's, which is clear there */
      CHECK(!scene_shadows_draw(&stream,sink,NULL) && !drawn);cls[0].physics.flags=0x20000u;low_u=9;high_u=-9;
      CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2 && rf_scene_shadows[0]==1 && rf_scene_shadows[1]==1);
      low=low_u;high=high_u;CHECK(low<0 && low>-.4f && high>1 && high<1.4f);
      body[0].object_flags=2;CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2);body[0].object_flags=0;
      owner[0].room=1;CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2);owner[0].room=0;
      owner[0].position[1]=2.9f;CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2 && rf_scene_shadows[0]==2);owner[0].position[1]=.9f; /* too high above the floor */
      stream.particle_camera.projection.origin[0]=-10;CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2 && rf_scene_shadows[0]==2);
      stream.particle_camera.projection.origin[0]=3;
      /* Its body keeps the place where death found it. */
      owner[0].owned=(rf_entity_owned_pose *)&pose;campaign_live_corpses.pool.active_mask=1;campaign_live_corpses.slots[0].corpse.update.model=1;
      CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==2);campaign_live_corpses.slots[0].corpse.update.fade.flags_29c=0x80u;
      owner[0].position[0]=6;CHECK(!scene_shadows_draw(&stream,sink,NULL) && drawn==4 && scene_shadows.bodies[0].position[0]==3.5f);
      campaign_live_corpses.pool.active_mask=0;campaign_seeds.classes=NULL;campaign_seeds.class_count=0;campaign_seeds.items=NULL;campaign_seeds.records.count=0;}
     campaign_model_owners=NULL;campaign_model_owner_count=0;campaign_npc_bodies=NULL;campaign_npc_body_count=0;}
    /* A clock on the wall, three hands; not in an unseen room, nor when hidden. */
    {static rf_clutter_base_owner clock;static rf_clutter_class cls[2];rf_clutter_base_owner *bodies[1]={&clock};static rf_level_clutter entry[1];
     rf_visibility_camera_parameters camera={{640,480,0,0,1,1,1000,1},{3,2,3},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};CHECK(!rf_visibility_camera_setup(&camera,&stream.particle_camera));
     cls[0].flags=0x100u;clock.state.definition=cls+1;clock.state.position[0]=3;clock.state.position[1]=2;clock.state.position[2]=6;
     clock.matrix[0]=-1;clock.matrix[4]=1;clock.matrix[8]=-1;clock.attachment.radius=.5f;clock.state.first_word=1;
     campaign_clutter_records.count=1;campaign_clutter_records.items=entry;campaign_clutter_bodies=bodies;campaign_blackout_now=75000;
     scene_clocks_open(NULL,0);CHECK(!rf_scene_clocks[0]);clock.state.definition=cls;scene_clocks_open(NULL,0);CHECK(rf_scene_clocks[0]==1);
     drawn=0;over=0;CHECK(!scene_clocks_draw(&stream,sink,NULL) && !drawn); /* no pictures here */
     for(i=0;i<3;i++)scene_clock_images[i]=1;CHECK(!scene_clocks_draw(&stream,sink,NULL) && drawn==3 && rf_scene_clocks[1]==3);
     clock.state.flags=0x4000u;CHECK(!scene_clocks_draw(&stream,sink,NULL) && drawn==3);clock.state.flags=0;
     clock.state.position[2]=-6;CHECK(!scene_clocks_draw(&stream,sink,NULL) && drawn==3);
     campaign_clutter_records.count=0;campaign_clutter_records.items=NULL;campaign_clutter_bodies=NULL;rf_scene_clocks[0]=0;}
    CHECK(!rf_scene_decals[7]);scene_decals_close();CHECK(!scene_decals);rf_geometry_collision_world_close(&world);
    puts("PASS decals: records, placement, wrapping, limits, glass, authored light and tiling, crater burns, blood, shadows, clocks");return 0;
}
