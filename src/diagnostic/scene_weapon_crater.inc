#ifndef RF_SCENE_WEAPON_CRATER_INC
#define RF_SCENE_WEAPON_CRATER_INC
/* What follows when a weapon opens the ground (4c532b, 4c6c1a), and the burst
 * of the shoulder cannon. Include after scene_explosion_terrain.
 *   4c0160 triggers that answer to craters, those of kind 5, fire where the
 *          weapon is in them, once (4c0050).
 *   4c5410 the camera shakes within 10 units; the cannon has a shake of its own.
 *   4c4cfd a cannon shot bursts: a shake within 33.3 units of the eye, and
 *          within 50 a pale flash, strong where one looks at it. */
uint32_t rf_scene_weapon_crater[4]; /* craters, triggers, shakes, flashes */
static int scene_crater_triggers(scene_stream *s,uint32_t frame,const float point[3])
{
    campaign_activation_context context={campaign_blackout_now,frame,&s->particles};
    float seconds=(float)campaign_blackout_now*.001f;uint32_t i,k,clock_bits;int status;
    memcpy(&clock_bits,&seconds,4);
    for(i=0;i<campaign_triggers.count;i++) {
        rf_runtime_trigger *t=campaign_triggers.items+i;const rf_trigger_volume *v=&t->volume;uint32_t fired=0;double d=0;
        if(!t->authored || t->authored->record.value_byte!=5 || (t->state.flags&0x10u) || (t->activation.object_flags&2u))continue;
        if(v->shape==0) {
            for(k=0;k<3;k++){double x=(double)point[k]-v->center[k];d+=x*x;}
            if(d>(double)v->radius*v->radius)continue;
        } else if(v->shape==1) { /* 507a50 */
            for(k=0;k<3;k++) {
                uint32_t n;d=0;for(n=0;n<3;n++)d+=((double)point[n]-v->center[n])*v->matrix[k][n];
                if(fabs(d)>.5*v->size[k])break;
            }
            if(k<3)continue;
        }
        status=rf_runtime_trigger_fire_links(&campaign_triggers,t->handle,UINT32_MAX,context.now,clock_bits,0,0,campaign_link_effect,&context,&fired);
        if(status)return status;
        if(fired){t->state.flags|=0x50u;++rf_scene_weapon_crater[1];}
    }
    return RF_OK;
}
static int32_t scene_crater_now(uint32_t frame){return (int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD);}
static int scene_weapon_terrain(scene_stream *s,uint32_t frame,const rf_weapon_flight_contact *contact,float crater_radius,uint32_t shakes)
{
    rf_geomod_region_result region;uint32_t k;double d=0;int status=scene_explosion_terrain(s,frame,contact,crater_radius);
    if(status)return status;
    /* Where the level lets the ground open the original has its crater; what of
     * it this port cannot cut still counts. */
    if(contact->object!=UINT32_MAX || !(crater_radius>=1.f))return RF_OK;
    if(!scene_explosion_carved && (rf_geomod_regions_prepare(s->terrain_regions,s->terrain_region_count,s->terrain_default_hardness,
        contact->hit.point,1,&region) || !region.hardness.allowed))return RF_OK;
    ++rf_scene_weapon_crater[0];
    status=scene_crater_triggers(s,frame,contact->hit.point);if(status)return status;
    for(k=0;k<3;k++){double x=(double)contact->hit.point[k]-scene_actor_body.state.position[k];d+=x*x;}
    if(shakes && d<100 && !rf_scene_player_feedback(campaign_player_object.handle,.003f,.75f,scene_crater_now(frame)))++rf_scene_weapon_crater[2];
    return RF_OK;
}
/* 4c4d32..4c4df1: alpha 32, more in front of the eye. */
static uint32_t scene_cannon_flash(const float point[3],const float eye[3],const float forward[3],float *distance)
{
    double length=0,ahead=0;uint32_t k;int alpha;
    for(k=0;k<3;k++){double x=(double)point[k]-eye[k];length+=x*x;ahead+=x*forward[k];}
    length=sqrt(length);*distance=(float)length;if(!(length<50))return 0;
    ahead=length>0?ahead/length:1;if(ahead<0)return 32;
    alpha=32-(int)((1-length*.02f)*(ahead+ahead)*-255);return alpha>255?255u:(uint32_t)alpha;
}
static void scene_cannon_burst(const float point[3],uint32_t frame)
{
    float distance;uint32_t alpha=scene_cannon_flash(point,rf_scene_gameplay_eye,(const float *)actor_look.eye_orientation+6,&distance);
    if(distance<33.3f)(void)rf_scene_player_feedback(campaign_player_object.handle,.003f,1.25f,scene_crater_now(frame));
    if(alpha && !rf_screen_flash_set(&campaign_player_flash,255,255,192,alpha))++rf_scene_weapon_crater[3];
}
#endif
