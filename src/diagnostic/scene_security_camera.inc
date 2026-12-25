#ifndef RF_SCENE_SECURITY_CAMERA_INCLUDED
#define RF_SCENE_SECURITY_CAMERA_INCLUDED
/* Security cameras ("camera2"), single player. Include after the alarm runner,
 * the sight rules and the fear reactions.
 *
 *  464010: an authored Waiting camera2 runs in mode 15 (404700), an authored
 *    Motion Detection one in mode 11 (404290).
 *  404360: without a target it turns between two authored yaw limits around its
 *    placed heading: heads for one, and once aligned (dot >= 0.99) rests 4 s
 *    before heading for the other. More than 180 degrees apart it keeps
 *    turning. Limits are degrees at entity+54c/+550.
 *  404700: unless neutral, every 600/450/300/200 ms (593e24 by difficulty) it
 *    looks for a hostile target within 30.0 by the 401de0 rules. Finding one
 *    makes it aim at it. For the player it also sounds its persona's $Alert,
 *    sends every waiting or patrolling actor naming it (entity+768) after the
 *    player (4048b0) and fires its Alarm event (entity+76c, type 0x2e).
 *  A target it cannot see beyond 20.0 is dropped, and it may alert again.
 *
 * Cameras are static fixtures: scene_turret_cameras_open appends them after the
 * authored and generated turrets, which gives them drawing, collision, damage,
 * the death effect and their UID, and leaves the saved turret rows unchanged.
 * Port policy: only the player is a target. Nothing here is saved; after a load
 * a camera is whole again and starts from its placed heading. */
enum {SCENE_SECURITY_CAMERA_LIMIT=24};
typedef struct scene_security_camera {
    uint32_t handle,uid,seed,event,look_due,sight_due,rest_due;int32_t low,high;
    float cone,angles[2],placed[2];rf_angular_velocity_state angular;
    uint8_t mode,upper,target,visible,rested,pad[3];
} scene_security_camera;
static scene_security_camera scene_security_cameras[SCENE_SECURITY_CAMERA_LIMIT];
static uint32_t scene_security_camera_count,scene_security_camera_ready;
static uint32_t scene_security_camera_links[RF_CAMPAIGN_ACTOR_SLOTS]; /* entity+768 */
/* cameras, turns, sightings, guards sent, alarms fired, lost, limits hit, last uid */
uint32_t rf_scene_security_camera[8];
static void scene_security_camera_reset(void)
{
    memset(scene_security_cameras,0,sizeof(scene_security_cameras));
    memset(rf_scene_security_camera,0,sizeof(rf_scene_security_camera));
    scene_security_camera_count=scene_security_camera_ready=0;
}
static void scene_security_camera_open(void)
{
    scene_security_camera_ready=1;
    for(uint32_t i=0;i<RF_CAMPAIGN_ACTOR_SLOTS;i++)scene_security_camera_links[i]=UINT32_MAX;
    for(uint32_t i=0;i<campaign_seeds.records.count&&i<RF_CAMPAIGN_ACTOR_SLOTS;i++){
        rf_level_entity_camera authored;
        if(!rf_level_entity_camera_read(campaign_seeds.records.items+i,&authored))scene_security_camera_links[i]=authored.alert_uid;
    }
    for(uint32_t i=0;i<scene_turret_count;i++){
        scene_turret_owner *o=scene_turrets+i;scene_security_camera *c;rf_level_entity_camera authored;rf_level_entity_ai ai;
        const rf_level_owned_entity *record=campaign_seeds.records.items+o->seed;
        if(o->uid==UINT32_MAX||o->seed>=campaign_seeds.records.count||strcmp(record->record.class_name,"camera2")||
           rf_level_entity_camera_read(record,&authored)||rf_level_entity_ai_read(record,&ai)||(ai.mode!=1&&ai.mode!=4))continue;
        if(scene_security_camera_count==SCENE_SECURITY_CAMERA_LIMIT){++rf_scene_security_camera[6];return;}
        c=scene_security_cameras+scene_security_camera_count++;
        c->handle=o->registration.handle;c->uid=o->uid;c->seed=o->seed;c->event=authored.event_uid;c->mode=(uint8_t)ai.mode;
        c->low=authored.minimum_yaw;c->high=authored.maximum_yaw;c->cone=cosf((float)ai.fov_degrees*.00872664626f);
        c->placed[0]=asinf(fmaxf(-1.f,fminf(1.f,o->basis[7])));c->placed[1]=atan2f(o->basis[6],o->basis[8]);
        ++rf_scene_security_camera[0];
    }
}
/* 40cb50 with the class turn rate and acceleration: heading about the world
 * vertical, then pitch about the camera's own side axis. */
