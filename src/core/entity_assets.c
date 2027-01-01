#include "rf/entity_assets.h"
#include "rf/clutter.h"
#include "rf/glare.h"
#include <limits.h>
#include "rf/model.h"
#include "rf/model_file.h"
#include "rf/effect.h"
#include "rf/audio.h"
#include "rf/eye.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>
#include <stdio.h>
int rf_entity_vitals_config_load(rf_vpp *tables,const char *class_name,uint32_t budget,
    rf_entity_creation_vitals_class *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !class_name || !*class_name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_entity_vitals_config_read(text,entry.size,class_name,result);
    free(text);return status;
}
int rf_entity_physics_config_load(rf_vpp *tables,const char *class_name,
    uint32_t scratch_budget,rf_entity_physics_config *result)
{
    rf_vpp_entry entity,material;rf_entity_physics_config value={0};
    uint32_t size;void *scratch;int status;
    if(!tables || !class_name || !*class_name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entity);if(status)return status;
    status=rf_vpp_find(tables,"materials.tbl",&material);if(status)return status;
    size=entity.size>material.size?entity.size:material.size;
    if(!entity.size || !material.size || size>scratch_budget)return RF_RANGE;
    scratch=malloc(size);if(!scratch)return RF_RANGE;
    status=rf_vpp_read(tables,&entity,0,scratch,entity.size);
    if(!status)status=rf_entity_class_physics_read(scratch,entity.size,class_name,&value.authored);
    if(!status)status=rf_entity_sphere_declarations_read(scratch,entity.size,class_name,&value.spheres);
    if(!status)status=rf_vpp_read(tables,&material,0,scratch,material.size);
    if(!status)status=rf_entity_material_read(scratch,material.size,value.authored.material,&value.material);
    free(scratch);if(!status)*result=value;return status;
}
int rf_entity_assets_load(const char *path,const char *class_name,const char *skin,
    rf_entity_assets *assets,uint32_t budget)
{
    rf_vpp archive;rf_vpp_entry entry;void *text=NULL;int status;
    if(!path || !class_name || !skin || !assets)return RF_RANGE;
    status=rf_vpp_open(&archive,path);if(status)return status;
    status=rf_vpp_find(&archive,"entity.tbl",&entry);
    if(!status && (!entry.size || entry.size>budget))status=RF_RANGE;
    if(!status) {text=malloc(entry.size);if(!text)status=RF_RANGE;}
    if(!status)status=rf_vpp_read(&archive,&entry,0,text,entry.size);
    if(!status)status=rf_entity_assets_read(text,entry.size,class_name,skin,assets);
    free(text);rf_vpp_close(&archive);return status;
}
int rf_entity_skeletal_filename(const char *authored,char compiled[64])
{return rf_model_compiled_filename(authored,compiled,".v3c");}
int rf_entity_state_motion_open(const char *tables_path,const char *class_name,
    const char *weapon,const char *state,rf_vpp *motions,uint32_t budget,rf_motion_file *file)
{
    char authored[64],compiled[64];rf_motion_file value;int status;
    if(!motions || !file)return RF_RANGE;
    status=rf_entity_state_motion_load(tables_path,class_name,weapon,state,authored,budget);
    if(status)return status;
    if(!*authored)return RF_NOT_FOUND;
    status=rf_motion_compiled_filename(authored,compiled);if(status)return status;
    status=rf_motion_file_open(&value,motions,compiled);if(status)return status;
    *file=value;return RF_OK;
}
int rf_entity_class_spheres_resolve(const rf_model_file *model,const float (*matrices)[12],uint32_t bone_count,
    const rf_entity_physics_config *config,rf_entity_class_sphere spheres[8],uint32_t *sphere_count)
{
    rf_entity_class_sphere resolved[8]={0};uint32_t n=0,j;int status;
    if(!model || !config || !spheres || !sphere_count || (bone_count && !matrices))return RF_RANGE;
    for(j=0;j<8;++j) {
        rf_model_collision_sphere sphere;float posed[4];
        status=rf_model_file_collision_sphere(model,j,&sphere);
        if(status==RF_NOT_FOUND)break;if(status)return status;
        status=rf_model_collision_sphere_pose(&sphere,matrices,bone_count,posed);if(status)return status;
        if(strlen(sphere.name)>=24)return RF_RANGE;
        strcpy(resolved[j].name,sphere.name);memcpy(resolved[j].center,posed,12);
        if(config->authored.flags&0x24000)resolved[j].center[0]=resolved[j].center[2]=0;
        resolved[j].radius=posed[3];resolved[j].selected_scalar=1;resolved[j].parameter_10=-1;resolved[j].model_index=j;++n;
    }
    status=rf_entity_sphere_overrides(resolved,n,config->spheres.items,config->spheres.count,0);if(status)return status;
    memcpy(spheres,resolved,sizeof(resolved));*sphere_count=n;return RF_OK;
}
int rf_entity_class_spheres_build(const rf_model_file *model,const float (*matrices)[12],uint32_t bone_count,
    const rf_entity_physics_config *config,rf_physics_sphere spheres[8],uint32_t *sphere_count)
{
    rf_entity_class_sphere resolved[8];uint32_t n,j;int status;
    if(!spheres || !sphere_count)return RF_RANGE;
    status=rf_entity_class_spheres_resolve(model,matrices,bone_count,config,resolved,&n);if(status)return status;
    /* Preserve the original physical projection, including unused output rows.
     * Damage metadata never changes the movement/stance sphere ABI. */
    for(j=0;j<n;++j) {
        memcpy(spheres[j].center,resolved[j].center,12);spheres[j].radius=resolved[j].radius;
        spheres[j].parameter_10=resolved[j].parameter_10;spheres[j].opaque_14=resolved[j].opaque_14;
    }
    *sphere_count=n;return RF_OK;
}
int rf_entity_class_stance_build(const rf_model_file *model,const rf_model_bone *bones,uint32_t bone_count,
    const rf_motion_playback_state *initial,const rf_motion_file *const *handles,
    const rf_motion_playback_resource *resources,uint32_t resource_count,int32_t crouch,
    const rf_entity_physics_config *config,const rf_physics_sphere *standing,uint32_t sphere_count,rf_physics_stance_cache *result,
    const rf_model_attachment *eye,const float eye_transform[12],float *eye_offsets,uint32_t scratch_budget)
{
    rf_motion_playback_state state;rf_motion_playback_resource *copied;
    uint64_t scratch=(uint64_t)resource_count*sizeof(*copied)+(uint64_t)bone_count*48;
    rf_physics_stance_cache value={0};uint16_t generations[256]={0};float displacement[3]={0};
    float (*matrices)[12],offsets[6],crouch_eye[12];uint32_t i;int status;
    if(!model || !initial || !config || !result || !bones || !bone_count || bone_count>256 ||
       sphere_count>8 || (sphere_count && !standing) || (resource_count && (!resources || !handles)) ||
       scratch>scratch_budget || (eye_offsets && (!eye || !eye_transform || (uint32_t)eye->parent>=bone_count)))return RF_RANGE;
    state=*initial;
    copied=resource_count?malloc(resource_count*sizeof(*copied)):NULL;
    if(resource_count && !copied)return RF_IO;
    if(resource_count)memcpy(copied,resources,resource_count*sizeof(*copied));
    matrices=malloc(bone_count*48);if(!matrices){free(copied);return RF_IO;}
    status=RF_OK;
    if(eye_offsets) {
        /* Class offsets use identity/zero placement, not the diagnostic's
         * root displacement. Re-evaluate the initial pose in this workspace. */
        for(i=0;i<bone_count;++i)generations[i]=(uint16_t)(state.generation-1);
        status=rf_model_evaluate_playback(bones,bone_count,&state,handles,copied,resource_count,displacement,matrices,generations,bone_count);
        if(!status)status=rf_model_compose_transform(eye_transform,matrices[eye->parent],crouch_eye);
        if(!status)memcpy(offsets,crouch_eye+9,12);
    }
    if(!status)status=rf_motion_stop_looping(&state,copied,resource_count);
    if(!status)status=rf_motion_set_weight(&state,copied,resource_count,crouch,1);
    if(!status)status=rf_motion_update(&state,copied,resource_count,.2f);
    for(i=0;i<bone_count;++i)generations[i]=(uint16_t)(state.generation-1);
    if(!status)status=rf_model_evaluate_playback(bones,bone_count,&state,handles,copied,resource_count,displacement,matrices,generations,bone_count);
    if(!status && eye_offsets) {
        status=rf_model_compose_transform(eye_transform,matrices[eye->parent],crouch_eye);
        if(!status) {
            memcpy(offsets+3,crouch_eye+9,12);
            /* 423bd0 / 40a150: class flag 20000 keeps only eye height. */
            if(config->authored.flags&0x20000u)offsets[0]=offsets[2]=offsets[3]=offsets[5]=0;
        }
    }
    value.count=sphere_count;
    for(i=0;!status && i<value.count;++i) {
        rf_model_collision_sphere sphere;float posed[4],difference;
        status=rf_model_file_collision_sphere(model,i,&sphere);if(status)break;
        status=rf_model_collision_sphere_pose(&sphere,matrices,bone_count,posed);if(status)break;
        memcpy(value.centers[0][i],standing[i].center,12);
        memcpy(value.centers[1][i],posed,12);
        if(config->authored.flags&0x24000)value.centers[1][i][0]=value.centers[1][i][2]=0;
        difference=(float)((double)value.centers[0][i][1]-value.centers[1][i][1]);
        value.height_difference=fmaxf(value.height_difference,difference);
    }
    free(matrices);free(copied);if(!status) {*result=value;if(eye_offsets)memcpy(eye_offsets,offsets,sizeof(offsets));}return status;
}
float rf_entity_class_drag(float mass,float speed,float acceleration,uint32_t class_flags)
{
    double value;
    if(!isfinite(mass) || !isfinite(speed) || !isfinite(acceleration) || speed==0)return 100.0f;
    value=((double)mass*acceleration)/(((class_flags&0x40u)?2.0:1.0)*speed);
    return isfinite(value)?(float)value:100.0f;
}
int rf_entity_body_open_accounted(const rf_entity_physics_config *config,const rf_physics_sphere *spheres,
    uint32_t count,const float position[3],const float orientation[9],uint32_t creation_flags,
    uint32_t budget,rf_physics_body *result,const rf_prepare_memory *memory)
{
    rf_physics_body body={0};rf_physics_body_parameters parameters={0};int status;
    if(!config || !position || !orientation || !result || count>8 || (count && !spheres) ||
       result->allocated_bytes || result->spheres.items || result->spheres.count || result->spheres.allocated_bytes)return RF_RANGE;
    if(!(config->authored.mass>0))return RF_FORMAT; /* Generated mass remains separate. */
    parameters.mass=config->authored.mass;parameters.coefficients[0]=config->material.elasticity;
    parameters.coefficients[1]=10;parameters.coefficients[2]=config->material.friction;
    memcpy(parameters.position,position,12);memcpy(parameters.orientation,orientation,36);
    /* 42256b zero tensor;49ec90's empty-sphere fallback installs identity. */
    if(count==0)parameters.local_tensor[0]=parameters.local_tensor[4]=parameters.local_tensor[8]=1;
    parameters.flags=rf_entity_creation_physics_flags(creation_flags,config->authored.flags,
        config->authored.flags2,config->authored.use_kind,0);
    status=rf_physics_body_open_accounted(&parameters,NULL,0,budget,&body,memory);
    if(!status)status=rf_physics_body_replace_spheres_accounted(&body,spheres,count,budget,memory);
    if(status){rf_physics_body_close(&body);return status;}
    *result=body;return RF_OK;
}
int rf_entity_body_open(const rf_entity_physics_config *config,const rf_physics_sphere *spheres,
    uint32_t count,const float position[3],const float orientation[9],uint32_t creation_flags,
    uint32_t budget,rf_physics_body *result)
{return rf_entity_body_open_accounted(config,spheres,count,position,orientation,creation_flags,budget,result,NULL);}
typedef struct lexer {const unsigned char *text;uint32_t size,at;} lexer;
static int same(const char *a,const char *b)
{
    while(*a && *b) {unsigned x=(unsigned char)*a++,y=(unsigned char)*b++;
        if(x>='A' && x<='Z')x+=32;if(y>='A' && y<='Z')y+=32;if(x!=y)return 0;}
    return *a==*b;
}
/* Scoped table-text reuse (see entity_assets.h). Keyed by the bound archive
 * handle, its stream and open serial, plus the entry's byte range. */
#define TABLE_CACHE_SLOTS 4u
#define TABLE_CACHE_BYTES (160u*1024u)
static struct {
    rf_vpp *archive;FILE *stream;uint32_t serial,active,count,bytes;
    struct {uint32_t offset,size;void *text;} slots[TABLE_CACHE_SLOTS];
} table_cache;
void rf_table_text_cache_end(void)
{
    uint32_t i;
    for(i=0;i<table_cache.count;++i)free(table_cache.slots[i].text);
    memset(&table_cache,0,sizeof(table_cache));
}
void rf_table_text_cache_begin(rf_vpp *tables)
{
    rf_table_text_cache_end();if(!tables)return;
    table_cache.archive=tables;table_cache.stream=tables->stream;table_cache.serial=tables->serial;table_cache.active=1;
}
static int table_cache_bound(const rf_vpp *tables)
{
    return table_cache.active && tables==table_cache.archive &&
        tables->stream==table_cache.stream && tables->serial==table_cache.serial;
}
void *rf_table_text_acquire(rf_vpp *tables,const rf_vpp_entry *entry,int *status)
{
    uint32_t i;void *text;
    if(!tables || !entry || !status)return NULL;
    if(table_cache_bound(tables))for(i=0;i<table_cache.count;++i)
        if(table_cache.slots[i].offset==entry->offset && table_cache.slots[i].size==entry->size){*status=RF_OK;return table_cache.slots[i].text;}
    text=malloc(entry->size);if(!text)return NULL;
    *status=rf_vpp_read(tables,entry,0,text,entry->size);
    if(!*status && table_cache_bound(tables) && table_cache.count<TABLE_CACHE_SLOTS &&
       entry->size<=TABLE_CACHE_BYTES-table_cache.bytes) {
        table_cache.slots[table_cache.count].offset=entry->offset;table_cache.slots[table_cache.count].size=entry->size;
        table_cache.slots[table_cache.count++].text=text;table_cache.bytes+=entry->size;
    }
    return text;
}
void rf_table_text_release(void *text)
{
    uint32_t i;if(!text)return;
    for(i=0;i<table_cache.count;++i)if(table_cache.slots[i].text==text)return;
    free(text);
}
/* Writes only caller-local working records; public wrappers commit together. */
static int skeletal_assets_load(const char *tables_path,const char *class_name,const char *skin,
    rf_vpp *meshes,uint32_t table_budget,rf_entity_assets *assets,rf_vpp_entry *mesh)
{
    char compiled[64];const char *extension;int status;
    status=rf_entity_assets_load(tables_path,class_name,skin,assets,table_budget);
    if(status)return status;
    extension=strrchr(assets->model,'.');
    if(!extension || !same(extension,".vcm"))return RF_FORMAT;
    status=rf_entity_skeletal_filename(assets->model,compiled);if(status)return status;
    return rf_vpp_find(meshes,compiled,mesh);
}
int rf_entity_skeletal_assets_load(const char *tables_path,const char *class_name,const char *skin,
    rf_vpp *meshes,uint32_t table_budget,rf_entity_skeletal_assets *result)
{
    rf_entity_skeletal_assets value;int status;
    if(!tables_path || !class_name || !skin || !meshes || !result)return RF_RANGE;
    status=skeletal_assets_load(tables_path,class_name,skin,meshes,table_budget,&value.assets,&value.mesh);
    if(status)return status;
    *result=value;return RF_OK;
}
int rf_level_actor_assets_load(const rf_level *level,int32_t uid,const char *tables_path,
    rf_vpp *meshes,uint32_t table_budget,rf_level_actor_assets *result)
{
    rf_level_actor_assets value;int status;
    if(!level || !tables_path || !meshes || !result)return RF_RANGE;
    status=rf_level_entity_find(level,uid,&value.entity);if(status)return status;
    status=skeletal_assets_load(tables_path,value.entity.class_name,value.entity.skin,
        meshes,table_budget,&value.assets,&value.mesh);if(status)return status;
    *result=value;return RF_OK;
}
/* Equivalent to strchr("(){}",c) for the nonzero bytes token() tests;
 * avoids a library call per byte while scanning large tables. */
static int token_bracket(unsigned char c){return c=='(' || c==')' || c=='{' || c=='}';}
static int token(lexer *l,char out[256],int *quoted)
{
    uint32_t n=0;unsigned c;
    for(;;) {
        while(l->at<l->size && l->text[l->at]<=32) {if(!l->text[l->at])return RF_FORMAT;++l->at;}
        if(l->at==l->size)return RF_NOT_FOUND;
        if(l->at+1<l->size && l->text[l->at]=='/' && l->text[l->at+1]=='/') {
            while(l->at<l->size && l->text[l->at]!='\n')++l->at;
        } else break;
    }
    *quoted=l->text[l->at]=='"';
    if(*quoted) {
        ++l->at;
        while(l->at<l->size && l->text[l->at]!='"') {
            c=l->text[l->at++];if(!c || c=='\r' || c=='\n')return RF_FORMAT;
            if(n==255)return RF_RANGE;out[n++]=(char)c;
        }
        if(l->at==l->size)return RF_FORMAT;++l->at;
    } else if(token_bracket(l->text[l->at]))out[n++]=(char)l->text[l->at++];
    else while(l->at<l->size && l->text[l->at]>32 && !token_bracket(l->text[l->at]) && l->text[l->at]!='"') {
        if(l->at+1<l->size && l->text[l->at]=='/' && l->text[l->at+1]=='/')break;
        if(n==255)return RF_RANGE;out[n++]=(char)l->text[l->at++];
    }
    out[n]=0;return RF_OK;
}
int rf_movement_descriptor_load(rf_vpp *tables,uint32_t index,uint32_t budget,rf_movement_descriptor *result)
{
    static const char *names[]={"none","run","climb","fall","swim","apc","apc fall","sub","sub fall","fighter","turret","robot fly","hover","freelookcam","deadcam","john's descent flying mode"};
    static const char *refs[2][4]={{"none","eye","body","parent"},{"none","eye-obj","body-obj","body-world"}};
    rf_vpp_entry entry;rf_movement_descriptor value={0};lexer l;char t[256];void *text;
    uint32_t mask=0,axis,kind,i;int status,quoted,found=0;
    if(!tables || !result || index>=16)return RF_RANGE;
    status=rf_vpp_find(tables,"movemodes.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto done;
    l.text=text;l.size=entry.size;l.at=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted) {status=RF_FORMAT;goto done;}
            found=same(t,names[index]);
        } else if(found && (same(t,"$move") || same(t,"$rot"))) {
            kind=same(t,"$rot");
            if(token(&l,t,&quoted) || quoted) {status=RF_FORMAT;goto done;}
            axis=same(t,"x")?0:same(t,"y")?1:same(t,"z")?2:3;
            if(axis==3 || (mask&(1u<<(kind*3+axis))) || token(&l,t,&quoted) || quoted || !same(t,"ref:") ||
               token(&l,t,&quoted) || !quoted) {status=RF_FORMAT;goto done;}
            for(i=0;i<4;++i)if(same(t,refs[kind][i]))break;
            (kind?value.rotation:value.translation)[axis]=i==4?0:i;
            mask|=1u<<(kind*3+axis);
        }
    }
    if(status==RF_NOT_FOUND || status==RF_OK) {
        status=!found?RF_NOT_FOUND:mask!=63?RF_FORMAT:RF_OK;
        if(!status) {value.enabled=1;value.index=index;*result=value;}
    }
done:
    free(text);return status;
}
static int asset(char destination[64],const char *source)
{size_t n=strlen(source);if(!n || n>=64)return RF_RANGE;memcpy(destination,source,n+1);return RF_OK;}
int32_t rf_weapon_name_find(const rf_weapon_names *table,const char *name)
{
    uint32_t i;if(!name)name="";
    for(i=0;i<table->count;++i)if(same(table->names[i],name))return (int32_t)i;
    return -1;
}
int rf_weapon_names_read(const void *text,uint32_t bytes,rf_weapon_names *result)
{
    rf_weapon_names v={0};lexer l={(const unsigned char*)text,bytes,0};char t[256];int q,status,section=0;
    if(!text || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"#Primary") || same(t,"#Secondary")) {
            int next=same(t,"#Primary")?1:3;
            if((next==1 && section!=0) || (next==3 && section!=2))return RF_FORMAT;
            if(token(&l,t,&q) || q || !same(t,"Weapons"))return RF_FORMAT;
            section=next;
        } else if(same(t,"#End")) {
            if(section!=1 && section!=3)return RF_FORMAT;
            if(section==1)v.primary_count=v.count;
            ++section;
        } else if(same(t,"$Name:")) {
            if(section!=1 && section!=3)return RF_FORMAT;
            if(v.count==64)return RF_RANGE;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            if(*t){status=asset(v.names[v.count],t);if(status)return status;}
            ++v.count;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(section!=4)return RF_FORMAT;
    *result=v;return RF_OK;
}
int rf_weapon_names_load(rf_vpp *tables,uint32_t budget,rf_weapon_names *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_RANGE;
    if(!status)status=rf_weapon_names_read(text,entry.size,result);
    rf_table_text_release(text);return status;
}
int rf_entity_weapon_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_weapon_names *weapons,uint32_t groups[2])
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];uint32_t masks[2]={0};int status,q,selected=0,found=0;
    if(!text || !class_name || !*class_name || !weapons || weapons->count>64 || !groups)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"+Weapon")) {
            int32_t id;uint32_t bit;
            if(token(&l,t,&q) || q || !same(t,"Specific:"))return RF_FORMAT;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            id=rf_weapon_name_find(weapons,t);if(id<0)return RF_NOT_FOUND;
            bit=1u<<((uint32_t)id&31u);if(masks[(uint32_t)id>>5]&bit)return RF_FORMAT;
            masks[(uint32_t)id>>5]|=bit;
        }
    }
    if(status!=RF_NOT_FOUND && status!=RF_OK)return status;
    if(!found)return RF_NOT_FOUND;
    memcpy(groups,masks,sizeof(masks));return RF_OK;
}
int rf_entity_default_weapons_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_weapon_names *weapons,rf_entity_default_weapons *result)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];
    rf_entity_default_weapons v={-1,-1,-1};uint32_t mask=0;int status,q,selected=0,found=0;
    if(!text || !class_name || !*class_name || !weapons || weapons->count>64 || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"$Default")) {
            uint32_t bit;int32_t id;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            bit=same(t,"Primary:")?1:same(t,"Secondary:")?2:same(t,"Melee:")?4:0;if(!bit)continue;
            if(mask&bit || token(&l,t,&q) || !q)return RF_FORMAT;
            id=*t?rf_weapon_name_find(weapons,t):-1;
            if(bit==1)v.primary=id;else if(bit==2)v.secondary=id;else v.melee=id;mask|=bit;
        }
    }
    if(status!=RF_NOT_FOUND && status!=RF_OK)return status;
    if(!found)return RF_NOT_FOUND;if((mask&3)!=3)return RF_FORMAT;
    *result=v;return RF_OK;
}
static int sphere_number(lexer *l,float *result)
{
    char t[256];uint32_t at=0,digits=0;int quoted,status,negative=0,fraction=0,exponent=0,exp_negative=0;double value=0;
    status=token(l,t,&quoted);if(status || quoted)return RF_FORMAT;
    /* NXDK strtod/strtof are assertion stubs. Authored decimal syntax only. */
    if(t[at]=='+' || t[at]=='-')negative=t[at++]=='-';
    while(t[at]>='0' && t[at]<='9') {value=value*10+(t[at++]-'0');++digits;}
    if(t[at]=='.') {
        ++at;while(t[at]>='0' && t[at]<='9') {value=value*10+(t[at++]-'0');++digits;++fraction;}
    }
    if(!digits)return RF_FORMAT;
    if(t[at]=='e' || t[at]=='E') {
        ++at;if(t[at]=='+' || t[at]=='-')exp_negative=t[at++]=='-';
        digits=0;while(t[at]>='0' && t[at]<='9') {if(exponent<10000)exponent=exponent*10+t[at]-'0';++at;++digits;}
        if(!digits)return RF_FORMAT;
    }
    if(t[at])return RF_FORMAT;
    exponent=(exp_negative?-exponent:exponent)-fraction;
    if(value!=0) {
        if(exponent>308)return RF_FORMAT;
        if(exponent< -600)value=0;
        else {
            while(exponent>0) {value*=10;--exponent;}
            while(exponent<0) {value/=10;++exponent;}
        }
    }
    if(!isfinite(value) || value>FLT_MAX)return RF_FORMAT;
    *result=(float)(negative?-value:value);return RF_OK;
}
static int metadata_tag(lexer *l,const char *tag)
{
    lexer probe=*l;char expected[64],actual[256];uint32_t n;int quoted;
    while(*tag) {
        n=0;while(*tag && *tag!=' ')expected[n++]=*tag++;
        expected[n]=0;while(*tag==' ')++tag;
        if(token(&probe,actual,&quoted) || quoted || !same(actual,expected))return 0;
    }
    *l=probe;return 1;
}
static int metadata_string(lexer *l,char *destination,uint32_t capacity)
{
    char value[256];int quoted;size_t length;
    if(token(l,value,&quoted) || !quoted)return RF_FORMAT;
    length=strlen(value);if(length>=capacity)return RF_FORMAT;
    if(destination)memcpy(destination,value,length+1);
    return RF_OK;
}
static int metadata_item_xstr(lexer *l,char destination[64])
{
    char token_value[256];int quoted;size_t length;uint32_t i,formats=0;
    if(token(l,token_value,&quoted) || quoted || !same(token_value,"XSTR") ||
       token(l,token_value,&quoted) || quoted || strcmp(token_value,"("))return RF_FORMAT;
    if(token(l,token_value,&quoted) || quoted)return RF_FORMAT;
    length=strlen(token_value);if(!length)return RF_FORMAT;
    if(token_value[length-1]!=',')return RF_FORMAT;
    token_value[--length]=0;if(!length)return RF_FORMAT;
    for(i=0;i<length;i++)if(token_value[i]<'0' || token_value[i]>'9')return RF_FORMAT;
    if(token(l,token_value,&quoted) || !quoted || strlen(token_value)>=64)return RF_FORMAT;
    for(i=0;token_value[i];i++)if(token_value[i]=='%'){
        if(token_value[++i]!='d' || ++formats>1)return RF_FORMAT;
    }
    memcpy(destination,token_value,strlen(token_value)+1);
    if(token(l,token_value,&quoted) || quoted || strcmp(token_value,")"))return RF_FORMAT;
    return RF_OK;
}
static int metadata_integer(lexer *l,uint32_t *result)
{
    char value[256];uint32_t at=0,base=10,digit,digits=0;uint64_t number=0;int quoted,negative=0;
    if(token(l,value,&quoted) || quoted)return RF_FORMAT;
    if(value[at]=='-' || value[at]=='+')negative=value[at++]=='-';
    if(value[at]=='0' && (value[at+1]=='x' || value[at+1]=='X')) {at+=2;base=16;}
    for(;value[at];++at) {
        char c=value[at];digit=c>='0' && c<='9'?(uint32_t)(c-'0'):
            c>='a' && c<='f'?(uint32_t)(c-'a'+10):c>='A' && c<='F'?(uint32_t)(c-'A'+10):16;
        if(digit>=base)return RF_FORMAT;
        number=number*base+digit;if(number>(negative?2147483648ull:4294967295ull))return RF_FORMAT;++digits;
    }
    if(!digits)return RF_FORMAT;*result=negative?0u-(uint32_t)number:(uint32_t)number;return RF_OK;
}
int rf_item_definition_read(const void *text,uint32_t bytes,const char *name,rf_item_definition *result)
{
    lexer l={text,bytes,0};rf_item_definition v={0};char t[256];
    uint32_t mask=0,bit,value;int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Class")) {
            if(token(&l,t,&q) || q || !same(t,"Name:"))return RF_FORMAT;
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,name);found=selected;continue;
        }
        if(!selected)continue;if(same(t,"#End"))break;bit=0;
        if(same(t,"$V3D")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Filename:")) {bit=1;if(mask&bit)return RF_FORMAT;if(metadata_string(&l,v.mesh,64))return RF_FORMAT;}
            else if(same(t,"Type:")) {
                bit=2;if(mask&bit)return RF_FORMAT;if(token(&l,t,&q) || !q)return RF_FORMAT;
                if(same(t,"static"))v.mesh_kind=1;else if(same(t,"anim"))v.mesh_kind=3;else return RF_FORMAT;
            }
        } else if(same(t,"$Count:")) {
            bit=4;if(mask&bit || metadata_integer(&l,&value))return RF_FORMAT;
            if(value>INT32_MAX)return RF_RANGE;if(!(mask&8))v.count=(int32_t)value;
        } else if(same(t,"$Count")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Single:")) {bit=8;if(mask&bit || metadata_integer(&l,&value))return RF_FORMAT;if(value>INT32_MAX)return RF_RANGE;v.count=(int32_t)value;}
        } else if(same(t,"$Gives") || same(t,"$Ammo")) {
            int gives=same(t,"$Gives");
            if(token(&l,t,&q) || q || !same(t,gives?"Weapon:":"For:"))return RF_FORMAT;
            bit=16;if(mask&bit)return RF_FORMAT;if(metadata_string(&l,v.weapon,64))return RF_FORMAT;v.gives_weapon=(uint32_t)gives;
        } else if(same(t,"$Pickup")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Sound:")) {
                bit=1024;if(mask&bit || metadata_string(&l,v.pickup_sound,64) ||
                    sphere_number(&l,&v.pickup_sound_distance) || sphere_number(&l,&v.pickup_sound_volume))return RF_FORMAT;
                if(!v.pickup_sound[0] || v.pickup_sound_distance<=0 ||
                    v.pickup_sound_volume<0 || v.pickup_sound_volume>1)return RF_RANGE;
            } else if(same(t,"Msg")) {
                uint32_t message;
                if(token(&l,t,&q) || q)return RF_FORMAT;
                if(same(t,"W&A")) {
                    if(token(&l,t,&q) || q)return RF_FORMAT;
                    message=same(t,"Single:")?2:same(t,"Multi:")?3:4;
                } else message=same(t,"Single:")?0:same(t,"Multi:")?1:4;
                if(message<4) {
                    bit=64u<<message;if(mask&bit || metadata_item_xstr(&l,v.pickup_messages[message]))return RF_FORMAT;
                }
            }
        } else if(same(t,"$Flags:")) {
            bit=32;if(mask&bit)return RF_FORMAT;if(token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
            while(1){if(token(&l,t,&q))return RF_FORMAT;if(!q && !strcmp(t,")"))break;if(!q)return RF_FORMAT;if(same(t,"no_pickup"))v.flags|=1;else if(same(t,"spins_in_multi"))v.flags|=2;}
        }
        mask|=bit;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if((mask&3)!=3 || !(mask&12))return RF_FORMAT;
    *result=v;return RF_OK;
}
int rf_item_definition_load(rf_vpp *tables,const char *name,uint32_t budget,rf_item_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"items.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_item_definition_read(text,entry.size,name,result);
    free(text);return status;
}

