/* First-pass NPC primary cadence, shared by PC and Xbox.
 * Authored fire/burst timings are already decoded by rf_weapon_primary_load.
 * This is a port gameplay policy, not a reconstruction of the original AI
 * scheduler. A successful shot advances the burst; aim/LOS/range failures do
 * not. The interval between burst starts is at least fire_seconds, and a
 * burst's shots remain separated by burst_seconds. Reload/ammo is separate.
 * Include after rf_weapon_primary_definition is visible. No allocation. */
static int campaign_enemy_cadence(const rf_weapon_primary_definition *definition,
    uint32_t frame,uint32_t *remaining,uint32_t *due)
{
    uint32_t count=1,fire_ticks=60,burst_ticks=0,next,delay,span;
    if(!remaining || !due)return RF_RANGE;
    if(definition) {
        if(!isfinite(definition->fire_seconds) || definition->fire_seconds<=0 ||
           definition->fire_seconds>60 || !definition->burst_count ||
           definition->burst_count>32)return RF_RANGE;
        count=definition->burst_count;
        fire_ticks=(uint32_t)ceilf(definition->fire_seconds*60.0f);
        if(count>1) {
            if(!isfinite(definition->burst_seconds) || definition->burst_seconds<=0 ||
               definition->burst_seconds>60)return RF_RANGE;
            burst_ticks=(uint32_t)ceilf(definition->burst_seconds*60.0f);
        }
    }
    /* A weapon change can leave an old burst. Start this weapon afresh when
     * the retained count cannot describe it; target changes clear it upstream. */
    next=*remaining;
    if(!next || next>=count)next=count;
    --next;
    span=(count-1)*burst_ticks;
    delay=next?burst_ticks:(fire_ticks>span?fire_ticks-span:1);
    if(frame>UINT32_MAX-delay)return RF_RANGE;
    *remaining=next;*due=frame+delay;
    return RF_OK;
}

/* 425830 tail and 4c9a20: the wait after a shot by anyone but the player.
 * A continuous-fire weapon (weapon flags bit 2) waits twice its fire time. Others
 * wait their fire time, replaced for a few weapons, plus 0..200 ms (4fa3b0);
 * melee weapons (0x20) take no extra. Burst shots inside a burst keep theirs. */
static int campaign_npc_cadence(uint32_t slot,int32_t weapon,const rf_weapon_primary_definition *definition,
    uint32_t frame,uint32_t *remaining,uint32_t *due)
{
    uint32_t flags,ms=0,draw,ticks;int status=campaign_enemy_cadence(definition,frame,remaining,due);
    if(status || *remaining || !definition || weapon<0 || (uint32_t)weapon>=campaign_weapon_supply.names.count)return status;
    {int32_t reset=rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]);
     flags=reset>=0 && (uint32_t)reset<campaign_weapon_reset.names.count?campaign_weapon_reset.definitions[reset].flags_264:0;}
    if(flags&2u)ticks=(uint32_t)ceilf(definition->fire_seconds*120.0f);
    else {
        ticks=*due-frame;
        if(weapon==campaign_fusion_id || weapon==campaign_rail_id)ms=6000;
        else if(weapon==campaign_rocket_id)ms=4000;
        else if(weapon==rf_weapon_name_find(&campaign_weapon_supply.names,"HEAP")){rf_random_next(&campaign_enemy_spread_random,&draw);ms=1500+draw%2000;}
        else if(weapon==rf_weapon_name_find(&campaign_weapon_supply.names,"scope_assault_rifle")) {
            uint32_t quick=slot<campaign_seeds.records.count && campaign_seeds.items[slot].class_index<campaign_seeds.class_count &&
                (campaign_seeds.classes[campaign_seeds.items[slot].class_index].physics.flags&0x2000000u);
            rf_random_next(&campaign_enemy_spread_random,&draw);ms=quick?60+draw%100:400+draw%200;
        }
        if(ms)ticks=(ms*60+999)/1000;
        if(!(flags&0x20u)){rf_random_next(&campaign_enemy_spread_random,&draw);ticks+=(draw%201*60+500)/1000;}
    }
    if(frame>UINT32_MAX-ticks)return RF_RANGE;
    *due=frame+ticks;return RF_OK;
}

