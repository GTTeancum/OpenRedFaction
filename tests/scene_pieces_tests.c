/* Thrown pieces in a synthetic room: the tables' names, casings that fall
 * through the floor, clips and wreckage that bounce, fade and end. */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"pieces line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static unsigned char level_bytes[1024];static uint32_t at;
static void put(uint32_t v){memcpy(level_bytes+at,&v,4);at+=4;}
static void putf(float v){memcpy(level_bytes+at,&v,4);at+=4;}
static const char weapons[]="#Primary Weapons\n$Name: \"Rifle\"\n$Shells Ejected:\n  +V3D: \"case.v3d\" // brass\n  +Base Dir: <0.6, 0.8, -0.0>\n  +Eject Velocity: 2.5\n"
    "  +Custom Sound Set: \"Clatter\"\n  +Primary Pause Time Before Eject: 0.25\n$Clips Ejected:\n  +V3D: \"clip.v3d\"\n  +Drop Pause Time: 0.6\n  +Custom Sound Set: \"clatter\"\n$Damage: 5\n$Name: \"Stick\"\n$Damage: 9\n#End\n";
static const char entities[]="$Name: \"Guard\"\n$Debris Filename: \"\"\n$Helmet V3D Filename: \"clip.v3d\"\n$Name: \"Robot\"\n$Debris Filename: \"wreck.v3d\"\n";
static const char materials[]="#Material Hit Sounds\n\"Default\" \"Rock\" \"Metal\" \"Flesh\" \"Water\" \"Lava\" \"Solid\" \"Sand\" \"Ice\" \"Glass\"\n"
    "\"Default\" 0 0 0 0 0 0 0 0 0 0\n\"Rock\" 0 1 2 0 0 0 0 0 0 0\n\"Metal\" 0 1 3 0 0 0 0 0 0 0\n\"Flesh\" 0 0 0 0 0 0 0 0 0 0\n\"Water\" 0 0 0 0 0 0 0 0 0 0\n"
    "\"Lava\" 0 0 0 0 0 0 0 0 0 0\n\"Solid\" 0 0 0 0 0 0 0 0 0 0\n\"Sand\" 0 0 0 0 0 0 0 0 0 0\n\"Ice\" 0 0 0 0 0 0 0 0 0 0\n\"Glass\" 0 0 0 0 0 0 0 0 0 0\n";
