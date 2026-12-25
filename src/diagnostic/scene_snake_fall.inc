#ifndef SCENE_SNAKE_FALL_INC
#define SCENE_SNAKE_FALL_INC
/* 41ee40: classes with 728 bit 0x20 (Rock Snake, Big Snake) topple when they
 * die. 4b8, set at the death start (41fdc0) to 1600 ms (2000 for a radius over 6), is
 * the moment the body lands: from then on the player is crushed (1600 damage,
 * kind -1) if within 1.5 units (2.5 big) of the line from the snake's origin
 * along its facing for one radius, and the camera shakes (40e0b0, .003 for 1 s
 * or 1.25 s). The original repeats this until the death clip ends; the port
 * ends it one second after landing. */
typedef struct scene_snake_fall_row {uint32_t handle;float start[3],end[3];uint32_t big,left,seen,due;} scene_snake_fall_row;
static scene_snake_fall_row scene_snake_falls[4];
uint32_t rf_scene_snake_fall[4]; /* falls, landing ticks, crush hits, last status */
static void scene_snake_fall_reset(void){memset(scene_snake_falls,0,sizeof(scene_snake_falls));}
static int scene_snake_fall_land(scene_snake_fall_row *r,uint32_t frame)
{
    float along=0,length=0,d=0,reach=r->big?2.5f:1.5f,seconds=(float)frame/60,amount=0;uint32_t bits;int status;
    const float *at=scene_actor_body.state.position;int32_t now=(int32_t)(((uint64_t)frame*1000/60)%RF_TIMER_PERIOD);
    ++rf_scene_snake_fall[1];
    for(uint32_t k=0;k<3;k++){float v=r->end[k]-r->start[k];length+=v*v;along+=(at[k]-r->start[k])*v;}
    along=length>0?fmaxf(0,fminf(1,along/length)):0;
    for(uint32_t k=0;k<3;k++){float v=at[k]-(r->start[k]+(r->end[k]-r->start[k])*along);d+=v*v;}
    status=rf_scene_player_feedback(campaign_player_object.handle,.003f,r->big?1.25f:1.f,now);
    if(status&&status!=RF_NOT_FOUND)return status;
    if(d<reach*reach&&campaign_player_damage.state.effects.health>0){
        rf_damage_request request={0};combat_feedback feedback={now,0};
        rf_damage_effect_backend effects={combat_predicate,combat_uid,combat_source,combat_burn,
            combat_random,combat_notify,combat_playing,combat_play,&feedback};
        request.amount=1600.f;request.source=r->handle;request.kind=-1;request.auxiliary_uid=UINT32_MAX;
        memcpy(&bits,&seconds,4);++rf_scene_snake_fall[2];
        status=rf_scene_player_damage(campaign_player_object.handle,&request,1.f,bits,&effects,&amount);
        if(status)return status;if(feedback.status)return feedback.status;
    }
    return RF_OK;
}
static int scene_snake_fall_tick(uint32_t frame)
{
    int status=RF_OK;
    for(uint32_t i=0;i<campaign_npc_body_count;i++){
        campaign_npc_body *o=campaign_npc_bodies+i;scene_snake_fall_row *r=NULL;uint32_t cls;
        if(i>=campaign_seeds.records.count||!o->registration.handle)continue;
        cls=campaign_seeds.items[i].class_index;
        if(cls>=campaign_seeds.class_count||!(campaign_seeds.classes[cls].physics.flags2&0x20u))continue;
        for(uint32_t k=0;k<4;k++)if(scene_snake_falls[k].handle==o->registration.handle)r=scene_snake_falls+k;
        if(!(o->view.flags_810&1u)){ /* Only a snake seen alive can fall: a loaded save may hold a dead one. */
            for(uint32_t k=0;k<4&&!r;k++)if(!scene_snake_falls[k].handle){r=scene_snake_falls+k;r->handle=o->registration.handle;}
            continue;
        }
        if(!r||r->seen==2)continue;
        if(!r->seen){float radius=o->body.state.bounds.radius;
            if(!(radius>0)||!isfinite(radius)){r->seen=2;continue;}
            r->seen=1;r->big=radius>6.f;r->due=frame+(r->big?120:96);r->left=60;++rf_scene_snake_fall[0];
            for(uint32_t k=0;k<3;k++){r->start[k]=o->body.state.position[k];r->end[k]=r->start[k]+o->body.state.orientation[6+k]*radius;}
        }
        if(frame<r->due)continue;
        if(!r->left--){r->seen=2;continue;}
        status=scene_snake_fall_land(r,frame);if(status)break;
    }
    rf_scene_snake_fall[3]=(uint32_t)status;return status;
}
#endif
