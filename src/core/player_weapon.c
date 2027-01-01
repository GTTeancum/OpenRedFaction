#include "rf/player_weapon.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
int rf_player_weapon_state_validate(rf_vpp *meshes,rf_vpp *motions,
    const rf_weapon_fp_state_definition *definition,uint32_t budget,uint32_t *valid_mask)
{
    struct state_scratch {
        rf_model_file model;rf_model_bone bones[50];unsigned char raw[4+50*56];
    } *scratch=NULL;
    rf_motion_file motion;rf_motion_track track;rf_motion_rotation_key rotation;rf_motion_position_key position;
    void *payload=NULL;uint32_t i,j,k,bone_count=0,bone_sections=0,mask=0;int status;
    if(!meshes || !motions || !definition || !valid_mask || definition->state_count>3 ||
       definition->primary_continuous>1 || definition->alternate_continuous>1 ||
       !memchr(definition->mesh,0,64) || (definition->state_count!=0)!=(definition->mesh[0]!=0))return RF_RANGE;
    for(i=0;i<3;++i)if(!memchr(definition->states[i],0,64) ||
       (i<definition->state_count)!=(definition->states[i][0]!=0))return RF_RANGE;
    if(!definition->state_count){*valid_mask=0;return RF_OK;}
    if(sizeof(*scratch)>budget)return RF_RANGE;
    scratch=malloc(sizeof(*scratch));if(!scratch)return RF_IO;
    status=rf_model_file_open(&scratch->model,meshes,definition->mesh);if(status)goto done;
    for(i=0;i<scratch->model.section_count;++i)if(scratch->model.sections[i].type==0x424f4e45) {
        const rf_model_section *section=scratch->model.sections+i;
        if(++bone_sections!=1){status=RF_FORMAT;goto done;}
        if(section->size>sizeof(scratch->raw)){status=RF_RANGE;goto done;}
        status=rf_vpp_read(meshes,&scratch->model.entry,section->offset,scratch->raw,section->size);if(status)goto done;
        status=rf_model_decode_bones(scratch->raw,section->size,scratch->bones,50,&bone_count);if(status)goto done;
    }
    if(!bone_count){status=RF_FORMAT;goto done;}
    /* Only the validated skeleton count crosses into motion admission. No
     * transforms, geometry, materials or character playback are constructed. */
    free(scratch);scratch=NULL;
    for(i=0;i<definition->state_count;++i) {
        status=rf_motion_file_open(&motion,motions,definition->states[i]);if(status)goto done;
        if(motion.header[6]!=bone_count){status=RF_FORMAT;goto done;}
        if(motion.entry.size>budget){status=RF_RANGE;goto done;}
        payload=malloc(motion.entry.size);if(!payload){status=RF_IO;goto done;}
        status=rf_vpp_read(motions,&motion.entry,0,payload,motion.entry.size);if(status)goto done;
        status=rf_motion_file_bind_memory(&motion,payload,motion.entry.size);if(status)goto done;
        for(j=0;j<bone_count;++j) {
            status=rf_motion_file_track(&motion,j,&track);if(status)goto done;
            for(k=0;k<track.rotation_count;++k) {
                status=rf_motion_file_rotation(&motion,j,k,&rotation);if(status)goto done;
            }
            for(k=0;k<track.position_count;++k) {
                status=rf_motion_file_position(&motion,j,k,&position);if(status)goto done;
            }
        }
        free(payload);payload=NULL;mask|=1u<<i;
    }
    *valid_mask=mask;status=RF_OK;
done:
    free(payload);free(scratch);return status;
}
void rf_player_weapon_close(rf_player_weapon **weapon)
{
    uint32_t i;rf_player_weapon *w;if(!weapon || !(w=*weapon))return;
    for(i=0;i<RF_PLAYER_WEAPON_CLIPS;i++)free(w->payloads[i]);
    rf_model_geometry_close(&w->geometry);rf_model_materials_close(&w->materials);
    free(w);*weapon=NULL;
}
int rf_player_weapon_open_view(rf_vpp *meshes,rf_vpp *motions,rf_vpp *maps,uint32_t map_count,
    const rf_weapon_view_definition *definition,uint32_t budget,rf_player_weapon **result)
{
    rf_player_weapon *w=NULL;rf_model_file *model=NULL;unsigned char *bones=NULL;
    uint32_t i,j,used=sizeof(rf_player_weapon),scratch=sizeof(rf_model_file)+4+50*56;int status;
    if(!meshes || !motions || !maps || !map_count || !definition || !result || *result)return RF_RANGE;
    if(!memchr(definition->mesh,0,64) || !definition->mesh[0])return RF_RANGE;
    if(!isfinite(definition->fov) || definition->fov<=0 || definition->fov>=180)return RF_RANGE;
    for(i=0;i<3;i++)if(!isfinite(definition->position[i]))return RF_RANGE;
    for(i=0;i<4;i++)if(!memchr(definition->clips[i],0,64) || (i<2 && !definition->clips[i][0]))return RF_RANGE;
    if(budget<used || budget-used<scratch)return RF_RANGE;
    w=calloc(1,sizeof(*w));model=calloc(1,sizeof(*model));bones=malloc(4+50*56);
    if(!w || !model || !bones){status=RF_IO;goto done;}
    memcpy(w->position,definition->position,sizeof(w->position));w->fov=definition->fov;w->infrared=definition->infrared;
    w->clip_count=definition->clips[3][0]?4:definition->clips[2][0]?3:2;
    status=rf_model_file_open(model,meshes,definition->mesh);if(status)goto done;
    for(i=0;i<model->section_count;i++)if(model->sections[i].type==0x424f4e45) {
        if(model->sections[i].size>4+50*56){status=RF_RANGE;goto done;}
        status=rf_vpp_read(meshes,&model->entry,model->sections[i].offset,bones,model->sections[i].size);if(status)goto done;
        status=rf_model_decode_bones(bones,model->sections[i].size,w->bones,50,&w->bone_count);if(status)goto done;
    }
    if(!w->bone_count || !model->lod_count){status=RF_FORMAT;goto done;}
    for(i=0;i<w->bone_count;i++){status=rf_model_bone_transform(w->bones[i].rotation,w->bones[i].position,w->stored[i]);if(status)goto done;}
    {rf_model_attachment tag;uint32_t found=0;
     for(i=0;i<model->lods[0].attachment_count;i++) {
        status=rf_model_file_attachment(model,0,i,&tag);if(status)goto done;
        for(j=0;j<2;j++)if(!strcmp(tag.name,j?"ammo_digit_2":"ammo_digit_1") && tag.parent>=0 && (uint32_t)tag.parent<w->bone_count)
            {w->digit_tags[j]=tag;found|=1u<<j;}
        /* Muzzle_1 (5a0ea0); compared without case, as authored tag names vary in case. */
        if(!w->has_muzzle && tag.parent>=0 && (uint32_t)tag.parent<w->bone_count) {
            const char *a=tag.name,*b="muzzle_1";
            while(*a && *b && (*a>='A' && *a<='Z'?*a+32:*a)==*b){++a;++b;}
            if(!*a && !*b){w->muzzle_tag=tag;w->has_muzzle=1;}
        }
        if(!w->has_weapon_tag && tag.parent>=0 && (uint32_t)tag.parent<w->bone_count) {
            const char *a=tag.name,*b="weapon";
            while(*a && *b && (*a>='A' && *a<='Z'?*a+32:*a)==*b){++a;++b;}
            if(!*a && !*b){w->weapon_tag=tag;w->has_weapon_tag=1;}
        }
        for(j=0;j<3;j++)if(!w->has_eject_tag[j] && tag.parent>=0 && (uint32_t)tag.parent<w->bone_count) {
            const char *a=tag.name,*b=j==2?"clip_eject_1":j?"shell_eject_2":"shell_eject_1";
            while(*a && *b && (*a>='A' && *a<='Z'?*a+32:*a)==*b){++a;++b;}
            if(!*a && !*b){w->eject_tag[j]=tag;w->has_eject_tag[j]=1;}
        }
        for(j=0;j<4;j++)if(!w->has_effect_tag[j==3] && tag.parent>=0 && (uint32_t)tag.parent<w->bone_count) {
            static const char *const names[4]={"fork_1","thruster_1","pilot_light_1","cart_1"};const char *a=tag.name,*b=names[j];
            while(*a && *b && (*a>='A' && *a<='Z'?*a+32:*a)==*b){++a;++b;}
            if(!*a && !*b){w->effect_tag[j==3]=tag;w->has_effect_tag[j==3]=1;}
        }
     }
     w->ammo_digits=found==3;}
    status=rf_model_geometry_open(&w->geometry,model,0,budget-used-scratch);if(status)goto done;
    used+=w->geometry.accounted_bytes;
    /* Every first-person view repeats the hand/arm textures (envirohand,
     * hand1st, armnew1 ...); decode each archive entry once across views. */
    rf_materials_share_scope(1);
    status=rf_model_materials_open(&w->materials,model,maps,map_count,budget-used-scratch);
    rf_materials_share_scope(0);if(status)goto done;
    w->peak_bytes=used+w->materials.peak_bytes+scratch;used+=w->materials.resident_bytes;
    for(i=0;i<w->clip_count;i++) {
        rf_motion_track track;
        if(!definition->clips[i][0])continue;
        status=rf_motion_file_open(w->clips+i,motions,definition->clips[i]);if(status)goto done;
        if(w->clips[i].entry.size>budget-used-scratch){status=RF_RANGE;goto done;}
        w->payloads[i]=malloc(w->clips[i].entry.size);if(!w->payloads[i]){status=RF_IO;goto done;}
        status=rf_vpp_read(motions,&w->clips[i].entry,0,w->payloads[i],w->clips[i].entry.size);if(status)goto done;
        status=rf_motion_file_bind_memory(w->clips+i,w->payloads[i],w->clips[i].entry.size);if(status)goto done;
        for(j=0;j<w->bone_count;j++){status=rf_motion_file_track(w->clips+i,j,&track);if(status)goto done;}
        status=rf_motion_file_track(w->clips+i,0,&track);if(status)goto done;
        w->resources[i].comparison=track.envelope;w->resources[i].looping=i==0 || (i==3 && definition->alt_loop);
        w->clips[i].archive=NULL;used+=w->clips[i].entry.size;
    }
    /* The clips that only show: one that is missing or too large is left out. */
    for(i=RF_PLAYER_WEAPON_RUN;i<RF_PLAYER_WEAPON_CLIPS;i++) {
        const char *name=definition->more[i-RF_PLAYER_WEAPON_RUN];rf_motion_file *clip=w->clips+i;rf_motion_track track;
        if(!memchr(name,0,64) || !name[0] || rf_motion_file_open(clip,motions,name))continue;
        if(clip->entry.size<=budget-used-scratch && clip->entry.size<=RF_PLAYER_WEAPON_EXTRA_CLIP && (w->payloads[i]=malloc(clip->entry.size))!=NULL) {
            status=rf_vpp_read(motions,&clip->entry,0,w->payloads[i],clip->entry.size);
            if(!status)status=rf_motion_file_bind_memory(clip,w->payloads[i],clip->entry.size);
            if(!status && clip->header[6]!=w->bone_count)status=RF_FORMAT;
            for(j=0;!status && j<w->bone_count;j++)status=rf_motion_file_track(clip,j,&track);
            if(!status)status=rf_motion_file_track(clip,0,&track);
            if(!status){w->resources[i].comparison=track.envelope;w->resources[i].looping=i==RF_PLAYER_WEAPON_RUN;clip->archive=NULL;used+=clip->entry.size;w->extra_bytes+=clip->entry.size;continue;}
        }
        free(w->payloads[i]);w->payloads[i]=NULL;memset(clip,0,sizeof(*clip));
    }
    status=RF_OK;
    w->resident_bytes=used;if(used+scratch>w->peak_bytes)w->peak_bytes=used+scratch;
    *result=w;w=NULL;status=RF_OK;
done:
    free(bones);free(model);rf_player_weapon_close(&w);return status;
}