static int campaign_enemy_ammo_validate(const rf_weapon_inventory *inventory,
    const rf_weapon_acquire_definition *ammo,const rf_weapon_primary_definition *definition,
    int32_t weapon)
{
    if(!inventory || !ammo || !definition || weapon<0 || weapon>=64 || !inventory->owned[weapon] ||
       ammo->ammo_type<0 || ammo->ammo_type>=32 || ammo->magazine<=0 ||
       inventory->loaded[weapon]<0 || inventory->loaded[weapon]>ammo->magazine ||
       inventory->reserve[ammo->ammo_type]<0 || !isfinite(definition->reload_seconds) ||
       definition->reload_seconds<=0 || definition->reload_seconds>60)return RF_RANGE;
    return RF_OK;
}

/* Complete only an already-started, due reload for this same weapon. The
 * scene services this independently of target/order/awareness, as original
 * entity update41e4b0 ->419bc0 does. Keep the existing finite transfer policy;
 * no initiation, cancellation, selection, cadence or presentation here.
 * A successful zero transfer still completes (event2 in the ammo gate). */
static int campaign_enemy_reload_complete_present(rf_weapon_inventory *inventory,
    const rf_weapon_acquire_definition *ammo,const rf_weapon_primary_definition *definition,
    int32_t weapon,uint32_t frame,uint32_t present,uint32_t *reload_due,const int32_t *reload_weapon,
    uint32_t *completed)
{
    uint32_t transferred;int status;
    if(present>1 || !reload_due || !reload_weapon || !completed)return RF_RANGE;
    *completed=0;
    if((!present && !*reload_due) || *reload_weapon!=weapon || frame<*reload_due)return RF_OK;
    status=campaign_enemy_ammo_validate(inventory,ammo,definition,weapon);if(status)return status;
    status=rf_weapon_reload_transfer(inventory,ammo,weapon,&transferred);if(status)return status;
    *reload_due=0;*completed=1;return RF_OK;
}

/* Legacy callers intentionally retain positive-deadline ownership only. */
static int campaign_enemy_reload_complete(rf_weapon_inventory *inventory,
    const rf_weapon_acquire_definition *ammo,const rf_weapon_primary_definition *definition,
    int32_t weapon,uint32_t frame,uint32_t *reload_due,const int32_t *reload_weapon,uint32_t *completed)
{return campaign_enemy_reload_complete_present(inventory,ammo,definition,weapon,frame,0,reload_due,reload_weapon,completed);}

/* Magazine/reload gate for supported NPC firearms. Call every combat tick,
 * before the shot deadline/aim gate; consume one loaded round only once a
 * shot is emitted. Existing startup grants already fill magazine and reserve.
 * Zero reload_due means idle. Weapon changes cancel the old reload without
 * consuming reserve. Events:0 none,1 reload started,2 completed,3 exhausted.
 * Finite ammo is deliberate; no automatic replenishment or melee selection.
 * The original inventory primitives are reused; timing is a port policy. */
static int campaign_enemy_ammo_ready(rf_weapon_inventory *inventory,
    const rf_weapon_acquire_definition *ammo,const rf_weapon_primary_definition *definition,
    int32_t weapon,uint32_t frame,uint32_t *reload_due,int32_t *reload_weapon,
    uint32_t *ready,uint32_t *event)
{
    uint32_t deadline,ticks,completed=0,kind=0,can_fire=0;int32_t reloading;int status;
    if(!reload_due || !reload_weapon || !ready || !event)return RF_RANGE;
    status=campaign_enemy_ammo_validate(inventory,ammo,definition,weapon);if(status)return status;
    deadline=*reload_due;reloading=*reload_weapon;
    if(deadline && reloading!=weapon)deadline=0;
    status=campaign_enemy_reload_complete(inventory,ammo,definition,weapon,frame,
        &deadline,&reloading,&completed);if(status)return status;
    if(completed)kind=2;
    if(!deadline) {
        if(inventory->loaded[weapon]>0)can_fire=1;
        else if(inventory->reserve[ammo->ammo_type]>0) {
            ticks=(uint32_t)ceilf(definition->reload_seconds*60.0f);
            if(frame>UINT32_MAX-ticks)return RF_RANGE;
            deadline=frame+ticks;reloading=weapon;kind=1;
        } else if(!kind)kind=3;
    }
    *reload_due=deadline;*reload_weapon=reloading;*ready=can_fire;*event=kind;
    return RF_OK;
}
