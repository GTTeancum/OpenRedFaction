/* Events that turn lights on and off, change a rotating mover and put the weapon away (scene_switch_lights.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"switch lights line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    static scene_stream s;static rf_vfx_light_candidate sources[4];static rf_vfx_light_link pool_links[4];static rf_level_light_runtime lights[2];static rf_level_light_clock clocks[2];
    static rf_level_owned_lights owner;rf_vfx_light_definition d={0};static rf_runtime_event events[2];static rf_level_owned_event authored[2];static rf_switch_state state;
    static uint32_t uids[2]={700,701};static rf_level_link_target links[2]={{700,0,UINT32_MAX},{701,0,UINT32_MAX}};rf_physics_gravity gravity={0};rf_startup_events_report report;
    static rf_group_registered_controller controller;static rf_group_runtime_entry entry;static rf_level_owned_group group;static rf_level_group_key keys[2];uint32_t i,id,handle;
    d.type=2;d.radius=5;d.color[0]=1;d.intensity=1;
    CHECK(!rf_vfx_light_pool_init(&owner.pool,sources,pool_links,4));
    for(i=0;i<2;i++){CHECK(!rf_vfx_light_pool_create(&owner.pool,&d,1,&id));lights[i].uid=700+i;lights[i].id=id;}
    owner.count=2;owner.items=lights;owner.clocks=clocks;s.lights=&owner;scene_actor_collision_owner=&s;
    rf_object_registry_init(&campaign_registry);campaign_triggers.registry=&campaign_registry;campaign_triggers.switch_backend=&campaign_switch_backend;
    campaign_triggers.scene_action=campaign_event_scene_action;campaign_events.items=events;campaign_events.count=2;
    for(i=0;i<2;i++) {
        events[i].object_kind=6;events[i].authored=authored+i;authored[i].links=uids;events[i].links=links;authored[i].record.link_count=2;events[i].state.deadline=-1;
        CHECK(!rf_object_registry_insert(&campaign_registry,events+i,&events[i].handle));
    }
    events[0].state.type=32;events[0].switch_state=&state;CHECK(!rf_event_switch_init(&state,0,0,0,1));
    CHECK(sources[lights[0].id].enabled && sources[lights[1].id].enabled);
    CHECK(!rf_runtime_event_fire(&campaign_triggers,events[0].handle,0,0,1000,&gravity,NULL,NULL,&report) && state.disabled==1);
    CHECK(!sources[lights[0].id].enabled && !sources[lights[1].id].enabled && rf_scene_switch_lights[1]==2);
    /* Set_Light_State turns on, with either of its values, and not with others. */
    events[1].state.type=31;authored[1].record.words[0]=2;
    CHECK(!rf_runtime_event_fire(&campaign_triggers,events[1].handle,0,0,1100,&gravity,NULL,NULL,&report) && !sources[lights[0].id].enabled);
    authored[1].record.words[0]=0;
    CHECK(!rf_runtime_event_fire(&campaign_triggers,events[1].handle,0,0,1200,&gravity,NULL,NULL,&report) && sources[lights[0].id].enabled && sources[lights[1].id].enabled);
    CHECK(!scene_switch_lights_restore() && !sources[lights[0].id].enabled); /* the switch was left off */
    /* Faster by a fifth, then slower. */
    controller.object_kind=8;controller.runtime=&entry;entry.source=&group;group.keys=keys;group.record.key_count=2;keys[0].timing[0]=1;keys[0].timing[1]=10;keys[0].timing[2]=5;keys[1].timing[1]=7;
    CHECK(!rf_object_registry_insert(&campaign_registry,&controller,&handle));links[0].kind=1;links[0].value=handle;
    events[1].state.type=66;authored[1].record.values[0]=20;strcpy(authored[1].record.texts[0],"Increase");
    CHECK(!rf_runtime_event_fire(&campaign_triggers,events[1].handle,0,0,1300,&gravity,NULL,NULL,&report) && fabsf(keys[0].timing[1]-8)<1e-5f && fabsf(keys[0].timing[2]-4)<1e-5f);
    strcpy(authored[1].record.texts[0],"Decrease");
    CHECK(!rf_runtime_event_fire(&campaign_triggers,events[1].handle,0,0,1400,&gravity,NULL,NULL,&report) && fabsf(keys[0].timing[1]-9.6f)<1e-5f && keys[0].timing[0]==1 && keys[1].timing[1]==7);
    events[1].state.type=65;CHECK(!rf_runtime_event_fire(&campaign_triggers,events[1].handle,0,0,1500,&gravity,NULL,NULL,&report) && scene_player_weapon_holstered());
    CHECK(!report.unsupported_actions);puts("SCENE_SWITCH_LIGHTS PASS");return 0;
}