static int weapon_view_position(lexer *l,float result[3])
{
    uint32_t i,start;char t[256];int quoted;lexer number;float value[3];
    while(l->at<l->size && l->text[l->at]<=32)++l->at;
    if(l->at==l->size || l->text[l->at++]!='<')return RF_FORMAT;
    for(i=0;i<3;i++) {
        start=l->at;while(l->at<l->size && l->text[l->at]!=(i==2?'>':','))++l->at;
        if(l->at==l->size)return RF_FORMAT;
        number=(lexer){l->text+start,l->at-start,0};
        if(sphere_number(&number,value+i) || token(&number,t,&quoted)!=RF_NOT_FOUND)return RF_FORMAT;
        ++l->at;
    }
    memcpy(result,value,sizeof(value));return RF_OK;
}
int rf_weapon_view_read(const void *text,uint32_t bytes,const char *name,rf_weapon_view_definition *result)
{
    lexer l={text,bytes,0};rf_weapon_view_definition v={0};char t[256],file[64],alternate[64]={0};
    uint32_t mask=0,continuous_alt=0,continuous_primary=0;int selected=0,found=0,q,status,index;
    if(!text || !name || !*name || !result)return RF_RANGE;
    v.fov=90; /* Original4c3084..4c30a9: optional descriptor+74, global59613c. */
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,name);found=selected;continue;
        }
        if(!selected)continue;if(same(t,"#End"))break;
        if(same(t,"$Flags:")) {
            if(token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
            while(1) {
                if(token(&l,t,&q))return RF_FORMAT;
                if(!q && !strcmp(t,")"))break;
                if(!q)return RF_FORMAT;if(same(t,"alt_continuous_fire"))continuous_alt=1;
                if(same(t,"infrared"))v.infrared=1;
                if(same(t,"continuous_fire"))continuous_primary=1;
            }
        } else if(same(t,"$1st")) {
            if(token(&l,t,&q) || q || !same(t,"Person"))return RF_FORMAT;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Mesh:")) {
                if(mask&1)return RF_FORMAT;
                if(metadata_string(&l,file,sizeof(file)))return RF_FORMAT;
                status=rf_model_compiled_filename(file,v.mesh,".v3c");if(status)return status;mask|=1;
            } else if(same(t,"offset:")) {
                /*4c30ce..4c30e0 requires the normal offset at descriptor+4c.
                 * "offset SS:" tokenizes differently and must not replace it. */
                if(mask&64)return RF_FORMAT;
                if(weapon_view_position(&l,v.position))return RF_FORMAT;mask|=64;
            } else if(same(t,"FOV:")) {
                if(mask&128)return RF_FORMAT;
                if(sphere_number(&l,&v.fov))return RF_FORMAT;
                if(v.fov<=0 || v.fov>=180)return RF_RANGE;mask|=128;
            }
        } else if(same(t,"+State:") || same(t,"+Action:")) {
            int action=same(t,"+Action:");
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            {static const char *const more[9]={"run","draw","holster","jump","fire_fail","idle_1","idle_2","idle_3","custom_start"};uint32_t i;
             for(i=0;i<9;i++)if(action==(i!=0) && same(t,more[i]))break;
             if(i<9) { /* A name that cannot be compiled only loses this clip. */
                 if(metadata_string(&l,file,sizeof(file)))return RF_FORMAT;
                 if(!v.more[i][0] && file[0] && rf_motion_compiled_filename(file,v.more[i]))v.more[i][0]=0;
                 continue;
             }}
            index=!action && same(t,"idle")?0:action && same(t,"fire")?1:action && same(t,"reload")?2:!action && same(t,"loop_fire")?3:action && same(t,"alt_fire")?4:-1;
            if(index<0)continue;
            if(mask&(2u<<index))return RF_FORMAT;
            if(metadata_string(&l,file,sizeof(file)))return RF_FORMAT;
            status=rf_motion_compiled_filename(file,index==4?alternate:v.clips[index]);if(status)return status;mask|=2u<<index;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    /* Primary continuous weapons may declare only a looping fire state.
     * Reuse its single payload as primary slot1 before slot3 is assigned the
     * alternate action. alt_loop retains its existing alternate-only meaning;
     * the continuous-primary caller marks resource1 looping after view load. */
    if(!(mask&4) && continuous_primary && (mask&16)) {
        memcpy(v.clips[1],v.clips[3],64);mask|=4;
    }
    if((mask&71)!=71)return RF_FORMAT;
    if(!continuous_alt)memcpy(v.clips[3],alternate,64);
    else if(!(mask&16))return RF_FORMAT;
    v.alt_loop=continuous_alt;
    *result=v;return RF_OK;
}
int rf_weapon_view_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_view_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_weapon_view_read(text,entry.size,name,result);
    free(text);return status;
}

static int weapon_fp_state_profile(const char *name,uint32_t *count)
{
    static const struct {const char *name;uint32_t count;} profiles[]={
        {"12mm handgun",2},{"Assault Rifle",3},{"Riot Stick",3},{"Shotgun",2},
        {"Rocket Launcher",2},{"Grenade",2},{"Sniper Rifle",2},{"rail_gun",2},
        {"Remote Charge",2},{"Remote Charge Detonator",2},{"Flamethrower",3},
        {"riot shield",2},{"shoulder_cannon",2},{"Machine Pistol",3},
        {"heavy_machine_gun",3},{"scope_assault_rifle",2},
        {"Undercover 12mm handgun",2},{"Machine Pistol Special",3},{"Jeep Gun",1},
        {"Vauss",0},{"HEAP",0},{"Torpedo",0},{"APC Minigun",0},
        {"Fighter Minigun",0},{"Drill",0},{"Fighter Rocket",0},{"APC Rocket",0}
    };
    uint32_t i;
    for(i=0;i<sizeof(profiles)/sizeof(profiles[0]);++i)if(same(name,profiles[i].name)) {
        *count=profiles[i].count;return RF_OK;
    }
    return RF_NOT_FOUND;
}
int rf_weapon_fp_state_read(const void *text,uint32_t bytes,const char *name,rf_weapon_fp_state_definition *result)
{
    static const char *const states[]={"idle","run","loop_fire"};
    lexer l={text,bytes,0};rf_weapon_fp_state_definition value={0};char t[256],file[64];
    uint32_t expected,seen=0,flags,consumed;int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    status=weapon_fp_state_profile(name,&expected);if(status)return status;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,name);found=selected;continue;
        }
        if(!selected)continue;if(same(t,"#End"))break;
        if(same(t,"$Flags:")) {
            if(seen&1)return RF_FORMAT;
            status=rf_weapon_flags_read(l.text+l.at,l.size-l.at,0,&flags,&consumed);if(status)return status;
            l.at+=consumed;value.primary_continuous=(flags&2u)!=0;value.alternate_continuous=(flags&4u)!=0;seen|=1;
        } else if(same(t,"$1st")) {
            if(token(&l,t,&q) || q || !same(t,"Person"))return RF_FORMAT;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Mesh:"))continue;
            if(seen&2)return RF_FORMAT;
            if(metadata_string(&l,file,sizeof(file)))return RF_FORMAT;
            if((expected!=0)!=(*file!=0))return RF_FORMAT;
            if(*file){status=rf_model_compiled_filename(file,value.mesh,".v3c");if(status)return status;}
            seen|=2;
        } else if(same(t,"+State:")) {
            /*4c85b0 returns the authored ordinal. Never borrow action IDs or
             * the independent four-slot renderer layout for this receipt. */
            if(!(seen&2) || value.state_count>=expected || value.state_count>=3 ||
               token(&l,t,&q) || !q || !same(t,states[value.state_count]))return RF_FORMAT;
            if(metadata_string(&l,file,sizeof(file)) || !*file)return RF_FORMAT;
            status=rf_motion_compiled_filename(file,value.states[value.state_count]);if(status)return status;
            ++value.state_count;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    if(!(seen&1) || value.state_count!=expected || (expected && !(seen&2)))return RF_FORMAT;
    *result=value;return RF_OK;
}
int rf_weapon_fp_state_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_fp_state_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_weapon_fp_state_read(text,entry.size,name,result);
    free(text);return status;
}

int rf_weapon_primary_read(const void *text,uint32_t bytes,const char *name,rf_weapon_primary_definition *result)
{
    lexer l={text,bytes,0};rf_weapon_primary_definition v={0};char t[256];
    uint32_t mask=0,bit,other,burst_enabled=0,burst_alt=0,explosive=0,continuous=0,melee=0,multi=0;int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    v.burst_count=1;v.projectiles=1;v.ai_damage_scale[0]=v.ai_damage_scale[1]=1;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=same(t,name);found=selected;continue;
        }
        if(!selected)continue;
        if(same(t,"#End"))break;
        if(same(t,"$Weapon")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Type:"))continue;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            explosive=same(t,"explosive");continue;
        }
        bit=0;
        if(same(t,"$Flags:")) {
            if(mask&16)return RF_FORMAT;mask|=16;
            if(token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
            while(1) {
                if(token(&l,t,&q))return RF_FORMAT;
                if(!q && !strcmp(t,")"))break;
                if(!q)return RF_FORMAT;
                if(same(t,"semi_automatic"))v.semi_automatic=1;
                if(same(t,"continuous_fire"))continuous=1;
                if(same(t,"melee"))melee=1;
            }
        } else if(same(t,"$AI")) {
            float paired;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"attack")) {
                if(token(&l,t,&q) || q || !same(t,"range:"))return RF_FORMAT;
                bit=16384;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.ai_attack_range) || sphere_number(&l,&paired))return RF_FORMAT;
                if(!(v.ai_attack_range>0 && v.ai_attack_range<=1000000 && paired>0 && paired<=1000000))return RF_RANGE;
            } else if(same(t,"Damage")) {
                if(token(&l,t,&q) || q || !same(t,"Scale:"))return RF_FORMAT;
                bit=524288;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.ai_damage_scale[0]) || sphere_number(&l,&v.ai_damage_scale[1]))return RF_FORMAT;
                /* Port input bounds; the original parser only establishes the pair/default. */
                if(!(v.ai_damage_scale[0]>=0 && v.ai_damage_scale[0]<=1000000 &&
                     v.ai_damage_scale[1]>=0 && v.ai_damage_scale[1]<=1000000))return RF_RANGE;
            } else if(same(t,"Spread")) {
                if(token(&l,t,&q) || q || !same(t,"Degrees:"))return RF_FORMAT;
                bit=32768;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.ai_spread_degrees) || sphere_number(&l,&paired))return RF_FORMAT;
                if(!(v.ai_spread_degrees>=0 && v.ai_spread_degrees<=90 && paired>=0 && paired<=90))return RF_RANGE;
            } else continue;
        } else if(same(t,"$Num")) {
            if(token(&l,t,&q) || q || !same(t,"Projectiles:"))return RF_FORMAT;
            bit=65536;if(mask&bit)return RF_FORMAT;
            if(metadata_integer(&l,&v.projectiles))return RF_FORMAT;
            if(!v.projectiles || v.projectiles>32)return RF_RANGE;
        } else if(same(t,"$Spread")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Degrees:"))continue; /* Separate multiplayer clause. */
            bit=131072;if(mask&bit)return RF_FORMAT;
            if(sphere_number(&l,&v.spread_degrees))return RF_FORMAT;
            if(!(v.spread_degrees>=0 && v.spread_degrees<=90))return RF_RANGE;
        } else if(same(t,"$Piercing:")) {
            bit=1048576;if(mask&bit)return RF_FORMAT;
            if(token(&l,t,&q) || q || (!same(t,"true") && !same(t,"false")))return RF_FORMAT;
            v.piercing_enabled=same(t,"true");
        } else if(same(t,"+Piercing")) {
            if(token(&l,t,&q) || q || !same(t,"Power:"))return RF_FORMAT;
            bit=2097152;if(mask&bit)return RF_FORMAT;
            if(sphere_number(&l,&v.piercing_power))return RF_FORMAT;
            if(!(v.piercing_power>0 && v.piercing_power<=1000000))return RF_RANGE;
        } else if(same(t,"$Burst")) {
            if(token(&l,t,&q) || q || !same(t,"Mode:"))return RF_FORMAT;
            bit=64;if(mask&bit)return RF_FORMAT;
            if(token(&l,t,&q) || q || (!same(t,"true") && !same(t,"false")))return RF_FORMAT;
            burst_enabled=same(t,"true");
        } else if(same(t,"+Burst")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Count:")) {
                bit=128;if(mask&bit)return RF_FORMAT;
                if(metadata_integer(&l,&v.burst_count))return RF_FORMAT;
                if(!v.burst_count || v.burst_count>32)return RF_RANGE;
            } else if(same(t,"Delay:")) {
                bit=256;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.burst_seconds))return RF_FORMAT;
                if(!(v.burst_seconds>0 && v.burst_seconds<=60))return RF_RANGE;
            } else if(same(t,"Alt")) {
                bit=512;if(mask&bit)return RF_FORMAT;
                if(token(&l,t,&q) || q || !same(t,"Fire:"))return RF_FORMAT;
                if(token(&l,t,&q) || q || (!same(t,"true") && !same(t,"false")))return RF_FORMAT;
                burst_alt=same(t,"true");
            }
        } else if(same(t,"$Clip")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Size:")) {
                bit=1;if(mask&bit)return RF_FORMAT;
                if(metadata_integer(&l,&v.magazine) || metadata_integer(&l,&other))return RF_FORMAT;
                if(!v.magazine || v.magazine>256)return RF_RANGE;
            } else if(same(t,"Reload")) {
                if(token(&l,t,&q) || q || !same(t,"Time:"))return RF_FORMAT;
                bit=2;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.reload_seconds))return RF_FORMAT;
            } else if(same(t,"Drain")) {
                if(token(&l,t,&q) || q || !same(t,"Time:"))return RF_FORMAT;
                bit=4096;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.drain_seconds))return RF_FORMAT;
                if(!(v.drain_seconds>0 && v.drain_seconds<=60))return RF_RANGE;
            }
        } else if(same(t,"$Alt")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Fire")) {
                if(token(&l,t,&q) || q || !same(t,"Wait:"))continue;
                bit=1024;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.alt_fire_seconds))return RF_FORMAT;
                if(!(v.alt_fire_seconds>0 && v.alt_fire_seconds<=60))return RF_RANGE;
            } else if(same(t,"Spread")) {
                if(token(&l,t,&q) || q)return RF_FORMAT;
                if(!same(t,"Degrees:"))continue;
                bit=262144;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.alt_spread_degrees))return RF_FORMAT;
                if(!(v.alt_spread_degrees>=0 && v.alt_spread_degrees<=90))return RF_RANGE;
            } else if(same(t,"Damage:")) {
                bit=2048;if(mask&bit)return RF_FORMAT;
                if(sphere_number(&l,&v.alt_damage))return RF_FORMAT;
                if(!(v.alt_damage>0 && v.alt_damage<=1000000))return RF_RANGE;
            }
        } else if(same(t,"$Reload")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Zero"))continue;
            if(token(&l,t,&q) || q || !same(t,"Drain:"))return RF_FORMAT;
            bit=8192;if(mask&bit)return RF_FORMAT;
            if(sphere_number(&l,&v.reload_drain_seconds))return RF_FORMAT;
            if(!(v.reload_drain_seconds>0 && v.reload_drain_seconds<=60))return RF_RANGE;
        } else if(same(t,"$Fire")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Wait:")) {bit=4;if(mask&bit)return RF_FORMAT;if(sphere_number(&l,&v.fire_seconds))return RF_FORMAT;}
        } else if(same(t,"$Damage:")) {
            bit=8;if(mask&bit)return RF_FORMAT;if(sphere_number(&l,&v.damage))return RF_FORMAT;
        } else if(same(t,"$Damage")) {
            static const char *names[]={"bash","bullet","armor piercing bullet","explosive","fire","energy","electrical","acid","scalding"};
            uint32_t k;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Multi:")){if(sphere_number(&l,&v.damage_multi))return RF_FORMAT;multi=1;continue;}
            if(!same(t,"Type:"))continue;
            bit=32;if(mask&bit)return RF_FORMAT;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            for(k=0;k<9;k++)if(same(t,names[k]))break;
            if(k==9)return RF_FORMAT;v.damage_kind=(int32_t)k;
            /* Secondary missiles omit $Weapon Type but retain explosive damage. */
            if(k==3)explosive=1;
        }
        mask|=bit;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    /* Authored Vauss/creature claws have continuous_fire/melee respectively
     * and no magazine/reload declarations. Admit only a wholly absent clip
     * pair; partial pairs and all supplied field value guards still reject. */
    if((mask&44)!=44 || ((mask&3)!=3 && (!(explosive || continuous || melee) || (mask&3))))return RF_FORMAT;
    if(!(((mask&3)?v.reload_seconds>0 && v.reload_seconds<=60:v.reload_seconds==0) && v.fire_seconds>0 && v.fire_seconds<=60 && v.damage>0 && v.damage<=1000000))return RF_RANGE;
    if(v.piercing_enabled && !(mask&2097152))return RF_FORMAT;
    if(!v.piercing_enabled)v.piercing_power=0;
    if(burst_enabled && (mask&384)!=384)return RF_FORMAT;
    if(!burst_enabled || burst_alt){v.burst_count=1;v.burst_seconds=0;}
    if(!(mask&1024))v.alt_fire_seconds=v.fire_seconds;
    if(!(mask&2048))v.alt_damage=v.damage;
    if(!multi)v.damage_multi=v.damage;
    if(!(mask&262144))v.alt_spread_degrees=v.spread_degrees;
    if(v.reload_drain_seconds>v.reload_seconds)return RF_RANGE;
    *result=v;return RF_OK;
}
int rf_weapon_primary_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_primary_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_primary_read(text,entry.size,name,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_projectile_geometry_read(const void *text,uint32_t bytes,const char *name,
    rf_weapon_projectile_geometry *result)
{
    lexer l={text,bytes,0};rf_weapon_projectile_geometry value={0};char t[256];
    uint32_t mask=0;int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        uint32_t bit;float *field;
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=found=same(t,name);continue;
        }
        if(!selected)continue;
        if(same(t,"#End"))break;
        if(same(t,"$Velocity:")){bit=1;field=&value.speed;}
        else if(same(t,"$Collision")) {
            if(token(&l,t,&q) || q || !same(t,"Radius:"))return RF_FORMAT;
            bit=2;field=&value.collision_radius;
        } else continue;
        if(mask&bit)return RF_FORMAT;
        if(sphere_number(&l,field))return RF_FORMAT;
        if(*field<0 || (bit==1 && *field==0))return RF_RANGE;
        mask|=bit;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    if(mask!=3)return RF_FORMAT;
    *result=value;return RF_OK;
}
int rf_weapon_projectile_geometry_load(rf_vpp *tables,const char *name,uint32_t budget,
    rf_weapon_projectile_geometry *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_projectile_geometry_read(text,entry.size,name,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_impact_delays_read(const void *text,uint32_t bytes,const char *name,rf_weapon_impact_delays *result)
{
    lexer l={text,bytes,0};rf_weapon_impact_delays value={0};char t[256];
    int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        uint32_t *count;float *seconds;
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=found=same(t,name);continue;
        }
        if(!selected)continue;
        if(same(t,"#End"))break;
        if(same(t,"$Impact")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Delay:"))continue;
            count=&value.primary_count;seconds=value.primary_seconds;
        } else if(same(t,"$Alt")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Impact"))continue;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Delay:"))continue;
            count=&value.alt_count;seconds=value.alt_seconds;
        } else continue;
        /* Original4c3d98 zeroes both pairs;4c3dc8/4c3e03 bound independent
         * stores to two. Reject excess fields rather than discard metadata. */
        if(*count==2)return RF_RANGE;
        if(sphere_number(&l,seconds+*count))return RF_FORMAT;
        if(seconds[*count]<0)return RF_RANGE;
        ++*count;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
int rf_weapon_impact_delays_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_impact_delays *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_impact_delays_read(text,entry.size,name,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_camera_shake_read(const void *text,uint32_t bytes,const char *name,rf_weapon_camera_shake *result)
{
    lexer l={text,bytes,0};rf_weapon_camera_shake value={0};char t[256];
    int selected=0,found=0,q,status;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=found=same(t,name);continue;
        }
        if(!selected)continue;
        if(same(t,"#End"))break;
        if(!same(t,"$Camera"))continue;
        if(token(&l,t,&q) || q)return RF_FORMAT;
        if(!same(t,"Shake:"))continue;
        /* Original4c4503..4c4565: presence sets+264 bit0x20000000;
         * +Distance/+Time store+4e0/+4e4, absent block zeroes both.
         * There is no boolean token between the label and +Distance:. */
        if(value.enabled)return RF_FORMAT;
        if(!metadata_tag(&l,"+Distance:") || sphere_number(&l,&value.strength) ||
           !metadata_tag(&l,"+Time:") || sphere_number(&l,&value.seconds))return RF_FORMAT;
        if(value.strength<0 || value.seconds<0)return RF_RANGE;
        value.enabled=1;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
int rf_weapon_camera_shake_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_camera_shake *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_camera_shake_read(text,entry.size,name,result);
    rf_table_text_release(text);return status;
}

static int weapon_glow_read(lexer *l,rf_weapon_explosive_definition *value)
{
    char t[256];int quoted;unsigned k;
    if(token(l,t,&quoted) || quoted)return RF_FORMAT;
    if(same(t,"false"))return RF_OK;
    if(!same(t,"true"))return RF_FORMAT;
    value->glow=1;
    if(!metadata_tag(l,"+Inner Radius:") || sphere_number(l,&value->glow_inner) ||
       !metadata_tag(l,"+Outer Radius:") || sphere_number(l,&value->glow_outer) ||
       !metadata_tag(l,"+Color:"))return RF_FORMAT;
    if(value->glow_inner<0 || value->glow_outer<=0 || value->glow_inner>value->glow_outer)return RF_RANGE;
    if(token(l,t,&quoted) || quoted || strcmp(t,"{"))return RF_FORMAT;
    for(k=0;k<3;k++) {
        uint32_t color=0,digits=0;
        while(l->at<l->size && l->text[l->at] && l->text[l->at]<=32)l->at++;
        while(l->at<l->size && l->text[l->at]>='0' && l->text[l->at]<='9') {
            color=color*10+l->text[l->at++]-'0';if(color>255)return RF_RANGE;digits++;
        }
        if(!digits)return RF_FORMAT;
        value->glow_color[k]=(float)color/255.f;
        while(l->at<l->size && l->text[l->at] && l->text[l->at]<=32)l->at++;
        if(l->at==l->size || l->text[l->at++]!=(k==2?'}':','))return RF_FORMAT;
    }
    return RF_OK;
}
int rf_weapon_explosive_read(const void *text,uint32_t bytes,const char *name,rf_weapon_explosive_definition *out)
{
    lexer l={text,bytes,0};rf_weapon_explosive_definition value={0};char t[256];
    uint32_t mask=0,bit,impact_radii=0;int q,status,found=0,selected=0;
    if(!text || !name || !*name || !out)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        float *field=NULL;if(q)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            selected=found=same(t,name);continue;
        }
        if(!selected)continue;
        if(same(t,"#End"))break;
        bit=0;
        if(same(t,"$Glow:")) {
            if(mask&64)return RF_FORMAT;
            status=weapon_glow_read(&l,&value);if(status)return status;mask|=64;continue;
        }
        if(same(t,"$Impact")) {
            int radii=0;uint32_t count=0;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Vclips")) {
                if(token(&l,t,&q) || q || !same(t,"Radius:"))return RF_FORMAT;
                radii=1;
            } else if(!same(t,"Vclips:"))continue;
            bit=radii?256u:128u;if(mask&bit)return RF_FORMAT;
            if(token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
            for(;;) {
                uint32_t before=l.at;
                if(token(&l,t,&q))return RF_FORMAT;
                if(!q && !strcmp(t,")"))break;
                if(count==3)return RF_RANGE;
                if(radii) {
                    l.at=before;
                    if(sphere_number(&l,value.impact_radius+count))return RF_FORMAT;
                    if(value.impact_radius[count]<0)return RF_RANGE;
                } else {
                    if(!q || !t[0] || strlen(t)>=sizeof(value.impact_vclips[0]))return RF_FORMAT;
                    strcpy(value.impact_vclips[count],t);
                }
                ++count;
            }
            if(radii)impact_radii=count;else value.impact_count=count;
            mask|=bit;continue;
        }
        if(same(t,"$Velocity:")){bit=1;field=&value.speed;}
        else if(same(t,"$Lifetime:")){bit=2;field=&value.lifetime;}
        else if(same(t,"$Collision")) {
            if(token(&l,t,&q) || q || !same(t,"Radius:"))return RF_FORMAT;
            bit=4;field=&value.collision_radius;
        } else if(same(t,"$Damage")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"Type:")) {
                if(mask&1024)return RF_FORMAT;
                if(token(&l,t,&q) || !q || !same(t,"explosive"))return RF_FORMAT;
                mask|=32|1024;continue;
            }
            if(!same(t,"Radius:"))continue; /* Multi is a separate field. */
            bit=8;field=&value.damage_radius;
        } else if(same(t,"+Crater")) {
            if(token(&l,t,&q) || q || !same(t,"Radius:"))return RF_FORMAT;
            bit=16;field=&value.crater_radius;
        } else if(same(t,"$Weapon")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Type:"))continue;
            bit=512;if(mask&bit)return RF_FORMAT;
            if(token(&l,t,&q) || !q || !same(t,"explosive"))return RF_FORMAT;
            mask|=32;
        }
        if(!bit)continue;
        if(mask&bit)return RF_FORMAT;
        if(field) {
            if(sphere_number(&l,field))return RF_FORMAT;
            if(*field<0 || (bit<=2 && *field==0))return RF_RANGE;
        }
        mask|=bit;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    if((mask&63)!=63)return RF_FORMAT;
    if((mask&384u) && ((mask&384u)!=384u || value.impact_count!=impact_radii))return RF_FORMAT;
    *out=value;return RF_OK;
}
int rf_weapon_projectile_light(const rf_weapon_explosive_definition *weapon,
    const rf_weapon_flight *flight,rf_vfx_light_source *out)
{
    rf_vfx_light_definition definition={0};rf_vfx_light_candidate candidate;int status;
    if(!weapon || !flight || !out || weapon->glow>1 || flight->active>1)return RF_RANGE;
    if(!weapon->glow || !flight->active)return RF_NOT_FOUND;
    definition.type=2;definition.profile=0;definition.light_class=1;
    definition.radius=weapon->glow_outer;definition.intensity=1;
    memcpy(definition.position,flight->position,sizeof(definition.position));
    memcpy(definition.color,weapon->glow_color,sizeof(definition.color));
    status=rf_vfx_light_create(&definition,&candidate);if(status)return status;
    *out=candidate.source;return RF_OK;
}
int rf_weapon_explosive_load(rf_vpp *tables,const char *name,uint32_t budget,rf_weapon_explosive_definition *out)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !out)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_explosive_read(text,entry.size,name,out);
    rf_table_text_release(text);return status;
}
static int weapon_preference_store(uint32_t index,uint32_t primary_count,
    uint32_t seen,uint32_t flags,uint32_t position,int32_t preference[32])
{
    if(!(seen&1) || ((flags&0x80u)!=0)!=((seen&2)!=0))return RF_FORMAT;
    /*4c4850 parses secondary descriptors but never inserts preference slots. */
    if(index>=primary_count || !(flags&0x80u))return RF_OK;
    if(position>=32)return RF_RANGE;
    if(preference[position]!=-1)return RF_FORMAT; /*4c2c15 duplicate assertion. */
    preference[position]=(int32_t)index;return RF_OK;
}
int rf_weapon_preference_read(const void *text,uint32_t bytes,
    const rf_weapon_names *names,int32_t preference[32])
{
    lexer l={text,bytes,0};char t[256],name[64];int32_t value[32];
    uint32_t index=0,i,seen=0,flags=0,position=0,used;
    int q,status,section=0,active=0;
    if(!text || !bytes || !names || !preference || names->count>64 ||
       names->primary_count>names->count)return RF_RANGE;
    for(i=0;i<names->count;i++)if(!memchr(names->names[i],0,sizeof(names->names[i])))return RF_FORMAT;
    for(i=0;i<32;i++)value[i]=-1; /*4c6801: preserve gaps; never sort/compact. */
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"#Primary") || same(t,"#Secondary")) {
            int next=same(t,"#Primary")?1:3;
            if((next==1 && section!=0) || (next==3 && section!=2))return RF_FORMAT;
            if(token(&l,t,&q) || q || !same(t,"Weapons"))return RF_FORMAT;
            section=next;
        } else if(same(t,"#End")) {
            if(section!=1 && section!=3)return RF_FORMAT;
            if(active) {
                status=weapon_preference_store(index-1,names->primary_count,seen,flags,position,value);
                if(status)return status;
            }
            if(index!=(section==1?names->primary_count:names->count))return RF_FORMAT;
            active=0;++section;
        } else if(same(t,"$Name:")) {
            if((section!=1 && section!=3) || index>=names->count ||
               (section==1 && index>=names->primary_count))return RF_FORMAT;
            if(active) {
                status=weapon_preference_store(index-1,names->primary_count,seen,flags,position,value);
                if(status)return status;
            }
            status=metadata_string(&l,name,sizeof(name));if(status)return status;
            if(!same(name,names->names[index]))return RF_FORMAT;
            ++index;active=1;seen=flags=position=0;
        } else if(same(t,"$Flags:")) {
            if(!active || (seen&1))return RF_FORMAT;
            status=rf_weapon_flags_read(l.text+l.at,l.size-l.at,0,&flags,&used);if(status)return status;
            l.at+=used;seen|=1;
        } else if(same(t,"$Pref")) {
            if(!active || (seen&2) || !metadata_tag(&l,"Position:"))return RF_FORMAT;
            status=metadata_integer(&l,&position);if(status)return status;seen|=2;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(section!=4 || active || index!=names->count)return RF_FORMAT;
    memcpy(preference,value,sizeof(value));return RF_OK;
}
int rf_weapon_preference_load(rf_vpp *tables,uint32_t budget,
    const rf_weapon_names *names,int32_t preference[32])
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !names || !preference || names->count>64 ||
       names->primary_count>names->count)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_preference_read(text,entry.size,names,preference);
    rf_table_text_release(text);return status;
}
int rf_weapon_supply_read(const void *ammo,uint32_t ammo_bytes,
    const void *weapons,uint32_t weapon_bytes,rf_weapon_supply_catalog *result)
{
    rf_weapon_supply_catalog v={0};char ammo_names[32][64]={{0}},t[256],name[64];
    uint32_t count=0,index=0,j,mask=0,first,second;int q,status,section=0,active=0;
    lexer l={(const unsigned char*)ammo,ammo_bytes,0};
    if(!ammo || !weapons || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"#Ammo")){if(section)return RF_FORMAT;section=1;}
        else if(same(t,"#End")){if(section!=1)return RF_FORMAT;section=2;}
        else if(same(t,"$Name:")) {
            if(section!=1)return RF_FORMAT;if(count==32)return RF_RANGE;
            status=metadata_string(&l,ammo_names[count],64);if(status)return status;++count;
        }
    }
    if(status!=RF_NOT_FOUND)return status;if(section!=2)return RF_FORMAT;
    status=rf_weapon_names_read(weapons,weapon_bytes,&v.names);if(status)return status;
    l.text=weapons;l.size=weapon_bytes;l.at=0;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(active && (mask&3)!=3)return RF_FORMAT;
            if(index>=v.names.count)return RF_FORMAT;
            status=metadata_string(&l,name,64);if(status)return status;
            if(!same(name,v.names.names[index]))return RF_FORMAT;
            v.definitions[index].ammo_type=-1;++index;active=1;mask=0;
        } else if(same(t,"#End")) {
            if(active && (mask&3)!=3)return RF_FORMAT;active=0;
        } else if(active && same(t,"$Max")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Ammo:"))continue;
            if(mask&1)return RF_FORMAT;
            if(metadata_integer(&l,&first) || metadata_integer(&l,&second))return RF_FORMAT;
            memcpy(&v.definitions[index-1].capacity,&first,4);mask|=1;
        } else if(active && same(t,"$Ammo")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Type:"))continue;
            if(mask&2)return RF_FORMAT;
            status=metadata_string(&l,name,64);if(status)return status;
            for(j=0;j<count;++j)if(same(ammo_names[j],name)){v.definitions[index-1].ammo_type=(int32_t)j;break;}
            mask|=2;
        } else if(active && same(t,"$Clip")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Size:"))continue;
            if(mask&4)return RF_FORMAT;
            if(metadata_integer(&l,&first) || metadata_integer(&l,&second))return RF_FORMAT;
            memcpy(&v.definitions[index-1].magazine,&first,4);mask|=4;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(index!=v.names.count || (active && (mask&3)!=3))return RF_FORMAT;
    *result=v;return RF_OK;
}
void rf_weapon_models_close(rf_weapon_model_owner *owner)
{
    uint32_t i;if(!owner)return;
    for(i=0;i<owner->count;++i) {
        rf_static_render_resource_close(&owner->items[i].render);
        rf_static_model_tags_close(&owner->items[i].tags);
    }
    free(owner->items);memset(owner,0,sizeof(*owner));
}
int rf_weapon_models_open(rf_vpp *meshes,const rf_weapon_model_names *names,
    const uint32_t selected[2],uint32_t budget,rf_weapon_model_owner *owner)
{
    rf_weapon_model_owner v={0},empty={0};rf_model_file *file=NULL;
    uint64_t bytes;uint32_t i,j,capacity=0;int status=RF_OK;
    if(!meshes || !names || !selected || !owner || names->count>64 || memcmp(owner,&empty,sizeof(empty)))return RF_RANGE;
    for(i=0;i<64;++i) {
        v.weapons[i].muzzle=v.weapons[i].grip=-1;
        if(i<names->count) {
            if(!memchr(names->files[i],0,64))return RF_RANGE;
            v.weapons[i].name_nonempty=names->files[i][0]!=0;
            if((selected[i/32]&(1u<<(i%32))) && names->files[i][0])++capacity;
        }
    }
    bytes=sizeof(v)+(uint64_t)capacity*sizeof(*v.items);
    if(bytes+(capacity?sizeof(*file):0)>budget)return RF_RANGE;
    if(capacity) {
        v.items=calloc(capacity,sizeof(*v.items));file=malloc(sizeof(*file));
        if(!v.items || !file){status=RF_IO;goto done;}
    }
    for(i=0;i<names->count;++i)if((selected[i/32]&(1u<<(i%32))) && names->files[i][0]) {
        char filename[64];rf_weapon_static_model *item;
        status=rf_model_compiled_filename(names->files[i],filename,".v3m");if(status)goto done;
        for(j=0;j<v.count;++j)if(same(filename,v.items[j].filename))break;
        if(j==v.count) {
            item=v.items+j;++v.count;memcpy(item->filename,filename,strlen(filename)+1);
            status=rf_model_file_open(file,meshes,filename);if(status)goto done;
            status=rf_static_render_resource_open(file,(uint32_t)(budget-bytes-sizeof(*file)+sizeof(item->render)),&item->render);if(status)goto done;
            bytes+=item->render.allocated_bytes-sizeof(item->render);
            status=rf_static_model_tags_open(file,(uint32_t)(budget-bytes-sizeof(*file)+sizeof(item->tags)),&item->tags);if(status)goto done;
            bytes+=item->tags.allocated_bytes-sizeof(item->tags);
        }
        v.weapons[i].model=j+1;
    }
    v.allocated_bytes=(uint32_t)bytes;v.peak_bytes=(uint32_t)(bytes+(capacity?sizeof(*file):0));
    *owner=v;memset(&v,0,sizeof(v));
done:
    free(file);rf_weapon_models_close(&v);return status;
}

