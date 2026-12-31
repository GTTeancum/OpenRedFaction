#ifndef RF_SCENE_GLASS_INC
#define RF_SCENE_GLASS_INC
/* Breakable glass: detail rooms with positive serialized life. Reconstructed
 * from RF.exe 4c4ec0 (weapon contact), 491f50 (blast), 490bb0/490c50 (break),
 * 492530 (pieces), 4910d0/491490 (piece motion), 491e80/558450 (drawing),
 * 4921f0 (removal) and 494950/494980 (saved list). See include/rf/glass.h.
 * Every weapon object, bullets included, passes through a pane it hits whether
 * or not the pane breaks (4c4c64 keeps it alive); only damage stays behind.
 * Bullet world flags 0x460 already skip intact panes, so shots keep their own
 * contacts and this owner replays the travelled segment against panes alone. */
#include "rf/glass.h"
typedef struct scene_glass_pane {
    uint32_t room,face,nodes,faces;float life; /* room and first face; tree counts while broken */
    float minimum[3],maximum[3];
} scene_glass_pane;
typedef struct scene_glass_owner {
    scene_stream *stream;scene_glass_pane *panes;uint8_t *broken,*staged;uint32_t count,rooms,stage; /* staged: 1 before,2 next */
    rf_glass_shard shards[RF_GLASS_SHARDS];uint64_t born[RF_GLASS_SHARDS],serial;uint8_t used[RF_GLASS_SHARDS];
    rf_random_state random;rf_image image;uint32_t image_ready,step;
    int32_t smash,drop;float quiet;          /* Foley groups; 77fc8c as seconds left */
    float drop_sum[3],drop_speed;uint32_t drops; /* 782500, 780ea8, 78273c */
} scene_glass_owner;
static scene_glass_owner *scene_glass;
static rf_geometry_collision_world *campaign_glass_world; /* the level's base collision */
/* panes, broken, live pieces, shots on panes, blasts on panes, player cuts, drop sounds, last status */
uint32_t rf_scene_glass[8];
static uint32_t rf_scene_glass_audio[9];
static uint32_t scene_glass_find(uint32_t room)
{
    uint32_t i;if(!scene_glass || room>=scene_glass->rooms)return UINT32_MAX;
    for(i=0;i<scene_glass->count;i++)if(scene_glass->panes[i].room==room)return i;
    return UINT32_MAX;
}
/* The base world and every overlay that copied its room descriptors. */
static uint32_t scene_glass_worlds(scene_stream *s,rf_geometry_collision_world *worlds[6])
{
    uint32_t n=0;
    if(campaign_glass_world)worlds[n++]=campaign_glass_world;
    if(s->terrain_collision.storage)worlds[n++]=&s->terrain_collision.world;
    if(s->campaign_wall){worlds[n++]=&s->campaign_wall->overlay[0].world;worlds[n++]=&s->campaign_wall->overlay[1].world;}
    if(s->terrain_publication && s->terrain_publication->detail)worlds[n++]=&s->terrain_publication->detail->overlay.world;
    return n;
}
/* 4921f0: the room's faces leave the solid; here its tree is emptied in place
 * (counts kept for a restore) and the renderers skip the room. */
