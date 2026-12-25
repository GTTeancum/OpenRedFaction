#include "rf/animation_check.h"
#include "rf/model.h"
#include "rf/model_file.h"
#include "rf/turn.h"
#include "rf/entity.h"
#include "rf/weapon.h"
#include "rf/effect.h"
#include "rf/frame_clock.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
/* Frame, operation stage, final status, render batch. Stages are documented in
 * docs/INPUT.md; retained after errors so QMP can identify a stopped stream. */
uint32_t rf_animation_progress[4];
/* Suppressed, actual mesh bytes, actual scratch bytes, omitted payload bytes. */
uint32_t rf_animation_render_memory[4];
/* Enabled mode, fast frames, skipped cache probes, skipped skinned vertices. */
uint32_t rf_animation_diagnostic_work[4];

static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count)
{
    const unsigned char *p=bytes;
    while (count--) hash=(hash ^ *p++)*16777619u;
    return hash;
}
typedef struct animation_reset {
    rf_weapon_reset_state *state; rf_weapon_descriptor *descriptors;
    rf_weapon_reset_context *context; rf_motion_playback_state *playback;
    rf_motion_playback_resource *resources; rf_turn_actor *actor;
    rf_effect_pair *effects;
} animation_reset;
static int stop_reset_effect(void *user,int32_t handle)
{
    animation_reset *r=user;
    return rf_effect_set_enabled(r->effects,1,handle,0,0,0);
}
static int reset_loaded_weapon(void *user)
{
    animation_reset *r=user;
    const rf_weapon_reset_ops ops={NULL,NULL,stop_reset_effect,NULL};
    return rf_weapon_reset(r->state,r->actor->weapon,r->descriptors,r->context,r->playback,r->resources,4,&ops,r);
}
/* Class sampling has no dependency on an instantiated physics body. The
 * caller supplies a pose and receives resolved records for body creation.
 * First-user cache ownership is still supplied by the diagnostic fixture.
 * 423bd0 model spheres and table overrides, with the existing eight-sphere
 * diagnostic limit. This does not implement the original no-model fallback. */
/* Materialize the neutral class first-controller pose on separate playback
 * storage before creating/replacing the player body. A campaign-wide class
 * registry must eventually own this first-use operation. */
static int campaign_class_build(const rf_model_file *model,const rf_model_bone *bones,uint32_t bone_count,
    const rf_motion_file *const *handles,const rf_motion_playback_resource *resources,uint32_t resource_count,
    const int32_t motions[23],const rf_animation_placement *placement,const rf_model_attachment *eye,
    const float eye_transform[12],rf_physics_sphere spheres[8],uint32_t *sphere_count)
{
    rf_motion_playback_state state={0};rf_motion_playback_resource copied[23];
    rf_motion_controller controller={0,-1,0,0,0,0};uint16_t generations[256]={0};
    float (*matrices)[12],displacement[3]={0};int status;
    if(resource_count>23 || bone_count>256 || !placement->stance_cache)return RF_RANGE;
    memcpy(copied,resources,resource_count*sizeof(*copied));
    /* References belong to the new playback instance, not the armed player. */
    {uint32_t i;for(i=0;i<resource_count;++i)copied[i].references=0;}
    state.completion.active.freeze_slot=-1;
    state.completion.active.primary_slot=state.completion.active.dominant_slot=-1;
    state.generation=1;
    matrices=malloc(bone_count*48);if(!matrices)return RF_IO;
    status=rf_motion_apply_controller(&controller,motions,1.0f/30.0f,&state,copied,resource_count);
    if(!status)status=rf_motion_update(&state,copied,resource_count,1.0f/30.0f);
    if(!status)status=rf_model_evaluate_playback(bones,bone_count,&state,handles,copied,resource_count,displacement,matrices,generations,bone_count);
    if(!status)status=rf_entity_class_spheres_build(model,matrices,bone_count,placement->physics_config,spheres,sphere_count);
    if(!status)status=rf_entity_class_stance_build(model,bones,bone_count,&state,handles,copied,resource_count,motions[8],
        placement->physics_config,spheres,*sphere_count,placement->stance_cache,eye,eye_transform,placement->initial_eye_offsets,64*1024);
    free(matrices);return status;
}
/* Prepare the complete form replacement before touching the live body or pose.
 * All three installed player rigs share bone names/parents, but their bind
 * transforms, eye attachments, class spheres and motion maps are distinct. */