int rf_projectile_model_catalog_read(const void *text,uint32_t bytes,rf_projectile_model_catalog *result)
{
    rf_projectile_model_catalog v={0};rf_weapon_names names;lexer l={text,bytes,0};
    char t[256];uint32_t index=0;int q,status,active=0,seen=0;
    if(!text || !result)return RF_RANGE;
    status=rf_weapon_names_read(text,bytes,&names);if(status)return status;v.count=names.count;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if((active && !seen) || index>=v.count)return RF_FORMAT;
            ++index;active=1;seen=0;
        } else if(same(t,"#End")) {
            if(active && !seen)return RF_FORMAT;active=0;
        } else if(active && same(t,"$V3D")) {
            char *extension;
            if(token(&l,t,&q) || q || !same(t,"Filename:") || seen)return RF_FORMAT;
            status=metadata_string(&l,v.files[index-1],64);if(status)return status;seen=1;
            extension=strrchr(v.files[index-1],'.');
            if(strlen(v.files[index-1])>=5)v.kinds[index-1]=extension && same(extension,".vfx")?3:1;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(index!=v.count || (active && !seen))return RF_FORMAT;*result=v;return RF_OK;
}
int rf_projectile_model_catalog_load(rf_vpp *tables,uint32_t budget,rf_projectile_model_catalog *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_projectile_model_catalog_read(text,entry.size,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_model_names_read(const void *text,uint32_t bytes,rf_weapon_model_names *result)
{
    rf_weapon_model_names v={0};rf_weapon_names names;lexer l={text,bytes,0};
    char t[256];uint32_t index=0;int q,status,active=0,seen=0;
    if(!text || !result)return RF_RANGE;
    status=rf_weapon_names_read(text,bytes,&names);if(status)return status;
    v.count=names.count;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(index>=v.count)return RF_FORMAT;
            ++index;active=1;seen=0;
        } else if(same(t,"#End"))active=0;
        else if(active && same(t,"$3rd")) {
            if(token(&l,t,&q) || q || !same(t,"Person"))return RF_FORMAT;
            if(token(&l,t,&q) || q)return RF_FORMAT;if(!same(t,"V3D:"))continue;
            if(seen)return RF_FORMAT;seen=1;
            status=metadata_string(&l,v.files[index-1],64);if(status)return status;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(index!=v.count)return RF_FORMAT;*result=v;return RF_OK;
}
int rf_weapon_model_names_load(rf_vpp *tables,uint32_t budget,rf_weapon_model_names *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_model_names_read(text,entry.size,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_reset_catalog_read(const void *text,uint32_t bytes,
    const uint32_t initial_flags[64],const rf_foley_owner *sounds,rf_weapon_reset_catalog *result)
{
    rf_weapon_reset_catalog v={0};lexer l={text,bytes,0};char t[256],name[64];
    uint32_t index=0,mask=0,flags,used;int q,status,active=0;
    if(!text || !initial_flags || !sounds || !result)return RF_RANGE;
    status=rf_weapon_names_read(text,bytes,&v.names);if(status)return status;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(active && !(mask&1))return RF_FORMAT;
            if(index>=v.names.count)return RF_FORMAT;
            status=metadata_string(&l,name,64);if(status)return status;
            if(!same(name,v.names.names[index]))return RF_FORMAT;
            v.definitions[index].flags_264=initial_flags[index];
            v.definitions[index].release_sound_class=-1;++index;active=1;mask=0;
        } else if(same(t,"#End")) {
            if(active && !(mask&1))return RF_FORMAT;active=0;
        } else if(active && (same(t,"$Flags:") || same(t,"$Flags2:"))) {
            uint32_t secondary=same(t,"$Flags2:"),bit=secondary?2:1;
            if(mask&bit)return RF_FORMAT;
            status=rf_weapon_flags_read(l.text+l.at,l.size-l.at,secondary,&flags,&used);if(status)return status;
            l.at+=used;mask|=bit;
            if(secondary)v.definitions[index-1].flags_268=flags;else v.definitions[index-1].flags_264|=flags;
        } else if(active && same(t,"$Stop")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;if(!same(t,"Sound:"))continue;
            if(mask&4)return RF_FORMAT;mask|=4;
            status=metadata_string(&l,name,64);if(status)return status;
            status=rf_foley_find(sounds,name,&v.definitions[index-1].release_sound_class);if(status)return status;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(index!=v.names.count || (active && !(mask&1)))return RF_FORMAT;
    *result=v;return RF_OK;
}
int rf_weapon_reset_catalog_load(rf_vpp *tables,uint32_t budget,
    const uint32_t initial_flags[64],const rf_foley_owner *sounds,rf_weapon_reset_catalog *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !initial_flags || !sounds || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_reset_catalog_read(text,entry.size,initial_flags,sounds,result);
    rf_table_text_release(text);return status;
}

int rf_weapon_launch_fail_groups_read(const void *text,uint32_t bytes,
    const rf_weapon_names *names,const rf_foley_owner *sounds,int32_t groups[64])
{
    lexer l={text,bytes,0};char t[256],name[64];int32_t value[64];
    uint32_t index=0,i;int q,status,active=0,seen=0;
    if(!text || !bytes || !names || names->count>64 || !sounds || !groups)return RF_RANGE;
    for(i=0;i<names->count;i++)if(!memchr(names->names[i],0,sizeof(names->names[i])))return RF_FORMAT;
    memset(value,0xff,sizeof(value));
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(same(t,"$Name:")) {
            if(index>=names->count)return RF_FORMAT;
            status=metadata_string(&l,name,sizeof(name));if(status)return status;
            if(!same(name,names->names[index]))return RF_FORMAT;
            ++index;active=1;seen=0;
        } else if(same(t,"#End"))active=0;
        else if(active && same(t,"$Launch")) {
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(!same(t,"Fail:"))continue;
            if(seen)return RF_FORMAT;seen=1;
            status=metadata_string(&l,name,sizeof(name));if(status)return status;
            status=rf_foley_find(sounds,name,value+index-1);if(status)return status;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(index!=names->count)return RF_FORMAT;
    memcpy(groups,value,sizeof(value));return RF_OK;
}
int rf_weapon_launch_fail_groups_load(rf_vpp *tables,uint32_t budget,
    const rf_weapon_names *names,const rf_foley_owner *sounds,int32_t groups[64])
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !names || !sounds || !groups)return RF_RANGE;
    status=rf_vpp_find(tables,"weapons.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_IO;
    if(!status)status=rf_weapon_launch_fail_groups_read(text,entry.size,names,sounds,groups);
    rf_table_text_release(text);return status;
}

int rf_weapon_supply_load(rf_vpp *tables,uint32_t budget,rf_weapon_supply_catalog *result)
{
    rf_vpp_entry ammo,weapons;unsigned char *text;int status;
    if(!tables || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"ammo.tbl",&ammo);if(status)return status;
    status=rf_vpp_find(tables,"weapons.tbl",&weapons);if(status)return status;
    if(!ammo.size || !weapons.size || ammo.size>budget || weapons.size>budget-ammo.size)return RF_RANGE;
    text=malloc(ammo.size+weapons.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&ammo,0,text,ammo.size);
    if(!status)status=rf_vpp_read(tables,&weapons,0,text+ammo.size,weapons.size);
    if(!status)status=rf_weapon_supply_read(text,ammo.size,text+ammo.size,weapons.size,result);
    free(text);return status;
}

static int metadata_pass(const void *text,uint32_t bytes,rf_sound_metadata *rows,uint32_t *count)
{
    lexer l={text,bytes,0};char trailing[256];int quoted;uint32_t n=0,value;
    if(!metadata_tag(&l,"$Sound Root:") || metadata_string(&l,NULL,219) ||
       !metadata_tag(&l,"$PS2 Sound Root:") || metadata_string(&l,NULL,219))return RF_FORMAT;
    metadata_tag(&l,"+Use Flat Directory Layout for PS2 Sounds");
    while(metadata_tag(&l,"$Folder:"))if(metadata_string(&l,NULL,256))return RF_FORMAT;
    while(metadata_tag(&l,"$Sound:")) {
        rf_sound_metadata row={0};
        if(n==RF_SOUND_METADATA_CAPACITY || metadata_string(&l,row.name,80) ||
           !metadata_tag(&l,"$Folder:") || metadata_string(&l,NULL,40))return RF_FORMAT;
        if(metadata_tag(&l,"+Time:") && metadata_integer(&l,&value))return RF_FORMAT;
        if(metadata_tag(&l,"+Music Track"))row.keyoff_flags|=0x20000000u;
        else {
            if(metadata_tag(&l,"+Ambient Sound"))row.loop_flags|=0x80000000u;
            if(!metadata_tag(&l,"$Envelope:") || metadata_integer(&l,&value) ||
               !metadata_tag(&l,"$Keyoff Time:") || metadata_integer(&l,&value))return RF_FORMAT;
            row.keyoff_flags|=value&0x0fffffffu;
        }
        if(metadata_tag(&l,"+Looping Sound")) {
            if(!metadata_tag(&l,"+Loop Start:") || metadata_integer(&l,&value))return RF_FORMAT;
            row.loop_flags|=0x40000000u|(value&0x07ffffffu);
        }
        if(metadata_tag(&l,"+Preload"))row.keyoff_flags|=0x80000000u;
        metadata_tag(&l,"+Incidental");
        if(metadata_tag(&l,"+Preserve Low Frequencies"))row.loop_flags|=0x10000000u;
        else if(metadata_tag(&l,"+Preserve Medium Frequencies"))row.loop_flags|=0x08000000u;
        row.keyoff_flags|=0x10000000u;
        if(rows)rows[n]=row;++n;
    }
    if(token(&l,trailing,&quoted)!=RF_NOT_FOUND)return RF_FORMAT;
    *count=n;return RF_OK;
}
int rf_sound_metadata_read(const void *text,uint32_t bytes,rf_sound_metadata *rows,uint32_t capacity,uint32_t *count)
{
    uint32_t i,n;int status;
    if(!text || !bytes || !count || (!rows && capacity))return RF_RANGE;
    for(i=0;i<bytes;++i)if(!((const unsigned char *)text)[i] || ((const unsigned char *)text)[i]>127)return RF_FORMAT;
    status=metadata_pass(text,bytes,NULL,&n);if(status)return status;
    if(rows && n>capacity)return RF_RANGE;
    if(rows) {status=metadata_pass(text,bytes,rows,&n);if(status)return status;}
    *count=n;return RF_OK;
}
int rf_sound_metadata_open(const void *text,uint32_t bytes,uint32_t budget,rf_sound_metadata_owner *result)
{
    rf_sound_metadata_owner value={0};uint32_t size;int status;
    if(!result || result->rows || result->order || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_sound_metadata_read(text,bytes,NULL,0,&value.count);if(status)return status;
    size=value.count*sizeof(*value.rows)+RF_SOUND_METADATA_CAPACITY*sizeof(*value.order);
    if(size+sizeof(value)>budget)return RF_RANGE;
    value.rows=malloc(size);if(!value.rows)return RF_RANGE;
    value.order=(uint16_t *)(value.rows+value.count);value.allocated_bytes=size+sizeof(value);
    status=rf_sound_metadata_read(text,bytes,value.rows,value.count,&value.count);
    if(!status)status=rf_sound_metadata_order(value.rows,value.count,value.order);
    if(status) {free(value.rows);return status;}
    *result=value;return RF_OK;
}
void rf_sound_metadata_close(rf_sound_metadata_owner *owner)
{ if(owner) {free(owner->rows);memset(owner,0,sizeof(*owner));} }
static int sound_table_pass(const void *text,uint32_t bytes,rf_audio_declaration *rows,uint32_t *count)
{
    lexer l={text,bytes,0};char t[256];int quoted;uint32_t n=0;
    if(token(&l,t,&quoted) || quoted || !same(t,"#Sounds") ||
       token(&l,t,&quoted) || quoted || !same(t,"Start"))return RF_FORMAT;
    for(;;) {
        rf_audio_declaration row={0};size_t length;
        if(token(&l,t,&quoted))return RF_FORMAT;
        if(!quoted && same(t,"#Sounds")) {
            if(token(&l,t,&quoted) || quoted || !same(t,"End") || token(&l,t,&quoted)!=RF_NOT_FOUND)return RF_FORMAT;
            *count=n;return RF_OK;
        }
        length=strlen(t);if(!quoted || !length || length>60 || n==2048)return RF_FORMAT;
        memcpy(row.name,t,length+1);
        if(sphere_number(&l,&row.near_distance) || sphere_number(&l,&row.volume) ||
           sphere_number(&l,&row.rolloff) || row.volume<0 || row.rolloff<=0)return RF_FORMAT;
        if(rows)rows[n]=row;++n;
    }
}
int rf_sound_table_read(const void *text,uint32_t bytes,rf_audio_declaration *rows,uint32_t capacity,uint32_t *count)
{
    uint32_t n;int status;
    if(!text || !bytes || !count || (!rows && capacity))return RF_RANGE;
    status=sound_table_pass(text,bytes,NULL,&n);if(status)return status;
    if(rows && n>capacity)return RF_RANGE;
    if(rows){status=sound_table_pass(text,bytes,rows,&n);if(status)return status;}
    *count=n;return RF_OK;
}
int rf_sound_table_load(rf_vpp *tables,uint32_t scratch_budget,
    rf_audio_declaration *rows,uint32_t capacity,uint32_t *count)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !count || (!rows && capacity))return RF_RANGE;
    status=rf_vpp_find(tables,"sounds.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>scratch_budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_sound_table_read(text,entry.size,rows,capacity,count);
    free(text);return status;
}
/* Unlike token(), original forward search skips comments only at its initial
 * cursor, then performs a literal substring search across remaining bytes. */
static int foley_skip(lexer *l)
{
    for(;;) {
        while(l->at<l->size && (l->text[l->at]==' ' ||
              (l->text[l->at]>=9 && l->text[l->at]<=13)))++l->at;
        if(l->at+1>=l->size || l->text[l->at]!='/')return RF_OK;
        if(l->text[l->at+1]=='/') {
            l->at+=2;while(l->at<l->size && l->text[l->at]!='\r')++l->at;
        } else if(l->text[l->at+1]=='*') {
            l->at+=2;
            while(l->at+1<l->size && !(l->text[l->at]=='*' && l->text[l->at+1]=='/'))++l->at;
            if(l->at+1>=l->size)return RF_FORMAT;l->at+=2;
        } else return RF_OK;
    }
}
static int foley_search(lexer *l,const char *word)
{
    uint32_t at,n=(uint32_t)strlen(word);int status=foley_skip(l);if(status)return status;
    for(at=l->at;at<=l->size && n<=l->size-at;++at)
        if(!memcmp(l->text+at,word,n)) {l->at=at;return RF_OK;}
    return RF_NOT_FOUND;
}
static int foley_pass(const void *text,uint32_t bytes,rf_foley_group *groups,
    rf_audio_declaration *samples,uint32_t *group_count,uint32_t *sample_count)
{
    static const char *materials[]={"default","rock","metal","flesh","water","laval",
        "solid","sand","ice","glass","ladder","chain fence"};
    lexer l={text,bytes,0};uint32_t ng=0,ns=0,i,j;int status;
    if(!metadata_tag(&l,"#Entity Sounds"))return RF_FORMAT;
    for(;;) {
        rf_foley_group group={0};group.count=1;group.first=ns;
        status=foley_search(&l,"$Name:");
        if(status==RF_NOT_FOUND) {
            if(foley_search(&l,"#End"))return RF_FORMAT;
            *group_count=ng;*sample_count=ns;return RF_OK;
        }
        if(status || ng==640 || !metadata_tag(&l,"$Name:") ||
           metadata_string(&l,group.name,sizeof(group.name)))return RF_FORMAT;
        if(metadata_tag(&l,"$Sounds:") && metadata_integer(&l,&group.count))return RF_FORMAT;
        if(group.count>4096-ns)return RF_RANGE;
        if(metadata_tag(&l,"$Material:")) {
            char material[32];if(metadata_string(&l,material,sizeof(material)))return RF_FORMAT;
            for(j=0;j<12;++j)if(same(material,materials[j]))break;
            if(j==12)return RF_FORMAT;group.material=j==10?1:j==11?2:j;
        }
        for(i=0;i<group.count;++i) {
            rf_audio_declaration sample={0};sample.rolloff=1;
            if(!metadata_tag(&l,"$Sound:") || metadata_string(&l,sample.name,sizeof(sample.name)))return RF_FORMAT;
            if(sample.name[0] && (sphere_number(&l,&sample.near_distance) ||
               sphere_number(&l,&sample.volume) || sample.volume<0))return RF_FORMAT;
            if(samples)samples[ns]=sample;++ns;
        }
        if(groups)groups[ng]=group;++ng;
    }
}
int rf_foley_table_read(const void *text,uint32_t bytes,
    rf_foley_group *groups,uint32_t group_capacity,
    rf_audio_declaration *samples,uint32_t sample_capacity,
    uint32_t *group_count,uint32_t *sample_count)
{
    uint32_t ng,ns,i;int status;
    if(!text || !bytes || !group_count || !sample_count ||
       (!groups && group_capacity) || (!samples && sample_capacity))return RF_RANGE;
    for(i=0;i<bytes;++i)if(!((const unsigned char *)text)[i])return RF_FORMAT;
    status=foley_pass(text,bytes,NULL,NULL,&ng,&ns);if(status)return status;
    if((groups && ng>group_capacity) || (samples && ns>sample_capacity))return RF_RANGE;
    if(groups || samples) {status=foley_pass(text,bytes,groups,samples,&ng,&ns);if(status)return status;}
    *group_count=ng;*sample_count=ns;return RF_OK;
}
int rf_foley_open(const void *text,uint32_t bytes,uint32_t budget,
    rf_ambient_register registration,void *context,rf_foley_owner *result)
{
    rf_foley_owner value={0};rf_audio_declaration *declarations=NULL;
    uint32_t storage,scratch,i;int status;
    if(!registration || !result || result->groups || result->samples ||
       result->group_count || result->sample_count || result->resident_bytes || result->peak_bytes)return RF_RANGE;
    status=rf_foley_table_read(text,bytes,NULL,0,NULL,0,&value.group_count,&value.sample_count);
    if(status)return status;
    storage=value.group_count*sizeof(*value.groups)+value.sample_count*sizeof(*value.samples);
    scratch=value.sample_count*sizeof(*declarations);
    value.resident_bytes=sizeof(value)+storage;value.peak_bytes=value.resident_bytes+scratch;
    if(value.peak_bytes>budget)return RF_RANGE;
    if(storage) {
        value.groups=malloc(storage);if(!value.groups)return RF_RANGE;
        value.samples=(int32_t *)(value.groups+value.group_count);
    }
    if(scratch) {declarations=malloc(scratch);if(!declarations){free(value.groups);return RF_RANGE;}}
    status=rf_foley_table_read(text,bytes,value.groups,value.group_count,declarations,
        value.sample_count,&value.group_count,&value.sample_count);
    if(status) {free(declarations);free(value.groups);return status;}
    for(i=0;i<value.sample_count;++i) {
        const rf_audio_declaration *sample=declarations+i;
        value.samples[i]=sample->name[0]?registration(context,sample->name,
            sample->near_distance,sample->volume,sample->rolloff):-1;
    }
    free(declarations);*result=value;return RF_OK;
}
void rf_foley_close(rf_foley_owner *owner)
{if(owner){free(owner->groups);memset(owner,0,sizeof(*owner));}}
int rf_foley_find(const rf_foley_owner *owner,const char *name,int32_t *group)
{
    uint32_t i;int32_t value=-1;
    if(!owner || !name || !group || owner->group_count>640 || (owner->group_count && !owner->groups))return RF_RANGE;
    for(i=0;i<owner->group_count;++i)if(!memchr(owner->groups[i].name,0,32))return RF_FORMAT;
    if(*name)for(i=0;i<owner->group_count;++i)if(same(owner->groups[i].name,name)){value=(int32_t)i;break;}
    *group=value;return RF_OK;
}
int rf_entity_jump_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group)
{
    lexer l={text,bytes,0};char t[256],name[64];int status,quoted,selected=0,seen=0;
    int32_t value=-1;
    if(!text || !bytes || !class_name || !*class_name || !group)return RF_RANGE;
    status=rf_foley_find(owner,"",&value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$JumpSnd:")) {
            if(seen++ || metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            status=rf_foley_find(owner,name,&value);if(status)return status;
        }
    }
    if(!selected)return RF_NOT_FOUND;*group=value;return RF_OK;
}
int rf_entity_land_sound_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t groups[10])
{
    lexer l={text,bytes,0};char t[256],name[64];int status,quoted,selected=0;
    int32_t value[10];uint32_t seen=0;
    if(!text || !bytes || !class_name || !*class_name || !groups)return RF_RANGE;
    status=rf_foley_bind_materials(owner,NULL,0,value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$LandSnd:")) {
            int32_t group;uint32_t material;
            if(metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            status=rf_foley_find(owner,name,&group);if(status)return status;
            if(group<0)continue;
            material=owner->groups[group].material;
            if(seen&(1u<<material))return RF_FORMAT;seen|=1u<<material;
            value[material]=group;
        }
    }
    if(!selected)return RF_NOT_FOUND;memcpy(groups,value,sizeof(value));return RF_OK;
}
static int entity_damage_sound_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *groups,uint32_t count)
{
    lexer l={text,bytes,0};char t[256],name[64];int status,quoted,selected=0;
    uint32_t seen=0,index;int32_t value[3]={-1,-1,-1};
    if(!text || !bytes || !class_name || !*class_name || !groups)return RF_RANGE;
    status=rf_foley_find(owner,"",&value[0]);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && (same(t,"$Low_Pain") || same(t,"$Med_Pain") || (count==3 && same(t,"$DeathSnd:")))) {
            index=same(t,"$Low_Pain")?0:same(t,"$Med_Pain")?1:2;
            if(seen&(1u<<index))return RF_FORMAT;seen|=1u<<index;
            if(index<2 && (token(&l,t,&quoted) || quoted || !same(t,"Sounds:")))return RF_FORMAT;
            if(metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            status=rf_foley_find(owner,name,value+index);if(status)return status;
        }
    }
    if(!selected)return RF_NOT_FOUND;memcpy(groups,value,count*sizeof(*value));return RF_OK;
}
static int entity_single_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group,int squash)
{
    lexer l={text,bytes,0};char t[256],name[64];int status,quoted,selected=0,seen=0;int32_t value;
    if(!text || !bytes || !class_name || !*class_name || !group)return RF_RANGE;
    value=squash?-1:*group;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,squash?"$Squash":"$Impact")) {
            if(seen++)return RF_FORMAT;
            if(squash){if(token(&l,t,&quoted) || quoted || !same(t,"Sounds:"))return RF_FORMAT;}
            else if(token(&l,t,&quoted) || quoted || !same(t,"Death") || token(&l,t,&quoted) || quoted || !same(t,"Sound:"))return RF_FORMAT;
            if(metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            status=rf_foley_find(owner,name,&value);if(status)return status;
        }
    }
    if(!selected)return RF_NOT_FOUND;*group=value;return RF_OK;
}
/* entity.tbl $StartleSnd (41c681 -> class168): one quoted Foley name. */
int rf_entity_startle_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group)
{
    lexer l={text,bytes,0};char t[256],name[64];int status,quoted,selected=0,seen=0;int32_t value=-1;
    if(!text || !bytes || !class_name || !*class_name || !group)return RF_RANGE;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$StartleSnd:")) {
            if(seen++ || metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            value=-1;status=rf_foley_find(owner,name,&value);if(status)return status;
        }
    }
    if(!selected)return RF_NOT_FOUND;*group=value;return RF_OK;
}
int rf_entity_impact_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group)
{return entity_single_sound_group_read(text,bytes,class_name,owner,group,0);}
int rf_entity_squash_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group)
{return entity_single_sound_group_read(text,bytes,class_name,owner,group,1);}
int rf_entity_pain_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t groups[2])
{return entity_damage_sound_groups_read(text,bytes,class_name,owner,groups,2);}
int rf_entity_damage_sound_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t groups[3])
{return entity_damage_sound_groups_read(text,bytes,class_name,owner,groups,3);}
int rf_entity_persona_groups_read(const void *entity_text,uint32_t entity_bytes,
    const char *class_name,const void *persona_text,uint32_t persona_bytes,
    const rf_foley_owner *owner,uint32_t medic,int32_t groups[3])
{
    lexer l={entity_text,entity_bytes,0};char t[256],persona[64]={0},name[64];
    int status,quoted,selected=0,seen=0;int32_t value=-1,values[3]={-1,-1,-1};
    if(!entity_text || !entity_bytes || !class_name || !*class_name ||
       !persona_text || !persona_bytes || !groups || medic>1)return RF_RANGE;
    status=rf_foley_find(owner,"",&value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$Persona:")) {
            if(seen++ || metadata_string(&l,persona,sizeof(persona)))return RF_FORMAT;
        }
    }
    if(!selected)return RF_NOT_FOUND;
    if(!persona[0]){memcpy(groups,values,sizeof(values));return RF_OK;}
    l=(lexer){persona_text,persona_bytes,0};selected=seen=0;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,persona);
        } else if(same(t,"#End"))break;
        else if(selected && (same(t,"$Use") || (medic && (same(t,"$Healing") || same(t,"$Heal"))) || (!medic && (same(t,"$Humming:") || same(t,"$Timeout:"))))) {
            uint32_t lane=same(t,"$Use")?0:(same(t,"$Healing") || same(t,"$Humming:"))?1:2;
            const char *tag=lane==0?"Key:":lane==1?"Gone:":"Ignore:";
            if((seen&(1u<<lane)) || ((lane==0 || medic) && !metadata_tag(&l,tag)) ||
               metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            seen|=1u<<lane;value=-1;
            status=rf_foley_find(owner,name,&value);if(status)return status;
            values[lane]=value;
        }
    }
    /* Original invalid persona/group selection yields no sample. */
    memcpy(groups,values,sizeof(values));return RF_OK;
}
/* Original personas.tbl parse (export lines 31560..31590, table 62f998):
 * persona row fields 0/1 are $Alert and $Under Alert, read by 4304b0/4304e0
 * for the 403bb0 target-spotted shout. Same persona/Foley rules as above. */
int rf_entity_persona_alert_groups_read(const void *entity_text,uint32_t entity_bytes,
    const char *class_name,const void *persona_text,uint32_t persona_bytes,
    const rf_foley_owner *owner,int32_t groups[2])
{
    lexer l={entity_text,entity_bytes,0};char t[256],persona[64]={0},name[64];
    int status,quoted,selected=0,seen=0;int32_t value=-1,values[2]={-1,-1};
    if(!entity_text || !entity_bytes || !class_name || !*class_name ||
       !persona_text || !persona_bytes || !groups)return RF_RANGE;
    status=rf_foley_find(owner,"",&value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$Persona:")) {
            if(seen++ || metadata_string(&l,persona,sizeof(persona)))return RF_FORMAT;
        }
    }
    if(!selected)return RF_NOT_FOUND;
    if(!persona[0]){memcpy(groups,values,sizeof(values));return RF_OK;}
    l=(lexer){persona_text,persona_bytes,0};selected=seen=0;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,persona);
        } else if(same(t,"#End"))break;
        else if(selected && (same(t,"$Alert:") || same(t,"$Under"))) {
            uint32_t lane=same(t,"$Alert:")?0:1;
            if((seen&(1u<<lane)) || (lane==1 && !metadata_tag(&l,"Alert:")) ||
               metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            seen|=1u<<lane;value=-1;
            status=rf_foley_find(owner,name,&value);if(status)return status;
            values[lane]=value;
        }
    }
    memcpy(groups,values,sizeof(values));return RF_OK;
}
int rf_entity_persona_action_groups_read(const void *entity_text,uint32_t entity_bytes,
    const char *class_name,const void *persona_text,uint32_t persona_bytes,
    const rf_foley_owner *owner,int32_t groups[5])
{
    lexer l={entity_text,entity_bytes,0};char t[256],persona[64]={0},name[64];
    int status,quoted,selected=0,seen=0;int32_t value=-1,values[5]={-1,-1,-1,-1,-1};
    if(!entity_text || !entity_bytes || !class_name || !*class_name ||
       !persona_text || !persona_bytes || !groups)return RF_RANGE;
    status=rf_foley_find(owner,"",&value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$Persona:")) {
            if(seen++ || metadata_string(&l,persona,sizeof(persona)))return RF_FORMAT;
        }
    }
    if(!selected)return RF_NOT_FOUND;
    if(!persona[0]){memcpy(groups,values,sizeof(values));return RF_OK;}
    l=(lexer){persona_text,persona_bytes,0};selected=seen=0;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,persona);
        } else if(same(t,"#End"))break;
        else if(selected && (same(t,"$Cower:") || same(t,"$Flee:") || same(t,"$Fight") || same(t,"$Panic:"))) {
            uint32_t lane=same(t,"$Cower:")?0:same(t,"$Flee:")?1:same(t,"$Panic:")?4:2;
            if(lane==2){
                if(metadata_tag(&l,"Mult:"))lane=3;
                else if(!metadata_tag(&l,"Single:"))return RF_FORMAT;
            }
            if((seen&(1u<<lane)) || metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            seen|=1u<<lane;value=-1;
            status=rf_foley_find(owner,name,&value);if(status)return status;
            values[lane]=value;
        }
    }
    memcpy(groups,values,sizeof(values));return RF_OK;
}
int rf_entity_use_sound_group_read(const void *entity_text,uint32_t entity_bytes,
    const char *class_name,const void *persona_text,uint32_t persona_bytes,
    const rf_foley_owner *owner,int32_t *group)
{
    int32_t groups[3];int status;if(!group)return RF_RANGE;
    status=rf_entity_persona_groups_read(entity_text,entity_bytes,class_name,persona_text,persona_bytes,owner,0,groups);
    if(!status)*group=groups[0];return status;
}

int rf_foley_bind_materials(const rf_foley_owner *owner,const char (*names)[32],
    uint32_t count,int32_t slots[10])
{
    int32_t value[10];uint32_t i,j;
    if(!owner || !slots || (count && !names) || owner->group_count>640 ||
       (owner->group_count && !owner->groups))return RF_RANGE;
    for(i=0;i<owner->group_count;++i)
        if(!memchr(owner->groups[i].name,0,32) || owner->groups[i].material>=10)return RF_FORMAT;
    for(i=0;i<10;++i)value[i]=-1;
    for(i=0;i<count;++i) {
        if(!memchr(names[i],0,32))return RF_FORMAT;
        if(!names[i][0])return RF_NOT_FOUND;
        for(j=0;j<owner->group_count;++j)if(same(owner->groups[j].name,names[i]))break;
        if(j==owner->group_count)return RF_NOT_FOUND;
        value[owner->groups[j].material]=(int32_t)j;
    }
    memcpy(slots,value,sizeof(value));return RF_OK;
}
int rf_entity_footstep_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t slots[10])
{
    lexer l={text,bytes,0};char t[256],name[1][32];int32_t value[10],binding[10];
    int status,quoted,selected=0;uint32_t i;
    if(!text || !bytes || !class_name || !*class_name || !slots)return RF_RANGE;
    status=rf_foley_bind_materials(owner,NULL,0,value);if(status)return status;
    for(;;) {
        status=token(&l,t,&quoted);
        if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$Footstep")) {
            if(token(&l,t,&quoted) || quoted || !same(t,"Sound:") ||
               metadata_string(&l,name[0],sizeof(name[0])))return RF_FORMAT;
            status=rf_foley_bind_materials(owner,name,1,binding);if(status)return status;
            for(i=0;i<10;++i)if(binding[i]>=0)value[i]=binding[i];
        }
    }
    if(!selected)return RF_NOT_FOUND;memcpy(slots,value,sizeof(value));return RF_OK;
}
int rf_entity_lod_distances_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_lod_distances *result)
{
    lexer l={text,bytes,0};char t[256];rf_entity_lod_distances value={0};
    int status,quoted,selected=0,found=0;
    if(!text || !bytes || !name || !*name || !result)return RF_RANGE;
    for(;;) {
        status=token(&l,t,&quoted);if(status==RF_NOT_FOUND)break;if(status)return status;
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,name);
        } else if(same(t,"#End"))break;
        else if(selected && same(t,"$LOD")) {
            if(found++ || token(&l,t,&quoted) || quoted || !same(t,"Distances:") ||
               token(&l,t,&quoted) || quoted || strcmp(t,"{"))return RF_FORMAT;
            for(;;) {
                lexer saved=l;float number;
                if(token(&l,t,&quoted))return RF_FORMAT;
                if(!quoted && !strcmp(t,"}"))break;
                l=saved;status=sphere_number(&l,&number);if(status)return status;
                if(value.count<4)value.distances[value.count++]=number;
            }
        }
    }
    if(!selected)return RF_NOT_FOUND;*result=value;return RF_OK;
}
/*433fb3..433fce reads this game.tbl setting into63c110. Completion
 * credits43dec6..43dee7 start that configured name, not a fixed credit track. */