static void scene_glass_set(scene_stream *s,uint32_t index,uint32_t broken)
{
    scene_glass_pane *p=scene_glass->panes+index;rf_geometry_collision_world *worlds[6];uint32_t i,n=scene_glass_worlds(s,worlds);
    if(scene_glass->broken[p->room]==broken)return;
    for(i=0;i<n;i++)if(p->room<worlds[i]->room_count) {
        rf_collision_tree *tree=&worlds[i]->rooms[p->room].tree;
        if(tree->storage!=campaign_glass_world->rooms[p->room].tree.storage)continue; /* replaced by a terrain owner */
        if(broken && !i){p->nodes=tree->node_count;p->faces=tree->face_count;}
        tree->node_count=broken?0:p->nodes;tree->face_count=broken?0:p->faces;
        if(worlds[i]->liquids)worlds[i]->liquids[p->room].face_count=tree->face_count;
    }
    scene_glass->broken[p->room]=(uint8_t)broken;s->world_projection.valid=0;campaign_dry_sweep_invalidate();
    if(broken)++rf_scene_glass[1];else --rf_scene_glass[1];
}
static void scene_glass_close(scene_stream *s)
{
    uint32_t i;if(!scene_glass)return;
    if(s)for(i=0;i<scene_glass->count;i++)scene_glass_set(s,i,0);
    rf_geometry_broken_rooms_set(NULL,NULL);
    if(scene_glass->image_ready)rf_image_close(&scene_glass->image);
    free(scene_glass->panes);free(scene_glass->broken);free(scene_glass->staged);free(scene_glass);scene_glass=NULL;
}
static int scene_glass_open(scene_stream *stream,const rf_geometry *geometry,rf_geometry_collision_world *world,rf_vpp *maps,uint32_t map_count)
{
    scene_glass_owner *g;uint32_t i,j,k,n=0;int status;
    scene_glass_close(NULL);campaign_glass_world=world;memset(rf_scene_glass,0,sizeof(rf_scene_glass));
    if(!geometry || !campaign_glass_world || campaign_glass_world->room_count!=geometry->rooms)return RF_OK;
    for(i=0;i<geometry->rooms;i++)n+=rf_geometry_room_life(geometry,i)>0;
    if(!n)return RF_OK;
    g=calloc(1,sizeof(*g));if(!g)return RF_IO;scene_glass=g;
    g->panes=calloc(n,sizeof(*g->panes));g->broken=calloc(geometry->rooms,1);g->staged=calloc(geometry->rooms,1);
    if(!g->panes || !g->broken || !g->staged){scene_glass_close(NULL);return RF_IO;}
    g->stream=stream;g->rooms=geometry->rooms;g->random.value=1;g->smash=g->drop=-1;
    (void)rf_foley_find(&campaign_foley,"Glass Smash",&g->smash);(void)rf_foley_find(&campaign_foley,"Glass Drop",&g->drop);
    for(i=0;i<geometry->rooms;i++)if(rf_geometry_room_life(geometry,i)>0) {
        scene_glass_pane *p=g->panes+g->count++;const rf_geometry_collision_room *room=campaign_glass_world->rooms+i;
        p->room=i;p->life=rf_geometry_room_life(geometry,i);p->face=UINT32_MAX;
        memcpy(p->minimum,room->minimum,12);memcpy(p->maximum,room->maximum,12);
        for(j=0;j<room->tree.face_count;j++){k=room->tree.source_indices[j];if(k<p->face)p->face=k;}
    }
    for(i=0;i<map_count && !g->image_ready;i++) {
        rf_vpp_entry entry;if(rf_vpp_find(maps+i,"big_glassblast_A.tga",&entry)!=RF_OK)continue;
        status=rf_image_open(&g->image,maps+i,&entry,256*1024);g->image_ready=!status;rf_scene_glass[7]=(uint32_t)status;break;
    }
    rf_geometry_broken_rooms_set(geometry,g->broken);rf_scene_glass[0]=g->count;return RF_OK;
}
static void scene_glass_sound(int32_t group,const float point[3])
{
    campaign_pain_audio_context audio={&scene_glass->random,0,rf_scene_glass_audio,0};int32_t sample;
    if(group<0)return;sample=campaign_pain_audio_resolve(&audio,group);
    if(audio.status || sample<0)return;
    campaign_pain_audio_play(&audio,point,sample);
    /* 490c25: loose pieces stay quiet for half the smash sound. */
    if(group==scene_glass->smash && !audio.status) {
        const rf_wave_pcm *pcm=rf_audio_bank_sample(&campaign_audio_bank,(uint32_t)sample);
        scene_glass->quiet=pcm && pcm->rate?.5f*(float)pcm->frames/(float)pcm->rate:0;
    }
}
/* 490dec..490f47 wakes every object whose box meets the pane's. Actors here test
 * their support each step; only weapons stuck to or lying on the pane hold. */
