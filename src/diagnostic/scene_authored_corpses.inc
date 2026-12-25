#ifndef RF_SCENE_AUTHORED_CORPSES_INCLUDED
#define RF_SCENE_AUTHORED_CORPSES_INCLUDED
/* Characters placed dead. 464010 with a named corpse pose removes the entity
 * at once and calls 416940(entity, pose, position, orientation, 1, 1): a
 * corpse that never fades and is not counted in the five-body limit (0x40),
 * jumped to the last frame of the named action (8). No damage, death sound,
 * loot or score. The corpse keeps the entity's uid and carries the "living"
 * object bit 0x400000, so When_Dead waits for the corpse itself to go.
 * Include after campaign_live_corpse_create. */
static int8_t scene_authored_corpse_actions[RF_CAMPAIGN_ACTOR_SLOTS];
static uint32_t scene_authored_corpses_pending; /* 2: wait for the save, 1: place now */
uint32_t rf_scene_authored_corpses[4]; /* placed, failed, last uid, already dead */
/* The authored pose action, or -1 for a character placed alive. */
static int32_t scene_authored_corpse_action(uint32_t slot)
{return slot<RF_CAMPAIGN_ACTOR_SLOTS&&slot<campaign_npc_body_count?(int32_t)scene_authored_corpse_actions[slot]-1:-1;}
static void scene_authored_corpses_open(void)
{
    uint32_t i,k;char name[RF_LEVEL_NAME_CAPACITY];
    memset(scene_authored_corpse_actions,0,sizeof(scene_authored_corpse_actions));
    memset(rf_scene_authored_corpses,0,sizeof(rf_scene_authored_corpses));
    scene_authored_corpses_pending=rf_scene_mp[0]?0:2;
    if(rf_scene_mp[0])return;
    for(i=0;i<campaign_npc_body_count&&i<campaign_seeds.records.count&&i<RF_CAMPAIGN_ACTOR_SLOTS;i++) {
        if(rf_level_entity_corpse_pose_read(campaign_seeds.records.items+i,name)||!name[0])continue;
        for(k=0;k<45;k++)if(campaign_corpse_pose_name(k)&&!strcmp(name,campaign_corpse_pose_name(k))) {
            scene_authored_corpse_actions[i]=(int8_t)(k+1);break;
        }
    }
}
static void scene_authored_corpses_tick(void);
static int scene_authored_corpse_place(uint32_t slot,int32_t action)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;rf_entity_pose *pose=NULL;uint32_t entered=0,before;int status;
    int32_t motion=o->selection.mapping.actions[action];
    if(motion<0)return RF_NOT_FOUND;
    status=campaign_actor_pose(slot,&pose);if(status)return status;if(!pose)return RF_NOT_FOUND;
    if(o->selection.mapping.skeleton!=pose->skeleton)return RF_NOT_FOUND;
    status=campaign_npc_motion_require(pose->skeleton,(uint32_t)motion);if(status)return status;
    status=rf_scene_npc_death_entry(o->registration.handle,&entered);if(status)return status;
    status=scene_npc_speech_remove_owned(slot);if(status)return status;
    o->script_move.active=0;o->damage.effects.health=o->damage.effects.armor=0;
    o->death.action_824=action;before=rf_scene_live_corpses[0];
    campaign_live_corpse_create(slot);
    return rf_scene_live_corpses[0]>before?RF_OK:RF_NOT_FOUND;
}
/* Frame 0, just after any save was read: the save must see every character
 * still whole (one it holds as living would have lost its body to a corpse). */
static void scene_authored_corpses_admit(void)
{
    if(scene_authored_corpses_pending!=2)return;
    scene_authored_corpses_pending=1;scene_authored_corpses_tick();
}
/* Runs once after a level opens or a save is restored. Bodies the save already
 * holds as dead were rebuilt by scene_corpse_checkpoint_tick just before. */
static void scene_authored_corpses_tick(void)
{
    uint32_t i;
    if(scene_authored_corpses_pending!=1)return;
    scene_authored_corpses_pending=0;
    for(i=0;i<campaign_npc_body_count;i++) {
        campaign_npc_body *o=campaign_npc_bodies+i;int32_t action=scene_authored_corpse_action(i);
        if(action<0||!o->registration.view||i>=campaign_model_owner_count||!campaign_model_owners[i].registration.loaded)continue;
        if(campaign_model_owners[i].owned){++rf_scene_authored_corpses[3];continue;}
        rf_scene_authored_corpses[2]=(uint32_t)campaign_seeds.records.items[i].record.uid;
        ++rf_scene_authored_corpses[scene_authored_corpse_place(i,action)?1:0];
    }
}
#endif
