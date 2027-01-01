/* What the player's own weapon shows beside itself (scene_view_fx*.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"view fx line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static struct {float center[2],low[2],high[2];uint32_t argb,mode;const rf_image *image;} drawn[64];static uint32_t draws;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    uint32_t i,k;(void)context;if(draws==64)return RF_RANGE;
    for(k=0;k<2;k++){drawn[draws].low[k]=1e9f;drawn[draws].high[k]=-1e9f;}
    for(i=0;i<count;i++)for(k=0;k<2;k++){drawn[draws].low[k]=fminf(drawn[draws].low[k],v[i].screen[k]);drawn[draws].high[k]=fmaxf(drawn[draws].high[k],v[i].screen[k]);}
    for(k=0;k<2;k++)drawn[draws].center[k]=(drawn[draws].low[k]+drawn[draws].high[k])*.5f;
    drawn[draws].argb=v[0].argb;drawn[draws].mode=mode;drawn[draws++].image=image;return RF_OK;
}
int main(void)
{
    static scene_stream s;static rf_player_weapon weapon;static rf_image picture[3];static uint8_t pixel[3][4];
    rf_visibility_camera_parameters p={{640,480,0,0,1,90,1000,1},{5,2,-3},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};
    rf_model_projection view;rf_model_clip_projection clip;scene_corona_context c={0};uint32_t i,k,frame=1;float last;
    for(i=0;i<3;i++){picture[i].width=picture[i].height=1;picture[i].rgba=pixel[i];picture[i].bytes=4;}
    CHECK(!rf_visibility_camera_setup(&p,&s.particle_camera));rf_scene_view_squeeze=1;
    memcpy(s.rocket_camera.player_position,s.particle_camera.view.origin,12);for(k=0;k<3;k++)s.rocket_camera.player_orientation[k][k]=1;
    weapon.bone_count=1;weapon.initialized=1;weapon.fov=65;weapon.position[0]=.1f;weapon.position[1]=-.2f;weapon.position[2]=.15f;
    weapon.pose[0][0]=weapon.pose[0][4]=weapon.pose[0][8]=1;weapon.effect_tag[0].rotation[3]=weapon.effect_tag[1].rotation[3]=1;
    weapon.effect_tag[0].position[0]=.15f;weapon.effect_tag[0].position[1]=.05f;weapon.effect_tag[0].position[2]=.9f;weapon.effect_tag[1].position[2]=.4f;
    weapon.has_effect_tag[0]=weapon.has_effect_tag[1]=1;
    CHECK(!scene_player_weapon_view_prepare(&weapon,&view,&clip));
    /* A model at a tag covers the pixels it would have in the weapon's own view. */
    {static rf_preview_vertex out[64];rf_preview_mesh mesh={.vertices=out};rf_geomod_vertex v[3]={{{0}}};rf_geomod_face f={0,3,0,UINT32_MAX};
     rf_geomod_mesh_view m={0};rf_collision_face bound;rf_collision_face_filter filter={0};float positions[3][3],position[3],basis[9];
     static const float pose[12]={.8f,0,.6f,0,1,0,-.6f,0,.8f,.15f,.05f,.9f},corner[3][3]={{0,0,0},{0,.1f,.05f},{.12f,0,-.03f}};
     CHECK(scene_view_fx_place(&s,&view,pose,position,basis));
     for(i=0;i<3;i++)for(k=0;k<3;k++)v[i].position[k]=position[k]+corner[i][0]*basis[k]+corner[i][1]*basis[3+k]+corner[i][2]*basis[6+k];
     m.vertices=v;m.faces=&f;m.vertex_count=3;m.face_count=1;
     CHECK(!rf_geomod_collision_faces(&m,&filter,positions,3,&bound,1) && !rf_preview_geomod(&mesh,sizeof(out),&m,&bound,1,&s.rocket_camera));
     CHECK(mesh.count==3);
     for(i=0;i<3;i++) {
         float e[3];uint32_t j,near=0;
         for(k=0;k<3;k++)e[k]=(corner[i][0]*pose[k]+corner[i][1]*pose[3+k]+corner[i][2]*pose[6+k]+pose[9+k]-view.camera[k])*view.rotation[k*4];
         for(j=0;j<3;j++)near|=fabsf(out[j].position[0]-(view.screen[2]+view.screen[0]*e[0]/e[2]))<.07f && fabsf(out[j].position[1]-(view.screen[3]+view.screen[1]*e[1]/e[2]))<.07f && fabsf(out[j].texture[2]*e[2]-1)<.001f;
         CHECK(near);
     }}
    /* Rail driver: the glow sprite swells for .2 s, shrinks for .2 s, then is gone. */
    campaign_weapon_supply.names.count=1;strcpy(campaign_weapon_supply.names.names[0],"rail_gun");campaign_rail_id=0;campaign_equipped_slot=7;
    s.player_weapon[7]=&weapon;scene_view_fx.rail.images=picture;scene_view_fx.rail.count=1;c.stream=&s;c.sink=sink;particle_draw_stream=&s;
    weapon.has_muzzle=1;weapon.muzzle_tag.rotation[3]=1;weapon.muzzle_tag.position[2]=.9f;scene_player_muzzle_update(&s,&weapon,&view,7);scene_muzzle_flash_pose(1);
    CHECK(!scene_view_fx_tick(&s,frame++,0) && !scene_view_fx_draw(&s,&weapon,&view) && scene_view_fx_players[0].tags==3);
    CHECK(!scene_view_fx_sprites(&c) && !scene_view_fx_screen(sink,NULL) && !draws); /* no shot yet */
    weapon.current=1;scene_view_fx_players[0].weapon=0;CHECK(!scene_view_fx_tick(&s,frame++,1));scene_view_fx_players[0].tags=3;last=0;
    for(i=1;i<24;i++) {
        float t=(float)i/60,size=t<.2f?sqrtf(5*t):(.4f-t)*5*(.4f-t)*5,half;
        CHECK(!scene_view_fx_tick(&s,frame++,0));draws=0;CHECK(!scene_view_fx_sprites(&c) && !scene_view_fx_screen(sink,NULL));
        if(t>.38f)continue;
        CHECK(draws==2 && drawn[0].image==picture && drawn[0].argb==0xff80ffffu && drawn[1].mode==0x18000 && fabsf((float)(drawn[1].argb>>24)-size*64)<=1.01f);
        half=size*view.rotation[4]*240/1.05f; /* tag .9 + .15 ahead */
        if(drawn[0].low[0]>1 && drawn[0].high[0]<639 && drawn[0].low[1]>1 && drawn[0].high[1]<479)CHECK(fabsf((drawn[0].high[1]-drawn[0].low[1])*.5f-half)<.6f);
        last=size;
    }
    CHECK(last>0);CHECK(!scene_view_fx_tick(&s,frame++,0) && !scene_view_fx_tick(&s,frame++,0));draws=0;CHECK(!scene_view_fx_sprites(&c) && !draws);
    /* Shoulder cannon: each picture of the film once. */
    campaign_rail_id=-1;campaign_fusion_id=0;campaign_equipped_slot=12;scene_view_fx.boom.images=picture;scene_view_fx.boom.count=3;scene_view_fx.boom.rate=15;scene_flash.radius[0][0]=.5f;
    CHECK(!scene_view_fx_tick(&s,frame++,1));
    for(i=0;i<14;i++) {
        draws=0;CHECK(!scene_view_fx_sprites(&c));CHECK(draws==(i<12) && (i>=12 || drawn[0].image==picture+(i<4?0:i<8?1:2)));
        CHECK(!scene_view_fx_tick(&s,frame++,0));
    }
    /* Riot stick: sparks once drawn, then again, never empty. */
    {static scene_rocket_visual nothing;static rf_vfx_geometry_asset empty;uint32_t first=0,second=0;
     campaign_fusion_id=-1;campaign_riot_id=0;campaign_equipped_slot=2;nothing.geometry=&empty;scene_view_fx.vfx[SCENE_VIEW_SPARK]=&nothing;scene_view_fx.frames[SCENE_VIEW_SPARK]=15;
     scene_view_fx_players[0].weapon=-1;rf_scene_combat[5]=50;
     for(i=0;i<620;i++){uint32_t was=rf_scene_view_fx[2];CHECK(!scene_view_fx_tick(&s,frame++,0));if(rf_scene_view_fx[2]!=was){if(!first)first=i;else if(!second)second=i;}}
     CHECK(first>25 && first<35 && second-first>=360 && second-first<=481);
     rf_scene_combat[5]=0;CHECK(!scene_view_fx_tick(&s,frame++,0));rf_scene_combat[5]=50;first=rf_scene_view_fx[2];
     for(i=0;i<600;i++)CHECK(!scene_view_fx_tick(&s,frame++,0));CHECK(rf_scene_view_fx[2]==first);
     rf_scene_riot[0]=1;CHECK(!scene_view_fx_tick(&s,frame++,0));rf_scene_riot[0]=0;
     for(i=0;i<181;i++)CHECK(!scene_view_fx_tick(&s,frame++,0));CHECK(rf_scene_view_fx[2]==first+1);
     scene_view_fx.vfx[SCENE_VIEW_SPARK]=NULL;}
    /* Riot shield: marks lie on its plate, stay with it, number 25 at most. */
    {static rf_player_weapon shield;static rf_model_draw_batch batch={.triangles=2,.vertices=4};static rf_model_vertex v[4];static int16_t reuse[4];
     static rf_model_triangle t[2]={{.indices={0,1,2}},{.indices={0,2,3}}};const float point[3]={.05f,0,.5f},normal[3]={0,0,-1};float low=9,high=-9;
     shield=weapon;shield.bone_count=1;strcpy(shield.bones[0].name,"fk-shield");shield.bones[0].parent=-1;shield.pose[0][9]=.02f;
     shield.prepared[0][0]=shield.prepared[0][4]=shield.prepared[0][8]=256.f/255.f;
     for(i=0;i<4;i++){v[i].weights[0]=255;v[i].position[0]=i==1 || i==2?.4f:-.4f;v[i].position[1]=i>1?.4f:-.4f;v[i].position[2]=.5f;}
     t[0].indices[1]=2;t[0].indices[2]=1;t[1].indices[1]=3;t[1].indices[2]=2;
     shield.geometry=(rf_model_geometry){&batch,v,t,reuse,1,4,2,0};s.player_weapon[11]=&shield;campaign_equipped_slot=11;
     scene_view_fx.mark.images=picture+2;scene_view_fx.mark.count=1;
     CHECK(!scene_view_fx_shield_mark(&shield,point,normal) && scene_view_fx_players[0].mark_count==1);
     {const scene_shield_mark *m=scene_view_fx_players[0].marks;CHECK(m->count>=2);
      for(i=0;i<m->count;i++)for(k=0;k<3;k++){float x=m->vertices[i][k].position[0];low=fminf(low,x);high=fmaxf(high,x);CHECK(fabsf(m->vertices[i][k].position[2]-.5f)<1e-4f);CHECK(m->vertices[i][k].uv[0]>=0 && m->vertices[i][k].uv[0]<=1);}
      CHECK(fabsf((low+high)*.5f-.03f)<1e-4f && high-low>.109f && high-low<.16f*1.4143f);}
     draws=0;CHECK(!scene_view_fx_sprites(&c) && draws>=2 && drawn[0].image==picture+2 && drawn[0].argb>>24==0x40);
     for(i=0;i<30;i++)CHECK(!scene_view_fx_shield_mark(&shield,point,normal));
     CHECK(scene_view_fx_players[0].mark_count==25);
     scene_view_fx_shatter();CHECK(scene_view_fx_shattering() && !scene_view_fx_players[0].mark_count);draws=0;CHECK(!scene_view_fx_sprites(&c) && !draws);
     CHECK(!scene_view_fx_tick(&s,frame++,0) && !scene_view_fx_shattering());} /* without the effect it is over at once */
    puts("SCENE_VIEW_FX PASS");return 0;
}