static void scene_glass_wake(uint32_t room)
{
    uint32_t i;
    for(i=0;i<RF_REMOTE_CHARGE_CAPACITY;i++) {
        rf_remote_charge *charge=scene_remote_charges+i;
        if(charge->flight.lifecycle.active && charge->attached && !charge->host_bound &&
           charge->contact.object==UINT32_MAX && charge->contact.room==room)charge->attached=charge->flight.resting=0;
    }
    for(i=0;i<SCENE_GRENADE_CAPACITY;i++)if(scene_grenades[i].flight.lifecycle.active && scene_grenades[i].has_contact &&
        scene_grenades[i].last_contact.object==UINT32_MAX && scene_grenades[i].last_contact.room==room)scene_grenades[i].flight.resting=0;
}
/* 492e30: a free slot, else the oldest piece of another room, else of this one. */
static uint32_t scene_glass_slot(uint32_t room)
{
    uint32_t i,other=UINT32_MAX,same=UINT32_MAX;
    for(i=0;i<RF_GLASS_SHARDS;i++) {
        uint32_t *best=scene_glass->shards[i].room==room?&same:&other;
        if(!scene_glass->used[i])return i;
        if(*best==UINT32_MAX || scene_glass->born[i]<scene_glass->born[*best])*best=i;
    }
    return other!=UINT32_MAX?other:same;
}
static int scene_glass_break(scene_stream *s,uint32_t index,const float point[3],const float *direction)
{
    scene_glass_pane *p=scene_glass->panes+index;rf_geometry_face face;rf_glass_grid *grid;rf_collision_room_location at;
    float corners[4][3],uv[4][2],center[3];uint32_t i,j,k;int status;
    if(scene_glass->broken[p->room] || p->face==UINT32_MAX)return RF_OK;
    status=rf_geometry_get_face(s->geometry,p->face,&face);if(status)return status;
    if(face.corners!=4)return RF_OK; /* 490bb7: only four-sided panes break */
    for(i=0;i<4;i++) {
        rf_geometry_corner c;status=rf_geometry_get_corner(s->geometry,p->face,i,&c);if(status)return status;
        status=rf_geometry_vertex(s->geometry,c.vertex,corners[i]);if(status)return status;memcpy(uv[i],c.uv,8);
    }
    for(k=0;k<3;k++) {
        float low=corners[0][k],high=low;
        for(i=1;i<4;i++){low=fminf(low,corners[i][k]);high=fmaxf(high,corners[i][k]);}
        center[k]=(low+high)*.5f;
    }
    scene_glass_sound(scene_glass->smash,point);
    status=rf_geometry_collision_world_locate(s->collision,center,&at);if(status)return status;
    scene_glass_set(s,index,1);scene_glass_wake(p->room);
    if(at.room==UINT32_MAX)return RF_OK; /* 490ca3 */
    /* 4929bd: pieces that lay on this pane fall with it. */
    for(i=0;i<RF_GLASS_SHARDS;i++)if(scene_glass->used[i] && scene_glass->shards[i].rest==p->room) {
        rf_glass_shard *shard=scene_glass->shards+i;shard->rest=UINT32_MAX;
        status=rf_glass_shard_respin(shard,&scene_glass->random);if(!status)status=rf_glass_shard_launch(shard,point,direction,&scene_glass->random);
        if(status)return status;
    }
    grid=malloc(sizeof(*grid));if(!grid)return RF_IO;
    status=rf_glass_grid_open((const float (*)[3])corners,(const float (*)[2])uv,face.plane,&scene_glass->random,grid);
    for(i=0;!status && i+1<grid->count[0];i++)for(j=0;!status && j+1<grid->count[1];j++) {
        rf_glass_shard shard;rf_collision_room_location own;uint32_t slot;
        status=rf_glass_shard_open(grid,i,j,&scene_glass->random,&shard);
        if(!status)status=rf_glass_shard_launch(&shard,point,direction,&scene_glass->random);if(status)break;
        shard.room=at.room;
        /* 492cd6: panes shared between rooms place each piece by its centre. */
        if(!rf_geometry_collision_world_locate(s->collision,shard.position,&own) && own.room!=UINT32_MAX)shard.room=own.room;
        slot=scene_glass_slot(shard.room);
        scene_glass->shards[slot]=shard;scene_glass->used[slot]=1;scene_glass->born[slot]=++scene_glass->serial;
    }
    free(grid);return status==RF_FORMAT?RF_OK:status; /* degenerate pane: gone without pieces */
}
/* 4c4f43..4c5026 along the part of a shot from fraction `from` to `to`. A hit
 * moves on .1 beyond the pane. through: the shot also passes solid walls. */