static const char foley[]="#Entity Sounds\n#End\n#Custom Sound Sets\n$name: \"Clatter\"\n+sound: \"all\" 2 \"a.wav\" 5 .5 \"b.wav\" 6 1\n$name: \"Mixed\"\n+sound: \"Rock\" 1 \"a.wav\" 5 1\n+sound: \"Metal\" 1 \"b.wav\" 5 1\n#End\n";
static int vpp(const char *path,const char *const *names,const void *const *data,const uint32_t *bytes,uint32_t count)
{
    static unsigned char block[2048];FILE *f=fopen(path,"wb");uint32_t head[4]={0x51890ace,1,count,0},i,total=4096;if(!f)return 1;
    for(i=0;i<count;i++)total+=(bytes[i]+2047)/2048*2048;
    head[3]=total;memcpy(block,head,16);fwrite(block,2048,1,f);memset(block,0,2048);
    for(i=0;i<count;i++){strcpy((char *)block+i*64,names[i]);memcpy(block+i*64+60,bytes+i,4);}
    fwrite(block,2048,1,f);
    for(i=0;i<count;i++){uint32_t n;for(n=0;n<bytes[i];n+=2048){memset(block,0,2048);memcpy(block,(const char *)data[i]+n,bytes[i]-n<2048?bytes[i]-n:2048);fwrite(block,2048,1,f);}}
    return fclose(f);
}
int main(void)
{
    static const char *const table_names[3]={"weapons.tbl","entity.tbl","materials.tbl"},*const wavs[6]={"a.wav","b.wav","Rock_hit_Metal1.wav","Rock_hit_Metal2.wav","Metal_hit_Rock3.wav","Metal_hit_Metal1.wav"};
    const void *table_data[3]={weapons,entities,materials},*wav_data[6]={"x","x","x","x","x","x"};uint32_t table_bytes[3]={sizeof(weapons)-1,sizeof(entities)-1,sizeof(materials)-1},wav_bytes[6]={1,1,1,1,1,1};
    static scene_stream stream;static rf_surface_materials palette;static scene_driller_resources models[3];static rf_model_part_metadata parts[3][3];
    static rf_entity_seed_class classes[2];static rf_entity_seed seeds[2];static rf_level_owned_entity records[2];
    static const float corner[8][3]={{0,0,0},{8,0,0},{8,4,0},{0,4,0},{0,0,8},{8,0,8},{8,4,8},{0,4,8}};
    static const uint32_t quads[6][4]={{0,1,2,3},{5,4,7,6},{4,0,3,7},{1,5,6,2},{4,5,1,0},{3,2,6,7}};
    static const float planes[6][4]={{0,0,1,0},{0,0,-1,8},{1,0,0,0},{-1,0,0,8},{0,1,0,0},{0,-1,0,4}};
    static const float port[3]={4,3,4},still[3]={0,0,0},eye[9]={1,0,0,0,1,0,0,0,1},dir[3]={1,0,0};
    rf_vpp tables={0},audio={0};campaign_foley_registration seen={0};rf_geometry g={0};rf_geometry_collision_world world={0};rf_piece_spawn spawn;uint32_t i,k,room_at[1],face_at[6],lowest=0;float low;
    CHECK(!vpp("pieces_tables.vpp",table_names,table_data,table_bytes,3) && !vpp("pieces_audio.vpp",wavs,wav_data,wav_bytes,6));
    CHECK(!rf_vpp_open(&tables,"pieces_tables.vpp") && !rf_vpp_open(&audio,"pieces_audio.vpp") && !rf_audio_bank_open(&audio,64,65536,&campaign_audio_bank));
    /* Sounds: the count tables name files both ways round; missing files drop out. */
    scene_piece_audio_open(&tables,foley,sizeof(foley)-1);(void)seen;
    CHECK(scene_piece_audio.hit_count==4 && scene_piece_audio.count[1][2]==3 && scene_piece_audio.count[2][2]==1 && !scene_piece_audio.count[1][1] && rf_scene_piece_audio[5]==3);
    CHECK(!strcmp(campaign_audio_bank.samples[scene_piece_audio.hits[scene_piece_audio.first[1][2]+2]].name,"Metal_hit_Rock3.wav"));
    CHECK(campaign_audio_bank.samples[scene_piece_audio.hits[scene_piece_audio.first[1][2]+1]].parameters.near_distance==10);
    CHECK(scene_piece_audio.set_count==2 && scene_piece_audio.sets[0].all && scene_piece_audio.sets[0].count[0]==2 && scene_piece_audio.sets[1].count[1]==1 && scene_piece_audio.sets[1].count[2]==1);
    CHECK(scene_piece_set_find("CLATTER")==0 && scene_piece_set_find("none")==-1);
    /* Tables: names already loaded are found again without a model archive. */
    palette.count=10;for(i=0;i<10;i++){palette.materials[i].index=i;palette.materials[i].elasticity=.5f;palette.materials[i].friction=.4f;palette.materials[i].density=.5f;}
    campaign_surface_palette=&palette;
    for(i=0;i<3;i++) {
        models[i].render.parts=parts[i];models[i].render.part_count=i==2?3:1;
        for(k=0;k<models[i].render.part_count;k++){parts[i][k].radius=i==2?.5f:.05f;parts[i][k].offset[0]=i==2?(float)k-1:0;}
        strcpy(scene_pieces.models[i].name,i==2?"wreck.v3d":i?"clip.v3d":"case.v3d");scene_pieces.models[i].resource=models+i;scene_pieces.models[i].merged=1;
    }
    scene_pieces.model_count=3;campaign_weapon_supply.names.count=2;strcpy(campaign_weapon_supply.names.names[0],"Rifle");strcpy(campaign_weapon_supply.names.names[1],"Stick");
    campaign_seeds.classes=classes;campaign_seeds.class_count=2;campaign_seeds.items=seeds;campaign_seeds.records.items=records;campaign_seeds.records.count=2;
    classes[1].record_index=1;seeds[1].class_index=1;strcpy(records[0].record.class_name,"Guard");strcpy(records[1].record.class_name,"Robot");
    for(i=0;i<64;i++)scene_pieces.weapons[i].shell=scene_pieces.weapons[i].clip=scene_pieces.weapons[i].shell_set=scene_pieces.weapons[i].clip_set=-1;
    for(i=0;i<SCENE_PIECE_TABLE;i++)scene_pieces.classes[i].helmet=scene_pieces.classes[i].wreck=-1;
    CHECK(!scene_piece_table(&tables,0,NULL,NULL,0) && !scene_piece_table(&tables,1,NULL,NULL,0));
    CHECK(scene_pieces.weapons[0].shell==0 && scene_pieces.weapons[0].clip==1 && scene_pieces.weapons[0].shell_set==0 && scene_pieces.weapons[0].clip_set==0);
    CHECK(fabsf(scene_pieces.weapons[0].base[0]-.6f)<1e-6f && fabsf(scene_pieces.weapons[0].base[1]-.8f)<1e-6f && scene_pieces.weapons[0].speed==2.5f &&
        scene_pieces.weapons[0].pause==.25f && fabsf(scene_pieces.weapons[0].drop-.6f)<1e-6f && scene_pieces.weapons[1].shell==-1 && scene_pieces.weapons[1].clip==-1);
    CHECK(scene_pieces.classes[0].helmet==1 && scene_pieces.classes[0].wreck==-1 && scene_pieces.classes[1].helmet==-1 && scene_pieces.classes[1].wreck==2);
    /* A room 8 by 4 by 8. */
    room_at[0]=at;put(100);for(i=0;i<3;i++)putf(0);putf(8);putf(4);putf(8);at=36;putf(-1);at+=2;
    g.room_links_offset=at;g.vertices=8;g.vertices_offset=at;for(i=0;i<8;i++)for(k=0;k<3;k++)putf(corner[i][k]);
    for(i=0;i<6;i++) {
        face_at[i]=at;for(k=0;k<4;k++)putf(planes[i][k]);put(0);put(UINT32_MAX);put(i);for(k=0;k<5;k++)put(0);put(0);put(4);
        for(k=0;k<4;k++){put(quads[i][k]);putf(0);putf(0);}
    }
    g.data=level_bytes;g.bytes=at;g.rooms=1;g.room_offsets=room_at;g.faces=6;g.face_offsets=face_at;g.corners=24;g.textures=1;
    CHECK(!rf_geometry_collision_world_open(&g,1<<20,&world));stream.geometry=&g;stream.collision=&world;
    CHECK(!rf_physics_gravity_set(&scene_gravity,9.8f));scene_pieces.random.value=7;scene_pieces.ready=1;
    /* A casing is gone after its 1.2 s and never stopped at the floor. */
    CHECK(!rf_piece_shell(port,dir,2.5f,eye,still,1,&scene_pieces.random,&spawn));scene_piece_throw(0,0,&spawn,0,1);
    for(low=9,k=0;k<71;k++){CHECK(!scene_pieces_tick(&stream,0) && scene_pieces.pool[0].active);low=fminf(low,scene_pieces.pool[0].position[1]);}
    CHECK(low<-2 && !rf_scene_piece_audio[2] && !scene_pieces.pool[0].bounces);
    for(k=0;k<10;k++)CHECK(!scene_pieces_tick(&stream,0));CHECK(!scene_pieces.pool[0].active && !scene_pieces.pool[0].body.allocated_bytes);
    /* A clip bounces once on the floor within its second and stays above it. */
    CHECK(!rf_piece_clip(port,eye,still,&spawn));spawn.position[1]=1;scene_piece_throw(1,0,&spawn,0,0);
    for(low=9,k=0;k<55;k++){CHECK(!scene_pieces_tick(&stream,0) && scene_pieces.pool[0].active);low=fminf(low,scene_pieces.pool[0].position[1]);}
    CHECK(low>.04f && low<.08f && scene_pieces.pool[0].bounces==1 && !rf_scene_pieces[11]);scene_pieces_reset();CHECK(!scene_pieces.pool[0].active);
    /* A robot of three parts: they fly apart, rest on the floor and are all gone in ten seconds. */
    scene_piece_wreck_class(1,port,eye,2);CHECK(scene_pieces.pool[0].active && scene_pieces.pool[1].active && scene_pieces.pool[2].active && rf_scene_pieces[6]==3);
    CHECK(scene_pieces.pool[0].position[0]==3 && scene_pieces.pool[2].position[0]==5 && fabsf(scene_pieces.pool[2].body.state.velocity[0]-8)<1e-5f && scene_pieces.pool[2].radius==.375f);
    for(k=0;k<601;k++) {
        CHECK(!scene_pieces_tick(&stream,0));
        for(i=0;i<3;i++)if(scene_pieces.pool[i].active) {
            const float *q=scene_pieces.pool[i].position;CHECK(q[0]>.36f && q[0]<7.64f && q[1]>.36f && q[1]<3.64f && q[2]>.36f && q[2]<7.64f);
            lowest+=q[1]<.42f;
        }
    }
    CHECK(lowest>60 && !scene_pieces.pool[0].active && !scene_pieces.pool[1].active && !scene_pieces.pool[2].active && !rf_scene_pieces[11]);
    /* A vehicle at its end is gone, its wreckage thrown once; a class with a model to leave keeps its place. */
    {
        static scene_passive_vehicle vehicle[2];uint32_t thrown=rf_scene_pieces[6];
        for(i=0;i<2;i++){vehicle[i].uid=70+i;vehicle[i].seat_driver=UINT32_MAX;vehicle[i].seat_occupants[0]=vehicle[i].seat_occupants[1]=-1;memcpy(vehicle[i].pose.position,port,12);memcpy(vehicle[i].pose.input_matrix,eye,36);}
        records[0].record.uid=70;records[1].record.uid=71;campaign_passive_vehicles=vehicle;campaign_passive_vehicle_count=2;
        scene_vehicle_death.count=2;scene_vehicle_death.classes[0].cls=0;scene_vehicle_death.classes[0].corpse=2;scene_vehicle_death.classes[0].slot=-1;
        scene_vehicle_death.classes[1].cls=1;scene_vehicle_death.classes[1].corpse=-1;scene_vehicle_death.classes[1].slot=-1;
        strcpy(scene_vehicle_death.classes[1].own.clip_name,"boom");scene_vehicle_death.classes[1].own.radius=3;
        CHECK(!scene_vehicle_death_tick(&stream,1) && !rf_scene_vehicle_death[1]);
        vehicle[0].damage.destroyed=vehicle[1].damage.destroyed=1;
        CHECK(!scene_vehicle_death_tick(&stream,2) && rf_scene_vehicle_death[1]==2 && rf_scene_pieces[6]==thrown+3 && !scene_vehicle_death.queued);
        CHECK(vehicle[0].damage.object_flags==2 && vehicle[1].damage.object_flags==(2|0x4000) && vehicle[1].pose.flags==(2|0x4000));
        CHECK(!scene_vehicle_death_tick(&stream,3) && rf_scene_vehicle_death[1]==2);
        campaign_passive_vehicle_count=0;campaign_passive_vehicles=NULL;scene_pieces_reset();
    }
    /* Timers: a shot after the pause, a reload two thirds into the drop time. */
    scene_piece_later(5,UINT32_MAX,0,0,.05f);scene_piece_later(5,UINT32_MAX,0,0,.1f);CHECK(scene_piece_due[0].left==.1f && !(scene_piece_due[1].left>0));
    CHECK(rf_piece_alpha(1500,0)==255 && rf_piece_alpha(500,0)==127 && rf_piece_alpha(500,RF_PIECE_KEEP)==255 && !rf_piece_alpha(0,0));
    scene_pieces.model_count=0;rf_vpp_close(&tables);rf_vpp_close(&audio);remove("pieces_tables.vpp");remove("pieces_audio.vpp");
    printf("SCENE_PIECES PASS\n");return 0;
}
