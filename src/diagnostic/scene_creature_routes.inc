#ifndef RF_SCENE_CREATURE_ROUTES_INCLUDED
#define RF_SCENE_CREATURE_ROUTES_INCLUDED
/* Flying and swimming actors on routes. Original 40b6d0/40bb70 move every
 * actor along the same route owner; only the movement mode decides whether
 * height counts (42a060: 9, 11, 12, 13, 15 fly; 42a0a0: 4, 7 swim). */
static uint32_t scene_creature_mode(uint32_t slot)
{
    uint32_t m;
    if(slot>=16)return 0;m=campaign_modes[slot].index;
    return m==4||m==7||m==9||m==11||m==12||m==13||m==15;
}
/* The bounded three-dimensional mover owns bodies, not vehicles, turrets or
 * security cameras; those have their own owners. */
static uint32_t scene_creature_class(uint32_t index)
{
    const rf_entity_seed_class *c;uint32_t cls;
    if(!campaign_seeds.items||!campaign_seeds.classes||index>=campaign_seeds.records.count)return 0;
    cls=campaign_seeds.items[index].class_index;if(cls>=campaign_seeds.class_count)return 0;
    c=campaign_seeds.classes+cls;
    return !(c->physics.flags&(0x200u|0x400u|0x800u|0x1000u|0x2000u|0x100000u|0x400000u))&&c->physics.use_kind!=1;
}
static uint32_t scene_creature_owner(const campaign_npc_body *o)
{return !rf_scene_mp[0]&&scene_creature_mode(o->movement_slot)&&scene_creature_class((uint32_t)(o-campaign_npc_bodies));}
/* Slide along whatever stops a flying or swimming body, in three dimensions. */
static int scene_creature_slide(scene_stream *stream,campaign_npc_body *o,rf_physics_body_state *proposal,
    rf_geometry_body_hit *hit,uint32_t *blocked)
{
    rf_collision_body_sphere scratch[8];uint32_t pass,j;int status;
    for(pass=0;pass<2&&*blocked;pass++){
        const float *n=hit->contact.normal;float d[3],inward=0,length=0;
        for(j=0;j<3;j++){d[j]=proposal->next_position[j]-proposal->position[j];inward+=d[j]*n[j];length+=n[j]*n[j];}
        if(!(length>.0001f)||inward>=0)return RF_OK;
        for(j=0,inward/=length,length=0;j<3;j++){d[j]-=n[j]*inward;length+=d[j]*d[j];}
        if(length<.00000001f)return RF_OK;
        for(j=0;j<3;j++)proposal->next_position[j]=proposal->position[j]+d[j];
        status=rf_physics_body_prepare_sweep(proposal);if(status)return status;
        status=scene_npc_live_body_sweep(stream->collision,o,proposal,0x460,scratch,8,hit,blocked);if(status)return status;
    }
    return RF_OK;
}
/* 40ba6e..40bb44: thrust scales with how far the body already faces its way.
 * A mostly vertical leg has no useful heading, so it is not held back. */
static float scene_creature_ahead(const campaign_npc_body *o,const float delta[3],float distance)
{
    const float *f=o->body.state.orientation+6;float way=sqrtf(delta[0]*delta[0]+delta[2]*delta[2]),flat=sqrtf(f[0]*f[0]+f[2]*f[2]),ahead;
    if(!(way>distance*.5f)||!(flat>.01f))return 1;
    ahead=(f[0]*delta[0]+f[2]*delta[2])/(flat*way);
    return !(ahead>.02f)?.02f:ahead>1?1:ahead;
}
/* A walking body held by the ground itself (a crease or low edge that the
 * slope step cannot clear) for a few frames retries raised by half its radius,
 * as the multiplayer bots do; the original's sphere physics rolls over such
 * contacts. The ground service lowers the body again. */
static uint8_t scene_npc_step_held[RF_CAMPAIGN_ACTOR_SLOTS];
uint32_t rf_scene_npc_step_lifts[2]; /* tried, freed */
static uint32_t scene_npc_step_lift(const campaign_npc_body *o,uint32_t slot,float *lift)
{
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||scene_npc_step_held[slot]<6)return 0;
    *lift=(o->navigation_radius>0?o->navigation_radius:.5f)*.5f;++rf_scene_npc_step_lifts[0];return 1;
}
/* The slope and wall attempts each clear one surface. Held by two at once
 * (a wall standing on a sloped floor), a walker moves along their crease; a
 * single surface is followed along its plane. */