static int scene_glass_path(scene_stream *s,int32_t weapon,float damage,uint32_t flags_264,uint32_t flags_268,uint32_t grenade,
    const float start[3],const float delta[3],float from,float to,uint32_t through)
{
    float position[3],direction[3],length=0,left,step;uint32_t k,n;int status;
    if(!scene_glass || scene_glass->count==rf_scene_glass[1] || !s || !s->collision || !(to>from))return RF_OK;
    for(k=0;k<3;k++){position[k]=start[k]+delta[k]*from;length+=delta[k]*delta[k];}
    length=sqrtf(length);if(!(length>0) || !isfinite(length))return RF_OK;
    for(k=0;k<3;k++)direction[k]=delta[k]/length;
    left=length*(to-from);
    for(n=0;n<32 && left>0;n++) {
        rf_geometry_world_hit hit;uint32_t matched,index,broken;float ray[3];
        for(k=0;k<3;k++)ray[k]=direction[k]*left;
        /* Bullet flags without 0x400: intact panes are solid to this query. */
        status=rf_geometry_collision_world_ray(s->collision,0x60,position,ray,1,&hit,&matched);if(status)return status;
        if(!matched)return RF_OK;
        index=scene_glass_find(hit.room);
        if(index==UINT32_MAX && !through)return RF_OK;
        if(index!=UINT32_MAX) {
            uint32_t blocked=0; /* a closed door or lift in front, which the world tree lacks */
            if(!through){status=rf_geometry_collision_ray(s->collision,&campaign_movers,position,hit.hit.point,0x27,NULL,&blocked);if(status)return status;}
            if(blocked)return RF_OK;
            ++rf_scene_glass[3];
            status=rf_glass_shot(&scene_glass->panes[index].life,damage,flags_264,flags_268,grenade,&broken);if(status)return status;
            if(!broken)scene_decal_glass(s,weapon,direction,hit.hit.point,hit.hit.normal,flags_264);
            if(broken){status=scene_glass_break(s,index,hit.hit.point,direction);if(status)return status;}
        }
        step=left*hit.hit.fraction+.1f;left-=step;for(k=0;k<3;k++)position[k]+=direction[k]*step;
    }
    return RF_OK;
}
static int scene_glass_round(scene_stream *s,int32_t weapon,const float start[3],const float delta[3],float from,float to,uint32_t through)
{
    uint32_t flags_264=0,flags_268=0;int32_t reset;
    if(!scene_glass || weapon<0 || weapon>=64 || (uint32_t)weapon>=campaign_weapon_supply.names.count)return RF_OK;
    reset=rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]);
    if(reset>=0 && reset<64){flags_264=campaign_weapon_reset.definitions[reset].flags_264;flags_268=campaign_weapon_reset.definitions[reset].flags_268;}
    return scene_glass_path(s,weapon,scene_glass_weapon_damage[weapon],flags_264,flags_268,weapon==campaign_grenade_id,start,delta,from,to,through);
}
/* A round resolved along its line meets water as well as glass. */
static int scene_glass_shot(scene_stream *s,int32_t weapon,const float start[3],const float delta[3],float from,float to,uint32_t through)
{
    int status=scene_water_shot(s,weapon,start,delta,from,to,through);
    return status?status:scene_glass_round(s,weapon,start,delta,from,to,through);
}
/* A projectile object's movement this tick. */
static int scene_glass_flight(scene_stream *s,int32_t weapon,const float from[3],const float to[3])
{
    float delta[3];uint32_t k;for(k=0;k<3;k++)delta[k]=to[k]-from[k];
    return scene_glass_round(s,weapon,from,delta,0,1,0);
}
/* The same for one whose own step does not report the water it enters. Its
 * barrel is not known here, so it leaves no bubbles. */
