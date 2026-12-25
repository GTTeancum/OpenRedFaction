#ifndef RF_SCENE_PROP_ATTACK_INCLUDED
#define RF_SCENE_PROP_ATTACK_INCLUDED
/* Attack (4bcac0) takes the first linked object of any kind as the target, so
 * a character can be ordered to shoot a prop or a pickup (L18S1 8559, L18S2
 * 8579). 403d10 lets go of a target that is gone or has no health. The port
 * carries the order on the Shoot_At owner, aimed at the prop, and ends it when
 * the prop is gone, an enemy hurts the character, or it sees the player as an enemy
 * (the last is ours; the original keeps shooting at a prop that has health).
 * Include after scene_ai_sight_rules.inc. */
uint32_t rf_scene_prop_attack[4]; /* started, ended, last event, last reason: 1 gone, 2 hurt, 3 enemy seen */
/* First linked prop or pickup of an Attack event. NOT_FOUND: no such link. */
static int scene_prop_attack_target(uint32_t uid,float point[3],uint32_t *alive)
{
    const scene_stream *stream=scene_actor_collision_owner;uint32_t i,j,k;
    for(i=0;i<campaign_events.count;i++) {
        const rf_runtime_event *e=campaign_events.items+i;
        if(!e->authored||e->authored->record.uid!=uid)continue;
        if(strcmp(e->authored->record.type,"Attack")||(e->authored->record.link_count&&!e->authored->links))return RF_NOT_FOUND;
        for(j=0;j<e->authored->record.link_count;j++) {
            uint32_t link=e->authored->links[j],present;
            for(k=0;campaign_clutter_bodies&&k<campaign_clutter_records.count;k++)
                if(campaign_clutter_records.items[k].uid==link&&campaign_clutter_bodies[k]) {
                    memcpy(point,campaign_clutter_records.items[k].position,12);
                    if(campaign_clutter_uid_life(link,&present,alive)!=RF_OK)
                        *alive=!(campaign_clutter_bodies[k]->state.flags&2u);
                    return RF_OK;
                }
            for(k=0;stream&&k<stream->pickups.count;k++)if(stream->pickups.items[k].uid==link) {
                memcpy(point,stream->pickups.items[k].position,12);
                *alive=!stream->pickup_taken[k];return RF_OK;
            }
        }
        return RF_NOT_FOUND;
    }
    return RF_NOT_FOUND;
}
static int scene_prop_attack_order(campaign_npc_body *o,uint32_t uid,const float point[3],uint32_t on)
{
    static rf_level_event order; /* 1.2 KB: kept off the console's stack */
    rf_level_link_target link={o->registration.handle,1,0};
    order.uid=uid;order.link_count=1;memcpy(order.position,point,12);
    return campaign_script_shoot_at(NULL,&order,&link,on);
}
static int scene_prop_attack_start(campaign_npc_body *o,uint32_t uid)
{
    float point[3];uint32_t alive=0;int status=scene_prop_attack_target(uid,point,&alive);
    if(status)return status;
    if(!alive)return RF_NOT_FOUND;
    status=scene_prop_attack_order(o,uid,point,1);if(status)return status;
    ++rf_scene_prop_attack[0];rf_scene_prop_attack[2]=uid;return RF_OK;
}
static int scene_prop_attack_tick(campaign_npc_body *o,uint32_t slot,uint32_t frame,const float player_eye[3])
{
    float point[3],ray[3],distance;const float *origin;
    uint32_t i,alive=0,reason=0,blocked=1;int status;
    if(!o->script_shoot.active||!o->registration.view||o->damage.effects.health<=0)return RF_OK;
    if(scene_prop_attack_target(o->script_shoot.event,point,&alive)!=RF_OK)return RF_OK; /* a real Shoot_At */
    if(o->combat_scripted!=3) { /* 407fb0: hurt by an enemy, which is now the target */
        o->script_shoot.active=0;++rf_scene_prop_attack[1];rf_scene_prop_attack[3]=2;return RF_OK;
    }
    if(!alive)reason=1;
    else if((frame+slot)%18==0&&scene_sight_player_candidate(o,100.f,frame,&distance)&&
       scene_sight_cone(o,scene_actor_body.state.position)) {
        origin=scene_sight_origin(o);for(i=0;i<3;i++)ray[i]=player_eye[i]-origin[i];
        status=combat_obstructed(scene_actor_collision_owner,origin,ray,&blocked);if(status)return status;
        if(!blocked)reason=3;
    }
    if(!reason)return RF_OK;
    status=scene_prop_attack_order(o,o->script_shoot.event,point,0);if(status&&status!=RF_NOT_FOUND)return status;
    ++rf_scene_prop_attack[1];rf_scene_prop_attack[3]=reason;return RF_OK;
}
#endif
