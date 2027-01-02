#ifndef RF_SCENE_VEHICLE_RAM_INCLUDED
#define RF_SCENE_VEHICLE_RAM_INCLUDED
/* RF.exe 427550 when a vehicle hits the level itself. An APC driven head-on
 * into a wall at over nine tenths of its speed (squared) punches its own
 * shape through at the bumper and takes 75 damage (42764d); a Driller that
 * meets drillable rock at over 3 units a second blasts a crater twice its
 * size, takes 100 and shakes its driver (42772b, 42776a). The collision
 * solver records the contact; the tick applies it after the step. */
uint32_t rf_scene_vehicle_crashes; /* hard landings */
uint32_t rf_scene_vehicle_ram[6]; /* APC hits, Driller hits, craters, damaged handle, frame, status */
static int scene_vehicle_ram_damage(uint32_t handle,const rf_damage_request *request,uint32_t frame)
{
    scene_driller_damage_runtime *runtime=scene_driller_damage_owner;uint32_t i,clock;float amount=0,seconds=(float)frame/60;int status;
    if(scene_driller_damage_runtime_valid(runtime) && runtime->damage.state.effects.handle==handle)
        return scene_driller_damage_runtime_receive(runtime,handle,request,frame,&amount);
    for(i=0;i<campaign_passive_vehicle_count;i++) {
        scene_passive_vehicle *o=campaign_passive_vehicles+i;combat_feedback feedback={(int32_t)((uint64_t)frame*1000/60),0};
        rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
            combat_random,combat_notify,combat_playing,combat_play,&feedback};
        if(o->handle!=handle || o->damage.destroyed)continue;
        memcpy(&clock,&seconds,4);
        status=scene_driller_damage_receive(&o->damage,request,1,clock,0,&effects,scene_passive_vehicle_destroy,o,&amount);
        return status?status:feedback.status;
    }
    return RF_OK;
}
/* 4278e0: "Sub Hit" at the contact, not again while it still sounds. */
uint32_t rf_scene_vehicle_thud[2]; /* hits, sounds */
static int scene_vehicle_thud(scene_vehicle_ram *ram)
{
    campaign_pain_audio_context audio={&combat_sound_random,RF_OK,rf_scene_weapon_audio,0};int32_t sample;
    if(!ram->thud)return RF_OK;
    ram->thud=0;++rf_scene_vehicle_thud[0];
    if(campaign_contact_sound_group<0 || (ram->voice>0 && campaign_pain_audio_playing(&audio,ram->voice-1)))return audio.status;
    sample=campaign_pain_audio_resolve(&audio,campaign_contact_sound_group);
    ram->voice=campaign_pain_audio_play_voice(&audio,ram->thud_at,sample)+1;
    if(ram->voice>0)++rf_scene_vehicle_thud[1];
    return audio.status;
}
static int scene_vehicle_ram_flush(scene_stream *s,uint32_t frame,scene_vehicle_ram *ram,uint32_t handle,
    const rf_vehicle_rigid_state *body,float radius,const rf_static_model_tags *tags,uint32_t driven)
{
    rf_weapon_flight_contact contact;rf_damage_request request={75,UINT32_MAX,-1,0,UINT32_MAX,0};
    rf_geomod_template *shape=&scene_vehicle_ram_shape;uint32_t route=ram->route,i,accepted=0;int status=RF_OK,post=0;
    status=scene_vehicle_thud(ram);if(status)return status;
    if(ram->crash>0) {
        /* 49cd80: landing on the hull hurts a vehicle twice as much as a person. */
        rf_damage_request crash={0,UINT32_MAX,9,0,UINT32_MAX,0};uint32_t eligible;
        status=rf_entity_impact_damage(ram->crash,1,0,1,0,&crash.amount,&eligible);ram->crash=0;if(status)return status;
        if(eligible){++rf_scene_vehicle_crashes;status=scene_vehicle_ram_damage(handle,&crash,frame);if(status)return status;}
    }
    if(!route)return RF_OK;
    ram->route=0;memset(&contact,0,sizeof(contact));rf_scene_vehicle_ram[3]=handle;rf_scene_vehicle_ram[4]=frame;
    memcpy(contact.hit.point,ram->hit.contact.point,12);memcpy(contact.hit.normal,ram->hit.contact.normal,12);
    contact.hit.fraction=ram->hit.contact.fraction;contact.object=UINT32_MAX;contact.room=ram->hit.room;contact.face=ram->hit.face;
    if(route==RF_CONTACT_SURFACE_APC) {
        ++rf_scene_vehicle_ram[0];
        for(i=0;tags && shape->face_count && i<tags->count;i++)if(!strcmp(tags->items[i].name,"bumper_1")) {
            float pose[12];
            status=rf_static_model_tag_place(tags,(int32_t)i,body->orientation,body->position,pose);if(status)break;
            /* Flags 0x1e: the APC's own basis and the shape at its own size. */
            status=scene_driller_excavate(s,frame,shape,&contact,pose+9,body->orientation,radius,0x1e,&accepted,&post);
            if(status==RF_NOT_FOUND)status=RF_OK;
            break;
        }
    } else {
        ++rf_scene_vehicle_ram[1];
        status=scene_explosion_terrain(s,frame,&contact,radius+radius);
        request=(rf_damage_request){100,handle,0,0,UINT32_MAX,0};
    }
    rf_scene_vehicle_ram[2]+=accepted;rf_scene_vehicle_ram[5]=(uint32_t)status;
    if(status && status!=RF_NOT_FOUND)return status;
    status=scene_vehicle_ram_damage(handle,&request,frame);if(status)return status;
    if(route==RF_CONTACT_SURFACE_DRILLER && driven) {
        status=rf_scene_player_feedback(campaign_player_object.handle,.9950000047683716f,.5f,(int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD));
        if(status==RF_NOT_FOUND)status=RF_OK;
        scene_hurt_by(2,contact.hit.normal);(void)scene_hurt_spend(scene_actor_body.state.orientation);
    }
    return status;
}
#endif