static int scene_water_flight(scene_stream *s,int32_t weapon,const float from[3],const float to[3])
{
    static const float nowhere[3]={1e9f,1e9f,1e9f};float delta[3];uint32_t k;int status;
    for(k=0;k<3;k++)delta[k]=to[k]-from[k];
    scene_shot_origin=nowhere;status=scene_water_shot(s,weapon,from,delta,0,1,0);scene_shot_origin=NULL;return status;
}
static int scene_glass_flight_damage(scene_stream *s,int32_t weapon,float damage,const float from[3],const float to[3])
{
    float delta[3];uint32_t k;int status;for(k=0;k<3;k++)delta[k]=to[k]-from[k];
    status=scene_water_flight(s,weapon,from,to);if(status)return status;
    return scene_glass_path(s,weapon,damage,0,0,0,from,delta,0,1,0);
}
/* 491f50 */
static int scene_glass_blast(scene_stream *s,const float center[3],float radius,float damage)
{
    uint32_t i,broken,thrown;int status;
    if(!scene_glass || !(radius>0))return RF_OK;
    for(i=0;i<RF_GLASS_SHARDS;i++)if(scene_glass->used[i]) {
        status=rf_glass_shard_blast(scene_glass->shards+i,center,radius,&scene_glass->random,&thrown);if(status)return status;
        if(thrown)scene_glass->shards[i].rest=UINT32_MAX;
    }
    for(i=0;i<scene_glass->count;i++)if(!scene_glass->broken[scene_glass->panes[i].room]) {
        scene_glass_pane *p=scene_glass->panes+i;float life=p->life;
        status=rf_glass_blast(&p->life,p->minimum,p->maximum,center,radius,damage,&broken);if(status)return status;
        rf_scene_glass[4]+=p->life!=life;
        if(broken){status=scene_glass_break(s,i,center,NULL);if(status)return status;}
    }
    return RF_OK;
}
/* 49111c..4912f2: every 32nd moving piece is tried against the player. */
static int scene_glass_player(scene_stream *s,rf_glass_shard *shard,uint32_t frame)
{
    extern rf_entity_room_state rf_scene_actor_room_state;scene_debris_chunk chunk={0};uint32_t k;int status;
    if(shard->touched || campaign_player_damage.state.effects.health<5 || !rf_scene_actor_room_state.room)return RF_OK;
    memcpy(chunk.position,shard->position,12);
    /* Shared debris contact charges speed*radius*.5; glass charges .3 (4912 71). */
    for(k=0;k<3;k++)chunk.velocity[k]=shard->velocity[k]*.6f;
    chunk.radius=shard->radius;chunk.room=rf_scene_actor_room_state.room-1;
    status=scene_debris_player_contact(s,&chunk,frame);if(status)return status;
    if(chunk.impact_flags&2){shard->touched=1;++rf_scene_glass[5];}
    return RF_OK;
}
static int scene_glass_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i,k,live=0;float dt=scene_step_seconds;int status;
    if(!scene_glass)return RF_OK;
    for(i=0;i<RF_GLASS_SHARDS;i++)if(scene_glass->used[i]) {
        rf_glass_shard *shard=scene_glass->shards+i;float delta[3],scale=1;rf_geometry_world_hit hit;uint32_t matched,wet=0,settled=0;
        ++live;
        if(shard->hang>0){shard->hang-=dt;continue;}
        if(shard->bounces<=0)continue;
        if(s->liquid_rooms && shard->room<s->swim_room_count && s->collision->contains_liquid && s->collision->contains_liquid[shard->room]==1) {
            const rf_liquid_room *room=s->liquid_rooms+shard->room;
            wet=shard->position[1]<=(double)room->minimum_y+room->depth;if(wet)scale=.2f; /* 4914e0 */
        }
        for(k=0;k<3;k++)delta[k]=shard->velocity[k]*dt*scale;
        /* 491bc0 tests every face of the rooms it crosses, panes included. */
        status=rf_geometry_collision_world_ray(s->collision,8,shard->position,delta,1,&hit,&matched);if(status)return status;
        if(!matched && !wet && s->liquid_rooms && shard->room<s->swim_room_count && s->collision->contains_liquid && s->collision->contains_liquid[shard->room]==1) {
            const rf_liquid_room *room=s->liquid_rooms+shard->room; /* 491a25 */
            float surface=(float)((double)room->minimum_y+room->depth),share=delta[1]<0?(surface-shard->position[1])/delta[1]:2;
            if(share>=0 && share<=1) {
                float point[3];for(k=0;k<3;k++)point[k]=shard->position[k]+delta[k]*share;
                status=scene_water_splash(s,0,point,.2f,1,frame);if(status)return status;
            }
        }
        if(!matched)for(k=0;k<3;k++)shard->position[k]+=delta[k];
        else {
            double squared=(double)shard->velocity[0]*shard->velocity[0]+(double)shard->velocity[1]*shard->velocity[1]+(double)shard->velocity[2]*shard->velocity[2];
            if(hit.hit.normal[1]>=.7f && squared>4 && !wet) { /* 49155d..4915d8 */
                ++scene_glass->drops;for(k=0;k<3;k++)scene_glass->drop_sum[k]+=shard->position[k];
                scene_glass->drop_speed+=squared>100?10.f:sqrtf((float)squared);
            }
            status=rf_glass_shard_contact(shard,hit.hit.point,hit.hit.normal,dt,scene_gravity.acceleration,&scene_glass->random,&settled);
            if(status)return status;
            if(settled){shard->rest=scene_glass_find(hit.room)!=UINT32_MAX?hit.room:UINT32_MAX;continue;}
        }
        if(shard->bounces>0){status=rf_glass_shard_turn(shard,dt,scene_gravity.acceleration);if(status)return status;}
        if(++scene_glass->step>=32){scene_glass->step=0;status=scene_glass_player(s,shard,frame);if(status)return status;}
        {rf_collision_room_location at; /* 491d20 follows the piece through portals */
         if(!matched && !(( frame+i)&3u) && !rf_geometry_collision_world_locate(s->collision,shard->position,&at) && at.room!=UINT32_MAX)shard->room=at.room;}
    }
    rf_scene_glass[2]=live;
    /* 491386..491474: one shared landing sound for more than five landings. */
    if(scene_glass->quiet>0)scene_glass->quiet-=dt;
    if(!(scene_glass->quiet>0) && scene_glass->drops>5) {
        float point[3],share=(float)scene_glass->drops*(1.f/192),gain;uint32_t draw;
        for(k=0;k<3;k++)point[k]=scene_glass->drop_sum[k]/(float)scene_glass->drops;
        gain=(scene_glass->drop_speed/(float)scene_glass->drops*.1f+1)*.5f;(void)gain; /* device path has no per-event gain */
        scene_glass_sound(scene_glass->drop,point);++rf_scene_glass[6];
        rf_random_next(&scene_glass->random,&draw);
        scene_glass->quiet=share<1?(float)draw/32768.f*(1-share)*.2f:0;
        scene_glass->drops=0;scene_glass->drop_speed=0;memset(scene_glass->drop_sum,0,12);
    }
    return RF_OK;
}
/* 558450: the pane's own texture coordinates on big_glassblast_A, alpha blended,
 * white and unlit. The original also writes depth (mode 418c41); the renderers'
 * translucent path does not, so overlapping pieces blend instead of hiding. */