static int scene_npc_crease_step(scene_stream *stream,campaign_npc_body *o,uint32_t slot,const float want[3],
    rf_physics_body_state *proposal,rf_geometry_body_hit *hit,uint32_t *blocked)
{
    rf_collision_body_sphere scratch[8];rf_physics_body_state trial=o->body.state;rf_geometry_body_hit contact=*hit;
    float n[2][3],d[3],c[3],dot,length;uint32_t planes=0,pass,j,stopped;int status;
    if(rf_scene_mp[0]||slot>=RF_CAMPAIGN_ACTOR_SLOTS||scene_npc_step_held[slot]<2)return RF_OK;
    memcpy(d,want,12);
    for(pass=0;pass<4;pass++){
        for(j=0;j<3;j++)trial.next_position[j]=trial.position[j]+d[j];
        status=rf_physics_body_prepare_sweep(&trial);if(status)return status;
        status=scene_npc_live_body_sweep(stream->collision,o,&trial,0x460,scratch,8,&contact,&stopped);if(status)return status;
        if(!stopped){*proposal=trial;*hit=contact;*blocked=0;return RF_OK;}
        for(j=0,length=0;j<3;j++)length+=contact.contact.normal[j]*contact.contact.normal[j];
        if(planes==2||!(length>.5f)||contact.contact.object_id==campaign_player_object.handle)return RF_OK;
        for(j=0,length=sqrtf(length);j<3;j++)n[planes][j]=contact.contact.normal[j]/length;
        ++planes;
        if(planes==1){
            for(j=0,dot=0;j<3;j++)dot+=want[j]*n[0][j];
            for(j=0;j<3;j++)d[j]=want[j]-n[0][j]*dot+n[0][j]*.002f;
        }else{
            c[0]=n[0][1]*n[1][2]-n[0][2]*n[1][1];c[1]=n[0][2]*n[1][0]-n[0][0]*n[1][2];c[2]=n[0][0]*n[1][1]-n[0][1]*n[1][0];
            for(j=0,length=0,dot=0;j<3;j++){length+=c[j]*c[j];dot+=want[j]*c[j];}
            if(length<.01f)return RF_OK;
            for(j=0;j<3;j++)d[j]=c[j]*dot/length+(n[0][j]+n[1][j])*.002f;
        }
        for(j=0,length=0;j<3;j++)length+=d[j]*d[j];
        if(length<.00002f)return RF_OK;
    }
    return RF_OK;
}
static void scene_npc_step_result(uint32_t slot,uint32_t blocked)
{
    if(slot>=RF_CAMPAIGN_ACTOR_SLOTS)return;
    if(!blocked){if(scene_npc_step_held[slot]>=6)++rf_scene_npc_step_lifts[1];scene_npc_step_held[slot]=0;}
    else if(scene_npc_step_held[slot]<255)++scene_npc_step_held[slot];
}
/* 403880: a Waiting ambient creature (class flag 0x800000: bat, fish) picks a
 * random destination whenever its timer runs out (40b520/4cecd0: the nearest
 * visible navigation node, then one of its linked nodes or that node itself),
 * travels there, and waits another random 0..2 s (407ee0). Travel is
 * transient: a load simply picks a new destination. */
typedef struct scene_creature_wander_state {uint32_t handle,nodes[2],count,at,due,stuck;} scene_creature_wander_state;
static scene_creature_wander_state scene_creature_wanders[RF_CAMPAIGN_ACTOR_SLOTS];
uint32_t rf_scene_creature_wander[4]; /* destinations, arrivals, blocked, no node */
static void scene_creature_wander_reset(void)
{memset(scene_creature_wanders,0,sizeof(scene_creature_wanders));memset(rf_scene_creature_wander,0,sizeof(rf_scene_creature_wander));}
static uint32_t scene_npc_fear_random(uint32_t); /* scene_npc_fear.inc */
static int scene_creature_wander_pick(scene_stream *stream,campaign_npc_body *o,scene_creature_wander_state *w)
{
    rf_collision_solid_view solid={0};rf_entity_navigation_selection sel;const rf_entity_navigation_reference *node;
    uint32_t i,allowed=0,pick;float radius=0,low=0,high=0;int status;
    if(!campaign_navigation.count||!campaign_navigation.references)return RF_NOT_FOUND;
    for(i=0;i<o->body.spheres.count;i++){
        const rf_physics_sphere *s=o->body.spheres.items+i;
        if(s->radius>radius)radius=s->radius;
        if(!i||s->center[1]-s->radius<low)low=s->center[1]-s->radius;
        if(!i||s->center[1]+s->radius>high)high=s->center[1]+s->radius;
    }
    if(o->navigation_radius>0)radius=o->navigation_radius;
    solid.rooms=stream->collision->views;solid.room_count=stream->collision->room_count;
    solid.primary=stream->collision->primary;solid.primary_count=stream->collision->primary_count;
    solid.children=stream->collision->children;solid.child_count=stream->collision->child_count;
    {campaign_route_visibility visibility={&solid,radius};
     status=rf_entity_navigation_select_limited(campaign_navigation.references,campaign_navigation.count,
        o->body.state.position,radius,high-low,0,1,campaign_route_visible,&visibility,FLT_MAX,&sel);if(status)return status;}
    if(sel.first>=campaign_navigation.count)return RF_NOT_FOUND;
    node=campaign_navigation.references+sel.first;
#define WANDER_ALLOWED(k) ((k)<campaign_navigation.count&&rf_entity_navigation_candidate_allowed(radius,high-low,0,\
        campaign_navigation.nodes[k].candidate.radius,campaign_navigation.nodes[k].candidate.height,campaign_navigation.nodes[k].candidate.word_040))
    for(i=0;i<node->neighbor_count;i++)allowed+=!!WANDER_ALLOWED(node->neighbors[i]);
    pick=scene_npc_fear_random(allowed+1);
    w->nodes[0]=sel.first;w->count=1;w->at=0;w->stuck=0;
    if(pick<allowed)for(i=0;i<node->neighbor_count;i++)if(WANDER_ALLOWED(node->neighbors[i])&&!pick--){
        w->nodes[1]=node->neighbors[i];w->count=2;break;}
