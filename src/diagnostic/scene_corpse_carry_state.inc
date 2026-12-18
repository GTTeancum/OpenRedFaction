#ifndef RF_SCENE_CORPSE_CARRY_STATE_INCLUDED
#define RF_SCENE_CORPSE_CARRY_STATE_INCLUDED
/* Carried-corpse state: the original player entity+0x75c (AI+0x4bc), set by
 * 409760 and cleared by 409a90/42cd60/417530. Kept host-side as a live-corpse
 * slot plus its registry handle; nothing is written into guest-owned memory.
 * Include right after campaign_live_corpses is declared. */
static int32_t scene_corpse_carry_slot=-1;
static uint32_t scene_corpse_carry_handle;
uint32_t rf_scene_corpse_carry[8]; /* pickups,drops,refused drops,forced drops,lost,refused pickups,blocked pickups,last status */
static void scene_corpse_carry_reset(void)
{scene_corpse_carry_slot=-1;scene_corpse_carry_handle=0;memset(rf_scene_corpse_carry,0,sizeof(rf_scene_corpse_carry));}
/* 4174c0(entity+0x75c): the handle must still name a live corpse. */
static rf_corpse_owned *scene_corpse_carried(void)
{
    rf_corpse_owned *o;int32_t slot=scene_corpse_carry_slot;
    if(slot<0)return NULL;
    if(slot>=RF_CORPSE_CAPACITY||!(campaign_live_corpses.pool.active_mask&(1u<<slot)))goto lost;
    o=campaign_live_corpses.slots+slot;
    if(o->construction!=RF_CORPSE_CONSTRUCT_COMPLETE||o->corpse.deletion.lifecycle||
       o->corpse.deletion.handle!=scene_corpse_carry_handle)goto lost;
    return o;
lost:scene_corpse_carry_slot=-1;scene_corpse_carry_handle=0;++rf_scene_corpse_carry[4];return NULL;
}
#endif