static int scene_glass_draw(scene_stream *s,uint32_t room,rf_scene_particle_sink sink,void *context)
{
    uint32_t i,k,m;int status;
    if(!scene_glass || !scene_glass->image_ready || !sink || !rf_scene_glass[2])return RF_OK;
    for(i=0;i<RF_GLASS_SHARDS;i++)if(scene_glass->used[i] && scene_glass->shards[i].room==room) {
        const rf_glass_shard *shard=scene_glass->shards+i;rf_particle_billboard_vertex q[4];
        for(k=0;k<4;k++) {
            for(m=0;m<3;m++)q[k].position[m]=shard->position[m]+shard->corners[k][0]*shard->basis[m]+
                shard->corners[k][1]*shard->basis[3+m]+shard->corners[k][2]*shard->basis[6+m];
            memcpy(q[k].uv,shard->uv[k],8);
        }
        status=scene_world_quad_draw(s,sink,context,&scene_glass->image,q,0xffffffffu,RF_PARTICLE_NORMAL_MODE);if(status)return status;
    }
    return RF_OK;
}
/* 494950/494980: the save holds only the list of broken panes; pieces are not
 * saved, and a restored pane is gone without sound or pieces. Placement checks
 * run between prepare and assign, so prepare already opens the saved panes and
 * a close without assign puts the present ones back. */