int rf_game_main_menu_music_read(const void *text,uint32_t bytes,char name[64])
{
    static const char *words[]={"$Main","Menu","Music","Filename:"};
    lexer l;char t[256],value[64];uint32_t match=0,i;int found=0,status,quoted;
    if(!text || !bytes || !name)return RF_RANGE;
    l.text=text;l.size=bytes;l.at=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted){match=0;continue;}
        if(same(t,words[match]))++match;
        else match=same(t,words[0])?1:0;
        if(match==4) {
            if(found)return RF_FORMAT;
            status=metadata_string(&l,value,sizeof(value));if(status)return status;
            if(!value[0])return RF_FORMAT;
            for(i=0;value[i];i++)if((unsigned char)value[i]<32 || (unsigned char)value[i]==127)return RF_FORMAT;
            found=1;match=0;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    memcpy(name,value,strlen(value)+1);return RF_OK;
}
int rf_game_main_menu_music_load(rf_vpp *tables,uint32_t budget,char name[64])
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name)return RF_RANGE;
    status=rf_vpp_find(tables,"game.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_game_main_menu_music_read(text,entry.size,name);
    free(text);return status;
}
int rf_game_jump_height_read(const void *text,uint32_t bytes,float *height)
{
    static const char *words[]={"$Max","Entity","Jump","Height:"};
    lexer l;char t[256];float value=0;uint32_t match=0;int found=0,status,quoted;
    if(!text || !bytes || !height)return RF_RANGE;
    l.text=text;l.size=bytes;l.at=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted){match=0;continue;}
        if(same(t,words[match]))++match;
        else match=same(t,words[0])?1:0;
        if(match==4) {
            if(found)return RF_FORMAT;
            status=sphere_number(&l,&value);if(status)return status;
            if(value<0)return RF_FORMAT;
            found=1;match=0;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    *height=value;return RF_OK;
}
int rf_game_jump_height_load(rf_vpp *tables,uint32_t budget,float *height)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !height)return RF_RANGE;
    status=rf_vpp_find(tables,"game.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_game_jump_height_read(text,entry.size,height);
    free(text);return status;
}
int rf_game_liquid_damage_read(const void *text,uint32_t bytes,float rates[2])
{
    static const char *words[2][4]={{"$Lava","Damage","Per","Second:"},{"$Acid","Damage","Per","Second:"}};
    lexer l;char t[256];float value[2]={0};uint32_t match[2]={0},found=0,i;int status,quoted;
    if(!text || !bytes || !rates)return RF_RANGE;
    l.text=text;l.size=bytes;l.at=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted){match[0]=match[1]=0;continue;}
        for(i=0;i<2;i++) {
            if(same(t,words[i][match[i]]))++match[i];else match[i]=same(t,words[i][0])?1:0;
            if(match[i]==4) {
                if(found&(1u<<i))return RF_FORMAT;
                status=sphere_number(&l,value+i);if(status)return status;
                if(!isfinite(value[i]) || value[i]<0)return RF_FORMAT;
                found|=1u<<i;match[0]=match[1]=0;break;
            }
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    if(found!=3)return RF_NOT_FOUND;
    memcpy(rates,value,sizeof(value));return RF_OK;
}
int rf_game_liquid_damage_load(rf_vpp *tables,uint32_t budget,float rates[2])
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !rates)return RF_RANGE;
    status=rf_vpp_find(tables,"game.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_game_liquid_damage_read(text,entry.size,rates);
    free(text);return status;
}
int rf_entity_movement_load(rf_vpp *tables,const char *name,uint32_t budget,rf_entity_movement_values *result)
{
    rf_vpp_entry entry;rf_entity_movement_values value={0,1,1,0,0};void *text;lexer l;
    char t[256];int status,quoted,found=0;uint32_t mask=0;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>budget)return RF_RANGE;text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto done;
    l.text=text;l.size=entry.size;l.at=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted) {status=RF_FORMAT;goto done;}
            found=same(t,name);
        } else if(found && same(t,"$Max")) {
            lexer saved;
            if(token(&l,t,&quoted)) {status=RF_FORMAT;goto done;}
            if(quoted || !same(t,"Vel:"))continue;
            if(mask&1 || sphere_number(&l,&value.speed)) {status=RF_FORMAT;goto done;}mask|=1;
            saved=l;
            if(!token(&l,t,&quoted) && !quoted && same(t,"+slow")) {
                if(token(&l,t,&quoted) || quoted || !same(t,"factor:") || sphere_number(&l,&value.slow_factor)) {status=RF_FORMAT;goto done;}
            } else l=saved;
            saved=l;
            if(!token(&l,t,&quoted) && !quoted && same(t,"+fast")) {
                if(token(&l,t,&quoted) || quoted || !same(t,"factor:") || sphere_number(&l,&value.fast_factor)) {status=RF_FORMAT;goto done;}
            } else l=saved;
        } else if(found && same(t,"$Acceleration:")) {
            if(mask&2 || sphere_number(&l,&value.acceleration)) {status=RF_FORMAT;goto done;}mask|=2;
        } else if(found && same(t,"$Movement")) {
            if(token(&l,t,&quoted)) {status=RF_FORMAT;goto done;}
            if(quoted || !same(t,"Radius:"))continue;
            if(mask&4 || sphere_number(&l,&value.radius) || value.radius<=0) {status=RF_FORMAT;goto done;}mask|=4;
        }
    }
    if(status==RF_OK || status==RF_NOT_FOUND) {
        status=!found?RF_NOT_FOUND:(mask&3)!=3 || value.speed<0 || value.acceleration<0 || value.slow_factor<0 || value.fast_factor<0?RF_FORMAT:RF_OK;
        if(!status)*result=value;
    }
done:
    free(text);return status;
}
int rf_entity_damage_factors_read(const void *text,uint32_t bytes,const char *name,float factors[11])
{
    static const char *names[]={"bash","bullet","armor piercing bullet","explosive","fire","energy","electrical","acid","scalding"};
    lexer l={(const unsigned char*)text,bytes,0};float value[11];
    char t[256];int status,quoted,found=0;uint32_t i;
    if(!text || !name || !*name || !factors)return RF_RANGE;
    for(i=0;i<11;++i)value[i]=1;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);
        } else if(found && same(t,"$Damage")) {
            if(token(&l,t,&quoted) || quoted || !same(t,"Type"))return RF_FORMAT;
            if(token(&l,t,&quoted) || quoted || !same(t,"Factor:"))return RF_FORMAT;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            for(i=0;i<9;++i)if(same(t,names[i]))break;
            if(i==9 || sphere_number(&l,&value[i]))return RF_FORMAT;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;memcpy(factors,value,sizeof(value));return RF_OK;
}
static int eye_limit_vector(lexer *l,float result[3])
{
    uint32_t i,start;char t[256];int quoted;float degrees;lexer number;
    while(l->at<l->size && l->text[l->at]<=32)++l->at;
    if(l->at==l->size || l->text[l->at++]!='<')return RF_FORMAT;
    for(i=0;i<3;i++) {
        start=l->at;while(l->at<l->size && l->text[l->at]!=(i==2?'>':','))++l->at;
        if(l->at==l->size)return RF_FORMAT;
        number=(lexer){l->text+start,l->at-start,0};
        if(sphere_number(&number,&degrees) || token(&number,t,&quoted)!=RF_NOT_FOUND)return RF_FORMAT;
        result[i]=(float)((double)degrees*(double)0.01745329238474369f);++l->at;
    }
    return RF_OK;
}
int rf_entity_rotation_values_read(const void *text,uint32_t bytes,const char *name,rf_entity_rotation_values *result)
{
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_rotation_values value={0};char t[256];int status,quoted,found=0;uint32_t seen=0;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK){
        if(quoted)continue;
        if(same(t,"$Name:")){
            if(found)break;if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;found=same(t,name);
        }else if(found && same(t,"$Max") && metadata_tag(&l,"Rot Vel:")){
            if((seen&1) || sphere_number(&l,&value.maximum_velocity))return RF_FORMAT;seen|=1;
        }else if(found && same(t,"$Rot") && metadata_tag(&l,"Acceleration:")){
            if((seen&2) || sphere_number(&l,&value.acceleration))return RF_FORMAT;seen|=2;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if(seen!=3)return RF_FORMAT;*result=value;return RF_OK;
}
int rf_entity_unholster_delay_read(const void *text,uint32_t bytes,const char *name,float *result)
{
    lexer l={(const unsigned char*)text,bytes,0};float value=0;char t[256];int status,quoted,found=0,seen=0;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);
        } else if(found && same(t,"$Unholster") && metadata_tag(&l,"Delay:")) {
            if(seen++ || sphere_number(&l,&value))return RF_FORMAT;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;*result=value;return RF_OK;
}
int rf_entity_blind_pursuit_read(const void *text,uint32_t bytes,const char *name,float *result)
{
    lexer l={(const unsigned char *)text,bytes,0};float value=0;char t[256];int status,q,found=0,seen=0;
    if(!text||!name||!*name||!result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK){
        if(q)continue;
        if(same(t,"$Name:")){
            if(found)break;if(token(&l,t,&q)||!q)return RF_FORMAT;found=same(t,name);
        }else if(found&&same(t,"$Blind")){
            if(!metadata_tag(&l,"Pursuit")||!metadata_tag(&l,"Time:")||seen++||sphere_number(&l,&value))return RF_FORMAT;
            if(!isfinite(value)||value<0)return RF_RANGE;
        }
    }
    if(status!=RF_OK&&status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if(!seen)return RF_FORMAT;*result=value;return RF_OK;
}
int rf_entity_blind_pursuit_load(rf_vpp *tables,const char *name,uint32_t budget,float *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables||!result)return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    if(!entry.size||entry.size>budget)return RF_RANGE;text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_entity_blind_pursuit_read(text,entry.size,name,result);free(text);return status;
}
int rf_entity_eye_limits_read(const void *text,uint32_t bytes,const char *name,rf_entity_eye_limits *result)
{
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_eye_limits value={{-1.5707963705062866f,0,0},{1.5707963705062866f,0,0}};
    char t[256];int status,quoted,found=0,seen=0;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);
        } else if(found && same(t,"$Min")) {
            if(!metadata_tag(&l,"Relative Eye PHB:"))continue;
            if(seen++)return RF_FORMAT;
            if(eye_limit_vector(&l,value.minimum) || !metadata_tag(&l,"$Max Relative Eye PHB:") ||
               eye_limit_vector(&l,value.maximum))return RF_FORMAT;
        } else if(found && same(t,"$Max") && metadata_tag(&l,"Relative Eye PHB:"))return RF_FORMAT;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;*result=value;return RF_OK;
}
int rf_entity_vitals_config_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_creation_vitals_class *result)
{
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_creation_vitals_class value={0};
    char t[256];uint32_t mask=0,bit;int status,quoted,found=0;float fov=0,cosine;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);
        } else if(found) {
            bit=same(t,"$Life:")?1:same(t,"$Envirosuit:")?2:same(t,"$FOV:")?4:0;
            if(!bit)continue;if(mask&bit)return RF_FORMAT;mask|=bit;
            if(sphere_number(&l,bit==1?&value.health:bit==2?&value.armor:&fov))return RF_FORMAT;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if(mask!=7 || fov<0 || fov>360)return RF_FORMAT;
    cosine=(float)cos(((double)fov*(double)0.01745329238474369f)*0.5);
    memcpy(&value.field_764,&cosine,4);*result=value;return RF_OK;
}
static int class_flags(lexer *l,uint32_t secondary,uint32_t *result)
{
    /* Original pointer tables 594598 (28) and 594608 (8), bit = name index. */
    static const char *primary[]={"walk","fly","climb","holds_weapons","sentient","alt_fire","water_only","linked_primaries","swim","apc","sub","fighter","driller","turret","mouselook","crusher","medic","humanoid","no_collide","collide_corpse","is_camera","custom_corpse","jeep","ambient","envirosuit","nano_shield","slippery","fire_outside_range"};
    static const char *second[]={"collide_player","collide_entity","merc","mutant","ignore_fire","drools slime","linked_eye","tankbot"};
    const char *const *names=secondary?second:primary;uint32_t count=secondary?8:28,i,value=0;
    char t[256];int quoted,status;
    if(token(l,t,&quoted) || quoted || strcmp(t,"("))return RF_FORMAT;
    while((status=token(l,t,&quoted))==RF_OK) {
        if(!quoted && !strcmp(t,")")) {*result=value;return RF_OK;}
        if(!quoted)return RF_FORMAT;
        for(i=0;i<count;++i)if(same(t,names[i]))break;
        if(i==count)return RF_FORMAT;value|=1u<<i;
    }
    return RF_FORMAT;
}
int rf_entity_class_physics_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_class_physics *result)
{
    static const char *movement[]={"none","run","climb","fall","swim","apc","apc fall","sub","sub fall","fighter","turret","robot fly","hover","freelookcam","deadcam","john's descent flying mode"};
    static const char *uses[]={"vehicle","switch","command","turret","monitor","medic","ai response","play_sound"};
    static const uint32_t kinds[]={1,2,3,4,5,6,9,10};
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_class_physics value={0};
    char t[256];uint32_t mask=0,bit,i;int status,quoted,found=0;
    if(!text || !name || !*name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);
        } else if(found) {
            if(same(t,"$Collision")) {
                if(token(&l,t,&quoted)||quoted)return RF_FORMAT;
                if(!same(t,"Radius:"))continue;
                bit=64;
            } else bit=same(t,"$Mass:")?1:same(t,"$Material:")?2:same(t,"$Flags:")?4:same(t,"$Flags2:")?8:same(t,"$Movemode:")?16:same(t,"$Use:")?32:0;
            if(!bit)continue;if(mask&bit)return RF_FORMAT;mask|=bit;
            if(bit==1) {if(sphere_number(&l,&value.mass))return RF_FORMAT;}
            else if(bit==64) {if(sphere_number(&l,&value.collision_radius))return RF_FORMAT;}
            else if(bit==2) {if(token(&l,t,&quoted) || !quoted || asset(value.material,t))return RF_FORMAT;}
            else if(bit==16) {
                if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
                for(i=0;i<16;++i)if(same(t,movement[i]))break;
                if(i==16)return RF_FORMAT;value.movement_index=i;
            } else if(bit==32) {
                if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
                for(i=0;i<8;++i)if(same(t,uses[i]))break;
                if(i<8) {
                    value.use_kind=kinds[i];
                    if(token(&l,t,&quoted) || quoted || !same(t,"+radius:") || sphere_number(&l,&value.use_radius))return RF_FORMAT;
                }
            } else if(class_flags(&l,bit==8,bit==8?&value.flags2:&value.flags))return RF_FORMAT;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if((mask&23)!=23)return RF_FORMAT;
    *result=value;return RF_OK;
}
int rf_entity_material_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_material *result)
{
    static const char *names[]={"Default","Rock","Metal","Flesh","Water","Lava","Solid","Sand","Ice","Glass"};
    static const char *tags[]={"$elasticity:","$friction:","$density:","$bouyancy:","$traction:"};
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_material value={0};
    float coefficients[5]={0};char t[256];uint32_t i,mask=0;int status,quoted,found=0,in_section=0;
    if(!text || !name || !result)return RF_RANGE;
    for(i=0;i<10;++i)if(same(name,names[i])) {value.index=i;break;}
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"#Materials")) {in_section=1;continue;}
        if(!in_section)continue;
        if(same(t,"#End"))break;
        if(same(t,"$name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,names[value.index]);
        } else if(found) {
            for(i=0;i<5;++i)if(same(t,tags[i])) {
                if(mask&(1u<<i))return RF_FORMAT;
                if(sphere_number(&l,coefficients+i))return RF_FORMAT;
                mask|=1u<<i;break;
            }
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    if(mask!=31)return RF_FORMAT;
    value.elasticity=coefficients[0];value.friction=coefficients[1];value.density=coefficients[2];
    value.buoyancy=coefficients[3];value.traction=coefficients[4];*result=value;return RF_OK;
}
int rf_surface_materials_read(const void *text,uint32_t bytes,rf_surface_materials *result)
{
    static const char *names[]={"Default","Rock","Metal","Flesh","Water","Lava","Solid","Sand","Ice","Glass"};
    rf_surface_materials value={0};lexer l={(const unsigned char*)text,bytes,0};
    char t[256];uint32_t i,current=0;int status,quoted,section=0,selected=0,ended=0;
    if(!text || !result)return RF_RANGE;
    for(i=0;i<10;++i) {
        status=rf_entity_material_read(text,bytes,names[i],value.materials+i);if(status)return status;
    }
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"#Materials")) {section=1;continue;}
        if(!section)continue;
        if(same(t,"#End")) {ended=1;break;}
        if(same(t,"$name:")) {
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            current=0;selected=1;
            for(i=0;i<10;++i)if(same(t,names[i])) {current=i;break;}
        } else if(same(t,"$bitmap")) {
            if(token(&l,t,&quoted) || quoted || !same(t,"prefix:"))return RF_FORMAT;
            if(!selected || token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            if(value.count==64 || strlen(t)>=32)return RF_RANGE;
            strcpy(value.prefixes[value.count].name,t);
            value.prefixes[value.count++].material=current;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!ended)return RF_FORMAT;
    *result=value;return RF_OK;
}
uint32_t rf_surface_material_lookup(const rf_surface_materials *table,const char *texture)
{
    const char *end;char prefix[32];uint32_t i;size_t length;
    if(!table || !texture || table->count>64)return 0;
    end=strchr(texture,'_');if(!end)return 0;
    length=(size_t)(end-texture);if(length>=sizeof(prefix))return 0;
    memcpy(prefix,texture,length);prefix[length]=0;
    for(i=0;i<table->count;++i)if(same(prefix,table->prefixes[i].name))
        return table->prefixes[i].material<10?table->prefixes[i].material:0;
    return 0;
}
int rf_entity_sphere_declarations_read(const void *text,uint32_t bytes,const char *class_name,
    rf_entity_sphere_declarations *result)
{
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_sphere_declarations value={0};char t[256];
    int status,quoted,selected=0,found=0;
    if(!text || !class_name || !*class_name || !result)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"$Collision")) {
            rf_entity_sphere_override *o;lexer saved;
            if(token(&l,t,&quoted) || quoted)return RF_FORMAT;
            if(!same(t,"Sphere:"))continue;
            if(value.count==8)return RF_RANGE;o=value.items+value.count++;
            if(token(&l,t,&quoted) || !quoted || strlen(t)>=24)return RF_FORMAT;
            memcpy(o->name,t,strlen(t)+1);o->radius=-1;o->parameter_10=-1;
            if(sphere_number(&l,&o->scalar_sp) || sphere_number(&l,&o->scalar_mp))return RF_FORMAT;
            saved=l;status=token(&l,t,&quoted);
            if(!status && !quoted && same(t,"+radius:")) {if(sphere_number(&l,&o->radius))return RF_FORMAT;}
            else l=saved;
            saved=l;status=token(&l,t,&quoted);
            if(!status && !quoted && same(t,"+spring")) {
                float length;
                if(token(&l,t,&quoted) || quoted || !same(t,"constant:") || sphere_number(&l,&o->parameter_10))return RF_FORMAT;
                if(token(&l,t,&quoted) || quoted || !same(t,"+spring"))return RF_FORMAT;
                if(token(&l,t,&quoted) || quoted || !same(t,"length:") || sphere_number(&l,&length))return RF_FORMAT;
                memcpy(&o->opaque_14,&length,4);
            } else l=saved;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;*result=value;return RF_OK;
}
static int state_group_exists(const void *text,uint32_t bytes,const char *class_name,const char *weapon)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];int status,quoted,selected=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(selected)return RF_NOT_FOUND;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            selected=same(t,class_name);if(selected && !*weapon)return RF_OK;
        } else if(selected && same(t,"+Weapon")) {
            status=token(&l,t,&quoted);if(status || quoted || !same(t,"Specific:"))return RF_FORMAT;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(same(t,weapon))return RF_OK;
        }
    }
    return status;
}
/* Load-time accelerator for rf_entity_base_motions_open (port scaffolding, no
 * original-code counterpart). The legacy readers above/below re-tokenize
 * entity.tbl from byte 0 for every (class, weapon, state/action) query: about
 * 69 full-prefix scans per weapon group, i.e. ~150 MB of tokenizing for L1S2's
 * classes. This keeps their results exact:
 *  - Before the selected class every reader only handles unquoted "$Name:"
 *    and its required quoted argument, so the lexer can start at the first
 *    matching "$Name:" token (tbl_index) with identical later tokens/errors.
 *  - Inside the class, one pass per reader kind (group/state/action) records
 *    the ordered keyword events each reader would see, including errors and
 *    the use-dependent +Footstep Trigger/asset/duplicate outcomes; replaying
 *    events reproduces each reader's status and output.
 * Any allocation failure or unindexed class falls back to the legacy readers. */
typedef struct tbl_span {const char *text;uint32_t length;} tbl_span;
enum {TBL_EV_WEAPON,TBL_EV_STATE,TBL_EV_ACTION,TBL_EV_ERROR,TBL_EV_END};
typedef struct tbl_event {
    uint8_t kind,tail_bad;int32_t status,foot_status;
    tbl_span name,motion,sound;uint32_t marker_count;float frames[2];
} tbl_event;
typedef struct tbl_events {tbl_event *items;uint32_t count,capacity;} tbl_events;
typedef struct tbl_section {const char *text;uint32_t bytes;tbl_events modes[3];} tbl_section;
typedef struct tbl_index {const char *text;uint32_t bytes,count,capacity;uint32_t *starts;} tbl_index;
static int tbl_span_same(tbl_span s,const char *b)
{
    uint32_t i;
    for(i=0;i<s.length;++i) {unsigned x=(unsigned char)s.text[i],y=(unsigned char)b[i];
        if(!y)return 0;if(x>='A' && x<='Z')x+=32;if(y>='A' && y<='Z')y+=32;if(x!=y)return 0;}
    return !b[s.length];
}
/* Content of the quoted token token() just returned (no escapes, no NUL). */
static tbl_span tbl_quoted_span(const lexer *l,const char *t)
{
    tbl_span s;s.length=(uint32_t)strlen(t);s.text=(const char*)l->text+l->at-1-s.length;return s;
}
static void tbl_index_close(tbl_index *x){free(x->starts);memset(x,0,sizeof(*x));}
/* Records each unquoted "$Name:" token offset in stream order up to the first
 * prefix error (which every reader would reproduce from the full text). */
static int tbl_index_open(const void *text,uint32_t bytes,tbl_index *x)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];int quoted;uint32_t at;
    memset(x,0,sizeof(*x));x->text=text;x->bytes=bytes;
    for(;;) {
        at=l.at;
        if(token(&l,t,&quoted))return RF_OK;
        if(quoted || !same(t,"$Name:"))continue;
        if(x->count==x->capacity) {
            uint32_t capacity=x->capacity?x->capacity*2:128;uint32_t *grown=realloc(x->starts,capacity*sizeof(*grown));
            if(!grown){tbl_index_close(x);return RF_IO;}
            x->starts=grown;x->capacity=capacity;
        }
        x->starts[x->count++]=at;
        if(token(&l,t,&quoted) || !quoted)return RF_OK;
    }
}
/* Slice beginning at the first "$Name:" whose argument matches; 0 if unknown. */
static int tbl_index_find(const tbl_index *x,const char *class_name,const char **text,uint32_t *bytes)
{
    uint32_t i;char t[256];int quoted;
    if(!x || !x->starts || !class_name)return 0;
    for(i=0;i<x->count;++i) {
        lexer l={(const unsigned char*)x->text,x->bytes,x->starts[i]};
        if(token(&l,t,&quoted) || quoted || !same(t,"$Name:"))return 0;
        if(token(&l,t,&quoted) || !quoted)return 0;
        if(same(t,class_name)) {*text=x->text+x->starts[i];*bytes=x->bytes-x->starts[i];return 1;}
    }
    return 0;
}
static int tbl_events_push(tbl_events *v,const tbl_event *e)
{
    if(v->count==v->capacity) {
        uint32_t capacity=v->capacity?v->capacity*2:64;tbl_event *grown=realloc(v->items,capacity*sizeof(*grown));
        if(!grown)return RF_IO;v->items=grown;v->capacity=capacity;
    }
    v->items[v->count++]=*e;return RF_OK;
}
/* mode 0: state_group_exists, 1: rf_entity_state_declaration_read,
 * 2: rf_entity_action_read token streams after the selected $Name:. */