typedef struct animation_player_swap {
    rf_model_file model;rf_model_bone bones[256];float stored[256][12];
    rf_model_attachment eye;float local[12],eye_offsets[6];int32_t eye_tag;
    const rf_motion_file *handles[23];rf_motion_playback_resource resources[23];
    int32_t motions[23];rf_physics_sphere spheres[8];rf_physics_stance_cache stance;
    uint32_t count,resource_count,sphere_count;
} animation_player_swap;
static int animation_player_swap_prepare(rf_vpp *meshes,const rf_model_bone *current,
    uint32_t current_count,uint32_t target,const rf_animation_placement *placement,
    animation_player_swap **prepared)
{
    static const char *const names[3]={"miner.v3c","parker_suit.v3c","parker_sci.v3c"};
    animation_player_swap *v;rf_animation_placement local_placement;void *payload=NULL;
    const rf_entity_state_set *set;uint32_t i;int found=0,status;
    if(!meshes || !current || !current_count || target>2 || !placement || !prepared ||
       !placement->form_states[target] || !placement->form_configs[target] ||
       !placement->stance_cache || !placement->initial_eye_offsets)return RF_RANGE;
    set=placement->form_states[target];if(!set->count || set->count>23)return RF_RANGE;
    v=calloc(1,sizeof(*v));if(!v)return RF_IO;
    status=rf_model_file_open(&v->model,meshes,names[target]);if(status)goto fail;
    for(i=0;i<v->model.section_count;++i)if(v->model.sections[i].type==0x424f4e45) {
        uint32_t bytes=v->model.sections[i].size;
        if(found || bytes>4+256*56){status=RF_FORMAT;goto fail;}
        payload=malloc(bytes);if(!payload){status=RF_IO;goto fail;}
        status=rf_vpp_read(meshes,&v->model.entry,v->model.sections[i].offset,payload,bytes);
        if(!status)status=rf_model_decode_bones(payload,bytes,v->bones,256,&v->count);
        free(payload);payload=NULL;if(status)goto fail;found=1;
    }
    if(!found || v->count!=current_count || !v->model.lod_count){status=RF_FORMAT;goto fail;}
    for(i=0;i<v->count;++i) {
        if(strcmp(v->bones[i].name,current[i].name) || v->bones[i].parent!=current[i].parent){status=RF_FORMAT;goto fail;}
        status=rf_model_bone_transform(v->bones[i].rotation,v->bones[i].position,v->stored[i]);if(status)goto fail;
    }
    found=0;
    for(i=0;i<v->model.lods[0].attachment_count;++i) {
        status=rf_model_file_attachment(&v->model,0,i,&v->eye);if(status)goto fail;
        if(!strcmp(v->eye.name,"eye")){v->eye_tag=(int32_t)i;found=1;break;}
    }
    if(!found || v->eye.parent<0 || (uint32_t)v->eye.parent>=v->count){status=RF_FORMAT;goto fail;}
    status=rf_model_attachment_transform(v->eye.rotation,v->eye.position,v->local);if(status)goto fail;
    v->resource_count=set->count;memcpy(v->motions,set->states,sizeof(v->motions));
    for(i=0;i<v->resource_count;++i) {
        rf_motion_track track;v->handles[i]=set->files+i;
        if(v->handles[i]->header[6]!=v->count){status=RF_FORMAT;goto fail;}
        status=rf_motion_file_track(v->handles[i],0,&track);if(status)goto fail;
        v->resources[i].comparison=track.envelope;v->resources[i].looping=1;
    }
    local_placement=*placement;local_placement.physics_config=placement->form_configs[target];
    local_placement.stance_cache=&v->stance;local_placement.initial_eye_offsets=v->eye_offsets;
    status=campaign_class_build(&v->model,v->bones,v->count,v->handles,v->resources,
        v->resource_count,v->motions,&local_placement,&v->eye,v->local,v->spheres,&v->sphere_count);
    if(status)goto fail;
    *prepared=v;return RF_OK;
fail:
    free(payload);free(v);return status;
}
#include "animation_motion_residency.inc"
static int animation_run(const char *meshes_path,const char *motions_path,uint32_t out[8],rf_preview_mesh *preview,uint32_t preview_frame,uint32_t budget,rf_animation_frame_sink sink,void *sink_context,const rf_animation_placement *placement,const rf_entity_state_set *authored)
{
    static const char *names[4]={"ult2_stand.rfa","ult2_crouch.rfa",
        "ult2_sidestep_left.rfa","ult2_sidestep_right.rfa"};
    rf_vpp meshes, archive; rf_model_file model; rf_motion_file files[4];
    const rf_motion_file *handles[23]={&files[0],&files[1],&files[2],&files[3]};
    rf_motion_playback_resource resources[23]={0}; rf_motion_playback_state state={0};
    uint32_t resource_count=authored?authored->count:4;
    uint32_t player_model_class=placement && placement->player_model_state?placement->player_model_state[0]:0;
    const rf_entity_physics_config *active_physics=placement?placement->physics_config:NULL;
    uint32_t motion_identities[4]={0};uint8_t motion_flags[4]={0};int32_t registered[4];
    rf_model_motion_registry registration={motion_identities,motion_flags,0,4};
    rf_motion_cache_record *motion_cache=NULL;
    animation_motion_cache *player_motion_cache=NULL;
    const rf_motion_file *resident_handles[23];
    rf_turn_effects effects={0}; rf_turn_actor actor={0};
    rf_locomotion_candidate_input selection={0,1,{0,0,0},0};
    rf_locomotion_candidates candidates;
    rf_entity_registry registry={0}; rf_entity_view entity={0};
    rf_weapon_reset_state weapon_state={0}; rf_weapon_descriptor descriptors[64]={0};
    rf_weapon_reset_context weapon_context={0};
    rf_effect_switch effect_objects[2]={{1,{0,0,0},77},{1,{0,0,0},99}};
    rf_effect_pair effect_pair={{{&effect_objects[0],&effect_objects[1]},{NULL,NULL}}};
    animation_reset reset={&weapon_state,descriptors,&weapon_context,&state,resources,&actor,&effect_pair};
    uint32_t weapon_flags[64]={6};
    rf_weapon_inventory inventory={0}; rf_weapon_supply supply[64]={0};
    int32_t preference[32],replacement,reserve;
    rf_weapon_empty_input empty_input={0,-1,-1,-1,-1,-1,1,0,0,0,0,1,0,0};
    rf_weapon_empty_action empty_action;
    rf_weapon_selection_state weapon_selection={-1,2000,1,255,{0xab,0xcd},99};
    rf_weapon_selection_input weapon_request={0,-1,-1,32,0,-1,0,0,0,1};
    int ready,eligible;
    rf_turn_context context={{0x800,6,.3f,1.5f,20,7,9},-1,1,0,0};
    int32_t actions[45],sounds[45],sound_class;
    rf_motion_controller controller={0,-1,0,0,0,0}; int32_t motions[23];
    struct pose_workspace {rf_model_bone bones[256];float matrices[256][12];} *workspace=NULL;
    rf_model_bone *bones;rf_model_attachment eye={0};
    float (*matrices)[12], local[12], tag[12], displacement[3]={.125f,-.25f,.5f};
    uint16_t generations[256]={0}; uint32_t count=0,i,frame=UINT32_MAX,frame_advance=1; int status,opened=0,found=0;
    rf_animation_model_view published={0};
    void *payload=NULL;
    float (*stored)[12]=NULL,(*prepared)[12]=NULL;uint16_t prepared_generations[256]={0};
    rf_model_geometry geometry={0};rf_model_vertex *vertices=NULL;uint32_t vertex_count=0,vertex_index,selected_lod;
    uint8_t *render_memory=NULL;uint32_t render_capacity=0,render_batch,render_bytes=0,emitted_indices=0;
    uint16_t *render_indices=NULL;rf_model_clip_pool *clip_pool=NULL;
    rf_model_clip_projection clip_projection={{320,240},{0,0},0,1};rf_model_clip_planes clip_planes={0};
    rf_model_render_buffers render_buffers={0};rf_model_projection render_view={0};rf_model_lighting render_lights={0};
    rf_model_render_output render_output={1,{255,255,255},255,1,1};
    uint32_t frame_count=sink && placement && placement->frame_count?placement->frame_count:64;
    /* Second human (placement->secondary_select): its own playback, controller,
     * resources and pose on the shared model and motion files. */
    struct animation_second {
        rf_motion_playback_state state;rf_motion_controller controller;rf_motion_playback_resource resources[23];
        float matrices[256][12];uint16_t generations[256];rf_animation_model_view published;
        const rf_motion_file *resident_handles[23];uint32_t ready;
    } *second=NULL;
    memset(rf_animation_render_memory,0,sizeof(rf_animation_render_memory));
    memset(rf_animation_diagnostic_work,0,sizeof(rf_animation_diagnostic_work));
    memset(rf_animation_motion_residency,0,sizeof(rf_animation_motion_residency));
    memset(rf_animation_progress,0,sizeof(rf_animation_progress));rf_animation_progress[0]=UINT32_MAX;
    if(placement && placement->animation_timing && !placement->animation_timing_wrap && frame_count>(placement->animation_timing_capacity?placement->animation_timing_capacity:64))return RF_RANGE;
    if (!out || (placement && (!isfinite(placement->step_seconds) || placement->step_seconds<0))) return RF_RANGE;
    if(placement && placement->published_model && *placement->published_model)return RF_RANGE;
    memset(out,0,8*4); out[0]=1;
    if(authored) {
        if(!resource_count || resource_count>23)return RF_RANGE;
        for(i=0;i<23;++i)if(authored->states[i]<-1 || authored->states[i]>=(int32_t)resource_count)return RF_RANGE;
        if(authored->states[0]<0 || authored->states[2]<0 || authored->states[8]<0)return RF_NOT_FOUND;
        memset(&candidates,0,sizeof(candidates));memset(&empty_action,0,sizeof(empty_action));
        ready=eligible=reserve=replacement=0;sound_class=-1;
    }
    /* Fixed 27 KiB workspace, separate from the caller's output-mesh budget.
     * Keep this live across callbacks without exhausting the Xbox's 64 KiB stack. */
    workspace=malloc(sizeof(*workspace));if(!workspace) {status=RF_IO;goto done;}
    bones=workspace->bones;matrices=workspace->matrices;
    status=rf_vpp_open(&meshes,meshes_path); if (status!=RF_OK) goto done;
    opened=1; status=rf_vpp_open(&archive,motions_path); if (status!=RF_OK) goto done;
    opened=2; status=rf_model_file_open(&model,&meshes,
        placement && placement->model_name?placement->model_name:"miner.v3c"); if (status!=RF_OK) goto done;
    for (i=0;i<model.section_count;++i) if (model.sections[i].type==0x424f4e45) {
        if (model.sections[i].size>4+256*56) { status=RF_RANGE; goto done; }
        out[7]=model.sections[i].size; payload=malloc(out[7]);
        if (!payload) { status=RF_RANGE; goto done; }
        status=rf_vpp_read(&meshes,&model.entry,model.sections[i].offset,payload,out[7]);
        if (status==RF_OK) status=rf_model_decode_bones(payload,out[7],bones,256,&count);
        free(payload); payload=NULL; if (status!=RF_OK) goto done;
    }
    if (!count || !model.lod_count) { status=RF_FORMAT; goto done; }
    if(placement && placement->model_bone_count)*placement->model_bone_count=count;
    stored=calloc(count*2,sizeof(*stored));if(!stored) { status=RF_RANGE;goto done; }
    prepared=stored+count;
    for(i=0;i<count;++i) {
        status=rf_model_bone_transform(bones[i].rotation,bones[i].position,stored[i]);if(status)goto done;
    }
    /* Fixed highest-detail diagnostic: use the original alternate-mode gate.
     * A camera-derived metric belongs to the live model draw path. */
    status=rf_model_file_select_lod(&model,0,0,1,0,0,1,0,&selected_lod);if(status)goto done;
    status=rf_model_geometry_open(&geometry,&model,selected_lod,1024*1024);if(status)goto done;
    vertices=geometry.vertices;vertex_count=geometry.vertex_count;
    if(!vertex_count) { status=RF_FORMAT;goto done; }
    for(i=0;i<geometry.batch_count;++i)if(geometry.batches[i].vertices>render_capacity)render_capacity=geometry.batches[i].vertices;
    if(!render_capacity || render_capacity>4096) {status=RF_RANGE;goto done;}
    render_bytes=render_capacity*56+4096*40;
    if(!(placement && placement->suppress_mesh)) {
    render_memory=malloc(render_bytes);render_indices=malloc(24576*sizeof(*render_indices));clip_pool=malloc(sizeof(*clip_pool));
    if(!render_memory || !render_indices || !clip_pool) {status=RF_IO;goto done;}
    memset(clip_pool,0,sizeof(*clip_pool));
    render_buffers.cache=(rf_model_render_cache*)render_memory;
    render_buffers.clip=(float(*)[3])(render_memory+render_capacity*32);
    render_buffers.second=(float(*)[3])(render_memory+render_capacity*44);
    render_buffers.vertices=(uint8_t(*)[40])(render_memory+render_capacity*56);render_buffers.capacity=render_capacity;
    }
    {uint32_t scratch_bytes=render_bytes+24576*sizeof(*render_indices)+sizeof(*clip_pool);
     uint32_t hidden=placement && placement->suppress_mesh;
     rf_animation_render_memory[0]=hidden;
     rf_animation_render_memory[1]=preview && !hidden?budget:0;
     rf_animation_render_memory[2]=hidden?0:scratch_bytes;
     rf_animation_render_memory[3]=hidden?scratch_bytes+(preview?budget:0):0;}
    /* Fixed view and ambient fixture; real animation poses feed the renderer.
     * Triangle submission and world-derived lighting remain separate. */
    render_view.camera[2]=-100;render_view.rotation[0]=render_view.rotation[4]=render_view.rotation[8]=1;
    render_view.perspective=render_view.compute_clip=render_view.clipping=1;
    render_view.screen[0]=320;render_view.screen[1]=-240;render_view.screen[2]=320;render_view.screen[3]=240;
    if(preview) {render_view.camera[2]=2.2f;render_view.rotation[0]=render_view.rotation[8]=-1;}
    render_lights.ambient[0]=40;render_lights.ambient[1]=50;render_lights.ambient[2]=60;
    out[1]=count;
    for (i=0;i<model.lods[0].attachment_count;++i) {
        status=rf_model_file_attachment(&model,0,i,&eye); if (status!=RF_OK) goto done;
        if (!strcmp(eye.name,"eye")) { found=1; break; }
    }
    if (!found || eye.parent<0 || (uint32_t)eye.parent>=count) { status=RF_FORMAT; goto done; }
    if(placement && placement->initial_eye_tag)*placement->initial_eye_tag=(int32_t)i;
    status=rf_model_attachment_transform(eye.rotation,eye.position,local); if (status!=RF_OK) goto done;
    state.completion.active.freeze_slot=-1;
    state.completion.active.primary_slot=state.completion.active.dominant_slot=-1;
    state.phase=placement && placement->physics_config && placement->physics_body?0:.25f; state.generation=1;
    /* Original model constructor 51af6c/51af7e: generation one, phase zero. */
    if(placement && placement->initial_animation) {
        memset(placement->initial_animation,0,48);
        memcpy(placement->initial_animation,&state.phase,4);placement->initial_animation[1]=state.generation;
    }
    if(authored) {
        for(i=0;i<resource_count;++i) {
            rf_motion_track track;handles[i]=authored->files+i;
            if(handles[i]->header[6]!=count) {status=RF_FORMAT;goto done;}
            status=rf_motion_file_track(handles[i],0,&track);if(status)goto done;
            resources[i].comparison=track.envelope;resources[i].looping=1;
        }
        memcpy(motions,authored->states,sizeof(motions));
    } else {
    motion_cache=calloc(4,sizeof(*motion_cache));if(!motion_cache) {status=RF_IO;goto done;}
    for (i=0;i<4;++i) {
        rf_motion_track track;int added;uint32_t identity;
        status=rf_motion_file_open(&files[i],&archive,names[i]); if (status!=RF_OK) goto done;
        status=rf_motion_cache_acquire(motion_cache,4,names[i],&identity);if(status)goto done;
        /* Cache slot +1 is a nonzero stable identity for the caller-owned
         * descriptors. Payload handles remain in files[], not raw pointer slots. */
        status=rf_model_register_motion(&registration,identity+1,(uint8_t)(i<2),registered+i,&added);
        if(status || !added || registered[i]!=(int32_t)i) {status=RF_FORMAT;goto done;}
        status=rf_motion_file_track(&files[i],0,&track); if (status!=RF_OK) goto done;
        resources[i].comparison=track.envelope; resources[i].looping=i<2;
        resources[i].markers[0]=3200; resources[i].markers[1]=6400;
    }
    for (i=0;i<23;++i) motions[i]=-1;
    motions[0]=registered[0]; motions[8]=registered[1];
    }
    for (i=0;i<45;++i) actions[i]=sounds[i]=-1;
    /* Original 0x4181d0 names actions 17/18 sidestep_left/right. Roll actions
     * 19/20 are absent; preparation still invokes its weapon-reset adapter. */
    if(!authored) {actions[17]=registered[2]; actions[18]=registered[3];}
    actor.info_flags=context.movement.flags; actor.weapon=0;
    actor.direction.entity_flags=10;
    entity.handle=0x10000; entity.linked_handle=-1;
    entity.weapons[0]=0; entity.weapons[1]=-1; entity.weapon_owner=&entity;
    weapon_state.sound_81c=weapon_state.sound_820=-1;
    weapon_state.flags_7d0=10;
    weapon_state.character_present=1; weapon_context.weapon_count=1;
    descriptors[0].flags_264=6; descriptors[0].flags_268=0x40; descriptors[0].release_sound_class=-1;
    inventory.owned[0]=inventory.owned[1]=1;
    supply[0].ammo_type=0; supply[0].capacity=10;
    supply[1].ammo_type=-1; supply[1].flags_268=0x100;
    for (i=0;i<32;++i) preference[i]=-1;
    preference[0]=1; preference[1]=0;
    entity.flags_7d0=10; registry.slots[0]=&entity;
    actor.direction.orientation[0]=actor.direction.orientation[4]=actor.direction.orientation[8]=1;
    for (i=3;i<=6;++i) out[i]=2166136261u;
    if(placement && placement->campaign_player) {
        /* Only active clips become resident. This optional owner adds no
         * failure requirement; non-player diagnostic streams are unchanged. */
        player_motion_cache=calloc(1,sizeof(*player_motion_cache));
        rf_animation_motion_residency[6]=ANIMATION_MOTION_BUDGET;
        rf_animation_motion_residency[7]=player_motion_cache?sizeof(*player_motion_cache):0;
    }
    published.model=&model;published.bones=bones;published.bone_count=count;
    published.matrices=(const float (*)[12])matrices;published.playback=&state;
    for (frame=0;frame<frame_count;frame+=frame_advance) {
        uint32_t diagnostics;
        /* Campaign play may cover two 60ths per update (30 Hz); frame numbers
         * keep counting 60ths. Diagnostic streams stay one frame per update. */
        if(placement && placement->campaign_player)rf_tick_frames=frame?frame_advance:1;
        const rf_motion_file *const *frame_handles=handles;
        rf_animation_progress[0]=frame;rf_animation_progress[1]=1;
        float frame_seconds=frame && placement && placement->step_seconds>0?placement->step_seconds*(placement->campaign_player?(float)rf_tick_frames:1.0f):1.0f/30.0f;
        if(placement && placement->begin_frame) {
            status=placement->begin_frame(placement->frame_context,frame);
            if(status==RF_NOT_FOUND){status=RF_OK;goto done;}if(status)goto done;
        }
        diagnostics=!placement || !placement->diagnostic_checksums || *placement->diagnostic_checksums;
        rf_animation_diagnostic_work[0]=diagnostics!=0;
        if(!diagnostics)++rf_animation_diagnostic_work[1];
        if(placement && placement->player_form && placement->player_model_state) {
            uint32_t target=placement->player_form[0]?(placement->player_form[1]?2u:1u):0u;
            if(target!=player_model_class) {
                animation_player_swap *next=NULL;rf_physics_body *body=placement->physics_body;
                if(!placement->campaign_player || !placement->suppress_mesh){status=RF_RANGE;goto done;}
                status=animation_player_swap_prepare(&meshes,bones,count,target,placement,&next);
                if(status)goto done;
                if(body && body->allocated_bytes) {
                    if(placement->stance_flags && (*placement->stance_flags&0x400u))
                        for(i=0;i<next->sphere_count;++i)memcpy(next->spheres[i].center,next->stance.centers[1][i],12);
                    status=rf_physics_body_replace_spheres(body,next->spheres,next->sphere_count,4096);
                    if(status){free(next);goto done;}
                }
                model=next->model;memcpy(bones,next->bones,count*sizeof(*bones));
                memcpy(stored,next->stored,count*sizeof(*stored));
                eye=next->eye;memcpy(local,next->local,sizeof(local));
                memcpy(handles,next->handles,sizeof(handles));memcpy(resources,next->resources,sizeof(resources));
                memcpy(motions,next->motions,sizeof(motions));resource_count=next->resource_count;
                rf_motion_playback_initialize(&state);controller=(rf_motion_controller){0,-1,0,0,0,0};
                memset(generations,0,sizeof(generations));memset(prepared_generations,0,sizeof(prepared_generations));
                *placement->stance_cache=next->stance;
                memcpy(placement->initial_eye_offsets,next->eye_offsets,sizeof(next->eye_offsets));
                if(placement->initial_eye_tag)*placement->initial_eye_tag=next->eye_tag;
                active_physics=placement->form_configs[target];
                if(placement->player_eye_flags)*placement->player_eye_flags=active_physics->authored.flags2;
                if(placement->player_movement_flags)*placement->player_movement_flags=active_physics->authored.flags;
                if(placement->player_material)*placement->player_material=active_physics->material.index;
                placement->player_model_state[0]=player_model_class=target;
                placement->player_model_state[1]=model.entry.size;
                placement->player_model_state[2]=count;++placement->player_model_state[3];
                free(next);
            }
        }
        if(sink){preview->count=0;preview->bytes=0;}
        rf_animation_progress[1]=2;
        if(authored) {
            static const int32_t sequence[4]={0,2,8,0};
            int handled=0;
            if(placement && placement->campaign_player && frame && placement->player_stance) {
                status=placement->player_stance(placement->stance_context,frame,&controller,motions);
                if(status){rf_animation_progress[1]=21;printf("ANIMATION_CONTROL_FAILURE stance %u %d %d %d\n",frame,status,controller.current,controller.next);goto done;}
            } else if(placement && !placement->campaign_player && placement->stance_effect && placement->stance_flags) {
                rf_motion_stance_decision decision;
                status=rf_motion_select_stance(&controller,motions,8,placement->crouch_request?*placement->crouch_request:(frame>=32 && frame<56),*placement->stance_flags,&decision);if(status)goto done;
                status=placement->stance_effect(placement->stance_context,frame,&decision,&controller);if(status)goto done;
                handled=decision.handled;
            }
            if(!handled && placement && placement->movement_select) {
                status=placement->movement_select(placement->stance_context,frame,&controller,motions);
                if(status){rf_animation_progress[1]=22;printf("ANIMATION_CONTROL_FAILURE movement %u %d %d %d\n",frame,status,controller.current,controller.next);goto done;}
            } else if(!handled && frame%16==0 && (!(placement && placement->physics_config && placement->physics_body) || !rf_motion_has_state(&controller,sequence[(frame%64)/16]))) {
                status=rf_motion_request_state(&controller,motions,sequence[(frame%64)/16],.25f);if(status)goto done;
            }
            status=rf_motion_apply_controller(&controller,motions,frame_seconds,&state,resources,resource_count);
            if(status){rf_animation_progress[1]=23;printf("ANIMATION_CONTROL_FAILURE apply %u %d %d %d %u\n",frame,status,controller.current,controller.next,resource_count);goto done;}
        } else {
        inventory.reserve[0]=frame<32 ? 1 : 0;
        status=rf_weapon_reserve(&inventory,supply,0,&reserve); if (status!=RF_OK) goto done;
        status=rf_weapon_choose_available(&inventory,supply,preference,1,&replacement); if (status!=RF_OK) goto done;
        /* This rig is a nonlocal player: original presentation returns without
         * model work. Local-player presentation remains an explicit adapter. */
        status=rf_weapon_current(&registry,entity.handle,0,NULL,NULL,&empty_input.current); if (status!=RF_OK) goto done;
        status=rf_weapon_decide_empty(&inventory,NULL,supply,weapon_flags,1,preference,&empty_input,&empty_action); if (status!=RF_OK) goto done;
        if (empty_action.kind==RF_WEAPON_EMPTY_SELECT) {
            /* Earlier selection gates are not assembled yet; this diagnostic
             * enters the recovered tail with the empty-handler request flags. */
            weapon_request.requested=empty_action.weapon;
            status=rf_weapon_finish_selection(&weapon_selection,&weapon_request,inventory.owned,weapon_flags,1,NULL,NULL);
            if (status!=RF_OK) goto done;
        }
        /* Scripted diagnostic requests, not the unrecovered locomotion selector. */
        if (frame==4 || frame==7 || frame==20 || frame==40) {
            status=rf_motion_request_state(&controller,motions,(frame==4 || frame==20) ? 8 : 0,.25f);
            if (status!=RF_OK) goto done;
        }
        controller.override_enabled=frame>=22 && frame<26;
        status=rf_motion_apply_controller(&controller,motions,frame_seconds,&state,resources,4); if (status!=RF_OK) goto done;
        actor.direction.count=frame>=8 && frame<56;
        actor.direction.vector[0]=frame<32 ? -1.0f : 1.0f;
        context.now_ms=(int32_t)frame*33;
        selection.action=frame>=62 ? 12 : frame>=60 ? 7 : frame>=58 ? 17 : 0;
        selection.velocity[0]=frame>=32 ? 1.0f : 0;
        actor.behavior=frame>=48;
        if (frame==48) weapon_state.active[0]=1;
        status=rf_locomotion_prepare(&effects.deadlines[3],-1,&context,&actor,weapon_flags,1,reset_loaded_weapon,&reset); if (status!=RF_OK) goto done;
        entity.action_520=selection.action;
        status=rf_entity_combat_predicates(&registry,&entity,NULL,0,&ready,&eligible); if (status!=RF_OK) goto done;
        selection.combat_eligible=(uint32_t)eligible;
        status=rf_locomotion_choose_candidates(&candidates,&selection,motions,&effects,&state,resources,4,
            actions,sounds,&context,&actor,NULL,NULL,&sound_class); if (status!=RF_OK) goto done;
        }
        status=rf_motion_update(&state,resources,resource_count,frame_seconds); if (status!=RF_OK) goto done;
        if(placement && placement->animation_timing) {
            uint32_t timing_frame=placement->animation_timing_wrap?frame%(placement->animation_timing_capacity?placement->animation_timing_capacity:64):frame;
            memcpy(placement->animation_timing[timing_frame],&frame_seconds,4);
            memcpy(placement->animation_timing[timing_frame]+1,&state.phase,4);
            placement->animation_timing[timing_frame][2]=state.generation;
        }
        if(frame==0 && placement && placement->initial_animation) {
            uint32_t *d=placement->initial_animation;
            memcpy(d+2,&controller,sizeof(controller));
            memcpy(d+8,&state.phase,4);
            d[9]=state.completion.active.count;
            if(state.completion.active.count) {
                memcpy(d+10,&state.completion.active.slots[0].tick,4);
                memcpy(d+11,&state.completion.active.slots[0].weight,4);
            }
        }
        rf_animation_progress[1]=3;
        if(player_motion_cache) {
            frame_handles=animation_motion_bind(player_motion_cache,handles,resource_count,&state,resident_handles);
        }
        status=rf_model_evaluate_playback(bones,count,&state,frame_handles,resources,resource_count,displacement,matrices,generations,256); if (status!=RF_OK) goto done;
        status=rf_model_compose_transform(local,matrices[eye.parent],tag); if (status!=RF_OK) goto done;
        /* These outputs are diagnostic parity only. In particular, the second
         * evaluation deliberately injects an X displacement to prove that the
         * already-current generation skips sampling; it is not player motion. */
        if(diagnostics) {
            out[3]=hash_bytes(out[3],matrices,count*48); out[4]=hash_bytes(out[4],&state,sizeof(state)); out[6]=hash_bytes(out[6],tag,48);
            out[4]=hash_bytes(out[4],&controller,sizeof(controller));
            for (i=0;i<resource_count;++i) out[4]=hash_bytes(out[4],&resources[i].references,4);
            out[4]=hash_bytes(out[4],&effects,sizeof(effects));
            out[4]=hash_bytes(out[4],&sound_class,4);
            out[4]=hash_bytes(out[4],&candidates,sizeof(candidates));
            out[4]=hash_bytes(out[4],&ready,4); out[4]=hash_bytes(out[4],&eligible,4);
            out[4]=hash_bytes(out[4],&weapon_state,sizeof(weapon_state));
            out[4]=hash_bytes(out[4],effect_objects,sizeof(effect_objects));
            out[4]=hash_bytes(out[4],&reserve,4); out[4]=hash_bytes(out[4],&replacement,4);
            out[4]=hash_bytes(out[4],&empty_action,sizeof(empty_action));
            out[4]=hash_bytes(out[4],&weapon_selection,sizeof(weapon_selection));
            displacement[0]=1;
            status=rf_model_evaluate_playback(bones,count,&state,frame_handles,resources,resource_count,displacement,matrices,generations,256); if (status!=RF_OK) goto done;
            if (displacement[0]!=1) { status=RF_FORMAT; goto done; }
            out[5]=hash_bytes(out[5],matrices,count*48); out[5]=hash_bytes(out[5],displacement,12);
            out[5]=hash_bytes(out[5],generations,count*2); displacement[0]=0;
        } else ++rf_animation_diagnostic_work[2];
        /* Hidden first-person bodies publish the same ordinary bone matrices.
         * Skinning matrices feed only the omitted mesh and diagnostic scan. */
        if(diagnostics || !(placement && placement->suppress_mesh)) {
            status=rf_model_prepare_skinning(stored,matrices,count,(uint16_t)state.generation,prepared,prepared_generations,count);if(status)goto done;
        }
        if(placement && placement->published_model)*placement->published_model=&published;
        if(placement && placement->physics_config && placement->physics_body) {
            rf_animation_progress[1]=4;
            rf_physics_body *body=placement->physics_body;
            if(frame==0) {
                const rf_entity_physics_config *config=placement->physics_config;
                rf_physics_sphere spheres[8];
                uint32_t n=0;
                if(placement->campaign_player) {
                    rf_animation_placement active_placement=*placement;
                    active_placement.physics_config=active_physics;
                    status=campaign_class_build(&model,bones,count,handles,resources,resource_count,motions,&active_placement,&eye,local,spheres,&n);
                } else status=rf_entity_class_spheres_build(&model,matrices,count,config,spheres,&n);
                if(status)goto done;
                if(placement->stance_cache && !placement->campaign_player) {
                    status=rf_entity_class_stance_build(&model,bones,count,&state,handles,resources,resource_count,motions[8],config,spheres,n,placement->stance_cache,
                        &eye,local,placement->initial_eye_offsets,64*1024);
                    if(status)goto done;
                }
                status=rf_entity_body_open(active_physics?active_physics:config,spheres,n,placement->position,placement->orientation,
                    placement->campaign_player?1:0,4096,body);if(status)goto done;
            }
            if(placement->physics_diagnostic) {
                uint32_t *d=placement->physics_diagnostic;
                d[0]=0x52465041;d[1]=1;d[2]=frame+1;d[3]=body->spheres.count;d[4]=body->allocated_bytes;
                d[5]=diagnostics?hash_bytes(2166136261u,&body->state,sizeof(body->state)):2166136261u;
                d[6]=diagnostics?hash_bytes(2166136261u,body->spheres.items,body->spheres.count*sizeof(*body->spheres.items)):2166136261u;
                memcpy(d+7,&body->state.bounds.radius,4);
            }
        }
        if(placement) {
            rf_animation_progress[1]=5;
            const rf_physics_body *body=placement->physics_body;
            const float *position=body && body->allocated_bytes?body->state.position:placement->position;
            const float *orientation=body && body->allocated_bytes?body->state.orientation:placement->orientation;
            rf_model_projection view=placement->world_view;
            if(placement->prepare_view) {status=placement->prepare_view(placement->view_context,frame,&controller,&view);if(status)goto done;}
            status=rf_model_local_view(&view,position,orientation,&render_view);if(status)goto done;
            clip_projection=placement->clip_projection;clip_planes=placement->planes;
        }
        if(placement && placement->secondary_select && placement->campaign_player && authored && frame) {
            int entered=placement->secondary_select(placement->secondary_context,frame,1);
            if(entered<0){status=entered;goto done;}
            if(entered>0) {
                const rf_motion_file *const *second_handles=handles;float zero[3]={0,0,0};int left;
                if(!second){second=calloc(1,sizeof(*second));if(!second){status=RF_IO;placement->secondary_select(placement->secondary_context,frame,0);goto done;}}
                if(!second->ready) {
                    /* Start from the primary's current playback, as the second
                     * human is created from a copy of the first. */
                    second->state=state;second->controller=controller;memcpy(second->resources,resources,sizeof(resources));
                    second->ready=1;
                }
                status=RF_OK;
                if(placement->player_stance)status=placement->player_stance(placement->stance_context,frame,&second->controller,motions);
                if(!status && placement->movement_select)status=placement->movement_select(placement->stance_context,frame,&second->controller,motions);
                if(!status)status=rf_motion_apply_controller(&second->controller,motions,frame_seconds,&second->state,second->resources,resource_count);
                if(!status)status=rf_motion_update(&second->state,second->resources,resource_count,frame_seconds);
                if(!status && player_motion_cache)second_handles=animation_motion_bind(player_motion_cache,handles,resource_count,&second->state,second->resident_handles);
                if(!status)status=rf_model_evaluate_playback(bones,count,&second->state,second_handles,second->resources,resource_count,zero,second->matrices,second->generations,256);
                if(!status) {
                    rf_model_projection second_view=placement->world_view;
                    second->published=published;second->published.matrices=(const float (*)[12])second->matrices;second->published.playback=&second->state;
                    if(placement->secondary_model)*placement->secondary_model=&second->published;
                    if(placement->published_model)*placement->published_model=&second->published;
                    if(placement->prepare_view)status=placement->prepare_view(placement->view_context,frame,&second->controller,&second_view);
                    if(placement->published_model)*placement->published_model=&published;
                }
                left=placement->secondary_select(placement->secondary_context,frame,0);
                if(!status)status=left;
                if(status)goto done;
            }
        }
        rf_animation_progress[1]=6;
        /* Collision ownership uses body spheres and the published bone pose,
         * not these discarded per-vertex positions. Retain this diagnostic in
         * checksummed runs, including its full validation and hash ordering. */
        if(diagnostics) {
            out[5]=hash_bytes(out[5],prepared,count*48);out[5]=hash_bytes(out[5],prepared_generations,count*2);
            for(vertex_index=0;vertex_index<vertex_count;++vertex_index) {
                rf_model_vertex *v=vertices+vertex_index;float position[3];
                status=rf_model_collision_vertex(v->position,v->weights,v->bones,prepared,count,position);if(status)goto done;
                out[5]=hash_bytes(out[5],position,sizeof(position));
            }
        } else rf_animation_diagnostic_work[3]+=vertex_count;
        for(render_batch=0;!(placement && placement->suppress_mesh) && render_batch<geometry.batch_count;++render_batch) {
            rf_animation_progress[1]=7;rf_animation_progress[3]=render_batch;
            const rf_model_draw_batch *draw=geometry.batches+render_batch;uint32_t n;
            uint32_t batch_indices;
            memset(render_memory,0xa5,render_bytes);
            status=rf_model_geometry_render_batch(&geometry,render_batch,prepared,count,&render_view,&render_lights,&render_output,&render_buffers);if(status)goto done;
            for(n=0;n<draw->vertices;++n) {
                uint32_t index=draw->first_vertex+n;int32_t distance=geometry.reuse[index];
                uint8_t *v=render_buffers.vertices[n];
                if(render_view.screen_clip && render_buffers.cache[n].clip)continue;
                if(distance>0) {
                    if(memcmp(render_buffers.cache[n].world,render_buffers.cache[n-distance].world,12) ||
                        render_buffers.cache[n].clip!=render_buffers.cache[n-distance].clip) {status=RF_FORMAT;goto done;}
                    if(render_buffers.cache[n].clip)continue;
                }
                if(memcmp(v+24,vertices[index].uv,8) || v[16]!=60 || v[17]!=50 || v[18]!=40 || v[19]!=255 ||
                    v[20]!=0xa5 || v[21]!=0xa5 || v[22]!=0xa5 || v[32]!=0xa5 || v[39]!=0xa5) {status=RF_FORMAT;goto done;}
            }
            status=rf_preview_model_emit(&geometry,render_batch,&render_buffers,render_indices,clip_pool,
                &render_view,&clip_planes,&clip_projection,&render_output,
                preview && (sink || frame==preview_frame)?preview:NULL,budget,&batch_indices);if(status)goto done;
            emitted_indices+=batch_indices;
        }
        out[2]=frame+1;
        rf_animation_progress[1]=8;
        if(sink) {preview->bytes=preview->count*sizeof(rf_preview_vertex);status=sink(sink_context,frame,preview);if(status)goto done;}
        rf_animation_progress[1]=9;
        frame_advance=placement && placement->campaign_player && rf_tick_frames_next>1?rf_tick_frames_next:1u;
    }
    if(!emitted_indices && !placement)status=RF_FORMAT;
done:
    rf_animation_progress[2]=(uint32_t)status;
    if(placement && placement->published_model)*placement->published_model=NULL;
    if(placement && placement->secondary_model)*placement->secondary_model=NULL;
    free(second);
    animation_motion_close(player_motion_cache);
    free(motion_cache);
    free(workspace);
    free(clip_pool);free(render_indices);
    free(render_memory);
    rf_model_geometry_close(&geometry);
    free(stored);
    free(payload);
    if (opened==2) rf_vpp_close(&archive);
    if (opened) rf_vpp_close(&meshes);
    out[0]=status==RF_OK ? 2u : 0x80000000u | (uint32_t)(-status);
    return status;
}

