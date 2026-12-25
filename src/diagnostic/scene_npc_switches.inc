#ifndef RF_SCENE_NPC_SWITCHES_INCLUDED
#define RF_SCENE_NPC_SWITCHES_INCLUDED
/* 464010 publishes the per-character designer switches on the new entity. The
 * three port views of entity 7d0 and the three of 810 stay coherent. Include
 * after campaign_npc_body and before campaign_npc_bodies_open. */
static void scene_npc_switches_load(uint32_t slot,campaign_npc_body *o)
{
    uint32_t s=0,orders=0,flags=0,extra=0;
    if(rf_scene_mp[0]||slot>=campaign_seeds.records.count||
       rf_level_entity_switches_read(campaign_seeds.records.items+slot,&s))return;
    if(s&RF_ENTITY_SWITCH_ONLY_PLAYER)orders|=0x80u;
    if(s&RF_ENTITY_SWITCH_DEAF)orders|=0x800u;
    if(s&RF_ENTITY_SWITCH_IGNORE_TERRAIN)orders|=0x1000u;
    if(s&RF_ENTITY_SWITCH_HOLSTERED)orders|=0x300u;
    if(s&RF_ENTITY_SWITCH_READY){orders=(orders|1u)&~0x100u;flags|=0x10u;}
    if(s&RF_ENTITY_SWITCH_FADE_CORPSE)flags|=0x4000000u;
    if(s&RF_ENTITY_SWITCH_PERFECT_AIM)extra|=4u;
    if(s&RF_ENTITY_SWITCH_KEEP_CORPSE)extra|=8u;
    if(s&RF_ENTITY_SWITCH_NEVER_FLEE)extra|=0x10u;
    if(s&RF_ENTITY_SWITCH_NEVER_LEAVE)extra|=0x80u;
    o->view.flags_7d0|=orders;o->firing.flags_7d0|=orders;o->ai_mode.flags_530|=orders;
    o->view.flags_810|=flags;o->damage.effects.flags_810|=flags;o->firing.flags_810|=flags;
    o->view.flags_814|=extra;o->damage.effects.flags_814|=extra;
    if(orders&0x100u)o->pain.ai_timer=o->unholster.deadline_518=-1; /* 408f00: both timers disabled */
}
#endif