static uint32_t scene_glass_checkpoint_count(void)
{
    uint32_t i,n=0;if(scene_glass)for(i=0;i<scene_glass->count;i++)n+=scene_glass->broken[scene_glass->panes[i].room];
    return n;
}
static uint32_t scene_glass_checkpoint_room(uint32_t index)
{
    uint32_t i;for(i=0;scene_glass && i<scene_glass->count;i++)
        if(scene_glass->broken[scene_glass->panes[i].room] && !index--)return scene_glass->panes[i].room;
    return UINT32_MAX;
}
static void scene_glass_checkpoint_close(void)
{
    uint32_t i;if(!scene_glass || !scene_glass->stage)return;
    scene_glass->stage=0;
    for(i=0;i<scene_glass->count;i++)scene_glass_set(scene_glass->stream,i,scene_glass->staged[scene_glass->panes[i].room]&1u);
}
static int scene_glass_checkpoint_prepare(const uint32_t *rooms,uint32_t count)
{
    uint32_t i;if(!scene_glass)return count?RF_FORMAT:RF_OK;
    if(scene_glass->stage || count>scene_glass->count)return RF_FORMAT;
    memcpy(scene_glass->staged,scene_glass->broken,scene_glass->rooms);
    for(i=0;i<count;i++) {
        if(scene_glass_find(rooms[i])==UINT32_MAX || (scene_glass->staged[rooms[i]]&2u))return RF_FORMAT;
        scene_glass->staged[rooms[i]]|=2u;
    }
    scene_glass->stage=1;
    for(i=0;i<count;i++)scene_glass_set(scene_glass->stream,scene_glass_find(rooms[i]),1);
    return RF_OK;
}
static void scene_glass_checkpoint_assign(void)
{
    uint32_t i;if(!scene_glass || !scene_glass->stage)return;
    scene_glass->stage=0;memset(scene_glass->used,0,sizeof(scene_glass->used));rf_scene_glass[2]=0;
    scene_glass->drops=0;scene_glass->drop_speed=0;memset(scene_glass->drop_sum,0,12);
    for(i=0;i<scene_glass->count;i++) {
        scene_glass_pane *p=scene_glass->panes+i;uint32_t broken=scene_glass->staged[p->room]>>1;
        scene_glass_set(scene_glass->stream,i,broken);if(!broken)p->life=rf_geometry_room_life(scene_glass->stream->geometry,p->room);
    }
}
#endif