static int tbl_section_pass(const char *text,uint32_t bytes,uint32_t mode,tbl_events *out)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];int quoted,status;tbl_event e;
    if(token(&l,t,&quoted) || quoted || !same(t,"$Name:") || token(&l,t,&quoted) || !quoted)return RF_FORMAT;
    for(;;) {
        memset(&e,0,sizeof(e));
        status=token(&l,t,&quoted);
        if(status) {e.kind=status==RF_NOT_FOUND?TBL_EV_END:TBL_EV_ERROR;e.status=status;return tbl_events_push(out,&e);}
        if(quoted)continue;
        if(same(t,"$Name:")) {e.kind=TBL_EV_END;return tbl_events_push(out,&e);}
        if(same(t,"+Weapon")) {
            if(token(&l,t,&quoted) || quoted || !same(t,"Specific:") || token(&l,t,&quoted) || !quoted)
                {e.kind=TBL_EV_ERROR;e.status=RF_FORMAT;return tbl_events_push(out,&e);}
            e.kind=TBL_EV_WEAPON;e.name=tbl_quoted_span(&l,t);
        } else if(mode==1 && same(t,"+State:")) {
            lexer probe;uint32_t count=0;float frames[2]={0,0};
            if(token(&l,t,&quoted) || !quoted){e.kind=TBL_EV_ERROR;e.status=RF_FORMAT;return tbl_events_push(out,&e);}
            e.name=tbl_quoted_span(&l,t);
            if(token(&l,t,&quoted) || !quoted){e.kind=TBL_EV_ERROR;e.status=RF_FORMAT;return tbl_events_push(out,&e);}
            e.motion=tbl_quoted_span(&l,t);e.kind=TBL_EV_STATE;
            /* Selected-state footstep consumption; the unselected stream skips
             * these same non-keyword tokens, so l continues from here. */
            probe=l;
            while(metadata_tag(&probe,"+Footstep Trigger:")) {
                if(count || sphere_number(&probe,&frames[0]) || sphere_number(&probe,&frames[1])){e.foot_status=RF_FORMAT;break;}
                count=2;
            }
            e.marker_count=count;memcpy(e.frames,frames,sizeof(frames));
        } else if(mode==2 && same(t,"+Action:")) {
            if(token(&l,t,&quoted) || !quoted){e.kind=TBL_EV_ERROR;e.status=RF_FORMAT;return tbl_events_push(out,&e);}
            e.name=tbl_quoted_span(&l,t);
            if(token(&l,t,&quoted) || !quoted){e.kind=TBL_EV_ERROR;e.status=RF_FORMAT;return tbl_events_push(out,&e);}
            e.motion=tbl_quoted_span(&l,t);e.kind=TBL_EV_ACTION;
            if(token(&l,t,&quoted) || !quoted){e.tail_bad=1;return tbl_events_push(out,&e);}
            e.sound=tbl_quoted_span(&l,t);
        } else continue;
        status=tbl_events_push(out,&e);if(status)return status;
    }
}
static void tbl_section_close(tbl_section *s)
{uint32_t i;for(i=0;i<3;++i)free(s->modes[i].items);memset(s,0,sizeof(*s));}
static int tbl_section_open(const char *text,uint32_t bytes,tbl_section *s)
{
    uint32_t i;int status;memset(s,0,sizeof(*s));s->text=text;s->bytes=bytes;
    for(i=0;i<3;++i){status=tbl_section_pass(text,bytes,i,s->modes+i);if(status){tbl_section_close(s);return status;}}
    return RF_OK;
}
static int tbl_section_group_exists(const tbl_section *s,const char *weapon)
{
    uint32_t i;if(!*weapon)return RF_OK;
    for(i=0;i<s->modes[0].count;++i) {
        const tbl_event *e=s->modes[0].items+i;
        if(e->kind==TBL_EV_WEAPON){if(tbl_span_same(e->name,weapon))return RF_OK;}
        else if(e->kind==TBL_EV_ERROR)return e->status;
        else break;
    }
    return RF_NOT_FOUND;
}
static int tbl_section_state(const tbl_section *s,const char *weapon,const char *state,rf_entity_state_declaration *result)
{
    rf_entity_state_declaration value={0};int group=!*weapon,matched=0;uint32_t i;
    for(i=0;i<s->modes[1].count;++i) {
        const tbl_event *e=s->modes[1].items+i;
        if(e->kind==TBL_EV_WEAPON)group=*weapon && tbl_span_same(e->name,weapon);
        else if(e->kind==TBL_EV_STATE) {
            if(!group || !tbl_span_same(e->name,state))continue;
            if(matched)return RF_FORMAT;
            if(e->motion.length) {if(e->motion.length>=64)return RF_RANGE;memcpy(value.motion,e->motion.text,e->motion.length);}
            matched=1;
            if(e->foot_status)return e->foot_status;
            value.marker_count=e->marker_count;memcpy(value.marker_frames,e->frames,sizeof(value.marker_frames));
        } else if(e->kind==TBL_EV_ERROR)return e->status;
        else break;
    }
    if(!matched)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
static int tbl_section_action(const tbl_section *s,const char *weapon,const char *action,rf_entity_action_declaration *result)
{
    rf_entity_action_declaration value={0};int group=!*weapon,matched=0,use;uint32_t i;
    for(i=0;i<s->modes[2].count;++i) {
        const tbl_event *e=s->modes[2].items+i;
        if(e->kind==TBL_EV_WEAPON)group=*weapon && tbl_span_same(e->name,weapon);
        else if(e->kind==TBL_EV_ACTION) {
            use=group && tbl_span_same(e->name,action);
            if(use) {
                if(matched)return RF_FORMAT;
                if(e->motion.length) {if(e->motion.length>=64)return RF_RANGE;memcpy(value.motion,e->motion.text,e->motion.length);}
            }
            if(e->tail_bad)return RF_FORMAT;
            if(use) {
                if(e->sound.length) {if(e->sound.length>=64)return RF_RANGE;memcpy(value.sound,e->sound.text,e->sound.length);}
                matched=1;
            }
        } else if(e->kind==TBL_EV_ERROR)return e->status;
        else break;
    }
    if(!matched)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
/* Same archive, same compiled name: rf_motion_file_open is a pure function of
 * the immutable entry, so successful results are reused within one load. */
typedef struct motion_memo_entry {uint32_t hash;char name[64];rf_motion_file file;} motion_memo_entry;
typedef struct motion_memo {motion_memo_entry *items;uint32_t count,capacity,disabled;rf_vpp *archive;} motion_memo;
static uint32_t motion_memo_hash(const char *s)
{uint32_t h=2166136261u;while(*s)h=(h^(unsigned char)*s++)*16777619u;return h;}
static int motion_memo_open(motion_memo *m,rf_motion_file *file,rf_vpp *motions,const char *name)
{
    uint32_t i,hash;int status;
    if(!m || m->disabled || m->archive!=motions || !file || !name)return rf_motion_file_open(file,motions,name);
    hash=motion_memo_hash(name);
    for(i=0;i<m->count;++i)
        if(m->items[i].hash==hash && !strcmp(m->items[i].name,name)){*file=m->items[i].file;return RF_OK;}
    status=rf_motion_file_open(file,motions,name);
    if(status || strlen(name)>=64)return status;
    if(m->count==m->capacity) {
        uint32_t capacity=m->capacity?m->capacity*2:64;motion_memo_entry *grown=realloc(m->items,capacity*sizeof(*grown));
        if(!grown){m->disabled=1;return RF_OK;}
        m->items=grown;m->capacity=capacity;
    }
    m->items[m->count].hash=hash;strcpy(m->items[m->count].name,name);m->items[m->count].file=*file;++m->count;
    return RF_OK;
}
static void motion_memo_close(motion_memo *m){free(m->items);memset(m,0,sizeof(*m));}
static int state_set_read_with(const void *text,uint32_t size,const char *class_name,const char *weapon,
    rf_vpp *motions,rf_entity_state_set *value,const tbl_section *section,motion_memo *memo)
{
    static const char *names[23]={"stand","attack_stand","walk","attack_walk","run","attack_run",
        "flee_run","flail_run","crouch","attack_crouch","attack_crouch_walk","attack_lean_left",
        "attack_lean_right","cower","freefall","on_turret","corpse_carry_stand","corpse_carry_walk",
        "swim_stand","swim_walk","jeep_drive","jeep_gun","custom"};
    rf_entity_state_declaration declaration;char compiled[64];uint32_t identities[23]={0},i,identity;
    uint8_t flags[23]={0};int status,added;int32_t index;
    rf_model_motion_registry registry={identities,flags,0,23};
    status=section?tbl_section_group_exists(section,weapon):state_group_exists(text,size,class_name,weapon);if(status)return status;
    for(i=0;i<45;++i)value->actions[i]=-1;
    for(i=0;i<23;++i) {
        value->states[i]=-1;
        status=section?tbl_section_state(section,weapon,names[i],&declaration):
            rf_entity_state_declaration_read(text,size,class_name,weapon,names[i],&declaration);
        if(status==RF_NOT_FOUND) {status=RF_OK;continue;}
        if(status)return status;
        if(!*declaration.motion)continue;
        value->marker_counts[i]=declaration.marker_count;memcpy(value->marker_frames[i],declaration.marker_frames,sizeof(declaration.marker_frames));
        status=rf_motion_cache_acquire(value->cache,23,declaration.motion,&identity);if(status)return status;
        status=rf_model_register_motion(&registry,identity+1,1,&index,&added);if(status)return status;
        if(added) {
            value->cache_indices[index]=identity;value->looping[index]=1;
            status=rf_motion_compiled_filename((const char*)value->cache[identity].bytes,compiled);if(status)return status;
            status=motion_memo_open(memo,value->files+index,motions,compiled);if(status)return status;
        }
        value->states[i]=index;
    }
    value->count=registry.count;return RF_OK;
}
static int state_set_read(const void *text,uint32_t size,const char *class_name,const char *weapon,
    rf_vpp *motions,rf_entity_state_set *value)
{
    return state_set_read_with(text,size,class_name,weapon,motions,value,NULL,NULL);
}
int rf_entity_state_set_open(const char *path,const char *class_name,const char *weapon,
    rf_vpp *motions,uint32_t budget,rf_entity_state_set *result)
{
    rf_vpp archive;rf_vpp_entry entry;rf_entity_state_set *value=NULL;char *text;int status;
    if(!path || !class_name || !*class_name || !weapon || !motions || !result)return RF_RANGE;
    status=rf_vpp_open(&archive,path);if(status)return status;
    status=rf_vpp_find(&archive,"entity.tbl",&entry);if(status)goto done;
    if(!entry.size || (uint64_t)entry.size+sizeof(*value)>budget){status=RF_RANGE;goto done;}
    value=calloc(1,sizeof(*value)+entry.size);if(!value){status=RF_IO;goto done;}
    text=(char*)(value+1);status=rf_vpp_read(&archive,&entry,0,text,entry.size);
    if(!status)status=state_set_read(text,entry.size,class_name,weapon,motions,value);
    if(!status)*result=*value;
done:
    free(value);rf_vpp_close(&archive);return status;
}
static const char *const entity_action_names[45]={"corpse_drop","corpse_carry","fire_stand","alt_fire_stand","fire_crouch","death_generic","death_blast_forward","death_blast_backward","death_head_forward","death_head_backward","death_head_neutral","death_chest_forward","death_chest_backward","death_chest_neutral","death_leg_left","death_leg_right","death_crouch","sidestep_left","sidestep_right","roll_left","roll_right","land","flinch_stand","flinch_attack_stand","flinch_chest","flinch_back","flinch_leg_left","flinch_leg_right","idle_to_ready","ready_to_idle","idle_1","idle_2","idle_3","idle_4","rock_drop","rock_pickup","death_still_1","death_still_2","death_still_3","reload","unholster","speak","speak_short","heal_light_1","hit_alarm"};
int32_t rf_entity_declared_action_lookup(const uint32_t declarations[2],uint32_t model,uint32_t model_kind,const char *name)
{
    const char *names[45];uint32_t i;if(!declarations)return -1;
    for(i=0;i<45;++i)names[i]=(declarations[i/32]&(1u<<(i%32)))?entity_action_names[i]:NULL;
    return rf_entity_action_name_lookup(model,model_kind,names,name);
}
int rf_entity_action_declarations_read(const void *text,uint32_t bytes,const char *class_name,const char *weapon,uint32_t result[2])
{
    uint32_t bits[2]={0},i;int status;rf_entity_action_declaration action;
    if(!text || !class_name || !*class_name || !weapon || !result)return RF_RANGE;
    for(i=0;i<45;++i) {
        status=rf_entity_action_read(text,bytes,class_name,weapon,entity_action_names[i],&action);
        if(status==RF_NOT_FOUND)continue;if(status)return status;bits[i/32]|=1u<<(i%32);
    }
    memcpy(result,bits,sizeof(bits));return RF_OK;
}
static int action_set_extend(const void *text,uint32_t size,const char *name,const char *weapon,rf_vpp *motions,rf_entity_state_set *v,
    const tbl_section *section,motion_memo *memo)
{
    const char *const *names=entity_action_names;

    uint32_t identities[68]={0},i,identity;uint8_t flags[68]={0};int status,added;int32_t index;char compiled[64];
    rf_model_motion_registry registry={identities,flags,0,68};
    /* Reconstruct registration keys from retained state cache identities. */
    if(v->count>23)return RF_RANGE;
    registry.count=v->count;
    for(i=0;i<v->count;++i){identities[i]=v->cache_indices[i]+1;flags[i]=v->looping[i];}
    for(i=0;i<45;++i) {
        rf_entity_action_declaration action;
        status=section?tbl_section_action(section,weapon,names[i],&action):
            rf_entity_action_read(text,size,name,weapon,names[i],&action);
        if(status==RF_NOT_FOUND)continue;if(status)return status;
        v->action_declarations[i/32]|=1u<<(i%32);
        memcpy(v->action_sounds[i],action.sound,64);
        if(!*action.motion)continue;
        status=rf_motion_cache_acquire(v->cache,68,action.motion,&identity);if(status)return status;
        status=rf_model_register_motion(&registry,identity+1,0,&index,&added);if(status)return status;
        if(added) {
            status=rf_motion_compiled_filename((const char*)v->cache[identity].bytes,compiled);if(status)return status;
            status=motion_memo_open(memo,v->files+index,motions,compiled);if(status)return status;
            v->cache_indices[index]=identity;v->looping[index]=0;
        }
        v->actions[i]=index;
    }
    v->count=registry.count;return RF_OK;
}
void rf_entity_base_motions_close(rf_entity_base_motions *m)
{
    uint32_t i;if(!m)return;
    for(i=0;i<m->group_count;++i)free(m->groups[i].files);
    free(m->groups);free(m->classes);memset(m,0,sizeof(*m));
}
const rf_entity_weapon_motion_group *rf_entity_weapon_motion_find(const rf_entity_base_motions *m,uint32_t class_index,int32_t weapon)
{
    uint32_t i;if(!m || class_index>=m->class_count || weapon<0)return NULL;
    for(i=0;i<m->group_count;++i)if(m->groups[i].class_index==class_index && m->groups[i].weapon==(uint32_t)weapon)return m->groups+i;
    return NULL;
}
int rf_entity_base_motions_open(const rf_entity_seeds *seeds,rf_vpp *tables,rf_vpp *motions,
    uint32_t budget,rf_entity_base_motions *result)
{
    rf_entity_base_motions v={0};rf_vpp_entry entry,weapon_entry;void *text=NULL;
    uint64_t bytes;uint32_t i,j,group_count=0,at=0,section_class=UINT32_MAX;int status;rf_entity_state_set *working=NULL;
    /* Load-time accelerators only; every result is identical to the legacy
     * full-table readers (see tbl_index/tbl_section/motion_memo). */
    tbl_index name_index={0};tbl_section section={0};motion_memo memo={0};int indexed=0,sectioned=0,located;
    if(!seeds || !tables || !motions || !result || result->classes || result->class_count ||
       result->resident_bytes || result->peak_bytes || result->weapons.count || result->weapons.primary_count || result->groups || result->group_count ||
       (seeds->class_count && !seeds->classes))return RF_RANGE;
    v.class_count=seeds->class_count;bytes=sizeof(v)+(uint64_t)v.class_count*sizeof(*v.classes);
    if(bytes>budget)return RF_RANGE;
    v.resident_bytes=v.peak_bytes=(uint32_t)bytes;
    if(!v.class_count){*result=v;return RF_OK;}
    status=rf_vpp_find(tables,"weapons.tbl",&weapon_entry);if(status)return status;
    if(!weapon_entry.size || bytes+weapon_entry.size>budget)return RF_RANGE;
    status=rf_weapon_names_load(tables,budget-(uint32_t)bytes,&v.weapons);if(status)return status;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    if(!entry.size || bytes+entry.size>budget)return RF_RANGE;
    v.peak_bytes+=entry.size>weapon_entry.size?entry.size:weapon_entry.size;
    v.classes=calloc(v.class_count,sizeof(*v.classes));text=malloc(entry.size);
    if(!v.classes || !text){status=RF_RANGE;goto done;}
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto done;
    indexed=!tbl_index_open(text,entry.size,&name_index);memo.archive=motions;
    for(i=0;i<v.class_count;++i) {
        const rf_entity_seed_class *c=seeds->classes+i;const char *class_text=text;uint32_t class_bytes=entry.size;
        for(j=0;j<23;++j)v.classes[i].states[j]=-1;
        for(j=0;j<45;++j)v.classes[i].actions[j]=-1;
        if(c->record_index>=seeds->records.count || !seeds->records.items){status=RF_RANGE;goto done;}
        located=indexed && tbl_index_find(&name_index,seeds->records.items[c->record_index].record.class_name,&class_text,&class_bytes);
        status=rf_entity_weapon_groups_read(class_text,class_bytes,seeds->records.items[c->record_index].record.class_name,&v.weapons,v.classes[i].weapon_groups);
        if(status)goto done;
        status=rf_entity_default_weapons_read(class_text,class_bytes,seeds->records.items[c->record_index].record.class_name,&v.weapons,&v.classes[i].default_weapons);
        if(status)goto done;
        if(c->model_kind!=2)continue;
        sectioned=located && !tbl_section_open(class_text,class_bytes,&section);
        status=state_set_read_with(class_text,class_bytes,seeds->records.items[c->record_index].record.class_name,"",motions,v.classes+i,
            sectioned?&section:NULL,&memo);
        if(!status)status=action_set_extend(class_text,class_bytes,seeds->records.items[c->record_index].record.class_name,"",motions,v.classes+i,
            sectioned?&section:NULL,&memo);
        if(sectioned){tbl_section_close(&section);sectioned=0;}
        if(status)goto done;
        for(j=0;j<v.weapons.count;++j)if(v.classes[i].weapon_groups[j>>5]&(1u<<(j&31)))++group_count;
    }
    if(group_count) {
        bytes+=(uint64_t)group_count*sizeof(*v.groups);
        if(bytes+entry.size+sizeof(*working)>budget){status=RF_RANGE;goto done;}
        v.groups=calloc(group_count,sizeof(*v.groups));working=calloc(1,sizeof(*working));
        if(!v.groups || !working){status=RF_RANGE;goto done;}
        v.group_count=group_count;v.resident_bytes=(uint32_t)bytes;
        for(i=0;i<v.class_count;++i)if(seeds->classes[i].model_kind==2)for(j=0;j<v.weapons.count;++j) {
            rf_entity_weapon_motion_group *g;uint64_t resource_bytes,peak;const char *name;
            const char *class_text=text;uint32_t class_bytes=entry.size;
            if(!(v.classes[i].weapon_groups[j>>5]&(1u<<(j&31))))continue;
            name=seeds->records.items[seeds->classes[i].record_index].record.class_name;
            located=indexed && tbl_index_find(&name_index,name,&class_text,&class_bytes);
            /* One event section per class, reused across its weapon groups. */
            if(sectioned && section_class!=i){tbl_section_close(&section);sectioned=0;}
            if(!sectioned && located){sectioned=!tbl_section_open(class_text,class_bytes,&section);section_class=i;}
            memset(working,0,sizeof(*working));
            status=state_set_read_with(class_text,class_bytes,name,v.weapons.names[j],motions,working,sectioned?&section:NULL,&memo);if(status)goto done;
            status=action_set_extend(class_text,class_bytes,name,v.weapons.names[j],motions,working,sectioned?&section:NULL,&memo);if(status)goto done;
            resource_bytes=(uint64_t)working->count*(sizeof(*g->files)+sizeof(*g->looping)+sizeof(*g->identities));
            peak=bytes+resource_bytes+entry.size+sizeof(*working);if(peak>budget){status=RF_RANGE;goto done;}
            if(peak>v.peak_bytes)v.peak_bytes=(uint32_t)peak;
            g=v.groups+at++;g->class_index=i;g->weapon=j;g->count=working->count;
            memcpy(g->states,working->states,sizeof(g->states));memcpy(g->actions,working->actions,sizeof(g->actions));
            memcpy(g->action_sounds,working->action_sounds,sizeof(g->action_sounds));
            memcpy(g->action_declarations,working->action_declarations,sizeof(g->action_declarations));
            if(resource_bytes) {
                g->files=malloc((size_t)resource_bytes);if(!g->files){status=RF_RANGE;goto done;}
                g->looping=(uint8_t*)(g->files+g->count);
                g->identities=(char(*)[64])(g->looping+g->count);
                memcpy(g->files,working->files,g->count*sizeof(*g->files));memcpy(g->looping,working->looping,g->count);
                {uint32_t k;for(k=0;k<g->count;++k)memcpy(g->identities[k],working->cache[working->cache_indices[k]].bytes,64);}
            }
            bytes+=resource_bytes;v.resident_bytes=(uint32_t)bytes;
        }
    }
    if(sectioned)tbl_section_close(&section);
    tbl_index_close(&name_index);motion_memo_close(&memo);
    free(working);free(text);*result=v;return RF_OK;
done:
    if(sectioned)tbl_section_close(&section);
    tbl_index_close(&name_index);motion_memo_close(&memo);
    free(working);free(text);rf_entity_base_motions_close(&v);return status;
}

/* Temporary per-model registry; it is discarded after copying exact resources. */
typedef struct catalog_work {
    rf_motion_cache_record *cache;uint32_t cache_capacity;
    rf_model_motion_registry registry;rf_entity_model_motion *resources;
} catalog_work;
static int catalog_bind(catalog_work *w,const rf_entity_state_set *base,
    const rf_entity_weapon_motion_group *group,rf_entity_motion_mapping *out)
{
    uint32_t count=base?base->count:group->count,i,identity;int status,added;
    int32_t remap[68],index;const int32_t *states=base?base->states:group->states;
    const int32_t *actions=base?base->actions:group->actions;
    if(count>68)return RF_RANGE;
    for(i=0;i<count;++i) {
        const char *name;uint8_t loop=base?base->looping[i]:group->looping[i];
        if(base) {
            if(base->cache_indices[i]>=68)return RF_RANGE;
            name=(const char*)base->cache[base->cache_indices[i]].bytes;
        } else name=group->identities[i];
        if(!*name)return RF_FORMAT;
        status=rf_motion_cache_acquire(w->cache,w->cache_capacity,name,&identity);if(status)return status;
        status=rf_model_register_motion(&w->registry,identity+1,loop,&index,&added);if(status)return status;
        if(added) {
            rf_entity_model_motion *r=w->resources+index;
            r->file=base?base->files[i]:group->files[i];r->looping=loop;
            {rf_motion_track track;status=rf_motion_file_track(&r->file,0,&track);if(status)return status;r->comparison=track.envelope;}
            memcpy(r->identity,w->cache[identity].bytes,64);
        }
        remap[i]=index;
    }
    for(i=0;i<68;++i) {
        int32_t source=i<23?states[i]:actions[i-23];
        if(source<-1 || (source>=0 && (uint32_t)source>=count))return RF_RANGE;
        if(i<23)out->states[i]=source<0?-1:remap[source];
        else out->actions[i-23]=source<0?-1:remap[source];
    }
    return RF_OK;
}
void rf_entity_motion_catalog_close(rf_entity_motion_catalog *v)
{
    uint32_t i;if(!v)return;
    for(i=0;i<v->model_count;++i)free(v->models[i].items);
    free(v->models);free(v->mappings);memset(v,0,sizeof(*v));
}
int rf_entity_motion_catalog_find(const rf_entity_motion_catalog *catalog,uint32_t skeleton,
    const char *name,uint32_t loop,int32_t *index)
{
    rf_motion_cache_record cache={0};uint32_t i,identity;int status;
    if(!catalog || !name || !*name || !index || loop>1 || skeleton>=catalog->model_count || !catalog->models)return RF_RANGE;
    status=rf_motion_cache_acquire(&cache,1,name,&identity);if(status)return status;
    for(i=0;i<catalog->models[skeleton].count;i++)if(catalog->models[skeleton].items[i].looping==loop &&
        same(catalog->models[skeleton].items[i].identity,(const char*)cache.bytes)){*index=(int32_t)i;return RF_OK;}
    return RF_NOT_FOUND;
}
int rf_entity_motion_catalog_append(rf_entity_motion_catalog *catalog,uint32_t skeleton,
    rf_vpp *archive,const char *name,uint32_t loop,uint32_t budget,int32_t *index)
{
    rf_motion_cache_record cache={0};rf_entity_model_motion motion={0},*items;
    rf_entity_model_motions *model;rf_motion_marker_names *markers;rf_motion_track track;
    uint32_t identity,i;uint64_t old_bytes,new_bytes,peak;char compiled[64];int status;
    if(!catalog || !archive || !name || !*name || !index || loop>1 || skeleton>=catalog->model_count || !catalog->models)return RF_RANGE;
    model=catalog->models+skeleton;if(model->count>=INT32_MAX)return RF_RANGE;
    status=rf_motion_cache_acquire(&cache,1,name,&identity);if(status)return status;
    for(i=0;i<model->count;i++)if(model->items[i].looping==loop && same(model->items[i].identity,(const char*)cache.bytes)) {
        *index=(int32_t)i;return RF_OK;
    }
    status=rf_motion_compiled_filename(name,compiled);if(status)return status;
    status=rf_motion_file_open(&motion.file,archive,compiled);if(status)return status;
    status=rf_motion_file_track(&motion.file,0,&track);if(status)return status;
    motion.comparison=track.envelope;motion.looping=(uint8_t)loop;memcpy(motion.identity,cache.bytes,64);
    old_bytes=(uint64_t)model->count*(sizeof(*items)+sizeof(*markers));
    new_bytes=(uint64_t)(model->count+1)*(sizeof(*items)+sizeof(*markers));
    peak=(uint64_t)catalog->resident_bytes+new_bytes;
    if(peak>budget || old_bytes>catalog->resident_bytes)return RF_RANGE;
    items=calloc(1,(size_t)new_bytes);if(!items)return RF_IO;
    markers=(rf_motion_marker_names *)(items+model->count+1);
    if(model->count){memcpy(items,model->items,model->count*sizeof(*items));memcpy(markers,model->marker_names,model->count*sizeof(*markers));}
    items[model->count]=motion;*index=(int32_t)model->count;
    free(model->items);model->items=items;model->marker_names=markers;++model->count;
    catalog->resident_bytes=(uint32_t)(catalog->resident_bytes-old_bytes+new_bytes);
    if(peak>catalog->peak_bytes)catalog->peak_bytes=(uint32_t)peak;return RF_OK;
}
int rf_entity_motion_mapping_overlay(const rf_entity_motion_mapping *base,
    const rf_entity_motion_mapping *weapon,rf_entity_motion_mapping *result)
{
    rf_motion_bindings a={0},b={0};rf_entity_motion_mapping v;uint32_t i;
    if(!base || !result || base->weapon!=-1 || (weapon && (weapon->weapon<0 ||
       weapon->class_index!=base->class_index || weapon->skeleton!=base->skeleton)))return RF_RANGE;
    for(i=0;i<68;++i) {
        int32_t x=i<23?base->states[i]:base->actions[i-23];
        int32_t y=!weapon?-1:i<23?weapon->states[i]:weapon->actions[i-23];
        if(x<-1 || y<-1)return RF_RANGE;
        if(i<23){a.states[i].motion=x;b.states[i].motion=y;}
        else {a.actions[i-23].motion=x;b.actions[i-23].motion=y;}
    }
    rf_motion_overlay_bindings(&a,&a,b.states,b.actions);v=*base;
    if(weapon)v.weapon=weapon->weapon;
    for(i=0;i<23;++i)v.states[i]=a.states[i].motion;
    for(i=0;i<45;++i)v.actions[i]=a.actions[i].motion;
    *result=v;return RF_OK;
}
int rf_entity_motion_selection_base(const rf_entity_motion_catalog *c,
    const rf_entity_base_motions *b,uint32_t class_index,rf_entity_motion_selection *result)
{
    rf_entity_motion_selection v;uint32_t i;
    if(!c || !b || !result || c->class_count!=b->class_count || class_index>=c->class_count ||
       !c->mappings || !b->classes || c->mapping_count<c->class_count)return RF_RANGE;
    v.mapping=c->mappings[class_index];
    if(v.mapping.class_index!=class_index || v.mapping.weapon!=-1)return RF_RANGE;
    if(v.mapping.skeleton==UINT32_MAX)return RF_NOT_FOUND;
    if(v.mapping.skeleton>=c->model_count)return RF_RANGE;
    for(i=0;i<45;++i)v.action_sounds[i]=b->classes[class_index].action_sounds[i];
    memcpy(v.action_declarations,b->classes[class_index].action_declarations,sizeof(v.action_declarations));
    *result=v;return RF_OK;
}
int rf_entity_motion_selection_weapon(const rf_entity_motion_catalog *c,
    const rf_entity_base_motions *b,uint32_t class_index,int32_t weapon,rf_entity_motion_selection *result)
{
    rf_entity_motion_selection v;const rf_entity_motion_mapping *map=NULL;
    const rf_entity_weapon_motion_group *group=NULL;uint32_t i,j;int status;int32_t alias;
    if(!result)return RF_RANGE;
    if(weapon<0)return RF_OK;
    status=rf_entity_motion_selection_base(c,b,class_index,&v);if(status)return status;
    if((uint32_t)weapon>=b->weapons.count || b->weapons.count>64 ||
       (uint64_t)c->class_count+b->group_count!=c->mapping_count || (b->group_count && !b->groups))return RF_RANGE;
    alias=rf_weapon_name_find(&b->weapons,"machine pistol special");
    if(weapon==alias) {
        weapon=rf_weapon_name_find(&b->weapons,"machine pistol");if(weapon<0)return RF_NOT_FOUND;
    }
    for(i=0;i<b->group_count;++i)if(b->groups[i].class_index==class_index && b->groups[i].weapon==(uint32_t)weapon) {
        group=b->groups+i;map=c->mappings+c->class_count+i;
        if(map->weapon!=weapon)return RF_RANGE;break;
    }
    status=rf_entity_motion_mapping_overlay(c->mappings+class_index,map,&v.mapping);if(status)return status;
    v.mapping.weapon=weapon;
    if(group)for(j=0;j<45;++j)if(map->actions[j]!=-1) {
        uint32_t bit=1u<<(j%32);
        v.action_sounds[j]=group->action_sounds[j];
        v.action_declarations[j/32]=(v.action_declarations[j/32]&~bit)|(group->action_declarations[j/32]&bit);
    }
    *result=v;return RF_OK;
}
typedef struct startup_weapon_binding_context {
    const rf_entity_motion_catalog *catalog;const rf_entity_base_motions *bindings;
    uint32_t class_index;rf_entity_motion_selection *selection;
} startup_weapon_binding_context;
static int startup_weapon_binding(void *context,int32_t weapon)
{
    startup_weapon_binding_context *c=context;
    if(c->catalog->mappings[c->class_index].skeleton==UINT32_MAX)return RF_OK;
    return rf_entity_motion_selection_weapon(c->catalog,c->bindings,c->class_index,weapon,c->selection);
}
int rf_entity_startup_weapon_bindings_sp(rf_weapon_inventory *inventory,rf_weapon_startup_state *state,
    const int32_t defaults[3],const rf_weapon_supply_catalog *supply,
    const rf_entity_motion_catalog *catalog,const rf_entity_base_motions *bindings,uint32_t class_index,
    rf_entity_motion_selection *selection)
{
    startup_weapon_binding_context context={catalog,bindings,class_index,selection};
    if(!supply || !catalog || !bindings || !selection || !catalog->mappings ||
        class_index>=catalog->class_count || class_index>=bindings->class_count ||
        memcmp(&supply->names,&bindings->weapons,sizeof(supply->names)))return RF_RANGE;
    return rf_weapon_startup_grant_sp(inventory,state,defaults,supply->definitions,startup_weapon_binding,&context);
}

static int catalog_markers(const rf_entity_skeletons *s,const rf_entity_base_motions *b,
    rf_entity_motion_catalog *v,uint32_t budget)
{
    rf_motion_cache_record *cache;uint64_t total=0,peak;uint32_t capacity,i,j,k,identity;int status=RF_OK;
    static const char *names[2]={"footstep_left","footstep_right"};
    for(i=0;i<v->model_count;++i)total+=v->models[i].count;
    if(!total)return RF_OK;
    capacity=(uint32_t)(total<800?total:800);peak=(uint64_t)v->resident_bytes+capacity*sizeof(*cache);
    if(peak>budget)return RF_RANGE;
    if(peak>v->peak_bytes)v->peak_bytes=(uint32_t)peak;
    cache=calloc(capacity,sizeof(*cache));if(!cache)return RF_IO;
    /* Markers belong to the motion cache, across models and loop registrations. */
    for(i=0;i<b->class_count;++i)if(s->class_indices[i]!=UINT32_MAX)for(j=0;j<23;++j) {
        const rf_entity_state_set *base=b->classes+i;int32_t index=base->states[j];
        if(index<0 || !base->marker_counts[j])continue;
        if(base->marker_counts[j]!=2 || (uint32_t)index>=base->count || base->cache_indices[index]>=68){status=RF_RANGE;goto done;}
        status=rf_motion_cache_acquire(cache,capacity,(const char*)base->cache[base->cache_indices[index]].bytes,&identity);if(status)goto done;
        for(k=0;k<2;++k){status=rf_motion_marker_register(cache+identity,names[k],base->marker_frames[j][k]);if(status)goto done;}
    }
    for(i=0;i<v->model_count;++i)for(j=0;j<v->models[i].count;++j) {
        rf_entity_model_motion *r=v->models[i].items+j;
        status=rf_motion_cache_acquire(cache,capacity,r->identity,&identity);if(status)goto done;
        for(k=0;k<2;++k) {
            memcpy(r->markers+k,cache[identity].bytes+0x50+k*20,4);
            memcpy(v->models[i].marker_names[j].names[k],cache[identity].bytes+0x40+k*20,16);
            if(cache[identity].bytes[0x40+k*20])r->marker_mask|=1u<<k;
        }
    }
done:
    free(cache);return status;
}
int rf_entity_motion_catalog_open(const rf_entity_skeletons *s,const rf_entity_base_motions *b,
    uint32_t budget,rf_entity_motion_catalog *result)
{
    rf_entity_motion_catalog v={0};catalog_work w={0};
    uint64_t bytes,capacity,scratch,peak;uint32_t i,j,k;int status=RF_RANGE;
    if(!s || !b || !result || result->models || result->mappings || result->model_count ||
       result->mapping_count || result->class_count || result->resident_bytes || result->peak_bytes ||
       s->class_count!=b->class_count || (s->class_count && (!s->class_indices || !b->classes)) ||
       (b->group_count && !b->groups) || (s->count && !s->items))return RF_RANGE;
    if((uint64_t)b->class_count+b->group_count>UINT32_MAX)return RF_RANGE;
    v.model_count=s->count;v.class_count=b->class_count;v.mapping_count=b->class_count+b->group_count;
    bytes=sizeof(v)+(uint64_t)v.model_count*sizeof(*v.models)+(uint64_t)v.mapping_count*sizeof(*v.mappings);
    if(bytes>budget)return RF_RANGE;
    v.resident_bytes=v.peak_bytes=(uint32_t)bytes;
    if(v.model_count){v.models=calloc(v.model_count,sizeof(*v.models));if(!v.models)return RF_IO;}
    if(v.mapping_count){v.mappings=calloc(v.mapping_count,sizeof(*v.mappings));if(!v.mappings){status=RF_IO;goto done;}}
    for(i=0;i<v.mapping_count;++i) {
        rf_entity_motion_mapping *m=v.mappings+i;
        m->class_index=i<v.class_count?i:b->groups[i-v.class_count].class_index;
        if(m->class_index>=v.class_count)goto done;
        m->skeleton=s->class_indices[m->class_index];
        if(m->skeleton!=UINT32_MAX && m->skeleton>=v.model_count)goto done;
        m->weapon=i<v.class_count?-1:(int32_t)b->groups[i-v.class_count].weapon;
        for(j=0;j<23;++j)m->states[j]=-1;for(j=0;j<45;++j)m->actions[j]=-1;
    }
    for(i=0;i<v.model_count;++i) {
        capacity=0;
        for(j=0;j<v.mapping_count;++j)if(v.mappings[j].skeleton==i)
            capacity+=j<v.class_count?b->classes[j].count:b->groups[j-v.class_count].count;
        if(!capacity)continue;
        if(capacity>INT32_MAX)goto done;
        w.cache_capacity=(uint32_t)(capacity<800?capacity:800);
        scratch=(uint64_t)w.cache_capacity*sizeof(*w.cache)+capacity*(sizeof(*w.registry.identities)+sizeof(*w.registry.flags)+sizeof(*w.resources));
        peak=bytes+scratch;if(peak>budget)goto done;
        if(peak>v.peak_bytes)v.peak_bytes=(uint32_t)peak;
        w.cache=calloc(w.cache_capacity,sizeof(*w.cache));
        w.registry.identities=calloc((size_t)capacity,sizeof(*w.registry.identities));
        w.registry.flags=calloc((size_t)capacity,sizeof(*w.registry.flags));
        w.resources=calloc((size_t)capacity,sizeof(*w.resources));
        if(!w.cache || !w.registry.identities || !w.registry.flags || !w.resources){status=RF_IO;goto done;}
        w.registry.count=0;w.registry.capacity=(uint32_t)capacity;
        for(j=0;j<v.class_count;++j)if(s->class_indices[j]==i) {
            for(k=0;k<b->group_count;++k)if(b->groups[k].class_index==j) {
                status=catalog_bind(&w,NULL,b->groups+k,v.mappings+v.class_count+k);if(status)goto done;
            }
            status=catalog_bind(&w,b->classes+j,NULL,v.mappings+j);if(status)goto done;
        }
        bytes+=(uint64_t)w.registry.count*(sizeof(*v.models[i].items)+sizeof(*v.models[i].marker_names));peak=bytes+scratch;
        status=RF_RANGE;if(peak>budget)goto done;
        if(peak>v.peak_bytes)v.peak_bytes=(uint32_t)peak;
        v.models[i].items=malloc(w.registry.count*(sizeof(*v.models[i].items)+sizeof(*v.models[i].marker_names)));
        if(!v.models[i].items){status=RF_IO;goto done;}
        v.models[i].count=w.registry.count;
        v.models[i].marker_names=(rf_motion_marker_names *)(v.models[i].items+w.registry.count);
        memset(v.models[i].marker_names,0,w.registry.count*sizeof(*v.models[i].marker_names));
        memcpy(v.models[i].items,w.resources,w.registry.count*sizeof(*w.resources));
        v.resident_bytes=(uint32_t)bytes;
        free(w.cache);free(w.registry.identities);free(w.registry.flags);free(w.resources);memset(&w,0,sizeof(w));
    }
    status=catalog_markers(s,b,&v,budget);if(status)goto done;
    *result=v;return RF_OK;
done:
    free(w.cache);free(w.registry.identities);free(w.registry.flags);free(w.resources);
    rf_entity_motion_catalog_close(&v);return status;
}
int rf_entity_state_declaration_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *state,rf_entity_state_declaration *result)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];rf_entity_state_declaration value={0};
    int quoted,status,selected=0,found=0,group,matched=0;
    if(!text || !class_name || !*class_name || !weapon || !state || !*state || !result)return RF_RANGE;
    group=!*weapon;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"+Weapon")) {
            status=token(&l,t,&quoted);if(status || quoted || !same(t,"Specific:"))return RF_FORMAT;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            group=*weapon && same(t,weapon);
        } else if(selected && same(t,"+State:")) {
            int use;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            use=group && same(t,state);
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(use) {
                if(matched)return RF_FORMAT;
                if(*t) {status=asset(value.motion,t);if(status)return status;}
                matched=1;
                while(metadata_tag(&l,"+Footstep Trigger:")) {
                    if(value.marker_count || sphere_number(&l,&value.marker_frames[0]) ||
                       sphere_number(&l,&value.marker_frames[1]))return RF_FORMAT;
                    value.marker_count=2;
                }
            }
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found || !matched)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
int rf_entity_state_motion_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *state,char motion[64])
{
    rf_entity_state_declaration value;int status;if(!motion)return RF_RANGE;
    status=rf_entity_state_declaration_read(text,bytes,class_name,weapon,state,&value);
    if(!status)memcpy(motion,value.motion,64);return status;
}
int rf_entity_action_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *action,rf_entity_action_declaration *result)
{
    lexer l={(const unsigned char*)text,bytes,0};char t[256];rf_entity_action_declaration value={0};
    int quoted,status,selected=0,found=0,group,matched=0;
    if(!text || !class_name || !*class_name || !weapon || !action || !*action || !result)return RF_RANGE;
    group=!*weapon;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Name:")) {
            if(found)break;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"+Weapon")) {
            status=token(&l,t,&quoted);if(status || quoted || !same(t,"Specific:"))return RF_FORMAT;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            group=*weapon && same(t,weapon);
        } else if(selected && same(t,"+Action:")) {
            int use;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;use=group && same(t,action);
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(use){if(matched)return RF_FORMAT;if(*t){status=asset(value.motion,t);if(status)return status;}}
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(use){if(*t){status=asset(value.sound,t);if(status)return status;}matched=1;}
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found || !matched)return RF_NOT_FOUND;
    *result=value;return RF_OK;
}
int rf_entity_state_motion_load(const char *path,const char *class_name,
    const char *weapon,const char *state,char motion[64],uint32_t budget)
{
    rf_vpp archive;rf_vpp_entry entry;void *text=NULL;int status;
    if(!path || !class_name || !weapon || !state || !motion)return RF_RANGE;
    status=rf_vpp_open(&archive,path);if(status)return status;
    status=rf_vpp_find(&archive,"entity.tbl",&entry);
    if(!status && (!entry.size || entry.size>budget))status=RF_RANGE;
    if(!status) {text=malloc(entry.size);if(!text)status=RF_RANGE;}
    if(!status)status=rf_vpp_read(&archive,&entry,0,text,entry.size);
    if(!status)status=rf_entity_state_motion_read(text,entry.size,class_name,weapon,state,motion);
    free(text);rf_vpp_close(&archive);return status;
}
static int class_assets_read(const void *text,uint32_t bytes,const char *class_name,const char *skin,rf_entity_assets *assets,int clutter,char *glare_out,uint32_t *glare_present)
{
    lexer l={(const unsigned char*)text,bytes,0};rf_entity_assets value={0};char t[256],glare[64]={0};uint32_t present=0;
    int quoted,status,selected=0,found=0,skin_found;
    if(!text || !class_name || !*class_name || !skin || !assets)return RF_RANGE;
    skin_found=!*skin;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if((!clutter && same(t,"$Name:")) || (clutter && same(t,"$Class") && metadata_tag(&l,"Name:"))) {
            if(found)break;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            selected=same(t,class_name);found=selected;
        } else if(selected && same(t,"$V3D")) {
            status=token(&l,t,&quoted);if(status || quoted || !same(t,"Filename:"))return RF_FORMAT;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(*t) {status=asset(value.model,t);if(status)return status;}else value.model[0]=0;
        } else if(selected && same(t,"$Skin:")) {
            int use;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;use=*skin && same(t,skin);
            status=token(&l,t,&quoted);if(status || quoted || strcmp(t,"("))return RF_FORMAT;
            if(use && skin_found) {if(!clutter)return RF_FORMAT;use=0;}
            for(;;) {
                status=token(&l,t,&quoted);if(status)return RF_FORMAT;
                if(!quoted && !strcmp(t,")"))break;
                if(!quoted)return RF_FORMAT;
                if(use) {if(value.texture_count==64)return RF_RANGE;status=asset(value.textures[value.texture_count++],t);if(status)return status;}
            }
            if(clutter && glare_out && metadata_tag(&l,"+Glare:")) {
                status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
                if(use) {
                    if(strlen(t)>=sizeof(glare))return RF_RANGE;
                    strcpy(glare,t);present=1;
                }
            }
            if(use)skin_found=1;
        }
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found || !skin_found)return RF_NOT_FOUND;
    *assets=value;if(glare_out){memcpy(glare_out,glare,64);*glare_present=present;}return RF_OK;
}
int rf_weapon_flags_read(const void *text,uint32_t bytes,uint32_t secondary,uint32_t *flags,uint32_t *consumed)
{
    static const char *const primary[]={"alt_fire","continuous_fire","alt_continuous_fire","flickers",
        "thruster","melee","remote_charge","player_wep","alt_zoom","underwater","from_eye","infrared",
        "gravity","fixed_muz_flash","alt_lock","silent","torpedo","drill","detonator","alt_custom_mode",
        "semi_automatic","autoaim","ps2_fp_full_clip"};
    static const char *const extra[]={"pierces_all","random_bmp_orient","cycle_alpha","no_fire_through",
        "no_world_collide","undeviating","flame","has_scanner","damage_self","has_pilot_flame","multi_mesh_collide"};
    const char *const *names;lexer l={(const unsigned char *)text,bytes,0};
    char t[256];int status,quoted;uint32_t value=0,i,count;
    if(!text || !flags || !consumed || secondary>1)return RF_RANGE;
    names=secondary?extra:primary;count=secondary?11:23;
    status=token(&l,t,&quoted);if(status || quoted || strcmp(t,"("))return RF_FORMAT;
    for(;;) {
        status=token(&l,t,&quoted);if(status)return RF_FORMAT;
        if(!quoted && !strcmp(t,")"))break;
        if(!quoted)return RF_FORMAT;
        for(i=0;i<count;++i)if(same(t,names[i]))break;
        if(i==count)return RF_FORMAT;value|=1u<<i;
    }
    *flags=value;*consumed=l.at;return RF_OK;
}
int rf_clutter_flags_read(const void *text,uint32_t bytes,uint32_t *flags,uint32_t *consumed)
{
    static const char *const names[]={"collectable","collide_weapon","collide_object","is_screen",
        "shatters","has_alpha","is_switch","can_carry","is_clock"};
    lexer l={(const unsigned char *)text,bytes,0};char t[256];int status,quoted;uint32_t value=0,i;
    if(!text || !flags || !consumed)return RF_RANGE;
    status=token(&l,t,&quoted);if(status || quoted || strcmp(t,"("))return RF_FORMAT;
    for(;;) {
        status=token(&l,t,&quoted);if(status)return RF_FORMAT;
        if(!quoted && !strcmp(t,")"))break;
        if(!quoted)return RF_FORMAT;
        for(i=0;i<9;++i)if(same(t,names[i]))break;
        if(i==9)return RF_FORMAT;value|=1u<<i;
    }
    *flags=value;*consumed=l.at;return RF_OK;
}
int rf_entity_assets_read(const void *text,uint32_t bytes,const char *class_name,const char *skin,rf_entity_assets *assets)
{return class_assets_read(text,bytes,class_name,skin,assets,0,NULL,NULL);}
int rf_entity_corona_read(const void *text,uint32_t bytes,const char *class_name,
    uint32_t ordinal,char glare[64],uint32_t *headlamp)
{
    char result[64]={0};uint32_t lamp=0,have=0;
    if(!text||!class_name||!*class_name||!ordinal||!glare||!headlamp)return RF_RANGE;
    /* The original stores marked glare-class IDs in a separate array. A
     * second pass preserves that rule when multiple slots share one class. */
    for(uint32_t pass=0;pass<2;pass++){
        lexer l={text,bytes,0};char t[256],name[64],label[32];int q,status,found=0;
        snprintf(label,sizeof(label),"%u:",ordinal);
        while((status=token(&l,t,&q))==RF_OK){
            if(q)continue;
            if(same(t,"$Name:")){
                if(found)break;
                if(token(&l,t,&q)||!q)return RF_FORMAT;
                found=same(t,class_name);continue;
            }
            if(!found||!same(t,"$Corona"))continue;
            if(!metadata_tag(&l,"( Glare )")||token(&l,t,&q)||q)return RF_FORMAT;
            uint32_t selected=!strcmp(t,label);
            if(metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
            lexer next=l;uint32_t marked=0;
            if(token(&next,t,&q)==RF_OK&&q){marked=same(t,"headlamp");l=next;}
            if(!pass&&selected){if(have)return RF_FORMAT;strcpy(result,name);have=1;}
            if(pass&&marked&&same(name,result))lamp=1;
        }
        if(status!=RF_OK&&status!=RF_NOT_FOUND)return status;
        if(!found||!have)return RF_NOT_FOUND;
    }
    memcpy(glare,result,sizeof(result));*headlamp=lamp;return RF_OK;
}
int rf_clutter_assets_read(const void *text,uint32_t bytes,const char *class_name,const char *skin,rf_entity_assets *assets)
{return class_assets_read(text,bytes,class_name,skin,assets,1,NULL,NULL);}
int rf_clutter_skin_assets_read(const void *text,uint32_t bytes,const char *class_name,
    const char *skin,rf_entity_assets *assets,char glare[64],uint32_t *present)
{
    if(!glare || !present)return RF_RANGE;
    return class_assets_read(text,bytes,class_name,skin,assets,1,glare,present);
}
static int glare_definition_read_selection(const void *text,uint32_t bytes,const char *name,uint32_t ordinal,rf_glare_definition *result)
{
    lexer l={(const unsigned char *)text,bytes,0};rf_glare_definition v={0};
    char t[256];uint32_t mask=0,bit,i,value,digits,row=0;int status,q,inside=0,found=0;float *number;
    if(!text || (ordinal==UINT32_MAX && (!name || !*name)) || !result)return RF_RANGE;
    while((status=token(&l,t,&q))==RF_OK) {
        if(q)continue;
        if(!inside){if(same(t,"#Glares"))inside=1;continue;}
        if(t[0]=='#')break;
        if(same(t,"$Name:")) {
            if(found)break;if(token(&l,t,&q) || !q)return RF_FORMAT;
            found=ordinal==UINT32_MAX?!strcmp(t,name):row++==ordinal;if(found){if(strlen(t)>=64)return RF_RANGE;strcpy(v.name,t);}continue;
        }
        if(!found)continue;bit=0;number=NULL;
        if(same(t,"$Light") && metadata_tag(&l,"Color:")) {
            bit=1;if(token(&l,t,&q) || q || strcmp(t,"{"))return RF_FORMAT;
            for(i=0;i<3;++i) {
                while(l.at<l.size && l.text[l.at]<=32)++l.at;value=digits=0;
                while(l.at<l.size && l.text[l.at]>='0' && l.text[l.at]<='9') {
                    value=value*10+l.text[l.at++]-'0';if(value>255)return RF_FORMAT;++digits;
                }
                if(!digits)return RF_FORMAT;v.color[i]=value;
                while(l.at<l.size && l.text[l.at]<=32)++l.at;
                if(l.at==l.size || l.text[l.at++]!=(i==2?'}':','))return RF_FORMAT;
            }
        } else if(same(t,"$Corona") && metadata_tag(&l,"Bitmap:")) {
            bit=2;v.fields|=1;if(metadata_string(&l,v.corona,64))return RF_FORMAT;
        } else if(same(t,"$Volumetric")) {
            if(metadata_tag(&l,"Bitmap:")){bit=4;v.fields|=2;if(metadata_string(&l,v.volumetric,64))return RF_FORMAT;}
            else if(metadata_tag(&l,"Height:")){bit=256;number=&v.height;}
            else if(metadata_tag(&l,"Length:")){bit=512;number=&v.length;}
        } else if(same(t,"$Reflection") && metadata_tag(&l,"Bitmap:")) {
            bit=8;v.fields|=4;if(metadata_string(&l,v.reflection,64))return RF_FORMAT;
        } else if(same(t,"$Cone") && metadata_tag(&l,"Angle:")){bit=16;number=&v.cone_degrees;}
        else if(same(t,"$Intensity:")){bit=32;number=&v.intensity;}
        else if(same(t,"$Radius")) {
            if(metadata_tag(&l,"Distance Factor:")){bit=64;number=&v.radius_distance;}
            else if(metadata_tag(&l,"Scale Factor:")){bit=128;number=&v.radius_scale;}
        } else if(same(t,"$Diminish") && metadata_tag(&l,"Distance:")){bit=1024;number=&v.diminish;}
        if(bit && (mask&bit))return RF_FORMAT;mask|=bit;
        if(number && sphere_number(&l,number))return RF_FORMAT;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if(!(mask&1))return RF_FORMAT;
    if((v.fields&1) && (mask&1264)!=1264)return RF_FORMAT;
    if((v.fields&2) && (mask&768)!=768)return RF_FORMAT;
    *result=v;return RF_OK;
}
int rf_glare_definition_read(const void *text,uint32_t bytes,const char *name,rf_glare_definition *result)
{return glare_definition_read_selection(text,bytes,name,UINT32_MAX,result);}

int rf_clutter_definition_read(const void *text,uint32_t bytes,const char *name,rf_clutter_definition *result)
{
    lexer l={(const unsigned char *)text,bytes,0};rf_clutter_definition v={0};
    char t[256],*destination;const char *extension;uint32_t mask=0,bit,used;
    int status,quoted,found=0;
    if(!text || !name || !*name || !result)return RF_RANGE;
    v.emitter_lifetime=v.radius=-1;v.screen_width=v.screen_height=64;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Class") && metadata_tag(&l,"Name:")) {
            if(found)break;
            if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
            found=same(t,name);if(found){if(strlen(t)>=64)return RF_RANGE;strcpy(v.name,t);}continue;
        }
        if(!found)continue;if(same(t,"$Skin:"))break;
        destination=NULL;bit=0;
        if(same(t,"$V3D") && metadata_tag(&l,"Filename:")){destination=v.model;bit=1;}
        else if(same(t,"$Material:")){destination=v.material;bit=2;}
        else if(same(t,"$Corpse") && metadata_tag(&l,"Class Name:")){destination=v.corpse;bit=16;}
        else if(same(t,"$Sound:")){destination=v.sound;bit=32;}
        else if(same(t,"$Explode") && metadata_tag(&l,"Anim:")){destination=v.explosion;bit=64;}
        else if(same(t,"$Glare:")){destination=v.glare;bit=128;}
        else if(same(t,"$Rod") && metadata_tag(&l,"Glare:")){destination=v.rod;bit=256;}
        else if(same(t,"$Emitter:")) {
            if(v.emitter_count==16)return RF_RANGE;
            if(metadata_string(&l,v.emitters[v.emitter_count++],64))return RF_FORMAT;continue;
        } else if(same(t,"$Life:")) {
            bit=4;if(sphere_number(&l,&v.life))return RF_FORMAT;
        } else if(same(t,"$Flags:")) {
            bit=8;status=rf_clutter_flags_read(l.text+l.at,l.size-l.at,&v.flags,&used);
            if(status)return status;l.at+=used;
        } else if(same(t,"$Emitter") && metadata_tag(&l,"Life:")) {
            bit=512;if(sphere_number(&l,&v.emitter_lifetime))return RF_FORMAT;
        } else if(same(t,"$Radius:")) {
            bit=1024;if(sphere_number(&l,&v.radius))return RF_FORMAT;
        } else if(same(t,"$Screen")) {
            if(metadata_tag(&l,"Width:")){bit=2048;if(metadata_integer(&l,&v.screen_width))return RF_FORMAT;}
            else if(metadata_tag(&l,"Height:")){bit=4096;if(metadata_integer(&l,&v.screen_height))return RF_FORMAT;}
        }
        if(bit && (mask&bit))return RF_FORMAT;mask|=bit;
        if(destination && metadata_string(&l,destination,64))return RF_FORMAT;
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;if((mask&15)!=15)return RF_FORMAT;
    extension=strrchr(v.model,'.');v.model_kind=extension && same(extension,".vfx")?3:1;
    v.resource_fields=(mask>>5)&15;
    *result=v;return RF_OK;
}
int rf_clutter_definition_bind(const rf_clutter_definition *d,const rf_clutter_resource_names *names,
    int32_t *emitter_ids,uint32_t capacity,rf_clutter_class_binding *binding)
{
    rf_clutter_class_binding v={0,-1,-1,-1,-1,NULL};int32_t ids[16];uint32_t i;int status;
    if(!d || !names || !binding || d->emitter_count>16 || d->emitter_count>capacity ||
       (d->emitter_count && !emitter_ids) || (d->resource_fields&~15u) ||
       names->emitter_count>INT_MAX || names->glare_count>INT_MAX ||
       (names->emitter_count && !names->emitters) || (names->glare_count && !names->glares))return RF_RANGE;
    if(!memchr(d->material,0,64))return RF_FORMAT;
    for(i=0;i<d->emitter_count;++i)if(!memchr(d->emitters[i],0,64))return RF_FORMAT;
    for(i=0;i<4;++i)if(d->resource_fields&(1u<<i)) {
        const char *field=i==0?d->sound:i==1?d->explosion:i==2?d->glare:d->rod;
        if(!memchr(field,0,64))return RF_FORMAT;
    }
    if((d->resource_fields&RF_CLUTTER_HAS_SOUND) && !names->sounds)return RF_RANGE;
    if((d->resource_fields&RF_CLUTTER_HAS_EXPLOSION) && !names->vclips)return RF_RANGE;
    for(i=0;i<d->emitter_count;++i)ids[i]=rf_emitter_name_lookup(names->emitters,names->emitter_count,d->emitters[i]);
    v.material=rf_clutter_material_index(d->material);
    if(d->resource_fields&RF_CLUTTER_HAS_SOUND){status=rf_foley_find(names->sounds,d->sound,&v.sound);if(status)return status;}
    if(d->resource_fields&RF_CLUTTER_HAS_EXPLOSION)v.explosion=rf_vclip_name_lookup(names->vclips,d->explosion);
    if(d->resource_fields&RF_CLUTTER_HAS_GLARE)v.glare=rf_glare_name_lookup(names->glares,names->glare_count,d->glare);
    if(d->resource_fields&RF_CLUTTER_HAS_ROD)v.rod=rf_glare_name_lookup(names->glares,names->glare_count,d->rod);
    if(d->emitter_count){memcpy(emitter_ids,ids,d->emitter_count*4);v.emitters=emitter_ids;}
    *binding=v;return RF_OK;
}
static int clutter_catalog_scan(const void *text,uint32_t bytes,uint32_t kind,
    const char **names,uint32_t capacity,char **storage,uint32_t *remaining,
    uint32_t *count,uint32_t *string_bytes)
{
    lexer l={text,bytes,0};char t[256];uint32_t n=0,strings=0,length;int status,quoted,inside=0;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(!inside) {
            if((kind==0 && same(t,"#particle") && metadata_tag(&l,"emitter types")) ||
               (kind==1 && same(t,"#Glares")) || (kind==2 && same(t,"#Vclips")))inside=1;
            continue;
        }
        if(same(t,"#End")){*count=n;*string_bytes=strings;return RF_OK;}
        if(!same(t,"$Name:"))continue;
        if(token(&l,t,&quoted) || !quoted)return RF_FORMAT;
        length=(uint32_t)strlen(t)+1;if(length>64 || n==64)return RF_RANGE;
        if(names) {
            if(n>=capacity || length>*remaining)return RF_RANGE;
            names[n]=*storage;memcpy(*storage,t,length);*storage+=length;*remaining-=length;
        }
        ++n;strings+=length;
    }
    if(status!=RF_NOT_FOUND)return status;
    return inside?RF_FORMAT:RF_NOT_FOUND;
}
void rf_glare_classes_close(rf_glare_classes *owner)
{if(!owner)return;free(owner->definitions);memset(owner,0,sizeof(*owner));}
int rf_glare_classes_open(rf_vpp *tables,uint32_t budget,rf_glare_classes *owner)
{
    rf_glare_classes next={0};rf_vpp_entry entry;void *text;uint32_t i,strings;uint64_t bytes;int status;
    if(!tables || !owner || owner->definitions || owner->items || owner->count || owner->allocated_bytes || owner->peak_bytes)return RF_RANGE;
    status=rf_vpp_find(tables,"effects.tbl",&entry);if(status)return status;
    if(!entry.size || (uint64_t)sizeof(next)+entry.size>budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto done;
    status=clutter_catalog_scan(text,entry.size,1,NULL,0,NULL,NULL,&next.count,&strings);if(status)goto done;
    bytes=sizeof(next)+(uint64_t)next.count*(sizeof(*next.definitions)+sizeof(*next.items));
    if(bytes+entry.size>budget || bytes>SIZE_MAX){status=RF_RANGE;goto done;}
    if(next.count) {
        next.definitions=malloc((size_t)(bytes-sizeof(next)));if(!next.definitions){status=RF_IO;goto done;}
        next.items=(rf_glare_class *)(next.definitions+next.count);
        for(i=0;i<next.count;++i) {
            status=glare_definition_read_selection(text,entry.size,NULL,i,next.definitions+i);if(status)goto done;
            next.items[i].size_first=next.definitions[i].height;next.items[i].size_second=next.definitions[i].length;
            next.items[i].definition=next.definitions+i;
        }
    }
    next.allocated_bytes=(uint32_t)bytes;next.peak_bytes=(uint32_t)(bytes+entry.size);
 done:
    free(text);if(status){rf_glare_classes_close(&next);return status;}*owner=next;return RF_OK;
}

int rf_clutter_catalogs_open(rf_vpp *tables,const rf_foley_owner *sounds,uint32_t budget,rf_clutter_catalogs *owner)
{
    static const char *const files[]={"emitters.tbl","effects.tbl","vclip.tbl"};
    rf_clutter_catalogs v={0};rf_vpp_entry entries[3];void *scratch=NULL;const char **pointers;
    char *strings;uint32_t counts[3],sizes[3],i,scratch_bytes=0,string_bytes=0,remaining,count,size;
    uint64_t bytes;int status;
    if(!tables || !owner || owner->storage || owner->names.emitters || owner->names.emitter_count ||
       owner->names.glares || owner->names.glare_count || owner->names.vclips || owner->names.sounds ||
       owner->allocated_bytes || owner->peak_bytes)return RF_RANGE;
    for(i=0;i<3;++i){status=rf_vpp_find(tables,files[i],entries+i);if(status)return status;
        if(entries[i].size>scratch_bytes)scratch_bytes=entries[i].size;}
    if(!scratch_bytes || (uint64_t)sizeof(v)+scratch_bytes>budget)return RF_RANGE;
    scratch=malloc(scratch_bytes);if(!scratch)return RF_IO;
    for(i=0;i<3;++i) {
        status=rf_vpp_read(tables,entries+i,0,scratch,entries[i].size);if(status)goto done;
        status=clutter_catalog_scan(scratch,entries[i].size,i,NULL,0,NULL,NULL,counts+i,sizes+i);if(status)goto done;
        string_bytes+=sizes[i];
    }
    bytes=(uint64_t)sizeof(v)+(counts[0]+counts[1]+64)*sizeof(*pointers)+string_bytes;
    if(bytes+scratch_bytes>budget || bytes+scratch_bytes>UINT32_MAX){status=RF_RANGE;goto done;}
    v.storage=malloc((size_t)bytes-sizeof(v));if(!v.storage){status=RF_IO;goto done;}
    v.allocated_bytes=(uint32_t)bytes;v.peak_bytes=(uint32_t)bytes+scratch_bytes;
    memset(v.storage,0,(size_t)bytes-sizeof(v));pointers=v.storage;
    v.names.emitters=counts[0]?pointers:NULL;v.names.emitter_count=counts[0];
    v.names.glares=counts[1]?pointers+counts[0]:NULL;v.names.glare_count=counts[1];
    v.names.vclips=pointers+counts[0]+counts[1];v.names.sounds=sounds;
    strings=(char *)(pointers+counts[0]+counts[1]+64);remaining=string_bytes;
    for(i=0;i<3;++i) {
        status=rf_vpp_read(tables,entries+i,0,scratch,entries[i].size);if(status)goto done;
        status=clutter_catalog_scan(scratch,entries[i].size,i,pointers,counts[i],&strings,&remaining,&count,&size);
        if(status)goto done;
        if(count!=counts[i] || size!=sizes[i]){status=RF_FORMAT;goto done;}pointers+=counts[i];
    }
    *owner=v;v.storage=NULL;status=RF_OK;
done:
    free(v.storage);free(scratch);return status;
}
void rf_clutter_catalogs_close(rf_clutter_catalogs *owner)
{if(owner){free(owner->storage);memset(owner,0,sizeof(*owner));}}
typedef struct clutter_archive_source {
    const unsigned char *text;uint32_t (*spans)[2];const rf_clutter_resource_names *resources;
    rf_clutter_definition definition;rf_clutter_class_binding binding;int32_t ids[16];
} clutter_archive_source;
static int clutter_archive_spans(clutter_archive_source *source,uint32_t bytes,uint32_t *count)
{
    lexer l={source->text,bytes,0};char t[256];uint32_t n=0,boundary;int status,quoted,inside=0;
    for(;;) {
        boundary=l.at;status=token(&l,t,&quoted);if(status)return status==RF_NOT_FOUND?RF_FORMAT:status;
        if(quoted)continue;
        if(!inside){if(same(t,"#Clutter"))inside=1;continue;}
        if(same(t,"#End")){if(n)source->spans[n-1][1]=boundary-source->spans[n-1][0];*count=n;return RF_OK;}
        if(!same(t,"$Class") || !metadata_tag(&l,"Name:"))continue;
        if(token(&l,t,&quoted) || !quoted || !*t)return RF_FORMAT;
        if(n==450 || strlen(t)>=64)return RF_RANGE;
        if(n)source->spans[n-1][1]=boundary-source->spans[n-1][0];
        source->spans[n][0]=boundary;source->spans[n][1]=0;++n;
    }
}
static int clutter_archive_fetch(void *context,uint32_t index,
    const rf_clutter_definition **definition,const rf_clutter_class_binding **binding)
{
    clutter_archive_source *source=context;uint32_t offset=source->spans[index][0],bytes=source->spans[index][1];
    lexer l={source->text+offset,bytes,0};char name[64];int status;
    if(!metadata_tag(&l,"$Class Name:") || metadata_string(&l,name,sizeof(name)))return RF_FORMAT;
    status=rf_clutter_definition_read(source->text+offset,bytes,name,&source->definition);if(status)return status;
    status=rf_clutter_definition_bind(&source->definition,source->resources,source->ids,16,&source->binding);if(status)return status;
    *definition=&source->definition;*binding=&source->binding;return RF_OK;
}
int rf_clutter_classes_load(rf_vpp *tables,const rf_clutter_resource_names *resources,
    uint32_t budget,rf_clutter_classes *owner,uint32_t *peak_bytes)
{
    clutter_archive_source *source;rf_vpp_entry entry;rf_clutter_classes value={0};
    uint64_t scratch;uint32_t count;int status;
    if(!tables || !resources || !owner || !peak_bytes || owner->storage || owner->items || owner->count || owner->allocated_bytes)return RF_RANGE;
    status=rf_vpp_find(tables,"clutter.tbl",&entry);if(status)return status;
    scratch=(uint64_t)sizeof(*source)+450*8+entry.size;
    if(scratch+sizeof(value)>budget || scratch>UINT32_MAX)return RF_RANGE;
    source=malloc((size_t)scratch);if(!source)return RF_IO;
    source->spans=(uint32_t (*)[2])(source+1);source->text=(const unsigned char *)(source->spans+450);source->resources=resources;
    status=rf_vpp_read(tables,&entry,0,(void *)source->text,entry.size);if(status)goto done;
    status=clutter_archive_spans(source,entry.size,&count);if(status)goto done;
    status=rf_clutter_classes_open_source(clutter_archive_fetch,source,count,budget-(uint32_t)scratch,&value);if(status)goto done;
    *owner=value;*peak_bytes=value.allocated_bytes+(uint32_t)scratch;
done:
    free(source);return status;
}

static int named_effect_block(const void *text,uint32_t bytes,const char *name,
    uint32_t *start,uint32_t *length,char authored_name[64])
{
    lexer l;char t[256];uint32_t body=0;int selected=0,status,quoted;
    if(!text || !bytes || !name || !*name || !start || !length || !authored_name)return RF_RANGE;
    l.text=text;l.size=bytes;l.at=0;
    for(;;) {
        uint32_t boundary=l.at;
        status=token(&l,t,&quoted);
        if(status==RF_NOT_FOUND || (!status && !quoted && (same(t,"$Name:") || same(t,"#End")))) {
            if(selected){*start=body;*length=boundary-body;return RF_OK;}
            if(status==RF_NOT_FOUND || same(t,"#End"))return RF_NOT_FOUND;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            selected=same(t,name);body=l.at;
            if(selected){if(strlen(t)>=64)return RF_RANGE;strcpy(authored_name,t);}
        } else if(status)return status;
    }
}
int rf_entity_corpse_config_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_corpse_config *result)
{
    rf_entity_corpse_config value={0};uint32_t start,length,seen=0;
    char authored[64],t[256];lexer l;int status,quoted;
    if(!result)return RF_RANGE;
    status=named_effect_block(text,bytes,name,&start,&length,authored);if(status)return status;
    l=(lexer){(const unsigned char *)text+start,length,0};value.emitter_lifetime=-1.0f;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Body") && metadata_tag(&l,"Temperature ( F ) :")) {
            if((seen&8) || sphere_number(&l,&value.body_temperature))return RF_FORMAT;seen|=8;continue;
        }
        if(!same(t,"$Corpse"))continue;
        if(metadata_tag(&l,"V3D Filename:")) {
            if(seen&7)return RF_FORMAT;
            if(metadata_string(&l,value.model,sizeof(value.model)))return RF_FORMAT;seen|=1;
        } else if(metadata_tag(&l,"Emitter:")) {
            if(seen&6)return RF_FORMAT;
            if(metadata_string(&l,value.emitter,sizeof(value.emitter)))return RF_FORMAT;seen|=2;
        } else if(metadata_tag(&l,"Emitter Lifetime:")) {
            if(!(seen&2) || (seen&4) || sphere_number(&l,&value.emitter_lifetime))return RF_FORMAT;seen|=4;
        } else return RF_FORMAT;
    }
    if(status!=RF_NOT_FOUND)return status;*result=value;return RF_OK;
}