int rf_animation_check(const char *meshes_path,const char *motions_path,uint32_t out[8])
{ return animation_run(meshes_path,motions_path,out,NULL,0,0,NULL,NULL,NULL,NULL); }

int rf_animation_placement_from_level(const rf_level *level,const rf_level_entity *entity,
    rf_animation_placement *placement)
{
    rf_animation_placement value={0};uint32_t i,j;
    if(!level || !entity || !placement)return RF_RANGE;
    for(i=0;i<3;++i) {
        if(!isfinite(level->player_position[i]) || !isfinite(entity->position[i]))return RF_FORMAT;
        value.world_view.camera[i]=level->player_position[i];value.position[i]=entity->position[i];
        for(j=0;j<3;++j) {
            float scale=i==1?4.0f/3.0f:1.0f;
            if(!isfinite(level->player_orientation[i][j]) || !isfinite(entity->orientation[i][j]))return RF_FORMAT;
            value.world_view.rotation[i*3+j]=level->player_orientation[i][j]*scale;
            if(!isfinite(value.world_view.rotation[i*3+j]))return RF_FORMAT;
            value.orientation[i*3+j]=entity->orientation[i][j];
        }
    }
    value.world_view.perspective=value.world_view.compute_clip=value.world_view.clipping=1;
    value.world_view.far_clip=1;value.world_view.far_depth=1000;
    value.world_view.screen[0]=320;value.world_view.screen[1]=-240;
    value.world_view.screen[2]=320;value.world_view.screen[3]=240;
    value.planes.near_depth=.1f;value.planes.far_depth=1000;
    value.clip_projection.scale[0]=320;value.clip_projection.scale[1]=240;value.clip_projection.clamp=1;
    *placement=value;return RF_OK;
}
int rf_animation_preview_placed(const char *meshes_path,const char *motions_path,
    const rf_animation_placement *placement,uint32_t frame,rf_preview_mesh *mesh,uint32_t budget)
{
    uint32_t out[8];int status;
    if(!placement || !mesh || mesh->vertices || frame>=64 || budget<sizeof(rf_preview_vertex))return RF_RANGE;
    memset(mesh,0,sizeof(*mesh));if(!placement->suppress_mesh){mesh->vertices=malloc(budget);if(!mesh->vertices)return RF_IO;}
    status=animation_run(meshes_path,motions_path,out,mesh,frame,budget,NULL,NULL,placement,NULL);
    if(status) {rf_preview_close(mesh);return status;}
    mesh->bytes=mesh->count*sizeof(rf_preview_vertex);return RF_OK;
}

