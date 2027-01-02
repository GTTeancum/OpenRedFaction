#ifndef RF_SCENE_AI_USUAL_WEAPON_INCLUDED
#define RF_SCENE_AI_USUAL_WEAPON_INCLUDED
/* 425700: back to the weapon the character's class starts with, given to it
 * loaded if it has none (4030d0), and half a second before it may shoot. */
static int scene_npc_usual_weapon(uint32_t slot,uint32_t frame,uint32_t *changed)
{
    campaign_npc_body *owner;uint32_t cls;int32_t weapon;int status;
    if(!changed || !campaign_npc_bodies || slot>=campaign_npc_body_count || !campaign_seeds.items)return RF_RANGE;
    *changed=0;owner=campaign_npc_bodies+slot;cls=campaign_seeds.items[slot].class_index;
    if(cls>=campaign_seeds.class_count || !campaign_base_motions.classes)return RF_RANGE;
    weapon=campaign_base_motions.classes[cls].default_weapons.primary;
    if(weapon<0 || weapon>=64 || (uint32_t)weapon>=campaign_weapon_supply.names.count)return RF_NOT_FOUND;
    if(weapon!=owner->view.weapons[0]) {
        status=rf_weapon_acquire_sp(&owner->inventory,campaign_weapon_supply.definitions+weapon,weapon,-1);if(status)return status;
        status=campaign_enemy_weapon_switch(slot,weapon);if(status)return status;
        *changed=1;
    }
    owner->combat_due=frame+30;return RF_OK;
}
/* 425280: nobody but the player runs out. An empty rocket launcher or shoulder
 * cannon is put away, any other reserve is full again. */
static int scene_npc_out_of_ammo(uint32_t slot,uint32_t frame,uint32_t *changed)
{
    campaign_npc_body *owner=campaign_npc_bodies+slot;const int32_t weapon=owner->view.weapons[0];
    const rf_weapon_acquire_definition *ammo;
    *changed=0;
    if(weapon<0 || weapon>=64 || (uint32_t)weapon>=campaign_weapon_supply.names.count)return RF_RANGE;
    if(rf_scene_mp[0])return campaign_enemy_ammo_fallback(slot,changed);
    ammo=campaign_weapon_supply.definitions+weapon;
    if(weapon==campaign_rocket_id || weapon==campaign_fusion_id || weapon==campaign_grenade_id) { /* grenades: 425c79 */
        int status=scene_npc_usual_weapon(slot,frame,changed);
        return status==RF_NOT_FOUND?campaign_enemy_ammo_fallback(slot,changed):status;
    }
    if(ammo->ammo_type<0 || ammo->ammo_type>=32 || ammo->capacity<=0)return campaign_enemy_ammo_fallback(slot,changed);
    owner->inventory.reserve[ammo->ammo_type]=ammo->capacity;return RF_OK;
}
/* 401701: no rocket or cannon shot at a target within half its blast, which
 * also changes the weapon, nor when a wall or something big stands within the
 * blast on the way. Grenades are put away within four units. */
static int scene_npc_blast_hold(scene_stream *stream,uint32_t slot,uint32_t frame,const float target[3],const float eye[3],uint32_t *hold)
{
    campaign_npc_body *owner=campaign_npc_bodies+slot;const int32_t weapon=owner->view.weapons[0];
    double distance=0;uint32_t k,changed;int status;
    const float blast=weapon==campaign_rocket_id?campaign_rocket.damage_radius:weapon==campaign_fusion_id?campaign_fusion.damage_radius:0;
    *hold=0;
    for(k=0;k<3;k++){double d=(double)target[k]-owner->body.state.position[k];distance+=d*d;}
    if(blast>0) {
        float origin[3],ray[3],fraction;uint32_t prop;
        if(distance<(double)blast*blast*.25) {
            status=scene_npc_usual_weapon(slot,frame,&changed);if(status && status!=RF_NOT_FOUND)return status;
            *hold=1;return RF_OK;
        }
        for(k=0;k<3;k++)ray[k]=eye[k]-owner->eye_position[k];
        {float length=sqrtf(ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2]);if(!(length>0))return RF_OK;for(k=0;k<3;k++)ray[k]*=blast/length;}
        scene_npc_shot_line(owner,weapon,UINT32_MAX,eye,0,origin,ray);
        status=combat_obstructed(stream,origin,ray,hold);if(status || *hold)return status;
        status=campaign_clutter_firearm_select(origin,ray,1,&prop,&fraction);if(status)return status;
        if(prop!=UINT32_MAX && campaign_clutter_bodies[prop]->body.state.bounds.radius>=1.2999999523162842f)*hold=1;
    } else if(weapon==campaign_grenade_id && distance<16) {
        status=scene_npc_usual_weapon(slot,frame,&changed);if(status && status!=RF_NOT_FOUND)return status;
        *hold=changed;
    }
    return RF_OK;
}
#endif