int rf_emitter_definition_read(const void *text,uint32_t bytes,const char *name,
    rf_particle_definition *result)
{
    uint32_t start,length;char authored[64];int status;
    if(!result)return RF_RANGE;
    status=named_effect_block(text,bytes,name,&start,&length,authored);if(status)return status;
    return rf_particle_definition_read((const unsigned char *)text+start,length,result);
}
int rf_emitter_definition_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,
    rf_particle_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"emitters.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>scratch_budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_emitter_definition_read(text,entry.size,name,result);
    free(text);return status;
}

/* Bounded particle metadata; runtime resources and direction normalization are
 * deliberately separate from authored storage. Fields follow 497590. */
int rf_particle_definition_read(const void *text,uint32_t bytes,rf_particle_definition *result)
{
    static const char *names[]={"pos","dir","dirrand","minvel","maxvel","spawnradius",
        "minspawndelay","maxspawndelay","emitterflags","initiallyon","alternatestates",
        "ontime","ontimevariance","offtime","offtimevariance","minlifesecs","maxlifesecs",
        "minpradius","maxpradius","growthrate","acceleration","gravityscale","bitmap",
        "particlecolor","particlecolordest","particleflags","bounciness","stickiness",
        "swirliness","damagefactor","agepcttofinishvbm"};
    rf_particle_definition v={0};const unsigned char *s=text;
    float *numbers[31]={v.position,v.direction,&v.direction_random,&v.min_velocity,&v.max_velocity,
        &v.spawn_radius,&v.min_spawn_delay,&v.max_spawn_delay,NULL,NULL,NULL,
        &v.cycle.on_time,&v.cycle.on_variance,&v.cycle.off_time,&v.cycle.off_variance,
        &v.min_life,&v.max_life,&v.min_radius,&v.max_radius,&v.growth,&v.acceleration,&v.gravity_scale,
        NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL,&v.age_to_finish_vbm};
    char emitter[256]={0},particle[256]={0};unsigned seen=0,present=0,initial=0,alternate=0;
    int packed[4]={0};uint32_t at=0;
    if(!text || !bytes || !result)return RF_RANGE;
    while(at<bytes) {
        char label[64],value[256],t[256];uint32_t n=0,k=0;unsigned field,i;int quote=0,q,status;
        lexer l;
        while(at<bytes && s[at]<=32) {if(!s[at])return RF_FORMAT;++at;}
        if(at==bytes)break;
        if(at+1<bytes && s[at]=='/' && s[at+1]=='/') {
            while(at<bytes && s[at]!='\n')++at;continue;
        }
        if(s[at++]!='$')return RF_FORMAT;
        while(at<bytes && s[at]!=':') {
            unsigned c=s[at++];if(!c || c=='\r' || c=='\n')return RF_FORMAT;
            if(c<=32 || c=='_')continue;if(c>='A' && c<='Z')c+=32;
            if(n>=sizeof(label)-1)return RF_RANGE;label[n++]=(char)c;
        }
        if(at==bytes)return RF_FORMAT;++at;label[n]=0;
        for(field=0;field<31 && strcmp(label,names[field]);++field){}
        if(field==31 || (seen&(1u<<field)))return RF_FORMAT;
        seen|=1u<<field;
        while(at<bytes && s[at]!='\r' && s[at]!='\n') {
            unsigned c=s[at++];if(!c)return RF_FORMAT;
            if(!quote && c=='/' && at<bytes && s[at]=='/') {
                while(at<bytes && s[at]!='\n')++at;break;
            }
            if(c=='"')quote=!quote;
            if(!quote && strchr("<>{},",c))c=' ';
            if(k==255)return RF_RANGE;value[k++]=(char)c;
        }
        if(quote)return RF_FORMAT;value[k]=0;l.text=(const unsigned char *)value;l.size=k;l.at=0;
        if(numbers[field]) {
            unsigned count=field<2?3:1;
            for(i=0;i<count;++i)if(sphere_number(&l,numbers[field]+i))return RF_FORMAT;
        } else if(field==8 || field==22 || field==25) {
            status=token(&l,t,&q);if(status || !q)return RF_FORMAT;
            if(field==22) {if(strlen(t)>=sizeof(v.bitmap))return RF_RANGE;strcpy(v.bitmap,t);}
            else strcpy(field==8?emitter:particle,t);
        } else if(field==9 || field==10) {
            unsigned b;status=token(&l,t,&q);if(status || q)return RF_FORMAT;
            if(same(t,"yes") || same(t,"true") || same(t,"1"))b=1;
            else if(same(t,"no") || same(t,"false") || same(t,"0"))b=0;
            else return RF_FORMAT;
            if(field==9)initial=b;else alternate=b;
        } else {
            unsigned count=field==23 || field==24?4:1;
            for(i=0;i<count;++i) {
                uint32_t mag=0,j=0,limit;int negative=0,integer;
                status=token(&l,t,&q);if(status || q)return RF_FORMAT;
                if(t[j]=='+' || t[j]=='-')negative=t[j++]=='-';
                if(!t[j])return RF_FORMAT;limit=negative?0x80000000u:0x7fffffffu;
                for(;t[j];++j) {
                    unsigned digit=(unsigned char)t[j]-'0';
                    if(digit>9 || mag>(limit-digit)/10)return RF_FORMAT;mag=mag*10+digit;
                }
                integer=negative?(mag==0x80000000u?(-2147483647-1):-(int)mag):(int)mag;
                if(count==4) {if(integer<0 || integer>255)return RF_FORMAT;
                    (field==23?v.color:v.color_destination)[i]=(uint8_t)integer;}
                else {packed[field-26]=integer;present|=1u<<(field-26);}
            }
        }
        if(token(&l,t,&q)!=RF_NOT_FOUND)return RF_FORMAT;
    }
    /* Required fields: all except spawn delays, cycle times, destination,
     * numeric nibble options and the optional animation completion fraction. */
    {
        const unsigned optional=(3u<<6)|(15u<<11)|(1u<<24)|(31u<<26);
        const unsigned required=0x7fffffffu & ~optional;
        if((seen&required)!=required)return RF_FORMAT;
    }
    if(((seen>>6)&3u)!=0 && ((seen>>6)&3u)!=3)return RF_FORMAT;
    if(alternate && (seen&(15u<<11))!=(15u<<11))return RF_FORMAT;
    if(!alternate && (seen&(15u<<11)))return RF_FORMAT;
    if(!(seen&(1u<<24)))memcpy(v.color_destination,v.color,4);
    v.has_age_to_finish_vbm=(seen>>30)&1u;
    rf_particle_flags_read(emitter,particle,&v.flags);
    rf_particle_flags_pack(&v.flags,present,packed);
    rf_particle_cycle_read(&v.flags,initial,alternate,&v.cycle,&v.cycle);
    *result=v;return RF_OK;
}