#undef WANDER_ALLOWED
    return RF_OK;
}
static int scene_creature_wander_tick(scene_stream *stream,campaign_npc_body *o,uint32_t slot,float elapsed,uint32_t frame)
{
    scene_creature_wander_state *w;rf_physics_body_state proposal;rf_collision_body_sphere scratch[8];rf_geometry_body_hit hit;
    const float *target;float delta[3],distance,step,turn;uint32_t blocked,j;int status;
    if(slot>=RF_CAMPAIGN_ACTOR_SLOTS||!stream->collision||!scene_creature_owner(o)||
       !(campaign_seeds.classes[campaign_seeds.items[slot].class_index].physics.flags&0x800000u)||
       !scene_xyz_pursuit_live(o)||(o->ai_mode.action_280!=2&&o->ai_mode.action_280!=0)||
       o->combat_alert||o->combat_scripted||o->script_look.active||o->script_animation.active||
       !isfinite(o->movement.speed)||o->movement.speed<=0||o->body.spheres.count>8)return RF_OK;
    w=scene_creature_wanders+slot;
    if(w->handle!=o->registration.handle){memset(w,0,sizeof(*w));w->handle=o->registration.handle;w->due=frame;}
    if(!w->count){
        if((int32_t)(frame-w->due)<0)return RF_OK;
        status=scene_creature_wander_pick(stream,o,w);
        if(status){if(status!=RF_NOT_FOUND)return status;++rf_scene_creature_wander[3];w->due=frame+60+scene_npc_fear_random(60);return RF_OK;}
        ++rf_scene_creature_wander[0];
    }
    target=campaign_navigation.nodes[w->nodes[w->at]].candidate.position;
    for(j=0,distance=0;j<3;j++){delta[j]=target[j]-o->body.state.position[j];distance+=delta[j]*delta[j];}
    distance=sqrtf(distance);
    if(!(distance>=.25f)||w->stuck>45){
        ++rf_scene_creature_wander[w->stuck>45?2:1];
        if(w->stuck<=45&&++w->at<w->count)return RF_OK;
        w->count=0;w->due=frame+scene_npc_fear_random(120);
        return campaign_script_locomotion(slot,0);
    }
    step=fminf(o->movement.speed*elapsed*scene_creature_ahead(o,delta,distance),distance);
    proposal=o->body.state;for(j=0;j<3;j++)proposal.next_position[j]=proposal.position[j]+delta[j]*(step/distance);
    status=rf_physics_body_prepare_sweep(&proposal);if(status)return status;
    status=scene_npc_live_body_sweep(stream->collision,o,&proposal,0x460,scratch,8,&hit,&blocked);if(status)return status;
    status=scene_creature_slide(stream,o,&proposal,&hit,&blocked);if(status)return status;
    if(blocked){++w->stuck;memcpy(proposal.next_position,o->body.state.position,12);}else w->stuck=0;
    status=rf_scene_npc_steer(o->registration.handle,target,elapsed,rf_scene_npc_playback[0],&turn);if(status)return status;
    status=rf_scene_npc_prepare_angular(o->registration.handle,elapsed);if(status)return status;
    memcpy(o->body.state.next_position,proposal.next_position,12);o->body.state.flags|=0x40000000u;
    status=rf_scene_npc_commit_ordinary(o->registration.handle,elapsed);if(status)return status;
    status=rf_scene_npc_publish_position(o->registration.handle);if(status)return status;
    return campaign_script_locomotion(slot,1);
}
#endif
