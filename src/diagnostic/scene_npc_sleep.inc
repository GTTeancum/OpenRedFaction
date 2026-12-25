#ifndef RF_SCENE_NPC_SLEEP_INCLUDED
#define RF_SCENE_NPC_SLEEP_INCLUDED
/* Actors authored Catatonic. 464010 stores the authored mode as the actor's
 * default (407eb0, +284) and enters it (407ee0): mode 1, which 403870 leaves
 * without any thinking. An order (Goto, Follow_Waypoints, Attack, Look_At,
 * Shoot_At) replaces the mode; when it ends, 407ee0 returns to the default, so
 * the actor sleeps again. Set_AI_Mode (4bc6c0 -> 407e20) changes only the
 * current mode, never the default (407eb0 is called by the loader alone): a
 * sleeper it wakes stays up until its next order ends, and an ordinary actor it
 * puts to sleep wakes for good with its next order. */
static uint8_t scene_npc_sleep_default[RF_CAMPAIGN_ACTOR_SLOTS],scene_npc_sleep_held[RF_CAMPAIGN_ACTOR_SLOTS];
uint32_t rf_scene_npc_sleep[3]; /* asleep at start, woken by an order, back to sleep */
static void scene_npc_sleep_mode(const campaign_npc_body *o,uint32_t asleep)
{
    uint32_t slot=(uint32_t)(o-campaign_npc_bodies);
    if(slot<RF_CAMPAIGN_ACTOR_SLOTS)scene_npc_sleep_held[slot]=(uint8_t)!asleep;
}
static uint32_t scene_npc_ordered(const campaign_npc_body *o)
{return o->script_move.active||o->combat_scripted||o->script_look.active||o->script_shoot.active;}
static int scene_npc_sleep_action(campaign_npc_body *o,int32_t action,int32_t now)
{
    rf_entity_ai_transition_state next=o->ai_mode;
    int status=rf_entity_ai_set_action(&next,action,UINT32_MAX,UINT32_MAX,(float)now,0,0);if(status)return status;
    o->ai_mode=next;o->view.action_520=next.action_280;return RF_OK;
}
static int scene_npc_sleep_initialize(campaign_npc_body *o,uint32_t index,int32_t now)
{
    rf_level_entity_ai ai;
    if(index>=RF_CAMPAIGN_ACTOR_SLOTS)return RF_OK;
    scene_npc_sleep_default[index]=0;
    scene_npc_sleep_held[index]=o->ai_mode.action_280>1;
    if(rf_scene_mp[0]||o->view.linked_handle!=-1||!scene_creature_class(index)||
       !campaign_seeds.records.items||index>=campaign_seeds.records.count||scene_masako_seed_is(index)||
       !strcmp(campaign_seeds.records.items[index].record.class_name,"masako")||
       campaign_seeds.items[index].spawn.seat_host_uid!=-1||
       rf_level_entity_ai_read(campaign_seeds.records.items+index,&ai)||ai.mode!=0)return RF_OK;
    scene_npc_sleep_default[index]=1;if(o->ai_mode.action_280)return RF_OK;++rf_scene_npc_sleep[0];
    return scene_npc_sleep_action(o,1,now);
}
/* Once per actor per tick, before its orders are carried out. */
static int scene_npc_sleep_tick(campaign_npc_body *o,uint32_t slot,int32_t now)
{
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||!o->registration.view||o->damage.effects.health<=0||
       (o->view.flags_810&1u)||o->view.linked_handle!=-1)return RF_OK;
    if(o->ai_mode.action_280==1){
        if(!scene_npc_ordered(o)||o->script_move.follow==2)return RF_OK;
        ++rf_scene_npc_sleep[1];return scene_npc_sleep_action(o,2,now);
    }
    if(!scene_npc_sleep_default[slot])return RF_OK;
    if(scene_npc_ordered(o)){scene_npc_sleep_held[slot]=0;return RF_OK;}
    if(scene_npc_sleep_held[slot]||o->ai_mode.action_280!=2||o->combat_alert||
       o->script_animation.active||o->medic.pending||o->alarm.present||o->flight.entered)return RF_OK;
    ++rf_scene_npc_sleep[2];return scene_npc_sleep_action(o,1,now);
}
#endif