int rf_vclip_definition_read(const void *text,uint32_t bytes,const char *name,rf_vclip_definition *result)
{
    rf_vclip_definition v={0};uint32_t start,length,seen=0;lexer l;char t[256];int status,q;
    static const char *labels[]={"$flags:","$damage:","$vbmfilename:","$vbmglow:","$explosionname:","$vfxfilename:","$vfxradius:","$foleysound:","$particlecount:"};
    if(!result)return RF_RANGE;
    status=named_effect_block(text,bytes,name,&start,&length,v.name);if(status)return status;
    v.vfx_radius=20;l.text=(const unsigned char *)text+start;l.size=length;l.at=0;
    while((status=token(&l,t,&q))==RF_OK) {
        char label[64]={0};uint32_t n=0,field;
        if(q || t[0]!='$')return RF_FORMAT;
        for(;;) {
            unsigned i;
            for(i=0;t[i];++i) {unsigned c=(unsigned char)t[i];if(c=='_')continue;if(c>='A' && c<='Z')c+=32;
                if(n==63)return RF_RANGE;label[n++]=(char)c;}
            if(n && label[n-1]==':')break;
            if(token(&l,t,&q) || q)return RF_FORMAT;
        }
        for(field=0;field<9 && strcmp(label,labels[field]);++field){}
        if(field==9 || (seen&(1u<<field)))return RF_FORMAT;seen|=1u<<field;
        if(field==0) {
            static const char *flags[]={"liquid_surface","radius_in_multiples","no_z_check","code_explode"};
            if(token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
            for(;;) {
                unsigned bit;if(token(&l,t,&q))return RF_FORMAT;
                if(!q && !strcmp(t,")"))break;
                if(!q && !strcmp(t,","))continue;
                if(!q)return RF_FORMAT;
                for(bit=0;bit<4 && !same(t,flags[bit]);++bit){}
                if(bit==4)return RF_FORMAT;v.flags|=1u<<bit;
            }
        } else if(field==1 || field==6) {
            if(sphere_number(&l,field==1?&v.damage:&v.vfx_radius))return RF_FORMAT;
        } else if(field==3) {
            if(!(seen&(1u<<2)) || token(&l,t,&q) || q)return RF_FORMAT;
            if(same(t,"yes") || same(t,"true") || !strcmp(t,"1"))v.glow=1;
            else if(!same(t,"no") && !same(t,"false") && strcmp(t,"0"))return RF_FORMAT;
        } else if(field==8) {
            unsigned at=0,negative=0;uint32_t mag=0,limit;
            if(token(&l,t,&q) || q)return RF_FORMAT;
            if(t[at]=='+' || t[at]=='-')negative=t[at++]=='-';
            if(!t[at])return RF_FORMAT;limit=negative?0x80000000u:0x7fffffffu;
            for(;t[at];++at) {unsigned digit=(unsigned char)t[at]-'0';
                if(digit>9 || mag>(limit-digit)/10)return RF_FORMAT;mag=mag*10+digit;}
            v.particle_count=negative?(mag==0x80000000u?(-2147483647-1):-(int32_t)mag):(int32_t)mag;
            v.has_particle=1;
            status=rf_particle_definition_read(l.text+l.at,l.size-l.at,&v.particle);if(status)return status;
            l.at=l.size;
        } else {
            char *dest=field==2?v.vbm:field==4?v.explosion:field==5?v.vfx:v.foley;
            unsigned capacity=field==4?32:64;
            if(token(&l,t,&q) || !q)return RF_FORMAT;
            if(strlen(t)>=capacity)return RF_RANGE;strcpy(dest,t);if(field==7)v.has_foley=1;
        }
    }
    if(status!=RF_NOT_FOUND)return status;
    *result=v;return RF_OK;
}
int rf_vclip_definition_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_vclip_definition *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"vclip.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>scratch_budget)return RF_RANGE;
    text=rf_table_text_acquire(tables,&entry,&status);if(!text)return RF_RANGE;
    if(!status)status=rf_vclip_definition_read(text,entry.size,name,result);
    rf_table_text_release(text);return status;
}

static int effect_label(lexer *l,const char *label,int required)
{
    lexer saved=*l;char t[256];int q,status=token(l,t,&q);
    if(!status && !q) {
        char *colon=strchr(t,':');
        if(colon){l->at-=(uint32_t)strlen(colon+1);colon[1]=0;}
    }
    if(!status && !q && same(t,label))return 1;
    *l=saved;
    if(status && status!=RF_NOT_FOUND)return status;
    return required?RF_FORMAT:0;
}
static int effect_string(lexer *l,char *out,unsigned capacity)
{
    char t[256];int q,status=token(l,t,&q);
    if(status || !q)return RF_FORMAT;if(strlen(t)>=capacity)return RF_RANGE;
    strcpy(out,t);return RF_OK;
}
static int effect_optional_float(lexer *l,const char *label,float fallback,float *out)
{
    int status=effect_label(l,label,0);if(status<0)return status;
    if(status)return sphere_number(l,out);*out=fallback;return RF_OK;
}
int rf_explosion_recipe_read(const void *text,uint32_t bytes,const char *name,rf_explosion_recipe *result)
{
    rf_explosion_recipe v={0};uint32_t start,length;char authored[64],t[256];lexer l;int q,status;
    if(!result)return RF_RANGE;
    status=named_effect_block(text,bytes,name,&start,&length,authored);if(status)return status;
    if(strlen(authored)>=sizeof(v.name))return RF_RANGE;strcpy(v.name,authored);
    l.text=(const unsigned char *)text+start;l.size=length;l.at=0;
    if(effect_label(&l,"$Flags:",1)!=1 || token(&l,t,&q) || q || strcmp(t,"("))return RF_FORMAT;
    for(;;) {
        if(token(&l,t,&q))return RF_FORMAT;
        if(!q && !strcmp(t,")"))break;
        if(!q || !same(t,"no_trails"))return RF_FORMAT;v.flags|=1;
    }
    if(effect_label(&l,"$Explosion_Play_Time:",1)!=1 || sphere_number(&l,&v.play_time))return RF_FORMAT;
    while((status=effect_label(&l,"+Central_Emitter:",0))==1) {
        rf_explosion_central *c;
        if(v.central_count==6)return RF_RANGE;c=v.central+v.central_count;
        status=effect_string(&l,c->emitter,sizeof(c->emitter));if(status)return status;
        if(effect_label(&l,"+process_per_frame:",1)!=1 || token(&l,t,&q) || q)return RF_FORMAT;
        if(same(t,"yes") || same(t,"true") || !strcmp(t,"1"))c->process_per_frame=1;
        else if(!same(t,"no") && !same(t,"false") && strcmp(t,"0"))return RF_FORMAT;
        status=effect_optional_float(&l,"+min_size_before_use:",0,&c->min_size);if(status)return status;
        status=effect_optional_float(&l,"+play_time_factor:",FLT_MAX,&c->play_factor);if(status)return status;
        status=effect_optional_float(&l,"+rand_pos_factor:",0,&v.central_random);if(status)return status;
        ++v.central_count;
    }
    if(status<0)return status;
    status=effect_label(&l,"$Sparks_Emitter:",0);if(status<0)return status;
    if(status) {
        uint32_t mag=0,limit;unsigned at=0,negative=0;v.present|=1;
        status=effect_string(&l,v.sparks,sizeof(v.sparks));if(status)return status;
        if(effect_label(&l,"+number:",1)!=1 || token(&l,t,&q) || q)return RF_FORMAT;
        if(t[at]=='+' || t[at]=='-')negative=t[at++]=='-';
        if(!t[at])return RF_FORMAT;limit=negative?0x80000000u:0x7fffffffu;
        for(;t[at];++at) {unsigned digit=(unsigned char)t[at]-'0';if(digit>9 || mag>(limit-digit)/10)return RF_FORMAT;mag=mag*10+digit;}
        v.sparks_count=negative?(mag==0x80000000u?(-2147483647-1):-(int32_t)mag):(int32_t)mag;
    }
    status=effect_label(&l,"$Trail_Head_Emitter:",0);if(status<0)return status;
    if(status) {
        v.present|=2;status=effect_string(&l,v.head,sizeof(v.head));if(status)return status;
        if(effect_label(&l,"+time_to_emit_head_parts:",1)!=1 || sphere_number(&l,&v.head_time))return RF_FORMAT;
        status=effect_optional_float(&l,"+rand_pos_factor:",0,&v.head_random);if(status)return status;
    }
    status=effect_label(&l,"$Trail_Tail_Emitter:",0);if(status<0)return status;
    if(status) {v.present|=4;status=effect_string(&l,v.tail,sizeof(v.tail));if(status)return status;}
    if(token(&l,t,&q)!=RF_NOT_FOUND)return RF_FORMAT;
    *result=v;return RF_OK;
}
int rf_explosion_recipe_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_explosion_recipe *result)
{
    rf_vpp_entry entry;void *text;int status;
    if(!tables || !name || !*name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"explosion.tbl",&entry);if(status)return status;
    if(!entry.size || entry.size>scratch_budget)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_RANGE;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=rf_explosion_recipe_read(text,entry.size,name,result);
    free(text);return status;
}

int rf_explosion_definition_resolve(const rf_explosion_recipe *recipe,const void *emitters,
    uint32_t bytes,rf_explosion_definition *result)
{
    rf_explosion_definition v={0};uint32_t slot;int status;
    if(!recipe || !emitters || !bytes || !result || recipe->central_count>6 || (recipe->present&~7u))return RF_RANGE;
    v.recipe=*recipe;v.resident_bytes=v.peak_bytes=sizeof(v);
    for(slot=0;slot<9;++slot) {
        const char *name;
        if(slot<6) {if(slot>=recipe->central_count)continue;name=recipe->central[slot].emitter;}
        else {if(!(recipe->present&(1u<<(slot-6))))continue;name=slot==6?recipe->sparks:slot==7?recipe->head:recipe->tail;}
        if(!memchr(name,0,64))return RF_RANGE;
        status=*name?rf_emitter_definition_read(emitters,bytes,name,v.emitters+slot):RF_NOT_FOUND;
        if(status==RF_NOT_FOUND && slot>=6)continue;if(status)return status;
        status=rf_particle_definition_prepare(v.emitters+slot,v.emitters+slot);if(status)return status;
        v.resolved|=1u<<slot;
    }
    *result=v;return RF_OK;
}
int rf_explosion_definition_load(rf_vpp *tables,const char *name,uint32_t budget,rf_explosion_definition *result)
{
    rf_vpp_entry recipes,emitters;rf_explosion_definition v={0};rf_explosion_recipe recipe={0};
    uint32_t scratch_size;void *scratch;int status;
    if(!tables || !name || !*name || !result || budget<sizeof(v))return RF_RANGE;
    status=rf_vpp_find(tables,"explosion.tbl",&recipes);if(status)return status;
    status=rf_vpp_find(tables,"emitters.tbl",&emitters);if(status)return status;
    scratch_size=recipes.size>emitters.size?recipes.size:emitters.size;
    if(!recipes.size || !emitters.size || scratch_size>budget-sizeof(v))return RF_RANGE;
    scratch=malloc(scratch_size);if(!scratch)return RF_RANGE;
    status=rf_vpp_read(tables,&recipes,0,scratch,recipes.size);
    if(!status)status=rf_explosion_recipe_read(scratch,recipes.size,name,&recipe);
    if(!status)status=rf_vpp_read(tables,&emitters,0,scratch,emitters.size);
    if(!status)status=rf_explosion_definition_resolve(&recipe,scratch,emitters.size,&v);
    free(scratch);if(status)return status;
    v.peak_bytes=v.resident_bytes+scratch_size;*result=v;return RF_OK;
}

void rf_entity_seeds_close(rf_entity_seeds *seeds)
{
    if(!seeds)return;
    rf_level_owned_entities_close(&seeds->records);
    free(seeds->items);free(seeds->classes);memset(seeds,0,sizeof(*seeds));
}
int rf_entity_class_death_bones(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    uint32_t cls,int32_t out[3])
{
    const rf_entity_seed_class *definition;uint32_t index;
    if(!seeds || !out || !seeds->classes || cls>=seeds->class_count)return RF_RANGE;
    definition=seeds->classes+cls;
    if(definition->model_kind!=2 || !(definition->physics.flags&0x20000u)) {
        out[0]=out[1]=out[2]=-1;return RF_OK;
    }
    if(!skeletons || !skeletons->class_indices || !skeletons->items || cls>=skeletons->class_count)return RF_RANGE;
    index=skeletons->class_indices[cls];if(index>=skeletons->count)return RF_RANGE;
    return rf_model_death_bones(skeletons->items[index].bones,skeletons->items[index].count,out);
}
int rf_entity_model_kind(const char *model,uint32_t *kind)
{
    const char *extension=NULL;uint32_t i;
    if(!model || !kind)return RF_RANGE;
    for(i=0;i<64 && model[i];++i)if(model[i]=='.')extension=model+i;
    if(i==64)return RF_RANGE;
    *kind=extension && same(extension,".vfx")?3u:extension && same(extension,".vcm")?2u:1u;
    return RF_OK;
}
void rf_entity_skeletons_close(rf_entity_skeletons *s)
{
    uint32_t i;if(!s)return;
    for(i=0;i<s->count;++i)free(s->items[i].bones);
    free(s->items);free(s->class_indices);memset(s,0,sizeof(*s));
}
int rf_entity_skeletons_open(const rf_entity_seeds *seeds,rf_vpp *meshes,uint32_t budget,rf_entity_skeletons *result)
{
    rf_entity_skeletons v={0};rf_model_file *model=NULL;void *payload=NULL;
    uint64_t bytes,peak;uint32_t i,j,k,total;int status=RF_OK;char compiled[64];
    if(!seeds || !meshes || !result || result->items || result->class_indices || result->count ||
       result->class_count || result->resident_bytes || result->peak_bytes ||
       (seeds->class_count && !seeds->classes))return RF_RANGE;
    v.class_count=seeds->class_count;
    bytes=sizeof(v)+(uint64_t)v.class_count*(sizeof(*v.items)+sizeof(*v.class_indices));
    if(bytes>budget)return RF_RANGE;
    v.resident_bytes=v.peak_bytes=(uint32_t)bytes;
    if(v.class_count) {
        v.items=calloc(v.class_count,sizeof(*v.items));v.class_indices=malloc(v.class_count*sizeof(*v.class_indices));
        if(!v.items || !v.class_indices){status=RF_RANGE;goto done;}
    }
    for(i=0;i<v.class_count;++i) {
        const rf_model_section *section=NULL;rf_entity_skeleton *item;
        v.class_indices[i]=UINT32_MAX;
        if(seeds->classes[i].model_kind!=2)continue;
        status=rf_entity_skeletal_filename(seeds->classes[i].model,compiled);if(status)goto done;
        for(j=0;j<v.count;++j)if(same(v.items[j].model,compiled))break;
        v.class_indices[i]=j;if(j<v.count)continue;
        if(bytes+sizeof(*model)>budget){status=RF_RANGE;goto done;}
        model=malloc(sizeof(*model));if(!model){status=RF_RANGE;goto done;}
        status=rf_model_file_open(model,meshes,compiled);if(status)goto done;
        for(k=0;k<model->section_count;++k)if(model->sections[k].type==0x424f4e45) {
            if(section){status=RF_FORMAT;goto done;}section=model->sections+k;
        }
        if(!section || section->size<4 || (section->size-4)%56){status=RF_FORMAT;goto done;}
        total=(section->size-4)/56;if(!total || total>256){status=RF_RANGE;goto done;}
        peak=bytes+(uint64_t)total*sizeof(rf_model_bone)+sizeof(*model)+section->size;
        if(peak>budget){status=RF_RANGE;goto done;}
        if(peak>v.peak_bytes)v.peak_bytes=(uint32_t)peak;
        item=v.items+v.count++;memcpy(item->model,compiled,strlen(compiled)+1);
        item->bones=calloc(total,sizeof(*item->bones));payload=malloc(section->size);
        if(!item->bones || !payload){status=RF_RANGE;goto done;}
        status=rf_vpp_read(meshes,&model->entry,section->offset,payload,section->size);
        if(!status)status=rf_model_decode_bones(payload,section->size,item->bones,total,&item->count);
        if(status)goto done;
        bytes+=(uint64_t)total*sizeof(*item->bones);v.resident_bytes=(uint32_t)bytes;
        free(payload);payload=NULL;free(model);model=NULL;
    }
    *result=v;return RF_OK;
done:
    free(payload);free(model);rf_entity_skeletons_close(&v);return status;
}
void rf_entity_playback_resources_close(rf_entity_playback_resources *r)
{
    if(!r)return;free(r->models);free(r->resources);free(r->cache_ids);memset(r,0,sizeof(*r));
}
int rf_entity_playback_resources_open(const rf_entity_motion_catalog *catalog,uint32_t budget,rf_entity_playback_resources *result)
{
    rf_entity_playback_resources v={0};rf_motion_cache_record *cache=NULL;
    uint64_t total=0,bytes,peak;uint32_t i,j,at=0,capacity;int status=RF_RANGE;
    if(!catalog || !result || result->models || result->resources || result->cache_ids || result->model_count ||
       result->resource_count || result->cache_count || result->resident_bytes || result->peak_bytes ||
       (catalog->model_count && !catalog->models))return RF_RANGE;
    for(i=0;i<catalog->model_count;++i) {
        if(catalog->models[i].count && !catalog->models[i].items)return RF_RANGE;
        total+=catalog->models[i].count;
    }
    if(total>UINT32_MAX)return RF_RANGE;capacity=total>800?800:(uint32_t)total;
    bytes=sizeof(v)+(uint64_t)catalog->model_count*sizeof(*v.models)+total*(sizeof(*v.resources)+sizeof(*v.cache_ids));
    peak=bytes+(uint64_t)capacity*sizeof(*cache);if(peak>budget)return RF_RANGE;
    v.model_count=catalog->model_count;v.resource_count=(uint32_t)total;v.resident_bytes=(uint32_t)bytes;v.peak_bytes=(uint32_t)peak;
    if(v.model_count)v.models=calloc(v.model_count,sizeof(*v.models));
    if(total){v.resources=calloc((size_t)total,sizeof(*v.resources));v.cache_ids=calloc((size_t)total,sizeof(*v.cache_ids));cache=calloc(capacity,sizeof(*cache));}
    if((v.model_count && !v.models) || (total && (!v.resources || !v.cache_ids || !cache)))goto done;
    for(i=0;i<v.model_count;++i) {
        rf_entity_playback_model *m=v.models+i;m->count=catalog->models[i].count;
        if(m->count){m->resources=v.resources+at;m->cache_ids=v.cache_ids+at;}
        for(j=0;j<m->count;++j,++at) {
            const rf_entity_model_motion *source=catalog->models[i].items+j;uint32_t id;
            status=rf_motion_cache_acquire(cache,capacity,source->identity,&id);if(status)goto done;
            v.cache_ids[at]=id;if(id>=v.cache_count)v.cache_count=id+1;
            v.resources[at].comparison=source->comparison;v.resources[at].looping=source->looping;
            memcpy(v.resources[at].markers,source->markers,sizeof(source->markers));
        }
    }
    free(cache);*result=v;return RF_OK;
done:
    free(cache);rf_entity_playback_resources_close(&v);return status;
}
int rf_entity_playback_cache_references(const rf_entity_playback_resources *r,uint32_t cache_id,uint32_t *references)
{
    uint64_t total=0;uint32_t i;
    if(!r || !references || cache_id>=r->cache_count || (r->resource_count && (!r->resources || !r->cache_ids)))return RF_RANGE;
    for(i=0;i<r->resource_count;++i)if(r->cache_ids[i]==cache_id) {
        if(r->resources[i].references<0)return RF_RANGE;
        total+=(uint32_t)r->resources[i].references;if(total>UINT32_MAX)return RF_RANGE;
    }
    *references=(uint32_t)total;return RF_OK;
}
void rf_entity_appearances_close(rf_entity_appearances *a)
{
    uint32_t i;if(!a)return;if(a->items)for(i=0;i<a->count;++i)free(a->items[i].textures);
    free(a->items);free(a->actor_indices);memset(a,0,sizeof(*a));
}
int rf_entity_appearances_open(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    rf_vpp *tables,uint32_t budget,rf_entity_appearances *result)
{
    rf_entity_appearances v={0};rf_vpp_entry entry;void *text=NULL;uint64_t bytes;
    uint32_t i,j,k;int status;rf_entity_assets selected;char model[64];
    if(!seeds || !skeletons || !tables || !result || result->items || result->actor_indices || result->count ||
       result->actor_count || result->resident_bytes || result->peak_bytes || seeds->class_count!=skeletons->class_count ||
       (seeds->records.count && (!seeds->items || !seeds->records.items)) || (skeletons->class_count && !skeletons->class_indices))return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    v.actor_count=seeds->records.count;
    bytes=sizeof(v)+(uint64_t)v.actor_count*(sizeof(*v.items)+sizeof(*v.actor_indices));
    if(bytes+entry.size>budget)return RF_RANGE;
    if(v.actor_count){v.items=calloc(v.actor_count,sizeof(*v.items));v.actor_indices=calloc(v.actor_count,sizeof(*v.actor_indices));}
    text=malloc(entry.size);if(!text || (v.actor_count && (!v.items || !v.actor_indices))){status=RF_RANGE;goto fail;}
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto fail;
    for(i=0;i<v.actor_count;++i) {
        uint32_t c=seeds->items[i].class_index,index;const rf_level_entity *record=&seeds->records.items[i].record;
        if(c>=skeletons->class_count){status=RF_RANGE;goto fail;}index=skeletons->class_indices[c];v.actor_indices[i]=UINT32_MAX;
        if(index==UINT32_MAX)continue;
        if(index>=skeletons->count || !skeletons->items){status=RF_RANGE;goto fail;}
        status=rf_entity_assets_read(text,entry.size,record->class_name,record->skin,&selected);if(status)goto fail;
        status=rf_entity_skeletal_filename(selected.model,model);if(status)goto fail;
        if(!same(model,skeletons->items[index].model)){status=RF_FORMAT;goto fail;}
        for(j=0;j<v.count;++j) {
            if(v.items[j].skeleton!=index || v.items[j].texture_count!=selected.texture_count)continue;
            for(k=0;k<selected.texture_count && same(v.items[j].textures[k],selected.textures[k]);++k){}
            if(k==selected.texture_count)break;
        }
        if(j==v.count) {
            rf_entity_appearance *a=v.items+v.count;uint32_t names=selected.texture_count*64;
            if(bytes+entry.size+names>budget){status=RF_RANGE;goto fail;}
            a->skeleton=index;a->texture_count=selected.texture_count;
            if(names){a->textures=malloc(names);if(!a->textures){status=RF_RANGE;goto fail;}memcpy(a->textures,selected.textures,names);}
            bytes+=names;++v.count;
        }
        v.actor_indices[i]=j;
    }
    v.resident_bytes=(uint32_t)bytes;v.peak_bytes=(uint32_t)(bytes+entry.size);free(text);*result=v;return RF_OK;
fail:
    free(text);rf_entity_appearances_close(&v);return status;
}
void rf_entity_render_models_close(rf_entity_render_models *models)
{
    uint32_t i,j;if(!models)return;
    if(models->items)for(i=0;i<models->count;++i) {
        rf_entity_render_model *m=models->items+i;
        if(m->lods)for(j=0;j<m->file.lod_count;++j)rf_model_geometry_close(m->lods+j);
        free(m->lods);free(m->stored);
    }
    free(models->items);memset(models,0,sizeof(*models));
}
int rf_entity_render_models_open(const rf_entity_skeletons *skeletons,rf_vpp *meshes,uint32_t budget,rf_entity_render_models *result)
{
    rf_entity_render_models v={0};uint64_t bytes;uint32_t i,j;int status=RF_RANGE;
    if(!skeletons || !meshes || !result || result->items || result->count || result->resident_bytes ||
       (skeletons->count && !skeletons->items))return RF_RANGE;
    bytes=sizeof(v)+(uint64_t)skeletons->count*sizeof(*v.items);if(bytes>budget)return RF_RANGE;
    v.count=skeletons->count;if(v.count){v.items=calloc(v.count,sizeof(*v.items));if(!v.items)return RF_RANGE;}
    for(i=0;i<v.count;++i) {
        rf_entity_render_model *m=v.items+i;const rf_entity_skeleton *s=skeletons->items+i;
        if(!s->bones || !s->count || s->count>50){status=RF_RANGE;goto fail;}
        status=rf_model_file_open(&m->file,meshes,s->model);if(status)goto fail;
        for(j=0;j<=8;++j) {
            rf_model_collision_sphere sphere;
            status=rf_model_file_collision_sphere(&m->file,j,&sphere);
            if(status==RF_NOT_FOUND){status=RF_OK;break;}if(status)goto fail;
            if(j==8){status=RF_RANGE;goto fail;}
            m->collision_spheres[m->collision_sphere_count++]=sphere;
        }
        m->bone_count=s->count;
        bytes+=(uint64_t)s->count*sizeof(*m->stored)+(uint64_t)m->file.lod_count*sizeof(*m->lods);
        if(bytes>budget){status=RF_RANGE;goto fail;}
        m->stored=calloc(s->count,sizeof(*m->stored));
        if(m->file.lod_count)m->lods=calloc(m->file.lod_count,sizeof(*m->lods));
        if(!m->stored || (m->file.lod_count && !m->lods)){status=RF_RANGE;goto fail;}
        for(j=0;j<s->count;++j){status=rf_model_bone_transform(s->bones[j].rotation,s->bones[j].position,m->stored[j]);if(status)goto fail;}
        for(j=0;j<m->file.lod_count;++j) {
            uint64_t available=(uint64_t)budget-bytes+sizeof(*m->lods);
            status=rf_model_geometry_open(m->lods+j,&m->file,j,available>UINT32_MAX?UINT32_MAX:(uint32_t)available);if(status)goto fail;
            bytes+=m->lods[j].accounted_bytes-sizeof(*m->lods);
        }
    }
    v.resident_bytes=(uint32_t)bytes;*result=v;return RF_OK;
fail:
    rf_entity_render_models_close(&v);return status;
}
void rf_entity_collision_models_close(rf_entity_collision_models *models)
{
    uint32_t i;if(!models)return;
    if(models->items)for(i=0;i<models->count;++i)rf_model_skin_geometry_close(models->items+i);
    free(models->items);free(models->lod_indices);memset(models,0,sizeof(*models));
}
int rf_entity_collision_models_open(const rf_entity_render_models *models,uint32_t budget,rf_entity_collision_models *result)
{
    rf_entity_collision_models value={0};uint64_t bytes;uint32_t i;int status;
    if(!models || !result || (models->count && !models->items) || result->items || result->lod_indices ||
        result->count || result->resident_bytes || result->max_vertices)return RF_RANGE;
    bytes=sizeof(value)+(uint64_t)models->count*(sizeof(*value.items)+sizeof(*value.lod_indices));
    if(bytes>budget)return RF_RANGE;
    value.count=models->count;
    if(value.count){value.items=calloc(value.count,sizeof(*value.items));value.lod_indices=calloc(value.count,sizeof(*value.lod_indices));}
    if(value.count && (!value.items || !value.lod_indices)){status=RF_IO;goto fail;}
    for(i=0;i<value.count;++i) {
        rf_model_part_metadata metadata;const rf_entity_render_model *model=models->items+i;
        if(!model->bone_count || model->bone_count>50){status=RF_RANGE;goto fail;}
        status=rf_model_file_part_metadata(&model->file,0,&metadata);if(status)goto fail;
        value.lod_indices[i]=metadata.first_lod+metadata.lod_count-1;
        status=rf_model_skin_geometry_open(value.items+i,&model->file,value.lod_indices[i],model->bone_count,
            (uint32_t)((uint64_t)budget-bytes+sizeof(*value.items)));if(status)goto fail;
        bytes+=value.items[i].accounted_bytes-sizeof(*value.items);
        if(value.items[i].max_vertices>value.max_vertices)value.max_vertices=value.items[i].max_vertices;
    }
    value.resident_bytes=(uint32_t)bytes;*result=value;return RF_OK;
 fail:
    rf_entity_collision_models_close(&value);return status;
}

