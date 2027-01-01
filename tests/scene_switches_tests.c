/* Switches: their brackets, their two looks and the way back (scene_switches.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"switches line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t lines,last_color;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{(void)context;if(image || mode!=0x18000u || count!=4)return RF_RANGE;++lines;last_color=v->argb;return RF_OK;}
int main(void)
{
    static const char table[]="#Clutter\n$Class Name: \"lamp\"\n$Skin: \"only\" ( \"a.tga\" )\n$Class Name: \"Switch\"\n$Flags: ( \"is_switch\" )\n"
        "$Skin: \"off\" ( \"off.tga\" )\n+Glare: \"red\"\n$Skin: \"on\" ( \"on.tga\" )\n+Glare: \"green\"\n$Class Name: \"last\"\n$Skin: \"x\" ( \"x.tga\" )\n#End\n";
    static scene_stream s;static rf_runtime_trigger triggers[2];static rf_level_owned_trigger authored[2];static rf_level_link_target links[2];static uint32_t uids[2]={500,501};
    static rf_clutter_base_owner body;static rf_clutter_class cls;rf_clutter_base_owner *bodies[1]={&body};static rf_level_clutter entry[1];static uint32_t slots[1];
    static rf_glare_base_owner lamp;rf_glare_base_owner *lamps[1]={&lamp};static rf_glare_definition glares[3];
    static rf_geometry_collision_world world;static rf_geometry geometry;campaign_activation_context c={0};
    rf_visibility_camera_parameters camera={{640,480,0,0,1,1,1000,1},{0,0,0},{1,0,0,0,1,0,0,0,1},.1f,1,1,1,0};
    char name[64];uint32_t i,fired,handle;
    CHECK(!rf_clutter_skin_name(table,sizeof(table)-1,"switch",0,name) && !strcmp(name,"off"));
    CHECK(!rf_clutter_skin_name(table,sizeof(table)-1,"Switch",1,name) && !strcmp(name,"on"));
    CHECK(rf_clutter_skin_name(table,sizeof(table)-1,"Switch",2,name)==RF_NOT_FOUND && rf_clutter_skin_name(table,sizeof(table)-1,"lamp",1,name)==RF_NOT_FOUND);
    CHECK(!rf_visibility_camera_setup(&camera,&s.particle_camera));s.collision=&world;s.geometry=&geometry;
    rf_object_registry_init(&campaign_registry);
    campaign_player_view.class_type=0;campaign_player_view.linked_handle=-1;campaign_player_view.flags_7c=8;
    {static rf_registered_entity_view registration;CHECK(!rf_entity_view_register(&campaign_registry,&campaign_entities,&campaign_player_view,&registration));}
    body.state.token=(uint32_t)(uintptr_t)&body.state;CHECK(!rf_object_registry_insert(&campaign_registry,&body.state,&handle));body.state.handle=handle;body.state.definition=&cls;cls.flags=0x40u;
    body.state.position[2]=3;body.attachment.radius=.5f;
    campaign_clutter_records.items=entry;campaign_clutter_records.count=1;campaign_clutter_bodies=bodies;campaign_clutter_appearance_slots=slots;rf_scene_clutter_skins[0]=3;
    campaign_triggers.registry=&campaign_registry;campaign_triggers.items=triggers;campaign_triggers.count=2;
    for(i=0;i<2;i++) {
        triggers[i].object_kind=5;triggers[i].authored=authored+i;authored[i].record.link_count=1;authored[i].links=uids+i;triggers[i].links=links+i;triggers[i].activation.limit=i?-1:1;
        authored[i].record.fields[0]=authored[i].record.fields[1]=authored[i].record.fields[2]=UINT32_MAX;triggers[i].state.deadline=0;triggers[i].state.flags=1;
        triggers[i].volume.radius=2;CHECK(!rf_object_registry_insert(&campaign_registry,triggers+i,&triggers[i].handle));triggers[i].state.handle=triggers[i].handle;
    }
    links[1].kind=1;links[1].value=handle;triggers[1].state.cooldown_ms=1000;authored[1].record.values[0]=2;
    campaign_glare_classes.definitions=glares;campaign_glare_classes.count=3;campaign_glare_instances=lamps;campaign_glare_instance_count=1;lamp.state.parent=handle;
    scene_switches.skin_count=1;scene_switches.skins[0].appearance[0]=1;scene_switches.skins[0].appearance[1]=2;scene_switches.skins[0].glare[0]=1;scene_switches.skins[0].glare[1]=2;slots[0]=1;
    CHECK(!scene_switches_open() && rf_scene_switches[0]==1 && scene_switches.items[0].trigger==1);
    /* In reach, seen, green; not from outside the trigger, behind, or hidden. */
    campaign_blackout_now=1000;s.particle_frame=1;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==8 && last_color==0xff20c020u);
    triggers[1].volume.center[0]=5;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==8);triggers[1].volume.center[0]=0;
    body.state.position[2]=-3;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==8);body.state.position[2]=3;
    scene_switches.items[0].hidden=1;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==8);scene_switches.items[0].hidden=0;
    triggers[1].state.flags|=16u;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==16 && last_color==0x80c02020u);triggers[1].state.flags&=~16u;
    /* Pressed: the other look and lamp, red until the trigger works again, back after two seconds. */
    c.now=1000;CHECK(!rf_runtime_trigger_fire_links(&campaign_triggers,triggers[1].handle,(uint32_t)campaign_player_view.handle,1000,0,0,0,campaign_link_effect,&c,&fired) && fired);
    CHECK(slots[0]==2 && lamp.state.class_index==2 && lamp.state.definition==glares+2 && rf_scene_switches[2]==1);
    CHECK(!scene_switches_draw(&s,sink,NULL) && lines==24 && last_color==0x80c02020u);
    triggers[1].state.flags&=~64u;campaign_blackout_now=2100;CHECK(!scene_switches_draw(&s,sink,NULL) && lines==32 && last_color==0xff20c020u);
    scene_switches_tick(2900);CHECK(slots[0]==2);scene_switches_tick(3000);CHECK(slots[0]==1 && lamp.state.class_index==1);scene_switches_tick(4000);CHECK(slots[0]==1);
    /* The last press takes the brackets away. */
    triggers[1].activation.limit=2;authored[1].record.values[0]=-1;
    CHECK(!rf_runtime_trigger_fire_links(&campaign_triggers,triggers[1].handle,(uint32_t)campaign_player_view.handle,5000,0,0,0,campaign_link_effect,&c,&fired) && fired);
    CHECK(slots[0]==2 && !scene_switches.count && !scene_switches_draw(&s,sink,NULL) && lines==32);scene_switches_tick(9000);CHECK(slots[0]==2);
    scene_switches_close();puts("SCENE_SWITCHES PASS");return 0;
}