int rf_animation_preview(const char *meshes_path,const char *motions_path,uint32_t frame,rf_preview_mesh *mesh,uint32_t budget)
{
    uint32_t out[8];int status;
    if(!mesh || mesh->vertices || frame>=64 || budget<sizeof(rf_preview_vertex))return RF_RANGE;
    memset(mesh,0,sizeof(*mesh));mesh->vertices=malloc(budget);if(!mesh->vertices)return RF_IO;
    status=animation_run(meshes_path,motions_path,out,mesh,frame,budget,NULL,NULL,NULL,NULL);
    if(status || !mesh->count) {rf_preview_close(mesh);return status?status:RF_FORMAT;}
    mesh->bytes=mesh->count*sizeof(rf_preview_vertex);return RF_OK;
}
int rf_animation_stream(const char *meshes_path,const char *motions_path,uint32_t budget,rf_animation_frame_sink sink,void *context)
{
    rf_preview_mesh mesh={0};uint32_t out[8];int status;
    if(!sink || budget<sizeof(rf_preview_vertex))return RF_RANGE;
    mesh.vertices=malloc(budget);if(!mesh.vertices)return RF_IO;
    status=animation_run(meshes_path,motions_path,out,&mesh,0,budget,sink,context,NULL,NULL);
    rf_preview_close(&mesh);return status;
}
int rf_animation_stream_placed(const char *meshes_path,const char *motions_path,uint32_t budget,
    const rf_animation_placement *placement,rf_animation_frame_sink sink,void *context)
{
    rf_preview_mesh mesh={0};uint32_t out[8];int status;
    if(!placement || !sink || budget<sizeof(rf_preview_vertex))return RF_RANGE;
    if(!placement->suppress_mesh){mesh.vertices=malloc(budget);if(!mesh.vertices)return RF_IO;}
    status=animation_run(meshes_path,motions_path,out,&mesh,0,budget,sink,context,placement,NULL);
    rf_preview_close(&mesh);return status;
}
int rf_animation_stream_states(const char *meshes_path,const char *motions_path,uint32_t budget,
    const rf_animation_placement *placement,const rf_entity_state_set *states,
    rf_animation_frame_sink sink,void *context)
{
    rf_preview_mesh mesh={0};uint32_t out[8];int status;
    if(!placement || !states || !sink || budget<sizeof(rf_preview_vertex))return RF_RANGE;
    if(!placement->suppress_mesh){mesh.vertices=malloc(budget);if(!mesh.vertices)return RF_IO;}
    status=animation_run(meshes_path,motions_path,out,&mesh,0,budget,sink,context,placement,states);
    rf_preview_close(&mesh);return status;
}