static int scene_security_camera_turn(scene_turret_owner *o,scene_security_camera *c,const float to[3])
{
    const rf_entity_seed_class *cls=campaign_seeds.classes+o->class_index;const float dt=1.f/60.f,rate=cls->rotation.maximum_velocity;
    const float *placed=campaign_seeds.records.items[c->seed].record.orientation[0];
    float length=sqrtf(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]),error[2],command[3]={0},turned[9],s,k;int status;
    if(!isfinite(length)||length<.01f||!(rate>0))return RF_OK;
    error[0]=asinf(fmaxf(-1.f,fminf(1.f,to[1]/length)))-c->placed[0]-c->angles[0];
    error[1]=scene_turret_angle_error(scene_turret_angle_error(atan2f(to[0],to[2]),c->placed[1]),c->angles[1]);
    for(uint32_t i=0;i<2;i++)command[i]=fmaxf(-1.f,fminf(1.f,error[i]/(rate*dt)));
    status=rf_angular_velocity_step(&c->angular,command,rate,cls->rotation.acceleration,1,dt,0,1);if(status)return status;
    for(uint32_t i=0;i<2;i++){
        float step=c->angular.velocity[i]*dt;
        if(step*error[i]>=0&&fabsf(step)>=fabsf(error[i])){step=error[i];c->angular.velocity[i]=0;}
        c->angles[i]+=step;if(i)c->angles[i]=scene_turret_angle_error(c->angles[i],0);
    }
    s=sinf(c->angles[1]);k=cosf(c->angles[1]);
    for(uint32_t i=0;i<9;i+=3){
        turned[i]=placed[i]*k+placed[i+2]*s;turned[i+1]=placed[i+1];turned[i+2]=placed[i+2]*k-placed[i]*s;}
    s=sinf(c->angles[0]);k=cosf(c->angles[0]);memcpy(o->basis,turned,12);
    for(uint32_t i=0;i<3;i++){o->basis[3+i]=turned[3+i]*k-turned[6+i]*s;o->basis[6+i]=turned[6+i]*k+turned[3+i]*s;}
    ++rf_scene_security_camera[1];return RF_OK;
}
static int scene_security_camera_sweep(scene_turret_owner *o,scene_security_camera *c,uint32_t frame)
{
    const int64_t range=(int64_t)c->high-c->low;const float *placed=campaign_seeds.records.items[c->seed].record.orientation[2];
    float angle,s,k,want[3];int status;
    if(range<=0)return RF_OK;
    if(range>180)return scene_security_camera_turn(o,c,o->basis); /* aim to its own side */
    if(c->rested&&frame<c->rest_due)return RF_OK;
    c->rested=0;
    angle=(float)(c->upper?c->high:c->low)*.0174532924f;s=sinf(angle);k=cosf(angle);
    want[0]=placed[0]*k+placed[2]*s;want[1]=placed[1];want[2]=placed[2]*k-placed[0]*s;
    status=scene_security_camera_turn(o,c,want);if(status)return status;
    if(want[0]*o->basis[6]+want[1]*o->basis[7]+want[2]*o->basis[8]>=.99f){
        c->rested=1;c->rest_due=frame+240u;c->upper^=1u;memset(&c->angular,0,sizeof(c->angular));}
    return RF_OK;
}
static uint32_t scene_security_camera_guards(uint32_t uid,uint32_t frame)
{
    uint32_t count=0;
    for(uint32_t i=0;i<campaign_npc_body_count&&i<RF_CAMPAIGN_ACTOR_SLOTS;i++){
        campaign_npc_body *o=campaign_npc_bodies+i;
        if(scene_security_camera_links[i]!=uid||!scene_sight_listener(o,NULL)||
           !scene_sight_hostile(o->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation))continue;
        scene_sight_take_target(o,campaign_player_object.handle,frame);++count;
    }
    return count;
}
static void scene_security_camera_voice(const scene_turret_owner *o)
{
    campaign_pain_audio_context audio={&scene_npc_use_random,0,rf_scene_npc_use_audio,0};int32_t sample;
    if(scene_security_camera_alert<0||(o->damage.effects.flags_814&0x200u))return;
    sample=campaign_pain_audio_resolve(&audio,scene_security_camera_alert);
    if(!audio.status&&sample>=0&&(uint32_t)sample<campaign_audio_bank.count)(void)campaign_sound_start(sample,o->position,1,0,1,0);
}
/* 401de0 for the player as the only candidate. */
static uint32_t scene_security_camera_sees(const scene_turret_owner *o,const scene_security_camera *c,const float eye[3],uint32_t frame)
{
    float to[3],distance,dot=0;
    if((campaign_player_view.flags_810&1u)||
       !scene_sight_hostile(o->damage.effects.affiliation,campaign_player_damage.state.effects.affiliation))return 0;
    distance=scene_sight_distance(o->position,scene_actor_body.state.position);
    if(!(distance<30.f)||scene_sight_disguise_hides(NULL,distance,frame))return 0;
    if(c->mode==4&&!scene_sight_moving(scene_actor_body.state.velocity)&&
       (scene_sight_player_noise_frame==UINT32_MAX||frame-scene_sight_player_noise_frame>SCENE_SIGHT_NOISE_FRAMES))return 0;
    for(uint32_t j=0;j<3;j++){to[j]=scene_actor_body.state.position[j]-eye[j];dot+=to[j]*o->basis[6+j];}
    distance=sqrtf(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]);
    return isfinite(distance)&&distance>.01f&&dot>=c->cone*distance;
}
static int scene_security_camera_tick(scene_stream *stream,uint32_t frame)
{
    static const uint32_t period[4]={36,27,18,12};uint32_t player;
    if(!frame||rf_scene_mp[0]||rf_scene_dev_room_enabled||!stream||campaign_cutscene_runtime.active||campaign_endgame.phase||
       !campaign_seeds.records.items)return RF_OK;
    if(!scene_security_camera_ready)scene_security_camera_open();
    player=campaign_player_object.view==&campaign_player_view&&isfinite(campaign_player_damage.state.effects.health)&&
        campaign_player_damage.state.effects.health>0;
    for(uint32_t i=0;i<scene_security_camera_count;i++){
        scene_security_camera *c=scene_security_cameras+i;scene_turret_owner *o=scene_turret_lookup(c->handle);
        float eye[3];uint32_t affiliation,alive,clear=0;int status;
        if(!o)continue;
        status=scene_turret_target(c->handle,eye,&affiliation,&alive);if(status)return status;if(!alive)continue;
        if(c->target){
            float to[3];
            if(!player){c->target=0;continue;}
            if(frame>=c->sight_due){
                c->sight_due=frame+12u+scene_npc_fear_random(13);
                status=scene_npc_fear_clear(stream,eye,rf_scene_gameplay_eye,&clear);if(status)return status;
                c->visible=(uint8_t)clear;
            }
            if(!c->visible&&scene_sight_distance(o->position,scene_actor_body.state.position)>20.f){
                c->target=0;++rf_scene_security_camera[5];continue;}
            for(uint32_t j=0;j<3;j++)to[j]=scene_actor_body.state.position[j]-eye[j];
            status=scene_security_camera_turn(o,c,to);if(status)return status;
            continue;
        }
        status=scene_security_camera_sweep(o,c,frame);if(status)return status;
        if(!player||affiliation==1||frame<c->look_due)continue;
        c->look_due=frame+period[rf_scene_session_get_difficulty()&3];
        if(!scene_security_camera_sees(o,c,eye,frame))continue;
        status=scene_npc_fear_clear(stream,eye,rf_scene_gameplay_eye,&clear);if(status)return status;
        if(!clear)continue;
        c->target=c->visible=1;c->sight_due=frame+12u;
        ++rf_scene_security_camera[2];rf_scene_security_camera[7]=c->uid;
        if(c->mode!=1)continue; /* 4042c0 only watches */
        scene_security_camera_voice(o);
        rf_scene_security_camera[3]+=scene_security_camera_guards(c->uid,frame);
        {rf_runtime_event *event=scene_alarm_runner_event(c->event);rf_startup_events_report report={0};
         if(!event)continue;
         ++rf_scene_security_camera[4];
         /* Links may remove actors or change section: nothing here is reused. */
         return rf_runtime_event_fire(&campaign_triggers,event->handle,UINT32_MAX,UINT32_MAX,
             (int32_t)((uint64_t)frame*1000/60%RF_TIMER_PERIOD),&scene_gravity,&stream->particles,&campaign_forces,&report);}
    }
    return RF_OK;
}
#endif