int rf_entity_poses_start_initial(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,rf_entity_poses *poses,const rf_movement_descriptor descriptors[16],float elapsed)
{
    uint32_t i;int status,handled;
    if(!seeds || !skeletons || !catalog || !resources || !poses || !descriptors || !isfinite(elapsed) || elapsed<0 ||
       poses->count!=seeds->records.count || catalog->class_count!=seeds->class_count ||
       (poses->count && (!poses->items || !seeds->items)) || (seeds->class_count && (!seeds->classes || !catalog->mappings)))return RF_RANGE;
    for(i=0;i<poses->count;++i)if(poses->items[i].skeleton!=UINT32_MAX) {
        rf_motion_playback_state initial;rf_motion_playback_initialize(&initial);
        if(memcmp(&poses->items[i].playback,&initial,sizeof(initial)))return RF_RANGE;
    }
    for(i=0;i<poses->count;++i) {
        rf_entity_pose *pose=poses->items+i;const rf_entity_seed_class *cls;const rf_entity_motion_mapping *map;
        rf_motion_priority priority={0};rf_motion_movement movement={0};rf_entity_playback_model *model;float displacement[3]={0};
        uint32_t class_index=seeds->items[i].class_index;
        if(pose->skeleton==UINT32_MAX)continue;
        if(class_index>=seeds->class_count || pose->skeleton>=resources->model_count || !resources->models)return RF_RANGE;
        cls=seeds->classes+class_index;map=catalog->mappings+class_index;model=resources->models+pose->skeleton;
        if(map->weapon!=-1 || map->skeleton!=pose->skeleton)return RF_RANGE;
        pose->controller=(rf_motion_controller){0,-1,0,0,0,0};
        priority.forced_state=-1;
        priority.physics_flags=rf_entity_creation_physics_flags(seeds->items[i].spawn.creation_flags,cls->physics.flags,cls->physics.flags2,cls->physics.use_kind,0);
        {
            uint32_t selected=rf_movement_start(descriptors,(int32_t)cls->physics.movement_index,&priority.physics_flags);
            priority.mode=(int32_t)descriptors[selected].index;
        }
        priority.linked_occupant_handle=-1;priority.entity_handle=-1;
        status=rf_motion_select_priority(&pose->controller,map->states,&priority,&handled);if(status)return status;
        if(!handled) {
            movement.mode=priority.mode;movement.idle_state=0;movement.move_state=2;movement.alternate_state=4;
            status=rf_motion_select_movement(&pose->controller,map->states,&movement);if(status)return status;
        }
        status=rf_motion_apply_controller(&pose->controller,map->states,elapsed,&pose->playback,model->resources,model->count);if(status)return status;
        status=rf_entity_pose_advance(pose,skeletons,catalog,resources,elapsed,displacement);if(status)return status;
    }
    return RF_OK;
}
static int entity_pose_reference_check(const rf_entity_pose *pose,const rf_entity_playback_resources *resources)
{
    const rf_entity_playback_model *model;const rf_motion_slot_state *active;uint32_t i,j;
    if(!pose || !resources || !resources->models || pose->skeleton>=resources->model_count ||
       !pose->generations || !pose->bone_count || pose->bone_count>50)return RF_RANGE;
    model=resources->models+pose->skeleton;active=&pose->playback.completion.active;
    if(active->count>16 || (active->count && !model->resources))return RF_RANGE;
    for(i=0;i<active->count;++i) {
        int32_t id=active->slots[i].motion;
        if(id<0 || (uint32_t)id>=model->count || model->resources[id].references<1)return RF_RANGE;
        for(j=0;j<i;++j)if(active->slots[j].motion==id)return RF_RANGE;
    }
    return RF_OK;
}
int rf_entity_pose_release(rf_entity_pose *pose,rf_entity_playback_resources *resources)
{
    rf_entity_playback_model *model;rf_motion_slot_state *active;uint32_t i;int status;
    status=entity_pose_reference_check(pose,resources);if(status)return status;
    model=resources->models+pose->skeleton;active=&pose->playback.completion.active;
    for(i=0;i<active->count;++i)--model->resources[active->slots[i].motion].references;
    rf_motion_playback_initialize(&pose->playback);memset(pose->generations,0,pose->bone_count*sizeof(*pose->generations));return RF_OK;
}
int rf_entity_pose_take(rf_entity_pose *source,const rf_entity_playback_resources *resources,
    uint32_t budget,rf_entity_owned_pose *result)
{
    rf_entity_owned_pose value={0};uint32_t bytes,matrix_bytes,override_bytes;int status;
    if(!source || !result || source==&result->pose || !source->matrices || result->storage || result->allocated_bytes ||
       result->pose.matrices || result->pose.generations || result->pose.overrides || result->pose.bone_count)return RF_RANGE;
    status=entity_pose_reference_check(source,resources);if(status)return status;
    matrix_bytes=source->bone_count*sizeof(*source->matrices);
    override_bytes=source->overrides?source->bone_count*sizeof(*source->overrides):0;
    bytes=matrix_bytes+override_bytes+source->bone_count*sizeof(*source->generations);
    if((uint64_t)sizeof(value)+bytes>budget)return RF_RANGE;
    value.storage=malloc(bytes);if(!value.storage)return RF_RANGE;
    value.pose=*source;value.pose.matrices=value.storage;
    value.pose.generations=(uint16_t *)((unsigned char *)value.storage+matrix_bytes+override_bytes);
    value.pose.overrides=override_bytes?(rf_model_bone_override *)((unsigned char *)value.storage+matrix_bytes):NULL;
    if(override_bytes)memcpy(value.pose.overrides,source->overrides,override_bytes);
    memcpy(value.pose.matrices,source->matrices,matrix_bytes);
    memcpy(value.pose.generations,source->generations,source->bone_count*sizeof(*source->generations));
    value.allocated_bytes=sizeof(value)+bytes;
    rf_motion_playback_initialize(&source->playback);memset(source->generations,0,source->bone_count*sizeof(*source->generations));
    if(override_bytes)memset(source->overrides,0,override_bytes);
    source->skeleton=UINT32_MAX;*result=value;return RF_OK;
}
int rf_entity_registered_pose_take(rf_model_skeletal_registration *registration,
    rf_entity_pose **published,const rf_entity_playback_resources *resources,
    uint32_t budget,rf_entity_owned_pose *result)
{
    int status;
    if(!registration || !published || !*published || !registration->loaded ||
       registration->active!=&(*published)->playback.completion.active ||
       !registration->next || !registration->previous ||
       registration->next->previous!=registration || registration->previous->next!=registration)return RF_RANGE;
    status=rf_entity_pose_take(*published,resources,budget,result);if(status)return status;
    *published=&result->pose;registration->active=&result->pose.playback.completion.active;
    return RF_OK;
}
int rf_entity_owned_pose_close(rf_entity_owned_pose *pose,rf_entity_playback_resources *resources)
{
    int status;if(!pose)return RF_RANGE;
    if(!pose->storage && !pose->allocated_bytes)return RF_OK;
    if(!pose->storage || !pose->allocated_bytes)return RF_RANGE;
    status=rf_entity_pose_release(&pose->pose,resources);if(status)return status;
    free(pose->storage);memset(pose,0,sizeof(*pose));return RF_OK;
}
void rf_entity_pose_batch_reset(rf_entity_pose_batch *batch)
{
    if(!batch)return;
    batch->skeletons=NULL;batch->catalog=NULL;
    batch->count=batch->next=batch->hits=batch->misses=batch->bypasses=0;
}
static int entity_pose_evaluate_shared(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,float displacement[3],rf_entity_pose_batch *batch)
{
    uint32_t i;float pending[3];int status;rf_entity_pose_batch_entry *entry;
    if(!batch)return rf_entity_pose_evaluate(pose,skeletons,catalog,displacement);
    if(!batch->count){batch->skeletons=skeletons;batch->catalog=catalog;}
    if(batch->count>16 || batch->next>=16 || batch->skeletons!=skeletons || batch->catalog!=catalog ||
       !pose->bone_count || pose->bone_count>50 || pose->playback.generation>65535 ||
       pose->playback.completion.active.count>16)goto bypass;
    for(i=0;i<pose->bone_count;++i)
        if(pose->generations[i]==(uint16_t)pose->playback.generation ||
           (pose->overrides && pose->overrides[i].enabled))goto bypass;
    for(i=0;i<batch->count;++i) {
        entry=batch->entries+i;
        /* Sampling reads only live motion/tick/weight slots and primary_slot.
         * Inactive slots and freeze/dominant selectors carry actor history,
         * not evaluated pose inputs. Each actor already advanced its own
         * controllers, events and reference counts before this lookup. */
        if(entry->skeleton!=pose->skeleton || entry->bone_count!=pose->bone_count ||
           entry->active.count!=pose->playback.completion.active.count ||
           entry->active.primary_slot!=pose->playback.completion.active.primary_slot ||
           memcmp(entry->active.slots,pose->playback.completion.active.slots,
               entry->active.count*sizeof(*entry->active.slots)) ||
           memcmp(entry->displacement,displacement,sizeof(entry->displacement)))continue;
        memcpy(pose->matrices,entry->matrices,pose->bone_count*sizeof(*pose->matrices));
        for(i=0;i<pose->bone_count;++i)pose->generations[i]=(uint16_t)pose->playback.generation;
        displacement[0]=displacement[1]=displacement[2]=0;
        ++batch->hits;return RF_OK;
    }
    memcpy(pending,displacement,sizeof(pending));++batch->misses;
    status=rf_entity_pose_evaluate(pose,skeletons,catalog,displacement);if(status)return status;
    entry=batch->entries+batch->next;batch->next=(batch->next+1)%16;
    if(batch->count<16)++batch->count;
    entry->skeleton=pose->skeleton;entry->bone_count=pose->bone_count;
    entry->active=pose->playback.completion.active;
    memcpy(entry->displacement,pending,sizeof(pending));
    memcpy(entry->matrices,pose->matrices,pose->bone_count*sizeof(*pose->matrices));return RF_OK;
bypass:
    ++batch->bypasses;return rf_entity_pose_evaluate(pose,skeletons,catalog,displacement);
}
static int entity_pose_advance(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,float elapsed,float displacement[3],
    rf_entity_pose_batch *batch)
{
    rf_entity_playback_model *model;int status;
    if(!pose || !skeletons || !catalog || !resources || !resources->models || !catalog->models || !displacement ||
       pose->skeleton>=resources->model_count || pose->skeleton>=catalog->model_count || pose->skeleton>=skeletons->count ||
       !skeletons->items || !pose->matrices || !pose->generations || pose->bone_count!=skeletons->items[pose->skeleton].count)return RF_RANGE;
    model=resources->models+pose->skeleton;
    if(model->count!=catalog->models[pose->skeleton].count)return RF_RANGE;
    status=rf_motion_update(&pose->playback,model->resources,model->count,elapsed);if(status)return status;
    return entity_pose_evaluate_shared(pose,skeletons,catalog,displacement,batch);
}
int rf_entity_pose_advance(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,float elapsed,float displacement[3])
{return entity_pose_advance(pose,skeletons,catalog,resources,elapsed,displacement,NULL);}
int rf_entity_pose_advance_shared(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,float elapsed,float displacement[3],
    rf_entity_pose_batch *batch)
{return entity_pose_advance(pose,skeletons,catalog,resources,elapsed,displacement,batch);}
int rf_entity_pose_evaluate(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,float pending_displacement[3])
{
    rf_motion_playback_state compact;rf_motion_playback_resource resources[16]={0};
    const rf_motion_file *files[16];const rf_entity_model_motions *model;
    const rf_entity_skeleton *skeleton;uint32_t i,count;
    if(!pose || !skeletons || !catalog || !pending_displacement || !skeletons->items || !catalog->models ||
       pose->skeleton>=skeletons->count || pose->skeleton>=catalog->model_count || !pose->matrices || !pose->generations)return RF_RANGE;
    skeleton=skeletons->items+pose->skeleton;model=catalog->models+pose->skeleton;
    if(!skeleton->bones || !skeleton->count || skeleton->count>50 || pose->bone_count!=skeleton->count)return RF_RANGE;
    compact=pose->playback;count=compact.completion.active.count;
    if(count>16 || (count && !model->items))return RF_RANGE;
    for(i=0;i<count;++i) {
        int32_t id=compact.completion.active.slots[i].motion;const rf_entity_model_motion *motion;
        if(id<0 || (uint32_t)id>=model->count)return RF_RANGE;
        motion=model->items+id;files[i]=&motion->file;resources[i].comparison=motion->comparison;
        resources[i].looping=motion->looping;resources[i].markers[0]=motion->markers[0];resources[i].markers[1]=motion->markers[1];
        compact.completion.active.slots[i].motion=(int32_t)i;
    }
    return rf_model_evaluate_overrides(skeleton->bones,skeleton->count,&compact,files,resources,count,
        pending_displacement,pose->matrices,pose->generations,pose->bone_count,pose->overrides);
}
int rf_entity_collision_cache_open(const rf_entity_pose *pose,uint32_t budget,rf_entity_collision_cache *cache)
{
    rf_entity_collision_cache value={0};uint32_t bytes,i;
    if(!pose || !cache || !pose->bone_count || pose->bone_count>50 || pose->skeleton==UINT32_MAX ||
        !pose->matrices || !pose->generations || pose->playback.generation>65535 ||
        cache->matrices || cache->generations || cache->bone_count || cache->skeleton || cache->allocated_bytes)return RF_RANGE;
    bytes=pose->bone_count*50;if((uint64_t)sizeof(value)+bytes>budget)return RF_RANGE;
    value.matrices=calloc(1,bytes);if(!value.matrices)return RF_IO;
    value.generations=(uint16_t *)((unsigned char *)value.matrices+pose->bone_count*48);
    value.bone_count=pose->bone_count;value.skeleton=pose->skeleton;value.allocated_bytes=(uint32_t)sizeof(value)+bytes;
    for(i=0;i<value.bone_count;++i)value.generations[i]=(uint16_t)(pose->playback.generation-1u);
    *cache=value;return RF_OK;
}
void rf_entity_collision_cache_close(rf_entity_collision_cache *cache)
{
    if(!cache)return;free(cache->matrices);memset(cache,0,sizeof(*cache));
}
int rf_entity_collision_cache_view(rf_entity_collision_cache *cache,const rf_entity_pose *pose,
    const float (*stored)[12],rf_collision_model_skin_pose *view)
{
    rf_collision_model_skin_pose value={0};uint32_t i;
    if(!cache || !pose || !stored || !view || !cache->matrices || !cache->generations ||
        !pose->matrices || !pose->generations || !pose->bone_count || pose->bone_count>50 ||
        cache->bone_count!=pose->bone_count || cache->skeleton!=pose->skeleton || pose->playback.generation>65535 ||
        cache->allocated_bytes!=sizeof(*cache)+pose->bone_count*50 ||
        (void *)cache->generations!=(unsigned char *)cache->matrices+pose->bone_count*48)return RF_RANGE;
    for(i=0;i<pose->bone_count;++i)if(pose->generations[i]!=(uint16_t)pose->playback.generation)return RF_RANGE;
    value.stored=stored;value.evaluated=pose->matrices;value.prepared=cache->matrices;value.generations=cache->generations;
    value.bone_count=value.capacity=pose->bone_count;value.generation=(uint16_t)pose->playback.generation;
    *view=value;return RF_OK;
}

void rf_entity_poses_close(rf_entity_poses *p)
{
    if(!p)return;free(p->items);free(p->matrices);free(p->generations);free(p->overrides);memset(p,0,sizeof(*p));
}
int rf_entity_poses_open(const rf_entity_seeds *seeds,const rf_entity_skeletons *s,uint32_t budget,rf_entity_poses *result)
{
    rf_entity_poses v={0};uint64_t bones=0,bytes;uint32_t i,at=0;
    if(!seeds || !s || !result || result->items || result->matrices || result->generations || result->overrides ||
       result->count || result->bone_count || result->resident_bytes || s->class_count!=seeds->class_count ||
       (seeds->records.count && !seeds->items) || (s->class_count && !s->class_indices) || (s->count && !s->items))return RF_RANGE;
    v.count=seeds->records.count;
    for(i=0;i<v.count;++i) {
        uint32_t c=seeds->items[i].class_index,index;if(c>=s->class_count)return RF_RANGE;
        index=s->class_indices[c];if(index==UINT32_MAX)continue;
        if(index>=s->count || !s->items[index].count || s->items[index].count>50)return RF_RANGE;
        bones+=s->items[index].count;
    }
    bytes=sizeof(v)+(uint64_t)v.count*sizeof(*v.items)+bones*(sizeof(*v.matrices)+sizeof(*v.generations)+sizeof(*v.overrides));
    if(bytes>budget || bones>UINT32_MAX)return RF_RANGE;
    v.bone_count=(uint32_t)bones;v.resident_bytes=(uint32_t)bytes;
    if(v.count)v.items=calloc(v.count,sizeof(*v.items));
    if(bones){v.matrices=calloc((size_t)bones,sizeof(*v.matrices));v.generations=calloc((size_t)bones,sizeof(*v.generations));v.overrides=calloc((size_t)bones,sizeof(*v.overrides));}
    if((v.count && !v.items) || (bones && (!v.matrices || !v.generations || !v.overrides))){rf_entity_poses_close(&v);return RF_RANGE;}
    for(i=0;i<v.count;++i) {
        rf_entity_pose *p=v.items+i;p->skeleton=s->class_indices[seeds->items[i].class_index];
        if(p->skeleton==UINT32_MAX)continue;
        p->bone_count=s->items[p->skeleton].count;p->matrices=v.matrices+at;p->generations=v.generations+at;p->overrides=v.overrides+at;
        rf_motion_playback_initialize(&p->playback);at+=p->bone_count;
    }
    *result=v;return RF_OK;
}
static int seed_class_read(const void *text,uint32_t bytes,const char *name,rf_entity_seed_class *c)
{
    rf_entity_assets assets;int status;
    status=rf_entity_vitals_config_read(text,bytes,name,&c->vitals);if(status)return status;
    status=rf_entity_eye_limits_read(text,bytes,name,&c->eye_limits);if(status)return status;
    status=rf_entity_unholster_delay_read(text,bytes,name,&c->unholster_delay);if(status)return status;
    status=rf_entity_rotation_values_read(text,bytes,name,&c->rotation);if(status)return status;
    status=rf_entity_corpse_config_read(text,bytes,name,&c->corpse);if(status)return status;
    status=rf_entity_damage_factors_read(text,bytes,name,c->damage_factors);if(status)return status;
    status=rf_entity_class_physics_read(text,bytes,name,&c->physics);if(status)return status;
    status=rf_entity_lod_distances_read(text,bytes,name,&c->lod);if(status)return status;
    status=rf_entity_assets_read(text,bytes,name,"",&assets);if(status)return status;
    memcpy(c->model,assets.model,sizeof(assets.model));
    return rf_entity_model_kind(assets.model,&c->model_kind);
}
int rf_entity_seed_class_read(rf_vpp *tables,const char *name,rf_entity_seed_class *result)
{
    rf_vpp_entry entry;rf_entity_seed_class value={0};void *text;int status;
    if(!tables || !name || !result)return RF_RANGE;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status;
    if(!entry.size)return RF_RANGE;
    text=malloc(entry.size);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);
    if(!status)status=seed_class_read(text,entry.size,name,&value);
    free(text);if(!status)*result=value;return status;
}
int rf_entity_seeds_open(const rf_level *level,rf_vpp *tables,uint32_t budget,rf_entity_seeds *result)
{
    rf_entity_seeds v={0};rf_vpp_entry entry;void *text=NULL;
    uint64_t bytes;uint32_t i,j;int status;
    if(!level || !tables || !result || result->records.storage || result->records.items ||
       result->records.count || result->records.allocated_bytes || result->items || result->classes ||
       result->class_count || result->resident_bytes || result->peak_bytes || budget<sizeof(v))return RF_RANGE;
    status=rf_level_owned_entities_open(level,budget-(uint32_t)(sizeof(v)-sizeof(v.records)),&v.records);
    if(status)return status;
    bytes=sizeof(v)+(uint64_t)v.records.allocated_bytes-sizeof(v.records);
    /* Original464625 skips a negative resolved class ID. Compact only the owned
     * record views; raw storage remains owned, so retained pointers stay valid. */
    if(v.records.count) {
        uint32_t kept=0;
        status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)goto done;
        if(!entry.size || bytes>budget || entry.size>budget-bytes){status=RF_RANGE;goto done;}
        text=malloc(entry.size);if(!text){status=RF_IO;goto done;}
        status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status)goto done;
        for(i=0;i<v.records.count;i++) {
            rf_entity_creation_vitals_class vitals;rf_level_entity_spawn spawn;
            status=rf_level_entity_spawn_read(v.records.items+i,&spawn);if(status)goto done;
            status=rf_entity_vitals_config_read(text,entry.size,v.records.items[i].record.class_name,&vitals);
            if(status==RF_NOT_FOUND)continue;if(status)goto done;
            v.records.items[kept++]=v.records.items[i];
        }
        v.records.count=kept;
    }
    bytes+=(uint64_t)v.records.count*sizeof(*v.items);
    if(bytes>budget){status=RF_RANGE;goto done;}
    if(v.records.count) {
        v.items=calloc(v.records.count,sizeof(*v.items));if(!v.items){status=RF_RANGE;goto done;}
    }
    for(i=0;i<v.records.count;++i) {
        status=rf_level_entity_spawn_read(v.records.items+i,&v.items[i].spawn);if(status)goto done;
        for(j=0;j<i;++j)if(same(v.records.items[j].record.class_name,v.records.items[i].record.class_name))break;
        v.items[i].class_index=j<i?v.items[j].class_index:v.class_count++;
    }
    bytes+=(uint64_t)v.class_count*sizeof(*v.classes);
    if(bytes>budget){status=RF_RANGE;goto done;}
    v.resident_bytes=(uint32_t)bytes;v.peak_bytes=v.resident_bytes;
    if(v.class_count) {
        if(entry.size>budget-bytes){status=RF_RANGE;goto done;}
        v.peak_bytes+=(uint32_t)entry.size;
        v.classes=calloc(v.class_count,sizeof(*v.classes));
        if(!v.classes){status=RF_RANGE;goto done;}
        for(i=0,j=0;i<v.records.count;++i)if(v.items[i].class_index==j) {
            status=seed_class_read(text,entry.size,v.records.items[i].record.class_name,v.classes+j);if(status)goto done;
            v.classes[j].record_index=i;++j;
        }
    }
    if(text && bytes+entry.size>v.peak_bytes)v.peak_bytes=(uint32_t)(bytes+entry.size);
    free(text);*result=v;return RF_OK;
done:
    free(text);rf_entity_seeds_close(&v);return status;
}

int rf_explosion_central_prepare(const rf_explosion_definition *definition,uint32_t slot,float size,
    rf_particle_definition *particle,float *random_extent)
{
    rf_particle_definition value;
    if(!definition || !particle || !random_extent || slot>=6 || definition->recipe.central_count>6 || slot>=definition->recipe.central_count)return RF_RANGE;
    if(!(definition->resolved&(1u<<slot)) || !(size>=definition->recipe.central[slot].min_size))return RF_NOT_FOUND;
    value=definition->emitters[slot];
    value.min_velocity*=size;value.max_velocity*=size;
    value.min_radius*=size;value.max_radius*=size;
    value.min_life*=size;value.max_life*=size;
    *particle=value;*random_extent=size*definition->recipe.central_random;return RF_OK;
}

int rf_explosion_clock_tick(const rf_explosion_recipe *recipe,float dt,
    rf_explosion_clock *clock,rf_explosion_clock_actions *actions)
{
    rf_explosion_clock next;rf_explosion_clock_actions out={0};unsigned slot;
    if(!recipe || !clock || !actions || recipe->central_count>6 || clock->active>1 ||
       (clock->live&~((1u<<recipe->central_count)-1u)) || !isfinite(dt) || !isfinite(clock->elapsed) || !isfinite(clock->size))return RF_RANGE;
    next=*clock;
    if(next.active) {
        next.elapsed+=dt;if(!isfinite(next.elapsed))return RF_RANGE;
        for(slot=0;slot<recipe->central_count;++slot)
            if((next.live&(1u<<slot)) && (recipe->central[slot].process_per_frame&255u)==1u &&
               (double)next.elapsed<(double)recipe->central[slot].play_factor*next.size)out.process|=1u<<slot;
        if(next.elapsed>recipe->play_time){out.release=next.live;next.live=0;next.active=0;}
    }
    *clock=next;*actions=out;return RF_OK;
}

#include "weapon_impact_audio_reader.inc"
static float vclip_range(rf_random_state *random,float low,float high)
{
    uint32_t draw;rf_random_next(random,&draw);
    return (float)(((double)high-low)*((double)draw/32768.0)+low);
}
uint32_t rf_vclip_particle_births(const rf_vclip_definition *clip,float scale)
{
    double births;uint32_t n;
    if(!clip || clip->particle_count<=0 || !clip->has_particle || !(scale>0) || !isfinite(scale))return 0;
    births=(double)clip->particle_count*scale;if(births>4096)return 4096;
    n=(uint32_t)births;return n+((double)n<births);
}
int rf_vclip_particle(const rf_vclip_definition *clip,const float position[3],const float *direction,
    float scale,rf_random_state *random,rf_particle_spawn *out)
{
    const rf_particle_definition *d;rf_particle_spawn v={0};rf_random_state next;float axis[3],speed,spread;double length;uint32_t k;int status;
    if(!clip || !clip->has_particle || !position || !random || !out || !isfinite(scale))return RF_RANGE;
    d=&clip->particle;memcpy(axis,direction?direction:d->direction,12);
    length=sqrt((double)axis[0]*axis[0]+(double)axis[1]*axis[1]+(double)axis[2]*axis[2]);
    if(!isfinite(length) || !(length>0))return RF_RANGE;
    for(k=0;k<3;k++)axis[k]=(float)(axis[k]*(1.0/length));
    next=*random;spread=d->direction_random;spread=spread<-1?-1:spread>1?1:spread;
    status=rf_particle_cone_oriented(axis,spread,&next,v.velocity);if(status)return status;
    for(k=0;k<3;k++) {
        float base=(float)((double)position[k]+d->position[k]),out_by=(float)((double)(float)((double)v.velocity[k]*d->spawn_radius)*scale);
        v.position[k]=(float)((double)base+out_by);
    }
    speed=vclip_range(&next,d->min_velocity,d->max_velocity);
    if(d->flags.emitter&8u)speed=(float)(((double)axis[0]*v.velocity[0]+(double)axis[1]*v.velocity[1]+(double)axis[2]*v.velocity[2])*speed); /* slower off the axis */
    for(k=0;k<3;k++)v.velocity[k]=(float)((double)v.velocity[k]*speed);
    if(clip->flags&2u)v.radius=vclip_range(&next,(float)((double)scale*d->min_radius),(float)((double)scale*d->max_radius));
    else v.radius=vclip_range(&next,d->min_radius,d->max_radius);
    v.life=vclip_range(&next,d->min_life,d->max_life);
    v.growth=d->growth;v.acceleration=d->acceleration;v.gravity_scale=d->gravity_scale;
    memcpy(&v.color,d->color,4);memcpy(&v.color_destination,d->color_destination,4);
    v.flags=d->flags.particle;v.age_to_finish_vbm=d->age_to_finish_vbm;*random=next;*out=v;return RF_OK;
}
static float bubble_way(const float start[3],const float end[3],float way[3])
{
    double length;uint32_t k;
    for(k=0;k<3;k++)way[k]=(float)((double)end[k]-start[k]);
    length=sqrt((double)way[0]*way[0]+(double)way[1]*way[1]+(double)way[2]*way[2]);
    if(!isfinite(length) || !(length>0))return 0;
    for(k=0;k<3;k++)way[k]=(float)(way[k]*(1.0/length));
    return (float)length;
}
float rf_bullet_bubbles(const float origin[3],const float start[3],const float end[3])
{
    double from=0,density;float way[3],count;uint32_t k;
    if(!origin || !start || !end)return 0;
    for(k=0;k<3;k++){double d=(double)(float)((double)end[k]-origin[k]);from+=d*d;}
    density=(float)(4.0-sqrt(from)*(double).165f);if(!(density>0))return 0;
    if(density>4)density=4;
    count=(float)((double)bubble_way(start,end,way)*density);return count>100?100.f:count>0?count:0;
}
int rf_bullet_bubble(const float start[3],const float end[3],float bubbles,uint32_t index,rf_random_state *random,rf_particle_spawn *out)
{
    rf_particle_spawn v={0};rf_random_state next;float way[3],jitter[3],length,along;uint32_t k;
    if(!start || !end || !random || !out || !(bubbles>=1) || !isfinite(bubbles) || !((length=bubble_way(start,end,way))>0))return RF_RANGE;
    next=*random;along=(float)((double)index*(float)((double)length/bubbles));
    for(k=3;k-->0;)jitter[k]=vclip_range(&next,-.02f,.02f);
    v.growth=vclip_range(&next,-.01f,-.03f);v.life=vclip_range(&next,1.5f,3);
    for(k=0;k<3;k++){v.position[k]=(float)((double)(float)((double)start[k]+(float)((double)way[k]*along))+jitter[k]);v.velocity[k]=jitter[k];}
    v.radius=vclip_range(&next,.01f,.02f);v.gravity_scale=vclip_range(&next,-.03f,-.1f); /* they rise */
    v.frame_count=1;v.color=0xffffffffu;v.color_destination=0x00ffffffu;v.flags=0xc;*random=next;*out=v;return RF_OK;
}
/* 4c96f0 */
int rf_muzzle_bubble(const float muzzle[3],rf_random_state *random,rf_particle_spawn *out)
{
    rf_particle_spawn v={0};rf_random_state next;float jitter[3];uint32_t k;
    if(!muzzle || !random || !out)return RF_RANGE;
    for(k=0;k<3;k++)if(!isfinite(muzzle[k]))return RF_RANGE;
    next=*random;for(k=3;k-->0;)jitter[k]=vclip_range(&next,-.05f,.05f);
    v.growth=vclip_range(&next,-.01f,-.05f);v.life=vclip_range(&next,1.5f,3);
    for(k=0;k<3;k++){v.position[k]=(float)((double)muzzle[k]+jitter[k]);v.velocity[k]=jitter[k];}
    v.radius=vclip_range(&next,.005f,.015f);v.gravity_scale=vclip_range(&next,-.03f,-.1f);
    v.frame_count=1;v.color=0xffffffffu;v.color_destination=0x00ffffffu;v.flags=0xc;*random=next;*out=v;return RF_OK;
}
int rf_prop_glass_shard(const float base[3],const float up[3],rf_random_state *random,rf_particle_spawn *out)
{
    rf_particle_spawn v={0};rf_random_state next;float by[3],speed;uint32_t k;int status;
    if(!base || !up || !random || !out)return RF_RANGE;
    next=*random;for(k=0;k<3;k++)by[k]=vclip_range(&next,0,1);
    for(k=0;k<3;k++)v.position[k]=(float)((double)(float)((double)base[k]+by[k])+(float)((double)up[k]*.1f));
    status=rf_particle_cone_oriented(up,.44f,&next,v.velocity);if(status)return status;
    speed=vclip_range(&next,1,5);for(k=0;k<3;k++)v.velocity[k]=(float)((double)v.velocity[k]*speed);
    v.radius=.2f;v.gravity_scale=1;v.life=3;v.frame_count=1;v.color=0xffffffffu;v.color_destination=0x00ffffffu;v.flags=0x20c;
    *random=next;*out=v;return RF_OK;
}
int rf_clutter_clock_hand(const float position[3],const float basis[9],float radius,float seconds,uint32_t hand,
    float vertices[4][3],float uv[4][2])
{
    static const struct {int32_t period;float part,length,half;} hands[3]={{60,.0166666675f,.75f,.0125f},{3600,.000277777785f,.75f,.025f},{216000,4.62962964e-06f,.5f,.025f}};
    static const float corner[4][2]={{0,-1},{1,-1},{1,1},{0,1}},picture[4][2]={{0,0},{1,0},{1,1},{0,1}};
    double angle,c,s;uint32_t i,k;
    if(!position || !basis || !vertices || !uv || hand>2 || !isfinite(radius) || !isfinite(seconds) || seconds<0 || seconds>2147483000.f)return RF_RANGE;
    angle=(double)(float)((double)((int32_t)seconds%hands[hand].period)*hands[hand].part*6.28318548f);c=cos(angle);s=sin(angle);
    for(i=0;i<4;i++) {
        double along=corner[i][0]*hands[hand].length*radius,across=corner[i][1]*hands[hand].half;
        double x=along*s+across*c,y=across*s-along*c;
        for(k=0;k<3;k++)vertices[i][k]=(float)((double)position[k]+basis[k]*x+basis[3+k]*y+basis[6+k]*.025f);
        memcpy(uv[i],picture[i],8);
    }
    return RF_OK;
}
int rf_clutter_skin_name(const void *text,uint32_t bytes,const char *class_name,uint32_t ordinal,char name[64])
{
    lexer l={(const unsigned char *)text,bytes,0};char t[256];int quoted,status,selected=0;
    if(!text || !class_name || !*class_name || !name)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(same(t,"$Class") && metadata_tag(&l,"Name:")) {
            if(selected)return RF_NOT_FOUND;
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;selected=same(t,class_name);
        } else if(selected && same(t,"$Skin:")) {
            status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
            if(ordinal--)continue;
            if(strlen(t)>=64)return RF_RANGE;
            strcpy(name,t);return RF_OK;
        }
    }
    return status;
}
int rf_hud_personas_read(const void *text,uint32_t bytes,rf_hud_persona *rows,uint32_t capacity,uint32_t *count)
{
    lexer l={(const unsigned char *)text,bytes,0};char t[256],*out;int quoted,status,inside=0;uint32_t n=0;
    if(!text || !rows || !capacity || !count)return RF_RANGE;
    while((status=token(&l,t,&quoted))==RF_OK) {
        if(quoted)continue;
        if(!inside){inside=same(t,"#Personas");continue;}
        if(same(t,"#End"))break;
        if(same(t,"$Name:")){if(n==capacity)break;memset(rows+n,0,sizeof(*rows));out=rows[n++].name;}
        else if(n && same(t,"$Display") && metadata_tag(&l,"Name:"))out=rows[n-1].display;
        else if(n && same(t,"$Image:"))out=rows[n-1].image;
        else continue;
        status=token(&l,t,&quoted);if(status || !quoted)return RF_FORMAT;
        t[34]=0;strcpy(out,t);
    }
    if(status!=RF_OK && status!=RF_NOT_FOUND)return status;
    *count=n;return inside?RF_OK:RF_FORMAT;
}
