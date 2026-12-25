#ifndef RF_SCENE_TRIGGER_EXTRA_INCLUDED
#define RF_SCENE_TRIGGER_EXTRA_INCLUDED
/* Three authored trigger kinds besides the ordinary walk-in/use ones.
 *  - Attached (record fields[1], runtime +300): 4bf8a8 moves the trigger to the
 *    linked object's position/orientation every frame, disables it (bit 0x10)
 *    while that object is hidden and enables it again afterwards; it goes away
 *    with the object.
 *  - Use clutter (fields[2], runtime +304): 4c06d0 rejects the trigger once the
 *    linked prop no longer exists.
 *  - Shot (flag bit 2): 48be00/4c06d0 accept only a projectile fired by the
 *    player, whose path crosses the volume. The projectile is not stopped.
 * Dwell on a shot trigger is not modelled (none is authored). Include after
 * campaign_link_effect; the lookups are defined with their owners. */
static int campaign_clutter_uid_life(uint32_t uid,uint32_t *present,uint32_t *alive);
/* 0: no such character here; 1: gone, dead or hidden; 2: present. */
static uint32_t scene_trigger_attached_pose(uint32_t uid,float position[3],float orientation[9]);
uint32_t rf_scene_trigger_extra[4]; /* attached present, prop rejected, shot tests, shot fired */
static void scene_trigger_attached_tick(void)
{
    uint32_t i;float position[3],basis[9];
    rf_scene_trigger_extra[0]=0;
    for(i=0;i<campaign_triggers.count;i++) {
        rf_runtime_trigger *t=campaign_triggers.items+i;uint32_t state;
        if(t->authored->record.fields[1]==UINT32_MAX || (t->activation.object_flags&2u))continue;
        state=scene_trigger_attached_pose(t->authored->record.fields[1],position,basis);
        if(state==1){t->state.flags|=16u;continue;}
        if(state!=2)continue;
        ++rf_scene_trigger_extra[0];t->state.flags&=~16u;
        memcpy(t->volume.center,position,12);memcpy(t->volume.matrix,basis,36);
    }
}
static uint32_t scene_trigger_prop_gone(uint32_t uid)
{
    uint32_t present=0,alive=0;
    if(uid==UINT32_MAX || campaign_clutter_uid_life(uid,&present,&alive)!=RF_OK || (present && alive))return 0;
    ++rf_scene_trigger_extra[1];return 1;
}
/* One flown segment of a player's projectile. */
static int scene_trigger_shot(scene_stream *stream,uint32_t frame,const float from[3],const float to[3])
{
    campaign_activation_context context={campaign_blackout_now,frame,&stream->particles};
    float seconds=(float)campaign_blackout_now*.001f,end[3],delta[3],length=0;uint32_t i,k,clock_bits,walled=0,clipped=0;int status;
    memcpy(&clock_bits,&seconds,4);
    for(i=0;i<campaign_triggers.count;i++) {
        rf_runtime_trigger *t=campaign_triggers.items+i;const rf_trigger_volume *v=&t->volume;
        uint32_t flags=t->state.flags,hit=0,fired=0;int expired;
        if(!(flags&2u) || (flags&(1u|0x80u|0x58u)) || (t->activation.object_flags&2u))continue;
        if(t->authored->record.value_byte==2 || t->authored->record.value_byte==4)continue;
        if(t->activation.limit!=-1 && (int32_t)t->state.count>=t->activation.limit)continue;
        if(scene_trigger_prop_gone(t->authored->record.fields[2]))continue;
        status=rf_timer_expired(t->state.deadline,context.now,&expired);if(status)return status;
        if(!expired)continue;
        if(!clipped) {
            rf_collision_solid_hit wall;clipped=1;
            status=rf_geometry_collision_ray(stream->collision,&campaign_movers,from,to,0x26,&wall,&walled);if(status)return status;
            for(k=0;k<3;k++){end[k]=walled?from[k]+(to[k]-from[k])*wall.hit.fraction:to[k];delta[k]=end[k]-from[k];length+=delta[k]*delta[k];}
        }
        ++rf_scene_trigger_extra[2];
        if(v->shape==0) {
            float along=0,distance=0;
            for(k=0;k<3;k++)along+=(v->center[k]-from[k])*delta[k];
            along=length>0?along/length:0;if(along<0)along=0;if(along>1)along=1;
            for(k=0;k<3;k++){float d=from[k]+delta[k]*along-v->center[k];distance+=d*d;}
            hit=distance<=v->radius*v->radius;
        } else {
            status=rf_trigger_box_contact(v->center,v->matrix,v->size,flags,from,from,end,&hit);if(status)return status;
        }
        if(!hit)continue;
        status=rf_runtime_trigger_fire_links(&campaign_triggers,t->handle,UINT32_MAX,context.now,clock_bits,0,0,
            campaign_link_effect,&context,&fired);
        if(status)return status;
        if(fired){t->state.flags|=64u;++rf_scene_trigger_extra[3];}
    }
    return RF_OK;
}
#endif
