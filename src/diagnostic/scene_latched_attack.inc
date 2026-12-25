#ifndef RF_SCENE_LATCHED_ATTACK_INCLUDED
#define RF_SCENE_LATCHED_ATTACK_INCLUDED
/* 4bcac0: while a Goto latch is held 408ac0 refuses the attack mode, but 409050
 * still stores the target, so the character attacks once it has arrived. A
 * later Goto (4bab45) or Attack OFF drops it. Include after
 * campaign_script_attack. */
static void scene_latched_attack_clear(uint32_t handle)
{
    for(uint32_t i=0;i<SCENE_LATCHED_ATTACKS;i++)if(scene_latched_attacks[i].handle==handle)scene_latched_attacks[i].handle=0;
}
static void scene_latched_attack_store(uint32_t handle,uint32_t event)
{
    scene_latched_attack_clear(handle);
    for(uint32_t i=0;i<SCENE_LATCHED_ATTACKS;i++)if(!scene_latched_attacks[i].handle){
        scene_latched_attacks[i].handle=handle;scene_latched_attacks[i].event=event;return;
    }
}
static int scene_latched_attack_tick(campaign_npc_body *o,void *context)
{
    uint32_t event=0,i;int status;
    for(i=0;i<SCENE_LATCHED_ATTACKS;i++)if(scene_latched_attacks[i].handle==o->registration.handle)break;
    if(i==SCENE_LATCHED_ATTACKS||!scene_latched_attacks[i].handle||campaign_npc_ai_suppressed(o))return RF_OK;
    event=scene_latched_attacks[i].event;scene_latched_attacks[i].handle=0;
    if(!(o->damage.effects.health>0))return RF_OK;
    for(i=0;i<campaign_events.count;i++) {
        const rf_runtime_event *e=campaign_events.items+i;
        if(!e->authored||e->authored->record.uid!=event)continue;
        status=campaign_script_attack(context,&e->authored->record,e->links,1);
        return status==RF_NOT_FOUND?RF_OK:status;
    }
    return RF_OK;
}
#endif