int rf_player_weapon_open(rf_vpp *meshes,rf_vpp *motions,rf_vpp *maps,uint32_t map_count,
    uint32_t budget,rf_player_weapon **result)
{
    const rf_weapon_view_definition pistol={"fp_glock.v3c",{"fp_glock_idle.rfa","fp_glock_fire.rfa","fp_glock_reload.rfa"},0,
        {-.110f,-.140f,-.342f},65,0};
    return rf_player_weapon_open_view(meshes,motions,maps,map_count,&pistol,budget,result);
}

int rf_player_weapon_choose(rf_motion_controller *c,const int32_t motions[23],const rf_player_weapon_motion *m)
{
    const float *v;int status;
    if(!c || !motions || !m || !isfinite(m->command[0]) || !isfinite(m->command[1]) || !isfinite(m->command[2]))return RF_RANGE;
    if(m->firing)return rf_motion_has_state(c,2)?RF_OK:rf_motion_request_state(c,motions,2,.2f);
    if(!rf_motion_has_state(c,0)){status=rf_motion_request_state(c,motions,0,.2f);if(status)return status;}
    v=m->command;
    /* 4aa423..4aa490 looks at swimming, falling and speed only to ask for idle
     * again, which the line above has just done. */
    if(!m->running || (v[0]==0 && v[1]==0 && v[2]==0) || rf_motion_has_state(c,1))return RF_OK;
    return rf_motion_request_state(c,motions,v[0]>.1f || v[0]<-.1f || v[2]>.1f || v[2]<-.1f?1:0,.2f);
}
static int player_weapon_action(const rf_player_weapon *w,uint32_t *playing)
{
    float left=0;int status=RF_OK;*playing=0;
    if(w->action){status=rf_motion_remaining(&w->playback,w->resources,RF_PLAYER_WEAPON_CLIPS,(int32_t)w->action,&left);*playing=!status && left>0;}
    return status;
}
int rf_player_weapon_advance(rf_player_weapon *w,int32_t request,const rf_player_weapon_motion *motion,float elapsed)
{
    const rf_motion_file *files[RF_PLAYER_WEAPON_CLIPS]={0};rf_player_weapon_motion m={0};float displacement[3]={0};
    int32_t motions[23];uint32_t i,playing;int status;
    if(!w || request<-1 || request>=RF_PLAYER_WEAPON_CLIPS || request==RF_PLAYER_WEAPON_RUN || (request>=0 && !w->payloads[request]) ||
       (request>=0 && request<4 && (uint32_t)request>=w->clip_count) || !isfinite(elapsed) || elapsed<0 || elapsed>1)return RF_RANGE;
    if(!w->initialized) {
        rf_motion_playback_initialize(&w->playback);
        for(i=0;i<RF_PLAYER_WEAPON_CLIPS;i++)w->resources[i].references=0; /* This owner is the only consumer. */
        memset(w->generations,0xff,sizeof(w->generations));memset(w->prepared_generations,0xff,sizeof(w->prepared_generations));
        w->states=(rf_motion_controller){.next=-1};w->loop=-1;w->action=0;w->initialized=1;
    }
    if(request>=0) {
        rf_motion_slot_state *active=&w->playback.completion.active;
        for(i=0;i<active->count;)if(!w->resources[active->slots[i].motion].looping) { /* 503400 */
            status=rf_motion_remove_slot(active,active->slots[i].motion,&w->resources[active->slots[i].motion].references);if(status)return status;
        } else i++;
        w->playback.completion.frozen=0;w->action=0;w->loop=-1;
        if(request && w->resources[request].looping)w->loop=request;
        else if(request){w->action=(uint32_t)request;status=rf_motion_start(&w->playback,w->resources,RF_PLAYER_WEAPON_CLIPS,request,1,0);if(status)return status;}
    }
    for(i=0;i<23;i++)motions[i]=-1;
    motions[0]=0;if(w->payloads[RF_PLAYER_WEAPON_RUN])motions[1]=RF_PLAYER_WEAPON_RUN;motions[2]=w->loop;
    if(motion)m=*motion;
    m.firing=w->loop>=0;
    if(w->loop<0) { /* the clip of a held fire that has ended fades out */
        if(w->states.current==2 || w->states.next==2)for(i=1;i<4;i++)if(w->resources[i].looping && w->resources[i].references>0)motions[2]=(int32_t)i;
        if(motions[2]<0){if(w->states.current==2)w->states=(rf_motion_controller){.next=-1};else if(w->states.next==2){w->states.next=-1;w->states.duration=0;}}
    }
    status=rf_player_weapon_choose(&w->states,motions,&m);if(status)return status;
    status=rf_motion_apply_controller(&w->states,motions,elapsed,&w->playback,w->resources,RF_PLAYER_WEAPON_CLIPS);if(status)return status;
    status=rf_motion_update(&w->playback,w->resources,RF_PLAYER_WEAPON_CLIPS,elapsed);if(status)return status;
    status=player_weapon_action(w,&playing);if(status)return status;
    if(!playing)w->action=0;
    w->current=w->action && (w->action<4 || w->action==RF_PLAYER_WEAPON_DRAW || w->action==RF_PLAYER_WEAPON_HOLSTER ||
        w->action==RF_PLAYER_WEAPON_FIRE_FAIL)?w->action:w->loop>0?(uint32_t)w->loop:0;
    for(i=0;i<RF_PLAYER_WEAPON_CLIPS;i++)if(w->payloads[i])files[i]=w->clips+i;
    status=rf_model_evaluate_playback(w->bones,w->bone_count,&w->playback,files,w->resources,RF_PLAYER_WEAPON_CLIPS,
        displacement,w->pose,w->generations,50);if(status)return status;
    return rf_model_prepare_skinning(w->stored,w->pose,w->bone_count,(uint16_t)w->playback.generation,
        w->prepared,w->prepared_generations,50);
}
int rf_player_weapon_step(rf_player_weapon *w,int32_t request,float elapsed){return rf_player_weapon_advance(w,request,NULL,elapsed);}
