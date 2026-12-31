#include "rf/decal.h"
#include "rf/level.h"
#include "rf/timer.h"
int rf_level_entity_find(const rf_level *level,int32_t uid,rf_level_entity *entity)
{
    rf_level_entity_reader reader;rf_level_entity current,selected={0};int status,found=0;
    if(!level || !entity)return RF_RANGE;
    status=rf_level_entities_begin(level,&reader);if(status)return status;
    while((status=rf_level_entity_next(&reader,&current))==RF_OK) {
        if(current.uid==uid) {if(found)return RF_FORMAT;selected=current;found=1;}
    }
    if(status!=RF_NOT_FOUND)return status;
    if(!found)return RF_NOT_FOUND;
    *entity=selected;return RF_OK;
}
#include <string.h>
#include <math.h>
#include <stdlib.h>
static void message_space(const char **cursor,const char *end)
{
    while(*cursor<end && (**cursor==' ' || **cursor=='\t' || **cursor=='\r' || **cursor=='\n'))++*cursor;
}
static int message_quoted(const char **cursor,const char *end,char *out,uint32_t capacity)
{
    const char *p=*cursor;uint32_t n=0;
    if(p==end || *p++!='"')return RF_FORMAT;
    while(p<end && *p!='"') {
        char c=*p++;if(!c)return RF_FORMAT;
        if(c=='\\') {
            if(p==end)return RF_FORMAT;c=*p++;
            if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';
            else if(out && c!='"' && c!='\\')return RF_FORMAT;
        }
        if(out){if(n+1>=capacity)return RF_RANGE;out[n++]=c;}
    }
    if(p==end)return RF_FORMAT;
    if(out)out[n]=0;*cursor=p+1;return RF_OK;
}
int rf_level_message_parse_language(const void *data,uint32_t bytes,uint32_t id,
    uint32_t language,rf_level_message *result)
{
    const char *p=data,*end;rf_level_message candidate={0},selected={0};char translated[512]={0};
    uint32_t current=0,have=0,found=0,seen=0;int status;
    if(!data || !result || bytes>65536 || language>=RF_TEXT_LANGUAGE_COUNT)return RF_RANGE;
    end=p+bytes;
    while(1) {
        message_space(&p,end);
        if(p==end || (*p>='0' && *p<='9')){
            if(have){
                if(!(seen&(1u<<RF_TEXT_ENGLISH)))return RF_FORMAT;
                if(current==id){
                    if(found)return RF_FORMAT;
                    if(language!=RF_TEXT_ENGLISH && rf_text_translation_available(translated,(uint32_t)strlen(translated)))
                        strcpy(candidate.text,translated);
                    selected=candidate;found=1;
                }
            }
            if(p==end)break;
            current=0;seen=0;translated[0]=0;memset(&candidate,0,sizeof(candidate));
            do {uint32_t digit=(uint32_t)(*p++-'0');if(current>(UINT32_MAX-digit)/10)return RF_RANGE;current=current*10+digit;} while(p<end && *p>='0' && *p<='9');
            candidate.id=current;have=1;message_space(&p,end);
            status=message_quoted(&p,end,candidate.voice,sizeof(candidate.voice));if(status)return status;
        }else if(end-p>=2 && p[0]=='/' && p[1]=='/'){
            while(p<end && *p!='\n' && *p!='\r')++p;
        }else {
            uint32_t lang;char *output=NULL;
            if(!have || end-p<3 || p[2]!=':')return RF_FORMAT;
            lang=rf_text_tag_language(p);p+=3;message_space(&p,end);
            if(lang<RF_TEXT_LANGUAGE_COUNT){
                if(seen&(1u<<lang))return RF_FORMAT;seen|=1u<<lang;
                if(lang==RF_TEXT_ENGLISH)output=candidate.text;
                else if(lang==language && current==id)output=translated;
            }
            {const char *start=p;
             status=message_quoted(&p,end,output,sizeof(candidate.text));
             if(status==RF_RANGE && output==translated){
                 /* A translated line outside the fixed subtitle budget is
                  * unavailable, not a reason to lose a valid English line. */
                 translated[0]=0;p=start;status=message_quoted(&p,end,NULL,0);
             }
             if(status)return status;}
        }
    }
    if(!found)return RF_NOT_FOUND;*result=selected;return RF_OK;
}
int rf_level_message_parse(const void *data,uint32_t bytes,uint32_t id,rf_level_message *result)
{return rf_level_message_parse_language(data,bytes,id,RF_TEXT_ENGLISH,result);}
int rf_level_message_read_language(const rf_level *level,uint32_t id,uint32_t language,rf_level_message *result)
{
    char name[RF_LEVEL_NAME_CAPACITY];const char *dot;uint32_t n;rf_vpp_entry entry;void *data;int status;
    if(!level || !level->archive || !result || language>=RF_TEXT_LANGUAGE_COUNT)return RF_RANGE;
    dot=strrchr(level->entry.name,'.');n=dot?(uint32_t)(dot-level->entry.name):(uint32_t)strlen(level->entry.name);
    if(n+10>sizeof(name))return RF_RANGE;
    memcpy(name,level->entry.name,n);memcpy(name+n,"_text.tbl",10);
    status=rf_vpp_find(level->archive,name,&entry);if(status)return status;
    if(entry.size>65536)return RF_RANGE;
    data=malloc(entry.size?entry.size:1);if(!data)return RF_IO;
    status=rf_vpp_read(level->archive,&entry,0,data,entry.size);
    if(!status)status=rf_level_message_parse_language(data,entry.size,id,language,result);
    free(data);return status;
}
int rf_level_message_read(const rf_level *level,uint32_t id,rf_level_message *result)
{return rf_level_message_read_language(level,id,RF_TEXT_ENGLISH,result);}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
uint32_t rf_level_waypoint_node(const rf_level_waypoint_path *path,uint32_t index)
{
    if(!path || !path->indices || index>=path->count)return UINT32_MAX;
    return le32(path->indices+4*index);
}
int rf_level_waypoint_find(const void *data,uint32_t bytes,uint32_t navigation_count,
    const char *name,rf_level_waypoint_path *result)
{
    const unsigned char *p=data;uint32_t cursor=4,n,i,j,found=0;
    rf_level_waypoint_path selected={0};size_t wanted=name?strlen(name):0;
    if(!data || (name && !result))return RF_RANGE;
    if(bytes<4)return RF_FORMAT;n=le32(p);
    if(n>(bytes-4)/6)return RF_FORMAT;
    for(i=0;i<n;i++) {
        uint32_t length,count;const unsigned char *text;
        if(bytes-cursor<2)return RF_FORMAT;
        length=p[cursor]|((uint32_t)p[cursor+1]<<8);cursor+=2;
        if(length>bytes-cursor)return RF_FORMAT;text=p+cursor;cursor+=length;
        if(memchr(text,0,length) || bytes-cursor<4)return RF_FORMAT;
        count=le32(p+cursor);cursor+=4;
        if(count>(bytes-cursor)/4)return RF_FORMAT;
        for(j=0;j<count;j++){uint32_t node=le32(p+cursor+4*j);if(node!=UINT32_MAX && node>=navigation_count)return RF_FORMAT;}
        if(name && wanted && wanted==length && !memcmp(name,text,length)) {
            /* Authored levels can repeat a path name (L6S1 has two "wibble"
             * rows). The original ordered lookup retains the first record. */
            if(!found){found=1;selected.indices=p+cursor;selected.count=count;}
        }
        cursor+=4*count;
    }
    if(cursor!=bytes)return RF_FORMAT;
    if(!name)return RF_OK;
    if(!found)return RF_NOT_FOUND;
    for(j=0;j<selected.count;j++)if(rf_level_waypoint_node(&selected,j)==UINT32_MAX)return RF_NOT_FOUND;
    *result=selected;return RF_OK;
}


static int entity_read(rf_level_entity_reader *r,void *data,uint32_t bytes)
{
    int status=rf_level_read(r->level,&r->section,r->cursor,data,bytes);
    if(!status)r->cursor+=bytes;return status;
}
static int entity_skip(rf_level_entity_reader *r,uint32_t bytes)
{
    if(r->cursor>r->section.size || bytes>r->section.size-r->cursor)return RF_RANGE;
    r->cursor+=bytes;return RF_OK;
}
static int entity_string(rf_level_entity_reader *r,char *out)
{
    uint8_t raw[2];uint32_t length;int status=entity_read(r,raw,2);if(status)return status;
    length=raw[0]|(uint32_t)raw[1]<<8;
    if(!out)return entity_skip(r,length);
    if(length>=256)return RF_RANGE;
    status=entity_read(r,out,length);if(status)return status;
    if(memchr(out,0,length))return RF_FORMAT;out[length]=0;return RF_OK;
}
int rf_level_items_begin(const rf_level *level,rf_level_entity_reader *reader)
{
    const rf_level_section *section;rf_level_entity_reader r={0};uint8_t raw[4];int status;
    if(!level || !reader || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0x40000);if(!section)return RF_NOT_FOUND;
    r.level=level;r.section=*section;status=entity_read(&r,raw,4);if(status)return status;r.count=le32(raw);
    if(section->size<4 || r.count>(section->size-4)/69)return RF_FORMAT;
    *reader=r;return RF_OK;
}
int rf_level_item_next(rf_level_entity_reader *reader,rf_level_item *item)
{
    rf_level_entity_reader r;rf_level_item v={0};uint8_t raw[48];uint32_t i,bits;int status;
    if(!reader || !item || !reader->level)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    r=*reader;v.offset=r.cursor;
    status=entity_read(&r,raw,4);if(status)return status;v.uid=le32(raw);
    status=entity_string(&r,v.class_name);if(status)return status;
    status=entity_read(&r,raw,48);if(status)return status;
    for(i=0;i<12;i++) {
        float x;bits=le32(raw+4*i);memcpy(&x,&bits,4);if(!isfinite(x))return RF_FORMAT;
        if(i<3)v.position[i]=x;else v.orientation[((i-3)/3+2)%3][(i-3)%3]=x;
    }
    status=entity_string(&r,v.script_name);if(status)return status;
    status=entity_read(&r,&v.common_flag,1);if(status)return status;
    status=entity_read(&r,raw,12);if(status)return status;
    bits=le32(raw);memcpy(&v.quantity,&bits,4);bits=le32(raw+4);memcpy(&v.respawn_seconds,&bits,4);
    bits=le32(raw+8);memcpy(&v.team,&bits,4);v.bytes=r.cursor-v.offset;
    ++r.index;if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*item=v;return RF_OK;
}
void rf_level_owned_items_close(rf_level_owned_items *items)
{if(items){free(items->items);memset(items,0,sizeof(*items));}}
int rf_level_owned_items_open(const rf_level *level,uint32_t budget,rf_level_owned_items *result)
{
    rf_level_entity_reader r;rf_level_item item;rf_level_owned_items v={0};uint64_t bytes;uint32_t i;int status;
    if(!level || !result || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_level_items_begin(level,&r);if(status)return status;
    v.count=r.count;bytes=sizeof(v)+(uint64_t)v.count*sizeof(*v.items);if(bytes>budget)return RF_RANGE;
    while((status=rf_level_item_next(&r,&item))==RF_OK){}
    if(status!=RF_NOT_FOUND)return status;
    v.allocated_bytes=(uint32_t)bytes;if(!v.count){*result=v;return RF_OK;}
    v.items=malloc(v.count*sizeof(*v.items));if(!v.items)return RF_IO;
    status=rf_level_items_begin(level,&r);if(status)goto fail;
    if(r.count!=v.count){status=RF_FORMAT;goto fail;}
    for(i=0;i<v.count;i++){status=rf_level_item_next(&r,v.items+i);if(status)goto fail;}
    *result=v;return RF_OK;
fail:
    rf_level_owned_items_close(&v);return status;
}

int rf_level_regions_begin(const rf_level *level,rf_level_entity_reader *reader)
{
    const rf_level_section *section;rf_level_entity_reader next;uint8_t raw[4];int status;
    if(!level || !reader || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0xd00);if(!section)return RF_NOT_FOUND;
    memset(&next,0,sizeof(next));next.level=level;next.section=*section;
    status=entity_read(&next,raw,4);if(status)return status;next.count=le32(raw);
    if(section->size<4 || next.count>(section->size-4)/73)return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_region_next(rf_level_entity_reader *reader,rf_player_movement_region *region)
{
    rf_level_entity_reader r;rf_player_movement_region value;uint8_t raw[48];uint32_t i,bits;int status;
    if(!reader || !region || !reader->level)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    r=*reader;memset(&value,0,sizeof(value));
    status=entity_skip(&r,4);if(status)return status;
    status=entity_string(&r,NULL);if(status)return status;
    status=entity_read(&r,raw,48);if(status)return status;
    for(i=0;i<12;++i) {
        float v;bits=le32(raw+i*4);memcpy(&v,&bits,4);if(!isfinite(v))return RF_FORMAT;
        if(i<3)value.center[i]=v;else value.matrix[((i-3)/3+2)%3][(i-3)%3]=v;
    }
    status=entity_string(&r,NULL);if(status)return status;
    status=entity_skip(&r,1);if(status)return status;
    status=entity_read(&r,raw,16);if(status)return status;value.kind=(int32_t)le32(raw);
    for(i=0;i<3;++i) {
        bits=le32(raw+4+i*4);memcpy(value.size+i,&bits,4);
        if(!isfinite(value.size[i]) || value.size[i]<0)return RF_FORMAT;
    }
    ++r.index;if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*region=value;return RF_OK;
}

void rf_level_owned_regions_close(rf_level_owned_regions *regions)
{
    if(regions){free(regions->items);memset(regions,0,sizeof(*regions));}
}
int rf_level_owned_regions_open(const rf_level *level,uint32_t budget,rf_level_owned_regions *result)
{
    rf_level_entity_reader reader;rf_player_movement_region record;
    rf_level_owned_regions value={0};uint64_t bytes;uint32_t i;int status;
    if(!level || !result || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_level_regions_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    while((status=rf_level_region_next(&reader,&record))==RF_OK){}
    if(status!=RF_NOT_FOUND)return status;
    value.allocated_bytes=(uint32_t)bytes;
    if(!value.count){*result=value;return RF_OK;}
    value.items=malloc((size_t)value.count*sizeof(*value.items));if(!value.items)return RF_RANGE;
    status=rf_level_regions_begin(level,&reader);if(status)goto failed;
    if(reader.count!=value.count){status=RF_FORMAT;goto failed;}
    for(i=0;i<value.count;++i) {
        status=rf_level_region_next(&reader,value.items+i);if(status)goto failed;
    }
    *result=value;return RF_OK;
failed:
    rf_level_owned_regions_close(&value);return status;
}

int rf_level_entities_begin(const rf_level *level,rf_level_entity_reader *reader)
{
    const rf_level_section *section;rf_level_entity_reader next;uint8_t raw[4];int status;
    if(!level || !reader || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0x30000);if(!section)return RF_NOT_FOUND;
    memset(&next,0,sizeof(next));next.level=level;next.section=*section;
    status=entity_read(&next,raw,4);if(status)return status;next.count=le32(raw);
    if(next.count>(section->size-4)/155)return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_entity_next(rf_level_entity_reader *reader,rf_level_entity *entity)
{
    rf_level_entity_reader r;rf_level_entity value;uint8_t raw[48],flags[17];unsigned i;int status;
    if(!reader || !entity || !reader->level)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    r=*reader;memset(&value,0,sizeof(value));value.offset=r.cursor;
    status=entity_read(&r,raw,4);if(status)return status;value.uid=(int32_t)le32(raw);
    status=entity_string(&r,value.class_name);if(status)return status;
    status=entity_read(&r,raw,48);if(status)return status;
    for(i=0;i<12;++i) {
        uint32_t bits=le32(raw+i*4);float v;
        if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
        memcpy(&v,&bits,4);
        if(i<3)value.position[i]=v;else value.orientation[((i-3)/3+2)%3][(i-3)%3]=v;
    }
    status=entity_string(&r,value.script_name);if(status)return status;
    status=entity_skip(&r,13);if(status)return status; /* editor byte and three relationship integers */
    for(i=0;i<2;++i) {status=entity_string(&r,NULL);if(status)return status;}
    status=entity_skip(&r,29);if(status)return status; /* six bytes, two angles, three bytes, life/armor/FOV */
    /* 464010: first two strings resolve to entity +2a4/+2a8 weapon IDs. */
    for(i=0;i<7;++i) {
        char *name=i==0?value.primary_weapon:i==1?value.secondary_weapon:
            i==3?value.state_animation:i==5?value.skin:NULL;
        status=entity_string(&r,name);if(status)return status;
    }
    status=entity_skip(&r,18);if(status)return status; /* two AI bytes and four reference integers */
    status=entity_read(&r,flags,17);if(status)return status;
    if(flags[16]>1)return RF_FORMAT;
    if(flags[16]) {status=entity_skip(&r,4);if(status)return status;}
    for(i=0;i<2;++i) {status=entity_string(&r,NULL);if(status)return status;}
    value.bytes=r.cursor-value.offset;++r.index;
    if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*entity=value;return RF_OK;
}

void rf_level_owned_entities_close(rf_level_owned_entities *entities)
{
    if(entities) {free(entities->storage);memset(entities,0,sizeof(*entities));}
}
int rf_level_owned_entities_open(const rf_level *level,uint32_t budget,rf_level_owned_entities *result)
{
    rf_level_owned_entities value={0};rf_level_entity_reader reader;rf_level_entity record;
    uint64_t bytes;uint32_t i;uint8_t *cursor,*end;int status;
    if(!level || !result || result->storage || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_level_entities_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    while((status=rf_level_entity_next(&reader,&record))==RF_OK) {
        bytes+=record.bytes;if(bytes>budget)return RF_RANGE;
    }
    if(status!=RF_NOT_FOUND)return status;
    value.allocated_bytes=(uint32_t)bytes;
    if(!value.count) {*result=value;return RF_OK;}
    value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;
    value.items=(rf_level_owned_entity *)value.storage;
    cursor=(uint8_t *)(value.items+value.count);end=(uint8_t *)value.storage+bytes-sizeof(value);
    status=rf_level_entities_begin(level,&reader);if(status)goto failed;
    if(reader.count!=value.count) {status=RF_FORMAT;goto failed;}
    for(i=0;i<value.count;++i) {
        rf_level_owned_entity *item=value.items+i;
        status=rf_level_entity_next(&reader,&item->record);if(status)goto failed;
        if(item->record.bytes>(uint64_t)(end-cursor)) {status=RF_FORMAT;goto failed;}
        item->raw=cursor;
        status=rf_level_read(level,&reader.section,item->record.offset,cursor,item->record.bytes);if(status)goto failed;
        cursor+=item->record.bytes;
    }
    if(cursor!=end) {status=RF_FORMAT;goto failed;}
    *result=value;return RF_OK;
failed:
    rf_level_owned_entities_close(&value);return status;
}

static int entity_raw_skip(uint32_t size,uint32_t *cursor,uint32_t bytes)
{
    if(*cursor>size || bytes>size-*cursor)return RF_RANGE;
    *cursor+=bytes;return RF_OK;
}
static int entity_raw_string(const uint8_t *raw,uint32_t size,uint32_t *cursor)
{
    uint32_t start=*cursor,length;int status=entity_raw_skip(size,cursor,2);if(status)return status;
    length=raw[start]|(uint32_t)raw[start+1]<<8;
    return entity_raw_skip(size,cursor,length);
}
static int entity_spawn_read(const rf_level_owned_entity *entity,rf_level_entity_spawn *result,uint32_t check_uid)
{
    rf_level_entity_spawn value;const uint8_t *raw;uint32_t cursor=0,size,start,i;int status;
    if(!entity || !result || !entity->raw)return RF_RANGE;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_skip(size,&cursor,4);if(status)return status;
    if(check_uid && le32(raw)!=(uint32_t)entity->record.uid)return RF_FORMAT;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    status=entity_raw_skip(size,&cursor,48);if(status)return status;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    start=cursor;status=entity_raw_skip(size,&cursor,13);if(status)return status;
    value.relationship_51c=le32(raw+start+1);value.friendliness=le32(raw+start+5);
    value.byte_28=raw[start+9];
    for(i=0;i<2;++i) {status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    status=entity_raw_skip(size,&cursor,29);if(status)return status;
    for(i=0;i<7;++i) {status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    start=cursor;status=entity_raw_skip(size,&cursor,18);if(status)return status;
    /* v180: two AI bytes, empty scripted-action count, then host UID.
     * Original 4643da reads it (since v98, default -1); 464dab stores +750.
     * Keep unresolved references intact for the post-spawn ownership pass. */
    {uint32_t bits=le32(raw+start+6);memcpy(&value.seat_host_uid,&bits,4);}
    start=cursor;status=entity_raw_skip(size,&cursor,17);if(status)return status;
    value.creation_flags=(raw[start+1]?2u:0u)|(raw[start+15]?4u:0u);
    /* 464455 -> 4648a3: the fourth authored entity switch sets +810 bit22. */
    value.endgame_if_killed=raw[start+3]==1;
    if(raw[start+16]>1)return RF_FORMAT;
    if(raw[start+16]) {status=entity_raw_skip(size,&cursor,4);if(status)return status;}
    for(i=0;i<2;++i) {status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    if(cursor!=size)return RF_FORMAT;
    *result=value;return RF_OK;
}

int rf_level_entity_spawn_read(const rf_level_owned_entity *entity,rf_level_entity_spawn *result)
{return entity_spawn_read(entity,result,1);}
int rf_level_entity_headlamp_read(const rf_level_owned_entity *entity,uint32_t *enabled)
{
    rf_level_entity_spawn checked;uint32_t at=4,size;int status;
    if(!enabled)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    size=entity->record.bytes;
    status=entity_raw_string(entity->raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(entity->raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(uint32_t i=0;i<2;i++){status=entity_raw_string(entity->raw,size,&at);if(status)return status;}
    if(at>size||size-at<29)return RF_FORMAT;
    *enabled=entity->raw[at+1]==1;return RF_OK;
}

/* Offsets of the fixed blocks between a record's strings: the relationship
 * integers, the 29 early bytes, the 18 AI bytes and the 17 late switches. */
static int entity_raw_blocks(const uint8_t *raw,uint32_t size,uint32_t at[4])
{
    static const uint32_t strings[4]={0,2,7,0},bytes[4]={13,29,18,17};uint32_t cursor=4,i,j;int status;
    status=entity_raw_string(raw,size,&cursor);if(!status)status=entity_raw_skip(size,&cursor,48);
    if(!status)status=entity_raw_string(raw,size,&cursor);if(status)return status;
    for(i=0;i<4;i++){
        for(j=0;j<strings[i];j++){status=entity_raw_string(raw,size,&cursor);if(status)return status;}
        at[i]=cursor;status=entity_raw_skip(size,&cursor,bytes[i]);if(status)return status;
    }
    return RF_OK;
}
int rf_level_entity_never_leave_read(const rf_level_owned_entity *entity,uint32_t *locked)
{
    rf_level_entity_spawn checked;uint32_t at[4];int status;
    if(!locked)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    status=entity_raw_blocks(entity->raw,entity->record.bytes,at);if(status)return status;
    *locked=entity->raw[at[3]+12]==1;return RF_OK;
}
static void put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
int rf_level_entities_add_vehicle(const rf_level *level,const char *class_name,int32_t uid,
    const float position[3],const float orientation[9],uint32_t locked,uint32_t budget,void **data,uint32_t *bytes)
{
    rf_level_entity_reader reader;rf_level_entity record,source={0};uint8_t *out,*p;uint32_t at[4],i,bits,found=0,size;int status;
    if(!level||!class_name||!position||!orientation||!data||!bytes||uid<=0)return RF_RANGE;
    for(i=0;i<12;i++)if(!isfinite(i<3?position[i]:orientation[i-3]))return RF_FORMAT;
    status=rf_level_entities_begin(level,&reader);if(status)return status;
    size=reader.section.size;
    while((status=rf_level_entity_next(&reader,&record))==RF_OK){
        if(record.uid==uid)return RF_FORMAT;
        if(!found&&!strcmp(record.class_name,class_name)){source=record;found=1;}
    }
    if(status!=RF_NOT_FOUND)return status;if(!found)return RF_NOT_FOUND;
    if(size>budget||source.bytes>budget-size)return RF_RANGE;
    out=malloc((size_t)size+source.bytes);if(!out)return RF_IO;
    status=rf_level_read(level,&reader.section,0,out,size);if(status){free(out);return status;}
    p=out+size;memcpy(p,out+source.offset,source.bytes);
    status=entity_raw_blocks(p,source.bytes,at);if(status){free(out);return status;}
    put32(out,reader.count+1);put32(p,(uint32_t)uid);
    i=4+2+(p[4]|(uint32_t)p[5]<<8); /* position and matrix follow the class name */
    for(uint32_t k=0;k<12;k++){
        const float v=k<3?position[k]:orientation[((k-3)/3+2)%3*3+(k-3)%3];
        memcpy(&bits,&v,4);put32(p+i+k*4,bits);
    }
    put32(p+at[0]+5,1);                 /* friendly to the player */
    memset(p+at[1]+1,0,5);              /* no early switches, so no pilot of its own */
    {const float full=-1;memcpy(&bits,&full,4);put32(p+at[1]+17,bits);put32(p+at[1]+21,bits);}
    p[at[2]]=1;                         /* waiting */
    for(i=0;i<3;i++)put32(p+at[2]+6+i*4,UINT32_MAX); /* no host, alert or event link */
    p[at[3]+1]=p[at[3]+3]=0;p[at[3]+12]=locked?1:0;   /* visible, not mission critical */
    *data=out;*bytes=size+source.bytes;return RF_OK;
}

int rf_level_entity_camera_read(const rf_level_owned_entity *entity,rf_level_entity_camera *result)
{
    rf_level_entity_spawn checked;rf_level_entity_camera value;const uint8_t *raw;uint32_t at=4,size,start,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    start=at;status=entity_raw_skip(size,&at,29);if(status)return status;
    value.minimum_yaw=(int32_t)le32(raw+start+6);value.maximum_yaw=(int32_t)le32(raw+start+10);
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    start=at;status=entity_raw_skip(size,&at,18);if(status)return status;
    value.alert_uid=le32(raw+start+10);value.event_uid=le32(raw+start+14);
    *result=value;return RF_OK;
}
int rf_level_entity_ai_read(const rf_level_owned_entity *entity,rf_level_entity_ai *result)
{
    rf_level_entity_spawn checked;rf_level_entity_ai value;
    const uint8_t *raw;uint32_t cursor=4,size,start,bits,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    status=entity_raw_skip(size,&cursor,48);if(status)return status;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    status=entity_raw_skip(size,&cursor,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    start=cursor;status=entity_raw_skip(size,&cursor,29);if(status)return status;
    value.enabled=raw[start+1]==1;bits=le32(raw+start+25);memcpy(&value.fov_degrees,&bits,4);
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    start=cursor;status=entity_raw_skip(size,&cursor,18);if(status)return status;
    value.mode=raw[start];value.attack_style=raw[start+1];*result=value;return RF_OK;
}

int rf_level_entity_chatter_flags_read(const rf_level_owned_entity *entity,uint32_t *flags)
{
    rf_level_entity_spawn checked;const uint8_t *raw;uint32_t at=4,size,start;int status;
    if(!flags)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(uint32_t i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(uint32_t i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    *flags=(raw[start+5]==1?1u:0u)|(raw[start+6]==1?2u:0u)|(raw[start+13]!=0?4u:0u);
    return RF_OK;
}

int rf_level_entity_run_read(const rf_level_owned_entity *entity,uint32_t *run)
{
    rf_level_entity_spawn checked;const uint8_t *raw;uint32_t at=4,size,start,i;int status;
    if(!run)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    *run=raw[start]==1;return RF_OK;
}
int rf_level_entity_switches_read(const rf_level_owned_entity *entity,uint32_t *switches)
{
    rf_level_entity_spawn checked;const uint8_t *raw,*early,*late;uint32_t at=4,size,i;int status;
    if(!switches)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    early=raw+at;status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    late=raw+at;status=entity_raw_skip(size,&at,17);if(status)return status;
    *switches=(early[2]==1?RF_ENTITY_SWITCH_READY:0u)|(early[3]==1?RF_ENTITY_SWITCH_ONLY_PLAYER:0u)|
        (early[4]==1?RF_ENTITY_SWITCH_HOLSTERED:0u)|(early[5]==1?RF_ENTITY_SWITCH_DEAF:0u)|
        (early[14]==1?RF_ENTITY_SWITCH_IGNORE_TERRAIN:0u)|(late[9]==1?RF_ENTITY_SWITCH_PERFECT_AIM:0u)|
        (late[10]==1?RF_ENTITY_SWITCH_KEEP_CORPSE:0u)|(late[11]==1?RF_ENTITY_SWITCH_NEVER_FLEE:0u)|
        (late[12]!=0?RF_ENTITY_SWITCH_NEVER_LEAVE:0u)|(late[14]==1?RF_ENTITY_SWITCH_FADE_CORPSE:0u)|(late[2]==1?RF_ENTITY_SWITCH_HELMET:0u);
    return RF_OK;
}
int rf_level_entity_corpse_pose_read(const rf_level_owned_entity *entity,char result[RF_LEVEL_NAME_CAPACITY])
{
    rf_level_entity_spawn checked;const uint8_t *raw;uint32_t at=4,size,start,length,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<4;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    start=at;status=entity_raw_string(raw,size,&at);if(status)return status;
    length=at-start-2;
    if(length>=RF_LEVEL_NAME_CAPACITY)return RF_RANGE;
    if(memchr(raw+start+2,0,length))return RF_FORMAT;
    memcpy(result,raw+start+2,length);result[length]=0;return RF_OK;
}
int rf_level_entity_cower_read(const rf_level_owned_entity *entity,uint32_t *cower)
{
    rf_level_entity_spawn checked;const uint8_t *raw;uint32_t at=4,size,start,i;int status;
    if(!cower)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    *cower=raw[start+4]==1;return RF_OK;
}

int rf_level_entity_combat_range_read(const rf_level_owned_entity *entity,
    rf_level_entity_combat_range *result)
{
    rf_level_entity_spawn checked;rf_level_entity_combat_range value={0,15.f};
    const uint8_t *raw;uint32_t at=4,size,start,bits;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(uint32_t i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(uint32_t i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    value.enabled=raw[start+16];
    if(value.enabled){
        start=at;status=entity_raw_skip(size,&at,4);if(status)return status;
        bits=le32(raw+start);memcpy(&value.range,&bits,4);
        if(!isfinite(value.range)||value.range<=0||value.range>1000000.f)return RF_RANGE;
    }
    *result=value;return RF_OK;
}

int rf_level_entity_hands_read(const rf_level_owned_entity *entity,char result[2][RF_LEVEL_NAME_CAPACITY])
{
    rf_level_entity_spawn checked;char value[2][RF_LEVEL_NAME_CAPACITY]={{0}};
    const uint8_t *raw;uint32_t at=4,size,start,length,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    if(raw[start+16]){status=entity_raw_skip(size,&at,4);if(status)return status;}
    for(i=0;i<2;i++){
        start=at;status=entity_raw_string(raw,size,&at);if(status)return status;
        length=raw[start]|(uint32_t)raw[start+1]<<8;
        if(length>=RF_LEVEL_NAME_CAPACITY||memchr(raw+start+2,0,length))return RF_FORMAT;
        memcpy(value[i],raw+start+2,length);value[i][length]=0;
    }
    memcpy(result,value,sizeof(value));return RF_OK;
}
int rf_level_entity_waypoint_read(const rf_level_owned_entity *entity,char result[2][RF_LEVEL_NAME_CAPACITY])
{
    rf_level_entity_spawn checked;char value[2][RF_LEVEL_NAME_CAPACITY]={{0}};
    const uint8_t *raw;uint32_t at=4,size,start,length,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){
        start=at;status=entity_raw_string(raw,size,&at);if(status)return status;
        length=raw[start]|(uint32_t)raw[start+1]<<8;
        if(length>=RF_LEVEL_NAME_CAPACITY||memchr(raw+start+2,0,length))return RF_FORMAT;
        memcpy(value[i],raw+start+2,length);value[i][length]=0;
    }
    memcpy(result,value,sizeof(value));return RF_OK;
}

int rf_level_entity_held_clutter_read(const rf_level_owned_entity *entity,char result[2][RF_LEVEL_NAME_CAPACITY])
{
    rf_level_entity_spawn checked;char value[2][RF_LEVEL_NAME_CAPACITY];
    const uint8_t *raw;uint32_t at=4,size,start,length,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<7;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,18);if(status)return status;
    start=at;status=entity_raw_skip(size,&at,17);if(status)return status;
    if(raw[start+16]){status=entity_raw_skip(size,&at,4);if(status)return status;}
    memset(value,0,sizeof(value));
    for(i=0;i<2;i++){
        start=at;status=entity_raw_string(raw,size,&at);if(status)return status;length=at-start-2;
        if(length>=RF_LEVEL_NAME_CAPACITY)return RF_RANGE;
        if(memchr(raw+start+2,0,length))return RF_FORMAT;
        memcpy(value[i],raw+start+2,length);
    }
    if(at!=size)return RF_FORMAT;
    memcpy(result,value,sizeof(value));return RF_OK;
}

int rf_level_entity_vitals_read(const rf_level_owned_entity *entity,rf_level_entity_vitals *result)
{
    rf_level_entity_spawn checked;rf_level_entity_vitals value;
    const uint8_t *raw;uint32_t cursor=4,size,start,bits,i;int status;
    if(!result)return RF_RANGE;
    /* Preserve authored raw data when DEV construction remaps the cached UID.
     * Reuse complete span/optional-flag/exhaustion validation without UID equality. */
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    status=entity_raw_skip(size,&cursor,48);if(status)return status;
    status=entity_raw_string(raw,size,&cursor);if(status)return status;
    status=entity_raw_skip(size,&cursor,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&cursor);if(status)return status;}
    start=cursor;status=entity_raw_skip(size,&cursor,29);if(status)return status;
    /* 464010 local_dc/local_e4: six bytes, two words, three bytes, floats. */
    bits=le32(raw+start+17);memcpy(&value.health,&bits,4);
    bits=le32(raw+start+21);memcpy(&value.armor,&bits,4);
    if(!isfinite(value.health) || !isfinite(value.armor))return RF_FORMAT;
    *result=value;return RF_OK;
}

int rf_level_entity_death_item_read(const rf_level_owned_entity *entity,char result[RF_LEVEL_NAME_CAPACITY])
{
    rf_level_entity_spawn checked;const uint8_t *raw;uint32_t at=4,size,start,length,i;int status;
    if(!result)return RF_RANGE;
    status=entity_spawn_read(entity,&checked,0);if(status)return status;
    raw=entity->raw;size=entity->record.bytes;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,48);if(status)return status;
    status=entity_raw_string(raw,size,&at);if(status)return status;
    status=entity_raw_skip(size,&at,13);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    status=entity_raw_skip(size,&at,29);if(status)return status;
    for(i=0;i<2;i++){status=entity_raw_string(raw,size,&at);if(status)return status;}
    start=at;status=entity_raw_string(raw,size,&at);if(status)return status;
    length=at-start-2;
    if(length>=RF_LEVEL_NAME_CAPACITY)return RF_RANGE;
    if(memchr(raw+start+2,0,length))return RF_FORMAT;
    memcpy(result,raw+start+2,length);result[length]=0;return RF_OK;
}

static int read_at(rf_level *level, uint32_t *cursor, void *data, uint32_t size)
{
    int result = rf_vpp_read(level->archive, &level->entry, *cursor, data, size);
    if (result == RF_OK) *cursor += size;
    return result;
}

static int read_string(rf_level *level, uint32_t *cursor, char *string)
{
    unsigned char raw[2];
    uint32_t length;
    int result = read_at(level, cursor, raw, 2);
    if (result != RF_OK) return result;
    length = raw[0] | (uint32_t)raw[1] << 8;
    if (length >= RF_LEVEL_NAME_CAPACITY) return RF_RANGE;
    result = read_at(level, cursor, string, length);
    if (result != RF_OK) return result;
    if (memchr(string, 0, length)) return RF_FORMAT;
    string[length] = 0;
    return RF_OK;
}

const rf_level_section *rf_level_find(const rf_level *level, uint32_t type)
{
    uint32_t i;
    if (!level || !level->archive) return NULL;
    for (i = 0; i < level->section_count; ++i)
        if (level->sections[i].type == type) return &level->sections[i];
    return NULL;
}

int rf_level_read(const rf_level *level, const rf_level_section *section,
                  uint32_t offset, void *data, uint32_t size)
{
    if (!level || !level->archive || !section) return RF_RANGE;
    {
        uint32_t k;
        for (k = 0; k < 4; ++k) if (level->overrides[k].data && section->type == level->overrides[k].type) {
            if (offset > level->overrides[k].size || size > level->overrides[k].size - offset) return RF_RANGE;
            memcpy(data, level->overrides[k].data + offset, size);
            return RF_OK;
        }
    }
    if (offset > section->size || size > section->size - offset ||
        (uint64_t)section->offset + 8 + section->size > level->entry.size) return RF_RANGE;
    return rf_vpp_read(level->archive, &level->entry, section->offset + 8 + offset, data, size);
}

static int load(rf_level *level, rf_vpp *archive, const char *name)
{
    unsigned char raw[48];
    uint32_t cursor = 0, count, player_offset, info_offset, i;
    const rf_level_section *player, *info;
    int result;
    level->archive = archive;
    result = rf_vpp_find(archive, name, &level->entry);
    if (result != RF_OK) return result;
    result = read_at(level, &cursor, raw, 28);
    if (result != RF_OK) return result;
    if (le32(raw) != 0xd4bada55u || le32(raw + 4) != 180) return RF_FORMAT;
    level->version = le32(raw + 4);
    level->timestamp = le32(raw + 8);
    player_offset = le32(raw + 12);
    info_offset = le32(raw + 16);
    count = le32(raw + 20);
    if (count > RF_LEVEL_MAX_SECTIONS) return RF_RANGE;
    result = read_string(level, &cursor, level->name);
    if (result != RF_OK) return result;
    result = read_string(level, &cursor, level->mod);
    if (result != RF_OK) return result;
    for (i = 0; i < count; ++i) {
        rf_level_section *section = &level->sections[i];
        uint32_t j;
        section->offset = cursor;
        result = read_at(level, &cursor, raw, 8);
        if (result != RF_OK) return result;
        section->type = le32(raw);
        section->size = le32(raw + 4);
        if (!section->type || section->size > level->entry.size - cursor) return RF_FORMAT;
        for (j = 0; j < i; ++j)
            if (level->sections[j].type == section->type) return RF_FORMAT;
        cursor += section->size;
    }
    result = read_at(level, &cursor, raw, 8);
    if (result != RF_OK) return result;
    if (le32(raw) != 0 || le32(raw + 4) != 0 || cursor != level->entry.size) return RF_FORMAT;
    level->section_count = count;
    player = rf_level_find(level, 0x70000);
    info = rf_level_find(level, 0x1000000);
    if (!player || !info || player->offset != player_offset || info->offset != info_offset || player->size != 48)
        return RF_FORMAT;
    result = rf_level_read(level, player, 0, raw, 48);
    if (result != RF_OK) return result;
    for (i = 0; i < 12; ++i) {
        uint32_t bits = le32(raw + 4 * i);
        float value;
        if ((bits & 0x7f800000u) == 0x7f800000u) return RF_FORMAT;
        _Static_assert(sizeof(float) == 4, "RFL requires binary32 floats");
        memcpy(&value, &bits, 4);
        if (i < 3) level->player_position[i] = value;
        else level->player_orientation[((i - 3) / 3 + 2) % 3][(i - 3) % 3] = value;
    }
    return RF_OK;
}

int rf_level_geomod_settings_decode(const void *data,uint32_t bytes,rf_level_geomod_settings *out)
{
    const unsigned char *p=data;rf_level_geomod_settings value={0};uint32_t n;
    if(!data || !out)return RF_RANGE;if(bytes<2)return RF_FORMAT;
    n=p[0]+((uint32_t)p[1]<<8);if(n>=sizeof(value.texture))return RF_RANGE;
    if(bytes<6+n || memchr(p+2,0,n))return RF_FORMAT;
    memcpy(value.texture,p+2,n);p+=2+n;
    value.hardness=p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
    *out=value;return RF_OK;
}
int rf_level_geomod_settings_read(const rf_level *level,rf_level_geomod_settings *out)
{
    const rf_level_section *section;unsigned char data[69];uint32_t n;int status;
    if(!level || !out || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0x900);if(!section)return RF_NOT_FOUND;
    status=rf_level_read(level,section,0,data,2);if(status)return status;
    n=data[0]+((uint32_t)data[1]<<8);if(n>=64)return RF_RANGE;
    status=rf_level_read(level,section,2,data+2,n+4);if(status)return status;
    return rf_level_geomod_settings_decode(data,n+6,out);
}
int rf_level_lighting_read(const rf_level *level,rf_level_lighting *out)
{
    const rf_level_section *section;unsigned char length[2],data[5];uint32_t at;int status;
    rf_level_lighting value;
    if(!level || !out || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0x900);if(!section)return RF_NOT_FOUND;
    status=rf_level_read(level,section,0,length,2);if(status)return status;
    at=6u+length[0]+((uint32_t)length[1]<<8);
    status=rf_level_read(level,section,at,data,5);if(status)return status;
    memcpy(value.color,data,4);value.directional=data[4];*out=value;return RF_OK;
}
int rf_level_fog_read(const rf_level *level,rf_level_fog *out)
{
    const rf_level_section *section;unsigned char length[2],data[12];uint32_t at;int status;rf_level_fog value;
    if(!level || !out || level->version!=180)return RF_RANGE;
    section=rf_level_find(level,0x900);if(!section)return RF_NOT_FOUND;
    status=rf_level_read(level,section,0,length,2);if(status)return status;
    at=11u+length[0]+((uint32_t)length[1]<<8); /* name, hardness, light colour, directional */
    status=rf_level_read(level,section,at,data,12);if(status)return status;
    memcpy(value.color,data,4);memcpy(&value.near_distance,data+4,4);memcpy(&value.far_distance,data+8,4);
    if(!isfinite(value.near_distance) || !isfinite(value.far_distance))return RF_FORMAT;
    value.kept=value.far_distance;*out=value;return RF_OK;
}
void rf_level_fog_state(rf_level_fog *fog,uint32_t on)
{
    if(on)fog->far_distance=fog->kept;
    else if(fog->far_distance!=-1.0f){fog->kept=fog->far_distance;fog->far_distance=-1.0f;}
}

int rf_level_override_section(rf_level *level,uint32_t type,const void *data,uint32_t size)
{
    uint32_t i, k;
    if (!level || !data || !size) return RF_RANGE;
    for (k = 0; k < 4 && level->overrides[k].data && level->overrides[k].type != type; ++k) {}
    if (k == 4) return RF_RANGE;
    for (i = 0; i < level->section_count && level->sections[i].type != type; ++i) {}
    if (i == level->section_count) {
        if (i >= RF_LEVEL_MAX_SECTIONS) return RF_RANGE;
        level->sections[i].type = type;level->sections[i].offset = 0;++level->section_count;
    }
    level->sections[i].size = size;
    level->overrides[k].data = data;level->overrides[k].type = type;level->overrides[k].size = size;
    return RF_OK;
}
int rf_level_open(rf_level *level, rf_vpp *archive, const char *name)
{
    int result;
    if (!level) return RF_RANGE;
    memset(level, 0, sizeof(*level));
    if (!archive || !name) return RF_RANGE;
    result = load(level, archive, name);
    if (result != RF_OK) memset(level, 0, sizeof(*level));
    return result;
}

/* Bounded v180 moving-group file reader, separate from runtime controllers. */
static int group_read(rf_level_group_reader *r,void *out,uint32_t size)
{
    int status;
    if(r->cursor>r->section.size || size>r->section.size-r->cursor)return RF_FORMAT;
    status=rf_level_read(r->level,&r->section,r->cursor,out,size);
    if(!status)r->cursor+=size;
    return status;
}
static int group_number(rf_level_group_reader *r,uint32_t *out)
{
    unsigned char raw[4];int status=group_read(r,raw,4);if(!status)*out=le32(raw);return status;
}
static int navigation_scan(rf_level_group_reader r,uint32_t count,
    rf_level_owned_navigation *out,uint32_t *words,uint32_t capacity)
{
    uint32_t i,j,k,n,value,total=0,used=0;uint8_t byte,ignored[3];int status;
    uint32_t *pool=out?(uint32_t *)(out->references+count):NULL;
    for(i=0;i<count;++i) {
        rf_level_navigation_node node={0};float radius,height,extra;
        if((status=group_number(&r,&node.uid)) || (status=group_read(&r,&byte,1)) ||
            (status=group_read(&r,&height,4)) || (status=group_read(&r,node.candidate.position,12)) ||
            (status=group_read(&r,&radius,4)) || (status=group_number(&r,&node.candidate.word_040)) ||
            (status=group_read(&r,&byte,1)))return status;
        node.oriented=byte!=0;
        if(node.oriented && (status=group_read(&r,node.orientation,36)))return status;
        if((status=group_read(&r,ignored,3)) || (status=group_read(&r,&extra,4)) ||
            (status=group_number(&r,&n)))return status;
        if(n>(r.section.size-r.cursor)/4 || n>UINT32_MAX-total)return RF_FORMAT;
        total+=n;if(out && total>capacity)return RF_FORMAT;
        node.candidate.radius=radius;node.candidate.height=height;
        memcpy(&node.candidate.retained_018,&radius,4);
        memcpy(node.candidate.retained_024,&extra,4);
        node.tag_count=n;node.tags=out && n?pool+used:NULL;
        for(j=0;j<n;++j) {
            if((status=group_number(&r,&value)))return status;
            if(out)pool[used++]=value;
        }
        if(out) {
            out->nodes[i]=node;out->references[i].candidate=&out->nodes[i].candidate;
            out->references[i].order_key=i;
        }
    }
    for(i=0;i<count;++i) {
        uint32_t begin=used;
        if((status=group_read(&r,&byte,1)))return status;
        n=byte;if(n>UINT32_MAX-total)return RF_FORMAT;
        total+=n;if(out && total>capacity)return RF_FORMAT;
        for(j=0;j<n;++j) {
            if((status=group_number(&r,&value)))return status;
            if(out && value<count) {
                for(k=begin;k<used && pool[k]!=value;++k) {}
                if(k==used)pool[used++]=value;
            }
        }
        if(out) {
            out->references[i].neighbor_count=used-begin;
            out->references[i].neighbors=used!=begin?pool+begin:NULL;
        }
    }
    if(r.cursor!=r.section.size)return RF_FORMAT;
    *words=total;return RF_OK;
}
void rf_level_owned_navigation_close(rf_level_owned_navigation *navigation)
{
    if(navigation){free(navigation->storage);memset(navigation,0,sizeof(*navigation));}
}
int rf_level_owned_navigation_open(const rf_level *level,uint32_t budget,
    rf_level_owned_navigation *result)
{
    rf_level_owned_navigation next={0};rf_level_group_reader reader={0};
    const rf_level_section *section;uint32_t words,second_words;uint64_t bytes;int status;
    if(!level || !result || result->storage || result->nodes || result->references ||
        result->count || result->allocated_bytes)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x20000);if(!section)return RF_NOT_FOUND;
    reader.level=level;reader.section=*section;
    if((status=group_number(&reader,&next.count)))return status;
    if(next.count>(section->size-reader.cursor)/42)return RF_FORMAT;
    if((status=navigation_scan(reader,next.count,NULL,&words,0)))return status;
    bytes=sizeof(next)+(uint64_t)next.count*(sizeof(*next.nodes)+sizeof(*next.references))+
        (uint64_t)words*4;
    if(bytes>budget)return RF_RANGE;
    next.allocated_bytes=(uint32_t)bytes;
    if(next.count) {
        next.storage=calloc(1,(size_t)(bytes-sizeof(next)));
        if(!next.storage)return RF_RANGE;
        next.nodes=next.storage;next.references=(rf_entity_navigation_reference *)(next.nodes+next.count);
        status=navigation_scan(reader,next.count,&next,&second_words,words);
        if(status || second_words!=words) {
            rf_level_owned_navigation_close(&next);return status?status:RF_FORMAT;
        }
    }
    *result=next;return RF_OK;
}
void rf_level_navigation_workspace_close(rf_level_navigation_workspace *workspace)
{if(workspace){free(workspace->storage);memset(workspace,0,sizeof(*workspace));}}
int rf_level_navigation_workspace_open(const rf_level_owned_navigation *source,uint32_t budget,
    rf_level_navigation_workspace *result)
{
    rf_level_navigation_workspace next={0};uint64_t words=2,bytes;uint32_t i,j,n,*pool;
    if(!source || !result || result->storage || result->references || result->adjacency || result->scratch ||
       result->count || result->allocated_bytes || source->count>65534 || (source->count && !source->references))return RF_RANGE;
    n=source->count+2;
    for(i=0;i<source->count;++i){
        const rf_entity_navigation_reference *ref=source->references+i;
        if(!ref->candidate || (ref->neighbor_count && !ref->neighbors))return RF_RANGE;
        for(j=0;j<ref->neighbor_count;++j)if(ref->neighbors[j]>=source->count)return RF_FORMAT;
        words+=(uint64_t)ref->neighbor_count+2;
    }
    bytes=sizeof(next)+(uint64_t)n*(sizeof(*next.references)+sizeof(*next.adjacency)+sizeof(*next.scratch))+words*4;
    if(bytes>budget)return RF_RANGE;
    next.storage=calloc(1,(size_t)(bytes-sizeof(next)));if(!next.storage)return RF_RANGE;
    next.references=next.storage;next.adjacency=(rf_entity_navigation_token_list *)(next.references+n);
    next.scratch=(uint32_t *)(next.adjacency+n);pool=next.scratch+n;
    next.count=source->count;next.allocated_bytes=(uint32_t)bytes;
    for(i=0;i<n;++i){
        uint32_t count=i<source->count?source->references[i].neighbor_count:0;
        uint32_t capacity=i<source->count?count+2:(i==source->count+1?2:0);
        next.references[i].candidate=i<source->count?source->references[i].candidate:NULL;
        next.references[i].order_key=i+1;
        next.adjacency[i]=(rf_entity_navigation_token_list){pool,count,capacity};
        next.references[i].neighbors=pool;next.references[i].neighbor_count=count;
        if(count)memcpy(pool,source->references[i].neighbors,count*4);
        pool+=capacity;
    }
    *result=next;return RF_OK;
}
static int clutter_string(rf_level_group_reader *r,char **names,uint32_t *remaining,const char **value)
{
    unsigned char raw[2];uint32_t length;int status=group_read(r,raw,2);if(status)return status;
    length=(uint32_t)raw[0]|(uint32_t)raw[1]<<8;
    if(length>r->section.size-r->cursor)return RF_FORMAT;
    if(!names) {
        if(remaining){if(length+1>UINT32_MAX-*remaining)return RF_RANGE;*remaining+=length+1;}
        r->cursor+=length;return RF_OK;
    }
    if(length+1>*remaining)return RF_FORMAT;
    status=group_read(r,*names,length);if(status)return status;
    if(memchr(*names,0,length))return RF_FORMAT;
    (*names)[length]=0;*value=*names;*names+=length+1;*remaining-=length+1;return RF_OK;
}
static int clutter_scan(rf_level_group_reader r,uint32_t count,rf_level_clutter *items,
    const uint8_t *raw,char *names,uint32_t *name_bytes)
{
    uint32_t i,j,begin,ignored;int status;
    for(i=0;i<count;++i) {
        rf_level_clutter node={0};unsigned char byte;float rows[3][3];
        begin=r.cursor;
        if((status=group_number(&r,&node.uid)) ||
            (status=clutter_string(&r,items?&names:NULL,name_bytes,&node.class_name)) ||
            (status=group_read(&r,node.position,12)) || (status=group_read(&r,rows,36)) ||
            (status=clutter_string(&r,items?&names:NULL,name_bytes,&node.name)) ||
            (status=group_read(&r,&byte,1)) || (status=group_number(&r,&node.common_count)))return status;
        /* 465220 reads the basis through 52cac0: file rows are forward, right,
         * up; the runtime basis is right, up, forward. */
        memcpy(node.matrix[0],rows[1],12);memcpy(node.matrix[1],rows[2],12);memcpy(node.matrix[2],rows[0],12);
        node.enabled=byte;node.common_offset=r.cursor-begin;
        if(node.common_count>(r.section.size-r.cursor)/6)return RF_FORMAT;
        for(j=0;j<node.common_count;++j) {
            if((status=clutter_string(&r,NULL,NULL,NULL)) || (status=group_number(&r,&ignored)))return status;
        }
        if((status=clutter_string(&r,items?&names:NULL,name_bytes,&node.resource_name)) ||
            (status=group_number(&r,&node.link_count)))return status;
        node.links_offset=r.cursor-begin;
        if(node.link_count>(r.section.size-r.cursor)/4)return RF_FORMAT;
        r.cursor+=node.link_count*4;node.bytes=r.cursor-begin;
        if(items){node.raw=raw+begin;items[i]=node;}
    }
    return r.cursor==r.section.size?RF_OK:RF_FORMAT;
}
void rf_level_owned_clutter_close(rf_level_owned_clutter *clutter)
{
    if(clutter){free(clutter->storage);memset(clutter,0,sizeof(*clutter));}
}
int rf_level_owned_clutter_open(const rf_level *level,uint32_t budget,rf_level_owned_clutter *result)
{
    rf_level_owned_clutter next={0};rf_level_group_reader reader={0};const rf_level_section *section;
    uint32_t names=0,remaining;uint64_t bytes;uint8_t *raw;int status;
    if(!level || !result || result->storage || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x50000);if(!section)return RF_NOT_FOUND;
    reader.level=level;reader.section=*section;
    if((status=group_number(&reader,&next.count)))return status;
    if(next.count>(section->size-reader.cursor)/67)return RF_FORMAT;
    status=clutter_scan(reader,next.count,NULL,NULL,NULL,&names);if(status)return status;
    bytes=sizeof(next)+(uint64_t)next.count*sizeof(*next.items)+(next.count?section->size:0)+names;
    if(bytes>budget)return RF_RANGE;next.allocated_bytes=(uint32_t)bytes;
    if(next.count) {
        next.storage=malloc((size_t)(bytes-sizeof(next)));if(!next.storage)return RF_RANGE;
        next.items=next.storage;raw=(uint8_t *)(next.items+next.count);remaining=names;
        status=rf_level_read(level,section,0,raw,section->size);
        if(!status)status=clutter_scan(reader,next.count,next.items,raw,(char *)raw+section->size,&remaining);
        if(status || remaining){rf_level_owned_clutter_close(&next);return status?status:RF_FORMAT;}
    }
    *result=next;return RF_OK;
}
int rf_level_clutter_link(const rf_level_clutter *clutter,uint32_t index,uint32_t *result)
{
    if(!clutter || !result || !clutter->raw || index>=clutter->link_count)return RF_RANGE;
    if(clutter->links_offset>clutter->bytes || clutter->link_count>(clutter->bytes-clutter->links_offset)/4)return RF_FORMAT;
    *result=le32(clutter->raw+clutter->links_offset+index*4);return RF_OK;
}
static int group_string(rf_level_group_reader *r,char out[256])
{
    unsigned char raw[2];uint32_t size;int status=group_read(r,raw,2);if(status)return status;
    size=raw[0]|(uint32_t)raw[1]<<8;if(size>=256)return RF_RANGE;
    status=group_read(r,out,size);if(status)return status;
    if(memchr(out,0,size))return RF_FORMAT;
    out[size]=0;return RF_OK;
}
static int group_floats(rf_level_group_reader *r,float *out,uint32_t count)
{
    uint32_t i,bits;int status;
    for(i=0;i<count;i++) {
        status=group_number(r,&bits);if(status)return status;
        if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
        memcpy(out+i,&bits,4);
    }
    return RF_OK;
}
static int trigger_byte(rf_level_trigger_reader *r,uint32_t *out)
{
    unsigned char byte;int status=group_read(r,&byte,1);if(!status)*out=byte;return status;
}
int rf_level_ambient_begin(const rf_level *level,rf_level_ambient_reader *reader)
{
    rf_level_ambient_reader next={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x500);if(!section)return RF_NOT_FOUND;
    next.level=level;next.section=*section;
    status=group_number(&next,&next.count);if(status)return status;
    if((uint64_t)next.count*35>section->size-next.cursor ||
        (!next.count && next.cursor!=section->size))return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_ambient_next(rf_level_ambient_reader *reader,rf_level_ambient_sound *record)
{
    rf_level_ambient_reader next;rf_level_ambient_sound value={0};int status;
    if(!reader || !record || !reader->level || reader->section.type!=0x500)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    next=*reader;value.offset=next.cursor;
    if((status=group_number(&next,&value.uid)) || (status=group_floats(&next,value.position,3)) ||
        (status=trigger_byte(&next,&value.header_byte)) || (status=group_string(&next,value.name)) ||
        (status=group_floats(&next,&value.near_distance,1)) || (status=group_floats(&next,&value.volume,1)) ||
        (status=group_floats(&next,&value.rolloff,1)) || (status=group_number(&next,&value.flags)))return status;
    value.bytes=next.cursor-value.offset;++next.index;
    if(next.index==next.count && next.cursor!=next.section.size)return RF_FORMAT;
    *reader=next;*record=value;return RF_OK;
}
void rf_level_owned_ambient_close(rf_level_owned_ambient *sounds)
{
    if(sounds){free(sounds->items);memset(sounds,0,sizeof(*sounds));}
}
int rf_level_owned_ambient_open(const rf_level *level,uint32_t budget,rf_level_owned_ambient *result)
{
    rf_level_owned_ambient value={0};rf_level_ambient_reader reader;
    uint64_t bytes;uint32_t i;int status;
    if(!level || !result || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_level_ambient_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    value.allocated_bytes=(uint32_t)bytes;
    if(value.count) {
        value.items=calloc(value.count,sizeof(*value.items));if(!value.items)return RF_RANGE;
        for(i=0;i<value.count;++i) {
            status=rf_level_ambient_next(&reader,value.items+i);
            if(status){rf_level_owned_ambient_close(&value);return status;}
        }
    }
    *result=value;return RF_OK;
}
int rf_level_forces_begin(const rf_level *level,rf_level_force_reader *reader)
{
    rf_level_force_reader next={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x1100);if(!section)return RF_NOT_FOUND;
    next.level=level;next.section=*section;
    status=group_number(&next,&next.count);if(status)return status;
    if((uint64_t)next.count*73>section->size-next.cursor ||
        (!next.count && next.cursor!=section->size))return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_force_next(rf_level_force_reader *reader,rf_level_force_region *record)
{
    rf_level_force_reader next;rf_level_force_region value={0};int status;
    if(!reader || !record || !reader->level || reader->section.type!=0x1100)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    next=*reader;value.offset=next.cursor;
    if((status=group_number(&next,&value.uid)) || (status=group_string(&next,value.name)) ||
        (status=group_floats(&next,value.position,3)) || (status=group_floats(&next,value.orientation_disk,9)) ||
        (status=group_string(&next,value.label)) || (status=trigger_byte(&next,&value.header_byte)) ||
        (status=group_number(&next,&value.shape)))return status;
    if(value.shape<1 || value.shape>3)return RF_FORMAT;
    if((status=group_floats(&next,value.extent,value.shape==1?1:3)) ||
        (status=group_floats(&next,&value.strength,1)) || (status=group_number(&next,&value.flags)))return status;
    value.bytes=next.cursor-value.offset;++next.index;
    if(next.index==next.count && next.cursor!=next.section.size)return RF_FORMAT;
    *reader=next;*record=value;return RF_OK;
}
void rf_level_owned_forces_close(rf_level_owned_forces *forces)
{
    if(forces) {free(forces->items);memset(forces,0,sizeof(*forces));}
}
int rf_level_owned_forces_open(const rf_level *level,uint32_t budget,rf_level_owned_forces *result)
{
    rf_level_owned_forces value={0};rf_level_force_reader reader;
    uint64_t bytes;uint32_t i;int status;
    if(!level || !result || result->items || result->count || result->allocated_bytes)return RF_RANGE;
    status=rf_level_forces_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    value.allocated_bytes=(uint32_t)bytes;
    if(value.count) {
        value.items=calloc(value.count,sizeof(*value.items));if(!value.items)return RF_RANGE;
        for(i=0;i<value.count;++i) {
            status=rf_level_force_next(&reader,value.items+i);
            if(status) {rf_level_owned_forces_close(&value);return status;}
        }
    }
    *result=value;return RF_OK;
}
/* 463210, version-180 records. Its flags always include permanent, oriented
 * and level (0xb). */
int rf_level_decals_begin(const rf_level *level,rf_level_decal_reader *reader)
{
    rf_level_decal_reader next={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x1000);if(!section)return RF_NOT_FOUND;
    next.level=level;next.section=*section;
    status=group_number(&next,&next.count);if(status)return status;
    if((uint64_t)next.count*84>section->size-next.cursor || (!next.count && next.cursor!=section->size))return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_decal_next(rf_level_decal_reader *reader,rf_level_decal *record)
{
    rf_level_decal_reader next;rf_level_decal value={0};char text[256];float disk[9];uint32_t i,mode,byte;int status;
    if(!reader || !record || !reader->level || reader->section.type!=0x1000)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    next=*reader;
    if((status=group_number(&next,&value.uid)) || (status=group_string(&next,text)) ||
        (status=group_floats(&next,value.position,3)) || (status=group_floats(&next,disk,9)) ||
        (status=group_string(&next,text)) || (status=trigger_byte(&next,&byte)) ||
        (status=group_floats(&next,value.extent,3)) || (status=group_string(&next,value.bitmap)) ||
        (status=group_number(&next,&value.alpha)) || (status=trigger_byte(&next,&byte)) ||
        (status=group_number(&next,&mode)) || (status=group_floats(&next,&value.tiling,1)))return status;
    for(i=0;i<9;i++)value.basis[i]=disk[(i+3)%9];
    value.flags=RF_DECAL_PERMANENT|RF_DECAL_ORIENTED|RF_DECAL_LEVEL|(byte?RF_DECAL_SELF_LIT:0u)|
        (mode==1?RF_DECAL_TILE_U:mode==2?RF_DECAL_TILE_V:0u);
    value.alpha&=255u;++next.index;
    if(next.index==next.count && next.cursor!=next.section.size)return RF_FORMAT;
    *reader=next;*record=value;return RF_OK;
}
int rf_level_triggers_begin(const rf_level *level,rf_level_trigger_reader *reader)
{
    rf_level_trigger_reader next={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x60000);if(!section)return RF_NOT_FOUND;
    next.level=level;next.section=*section;
    status=group_number(&next,&next.count);if(status)return status;
    if((uint64_t)next.count*4>section->size-next.cursor || (!next.count && next.cursor!=section->size))return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_trigger_next(rf_level_trigger_reader *reader,rf_level_trigger *trigger)
{
    rf_level_trigger_reader next;rf_level_trigger value={0};uint32_t i;int status;
    if(!reader || !trigger || !reader->level || reader->section.type!=0x60000)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    next=*reader;value.offset=next.cursor;
    if((status=group_number(&next,&value.uid)) || (status=group_string(&next,value.name)) ||
        (status=trigger_byte(&next,&value.header_byte)) || (status=group_number(&next,&value.shape)) ||
        (status=group_floats(&next,&value.timing,1)) || (status=group_number(&next,&value.unknown_word)) ||
        (status=trigger_byte(&next,&value.flags[0])) || (status=group_string(&next,value.script)) ||
        (status=trigger_byte(&next,&value.flags[1])) || (status=trigger_byte(&next,&value.value_byte)))return status;
    for(i=2;i<5;++i)if((status=trigger_byte(&next,value.flags+i)))return status;
    if((status=group_floats(&next,value.position,3)))return status;
    if(value.shape==0) {
        if((status=group_floats(&next,&value.radius,1)))return status;
    } else if(value.shape==1) {
        if((status=group_floats(&next,value.orientation_disk,9)) || (status=group_floats(&next,value.dimensions_disk,3)) ||
            (status=trigger_byte(&next,&value.box_flag)))return status;
    } else return RF_FORMAT;
    for(i=0;i<3;++i)if((status=group_number(&next,value.fields+i)))return status;
    if((status=trigger_byte(&next,&value.tail_flag)) || (status=group_floats(&next,value.values,2)) ||
        (status=group_number(&next,&value.tail_word)) || (status=group_number(&next,&value.link_count)))return status;
    value.link_offset=next.cursor;
    if((uint64_t)value.link_count*4>next.section.size-next.cursor)return RF_FORMAT;
    next.cursor+=value.link_count*4;value.bytes=next.cursor-value.offset;++next.index;
    if(next.index==next.count && next.cursor!=next.section.size)return RF_FORMAT;
    *reader=next;*trigger=value;return RF_OK;
}
int rf_level_trigger_link(const rf_level *level,const rf_level_trigger *trigger,uint32_t index,uint32_t *uid)
{
    const rf_level_section *section;unsigned char raw[4];uint64_t offset;int status;
    if(!level || !trigger || !uid || index>=trigger->link_count)return RF_RANGE;
    section=rf_level_find(level,0x60000);if(!section)return RF_NOT_FOUND;
    offset=(uint64_t)trigger->link_offset+(uint64_t)index*4;
    if(offset>section->size || section->size-offset<4)return RF_RANGE;
    status=rf_level_read(level,section,(uint32_t)offset,raw,4);if(!status)*uid=le32(raw);return status;
}
static int group_key(rf_level_group_reader *r,rf_level_group_key *key)
{
    float disk[9];uint32_t i;int status;
    memset(key,0,sizeof(*key));key->offset=r->cursor;
    if((status=group_number(r,&key->uid)) || (status=group_floats(r,key->position,3)) ||
       (status=group_floats(r,disk,9)) || (status=group_string(r,key->label)) ||
       (status=group_read(r,&key->flag,1)) || (status=group_floats(r,key->timing,5)))return status;
    for(i=0;i<9;i++)key->orientation[i/3][i%3]=disk[(i+3)%9];
    for(i=0;i<3;i++)if((status=group_number(r,key->links+i)))return status;
    status=group_floats(r,&key->rotation,1);key->bytes=r->cursor-key->offset;return status;
}
int rf_level_lights_begin(const rf_level *level,rf_level_light_reader *reader)
{
    rf_level_light_reader value={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x300);if(!section)return RF_NOT_FOUND;
    value.level=level;value.section=*section;status=group_number(&value,&value.count);if(status)return status;
    if((uint64_t)value.count*113>section->size-value.cursor || (!value.count && value.cursor!=section->size))return RF_FORMAT;
    *reader=value;return RF_OK;
}
int rf_level_light_next(rf_level_light_reader *reader,rf_level_light *light)
{
    rf_level_light_reader r;rf_level_light value={0};uint8_t byte;int status;
    if(!reader || !reader->level || !light)return RF_RANGE;r=*reader;
    if(r.index>=r.count)return r.index==r.count && r.cursor==r.section.size?RF_NOT_FOUND:RF_FORMAT;
    value.offset=r.cursor;
    if((status=group_number(&r,&value.uid)) || (status=group_string(&r,value.name)) ||
       (status=group_floats(&r,value.position,3)) || (status=group_floats(&r,value.orientation_disk,9)) ||
       (status=group_string(&r,value.script)) || (status=group_read(&r,&byte,1)))return status;
    value.header_byte=byte;
    if((status=group_number(&r,&value.flags)) || (status=group_read(&r,value.color,4)) ||
       (status=group_floats(&r,&value.radius,1)) || (status=group_floats(&r,&value.inner_angle,1)) ||
       (status=group_floats(&r,&value.outer_delta,1)) || (status=group_floats(&r,&value.cone_scale,1)) ||
       (status=group_number(&r,&value.profile)) || (status=group_floats(&r,&value.length,1)) ||
       (status=group_floats(&r,value.cycle,6)))return status;
    value.bytes=r.cursor-value.offset;++r.index;if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*light=value;return RF_OK;
}
int rf_level_emitters_begin(const rf_level *level,rf_level_emitter_reader *reader)
{
    rf_level_emitter_reader value={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0xa00);if(!section)return RF_NOT_FOUND;
    value.level=level;value.section=*section;status=group_number(&value,&value.count);if(status)return status;
    if((uint64_t)value.count*160>section->size-value.cursor)return RF_FORMAT;
    if(!value.count && value.cursor!=section->size)return RF_FORMAT;
    *reader=value;return RF_OK;
}
int rf_level_emitter_next(rf_level_emitter_reader *reader,rf_level_emitter *emitter)
{
    rf_level_emitter_reader r;rf_level_emitter e={0};int status;uint8_t byte;
    if(!reader || !reader->level || !emitter)return RF_RANGE;
    r=*reader;if(r.index>=r.count)return r.cursor==r.section.size?RF_NOT_FOUND:RF_FORMAT;
    e.offset=r.cursor;
#define EM_READ(call) do {status=(call);if(status)return status;} while(0)
    EM_READ(group_number(&r,&e.uid));EM_READ(group_string(&r,e.name));
    EM_READ(group_floats(&r,e.position,3));EM_READ(group_floats(&r,e.orientation_disk,9));
    EM_READ(group_string(&r,e.script));EM_READ(group_read(&r,&byte,1));e.header_byte=byte;
    EM_READ(group_number(&r,&e.header_word));EM_READ(group_floats(&r,&e.spawn_radius,1));
    EM_READ(group_floats(&r,e.unknown_floats,2));EM_READ(group_string(&r,e.bitmap));
    EM_READ(group_floats(&r,e.delay,2));EM_READ(group_floats(&r,e.speed,2));
    EM_READ(group_floats(&r,&e.acceleration,1));EM_READ(group_floats(&r,e.life,2));EM_READ(group_floats(&r,e.radius,2));
    EM_READ(group_floats(&r,&e.growth,1));EM_READ(group_floats(&r,&e.gravity_scale,1));EM_READ(group_floats(&r,&e.cone_angle,1));
    EM_READ(group_read(&r,e.color,4));EM_READ(group_read(&r,e.color_destination,4));
    EM_READ(group_number(&r,&e.emitter_flags));EM_READ(group_number(&r,&e.particle_flags));
    EM_READ(group_read(&r,&byte,1));e.enabled=byte;
    EM_READ(group_floats(&r,e.cycle,4));EM_READ(group_floats(&r,&e.finish_age,1));
#undef EM_READ
    e.bytes=r.cursor-e.offset;r.index++;
    if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *emitter=e;*reader=r;return RF_OK;
}
int rf_level_bolts_begin(const rf_level *level,rf_level_bolt_reader *reader)
{
    rf_level_bolt_reader value={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0xe00);if(!section)return RF_NOT_FOUND;
    value.level=level;value.section=*section;
    status=group_number(&value,&value.count);if(status)return status;
    /* The fixed fields alone consume 108 bytes per record. */
    if((uint64_t)value.count*108>section->size-value.cursor ||
       (!value.count && value.cursor!=section->size))return RF_FORMAT;
    *reader=value;return RF_OK;
}
int rf_level_bolt_next(rf_level_bolt_reader *reader,rf_level_bolt *bolt)
{
    rf_level_bolt_reader r;rf_level_bolt value={0};uint8_t byte;int status;
    if(!reader || !reader->level || !bolt)return RF_RANGE;
    r=*reader;
    if(r.index>=r.count)return r.index==r.count && r.cursor==r.section.size?RF_NOT_FOUND:RF_FORMAT;
    value.offset=r.cursor;
    if((status=group_number(&r,&value.uid)) || (status=group_string(&r,value.name)) ||
       (status=group_floats(&r,value.position,3)) || (status=group_floats(&r,value.orientation_disk,9)) ||
       (status=group_string(&r,value.script)) || (status=group_read(&r,&byte,1)))return status;
    value.header_byte=byte;
    if((status=group_number(&r,&value.target_uid)) || (status=group_floats(&r,value.leading_values,4)) ||
       (status=group_number(&r,&value.mid_word)) || (status=group_floats(&r,value.trailing_values,4)) ||
       (status=group_read(&r,value.color,4)) || (status=group_string(&r,value.bitmap)) ||
       (status=group_number(&r,&value.tail_word)) || (status=group_read(&r,&byte,1)))return status;
    value.enabled=byte;
    value.bytes=r.cursor-value.offset;++r.index;
    if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*bolt=value;return RF_OK;
}
int rf_level_targets_begin(const rf_level *level,rf_level_target_reader *reader)
{
    rf_level_target_reader value={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0xf00);if(!section)return RF_NOT_FOUND;
    value.level=level;value.section=*section;
    status=group_number(&value,&value.count);if(status)return status;
    if((uint64_t)value.count*57>section->size-value.cursor ||
       (!value.count && value.cursor!=section->size))return RF_FORMAT;
    *reader=value;return RF_OK;
}
int rf_level_target_next(rf_level_target_reader *reader,rf_level_target *target)
{
    rf_level_target_reader r;rf_level_target value={0};uint8_t byte;int status;
    if(!reader || !reader->level || !target)return RF_RANGE;
    r=*reader;
    if(r.index>=r.count)return r.index==r.count && r.cursor==r.section.size?RF_NOT_FOUND:RF_FORMAT;
    value.offset=r.cursor;
    if((status=group_number(&r,&value.uid)) || (status=group_string(&r,value.name)) ||
       (status=group_floats(&r,value.position,3)) || (status=group_floats(&r,value.orientation_disk,9)) ||
       (status=group_string(&r,value.script)) || (status=group_read(&r,&byte,1)))return status;
    value.header_byte=byte;value.bytes=r.cursor-value.offset;++r.index;
    if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *reader=r;*target=value;return RF_OK;
}

int rf_level_groups_begin(const rf_level *level,rf_level_group_reader *reader)
{
    rf_level_group_reader value={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x3000);if(!section)return RF_NOT_FOUND;
    value.level=level;value.section=*section;status=group_number(&value,&value.count);if(status)return status;
    if((uint64_t)value.count*48>section->size-value.cursor)return RF_FORMAT;
    if(!value.count && value.cursor!=section->size)return RF_FORMAT;
    *reader=value;return RF_OK;
}
int rf_level_group_next(rf_level_group_reader *reader,rf_level_group *group)
{
    rf_level_group_reader r;rf_level_group g={0};rf_level_group_key key;uint32_t i,j;int status;
    if(!reader || !reader->level || !group)return RF_RANGE;
    r=*reader;
    if(r.index>=r.count)return r.cursor==r.section.size?RF_NOT_FOUND:RF_FORMAT;
    g.offset=r.cursor;
    if((status=group_string(&r,g.name)) || (status=group_read(&r,g.header,2)) ||
       (status=group_number(&r,&g.key_count)))return status;
    g.key_offset=r.cursor;
    if((uint64_t)g.key_count*91>r.section.size-r.cursor)return RF_FORMAT;
    for(i=0;i<g.key_count;i++)if((status=group_key(&r,&key)))return status;
    if((status=group_number(&r,&g.legacy_count)))return status;
    g.legacy_offset=r.cursor;
    if((uint64_t)g.legacy_count*52>r.section.size-r.cursor)return RF_FORMAT;
    for(i=0;i<g.legacy_count;i++) {
        uint32_t uid;float pose[12];
        if((status=group_number(&r,&uid)) || (status=group_floats(&r,pose,12)))return status;
    }
    if((status=group_read(&r,g.flags,6)) || (status=group_number(&r,&g.mode)) ||
       (status=group_number(&r,&g.unknown)))return status;
    for(i=0;i<4;i++)if((status=group_string(&r,g.sounds[i])) || (status=group_floats(&r,&g.sound_values[i],1)))return status;
    for(i=0;i<2;i++) {
        if((status=group_number(&r,g.ids_count+i)))return status;
        g.ids_offset[i]=r.cursor;
        if((uint64_t)g.ids_count[i]*4>r.section.size-r.cursor)return RF_FORMAT;
        for(j=0;j<g.ids_count[i];j++) {uint32_t uid;if((status=group_number(&r,&uid)))return status;}
    }
    g.bytes=r.cursor-g.offset;r.index++;
    if(r.index==r.count && r.cursor!=r.section.size)return RF_FORMAT;
    *group=g;*reader=r;return RF_OK;
}
int rf_level_group_key_at(const rf_level *level,const rf_level_group *group,uint32_t index,rf_level_group_key *key)
{
    rf_level_group_reader r;rf_level_group_key value={0};uint32_t i;int status;
    if(!group || !key || index>=group->key_count)return RF_RANGE;
    status=rf_level_groups_begin(level,&r);if(status)return status;
    r.cursor=group->key_offset;
    for(i=0;i<=index;i++)if((status=group_key(&r,&value)))return status;
    *key=value;return RF_OK;
}
int rf_level_group_id_at(const rf_level *level,const rf_level_group *group,uint32_t list,uint32_t index,uint32_t *uid)
{
    rf_level_group_reader r;uint64_t offset;uint32_t value;int status;
    if(!group || !uid || list>=2 || index>=group->ids_count[list])return RF_RANGE;
    status=rf_level_groups_begin(level,&r);if(status)return status;
    offset=(uint64_t)group->ids_offset[list]+(uint64_t)index*4;
    if(offset>r.section.size)return RF_FORMAT;
    r.cursor=(uint32_t)offset;status=group_number(&r,&value);if(!status)*uid=value;return status;
}

void rf_level_owned_groups_close(rf_level_owned_groups *groups)
{
    if(groups) {free(groups->storage);memset(groups,0,sizeof(*groups));}
}
int rf_level_owned_groups_open(const rf_level *level,uint32_t budget,rf_level_owned_groups *result)
{
    rf_level_owned_groups value={0};rf_level_group_reader reader,fields;
    rf_level_group record;uint64_t bytes,part;uint32_t i,j,list;int status;
    unsigned char *cursor,*end;
    if(!level || !result)return RF_RANGE;
    status=rf_level_groups_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.groups);
    if(bytes>budget)return RF_RANGE;
    while((status=rf_level_group_next(&reader,&record))==RF_OK) {
        bytes+=(uint64_t)record.key_count*sizeof(rf_level_group_key)+(uint64_t)record.legacy_count*sizeof(rf_level_group_legacy)+
               ((uint64_t)record.ids_count[0]+record.ids_count[1])*4;
        if(bytes>budget)return RF_RANGE;
    }
    if(status!=RF_NOT_FOUND)return status;
    value.allocated_bytes=(uint32_t)bytes;
    if(bytes>sizeof(value)) {
        value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;
        value.groups=(rf_level_owned_group *)value.storage;
    }
    if(!value.count) {*result=value;return RF_OK;}
    cursor=(unsigned char *)(value.groups+value.count);end=(unsigned char *)value.storage+bytes-sizeof(value);
    status=rf_level_groups_begin(level,&reader);if(status)goto failed;
    if(reader.count!=value.count) {status=RF_FORMAT;goto failed;}
    for(i=0;i<value.count;i++) {
        rf_level_owned_group *g=value.groups+i;
        status=rf_level_group_next(&reader,&record);if(status)goto failed;
        part=(uint64_t)record.key_count*sizeof(*g->keys)+(uint64_t)record.legacy_count*sizeof(*g->legacy)+
             ((uint64_t)record.ids_count[0]+record.ids_count[1])*4;
        if(part>(uint64_t)(end-cursor)) {status=RF_FORMAT;goto failed;}
        g->record=record;g->keys=(rf_level_group_key *)cursor;cursor+=record.key_count*sizeof(*g->keys);
        g->legacy=(rf_level_group_legacy *)cursor;cursor+=record.legacy_count*sizeof(*g->legacy);
        fields=reader;fields.cursor=record.key_offset;
        for(j=0;j<record.key_count;j++)if((status=group_key(&fields,g->keys+j)))goto failed;
        fields.cursor=record.legacy_offset;
        for(j=0;j<record.legacy_count;j++)if((status=group_number(&fields,&g->legacy[j].uid)) ||
            (status=group_floats(&fields,g->legacy[j].pose,12)))goto failed;
        for(list=0;list<2;list++) {
            g->ids[list]=(uint32_t *)cursor;cursor+=record.ids_count[list]*4;fields.cursor=record.ids_offset[list];
            for(j=0;j<record.ids_count[list];j++)if((status=group_number(&fields,g->ids[list]+j)))goto failed;
        }
    }
    if(cursor!=end) {status=RF_FORMAT;goto failed;}
    *result=value;return RF_OK;
 failed:
    rf_level_owned_groups_close(&value);return status;
}
int rf_level_group_initial_flags(const rf_level_group *group,
    const rf_level_group_key *first,uint32_t *flags)
{
    uint32_t value,i,bits;
    if(!group || !first || !flags)return RF_RANGE;
    if(!group->key_count)return RF_NOT_FOUND;
    for(i=3;i<5;i++) {
        memcpy(&bits,first->timing+i,4);
        if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
    }
    value=group->flags[2]?0x80000100u:0x80002000u;
    if(group->flags[0])value|=2;
    if(group->flags[1]) {
        value|=4;
        if(first->timing[3]!=0 || first->timing[4]!=0)value|=0x40;
    }
    for(i=3;i<6;i++)if(group->flags[i])value|=1u<<(i+7);
    *flags=value;return RF_OK;
}

static uint32_t group_object_find(const rf_group_object *objects,uint32_t count,uint32_t uid)
{
    uint32_t i;
    if(uid==UINT32_MAX)return UINT32_MAX;
    for(i=0;i<count;i++)if((uint32_t)objects[i].uid==uid &&
        (uid!=(uint32_t)-999 || !(objects[i].flags&2)))return i;
    return UINT32_MAX;
}
int rf_group_motion_activate(rf_group_motion_state *state,uint32_t key_count)
{
    if(!state)return RF_RANGE;
    if(state->next_key!=-1)return RF_OK;
    if(!key_count || key_count>INT32_MAX || state->current_key<0 ||
        (uint32_t)state->current_key>=key_count || (!(state->flags&4) && key_count<2))return RF_RANGE;
    if(state->flags&4) {
        state->next_key=0;
        if(state->flags&0x40) {state->phase=0;state->flags=(state->flags&~0x20u)|0x10;}
    } else if(state->flags&0x2000) {
        state->next_key=state->current_key+1;
        if((uint32_t)state->next_key>=key_count)state->next_key=0;
        state->terminal_key=state->mode==1?(int32_t)key_count-1:-1;
    } else {
        state->next_key=state->current_key-1;
        if(state->next_key<0)state->next_key=(int32_t)key_count-1;
        state->terminal_key=state->mode==1?0:-1;
    }
    state->flags|=8;if(state->mode==1)state->flags&=~1u;
    return RF_OK;
}
int rf_group_motion_stop(rf_group_motion_state *state,float *speed,float *ramp_elapsed)
{
    if(!state || !speed || !ramp_elapsed)return RF_RANGE;
    if(state->flags&0x40u) {*ramp_elapsed=0;state->flags|=0x20u;}
    else state->next_key=-1;
    *speed=0;return RF_OK;
}
int rf_group_rotation_ramp(rf_group_motion_state *state,float *ramp_elapsed,
    float acceleration,float deceleration,float dt,float *scale)
{
    rf_group_motion_state value;float elapsed,result;double factor=1;
    if(!state || !ramp_elapsed || !scale || !isfinite(*ramp_elapsed) ||
       !isfinite(acceleration) || !isfinite(deceleration) || !isfinite(dt))return RF_RANGE;
    value=*state;elapsed=(float)((double)*ramp_elapsed+dt);if(!isfinite(elapsed))return RF_RANGE;
    if(value.flags&0x10u) {
        factor=(double)elapsed/acceleration;
        if(factor>=1) {factor=1;value.flags&=~0x10u;}
    } else if(value.flags&0x20u) {
        factor=1-(double)elapsed/deceleration;
        if(!(factor>0)) {factor=0;value.next_key=-1;value.flags&=~0x20u;elapsed=0;}
    }
    result=(float)factor;if(!isfinite(result))return RF_RANGE;
    *state=value;*ramp_elapsed=elapsed;*scale=result;return RF_OK;
}
int rf_group_activation_begin(rf_group_motion_state *state,uint32_t key_count,
    uint32_t controller_handle,rf_group_activation_actor *actor,uint32_t *started)
{
    rf_group_motion_state next;uint32_t backlink;int status;
    if(!state || !actor || !started || key_count>INT32_MAX ||
        (actor->entity_present && !actor->present))return RF_RANGE;
    if((actor->present && (actor->flags&0x4000)) || !key_count ||
        (!(state->flags&4) && key_count<2)) {*started=0;return RF_OK;}
    next=*state;backlink=actor->controller_handle;
    if(actor->entity_present && !(actor->flags&8) && (state->flags&2) &&
        !(state->current_key==1 && state->next_key==-1) &&
        !((state->flags&1) && state->next_key==1))backlink=controller_handle;
    status=rf_group_motion_activate(&next,key_count);if(status)return status;
    *started=state->next_key==-1;*state=next;actor->controller_handle=backlink;
    return RF_OK;
}
int rf_group_sound_start(rf_group_sound_state *sounds,uint32_t flags,int32_t next_key,
    const float position[3],rf_group_sound_play play,void *context)
{
    uint32_t slot;
    if(!sounds || !position || !play)return RF_RANGE;
    slot=((flags&4) && !(flags&0x2000)) || ((flags&2) && next_key==0)?3:0;
    sounds->handles[slot]=play(context,sounds->samples[slot],position,1.0f,0);
    if(sounds->samples[1]!=-1)sounds->handles[1]=play(context,sounds->samples[1],position,1.0f,0);
    return RF_OK;
}
int rf_group_wake_objects(rf_group_wake_object *objects,uint32_t object_count,
    const rf_group_wake_bounds *bounds,uint32_t bounds_count,
    const uint32_t *attached,uint32_t attached_count,
    const uint32_t *parents,uint32_t parent_count)
{
    uint32_t i,j,k;
    if((object_count && !objects) || (bounds_count && !bounds) ||
        (attached_count && !attached) || (parent_count && !parents))return RF_RANGE;
    for(i=0;i<object_count;i++)if(objects[i].family>1)return RF_RANGE;
    if(bounds_count>32)bounds_count=32;
    for(i=0;i<object_count;i++) {
        rf_group_wake_object *o=objects+i;
        if(!o->family) {
            if((o->flags&0x4000) || (o->class_flags&0x400))continue;
            for(k=0;k<attached_count;k++)if(attached[k]==o->handle)break;
            if(k<attached_count)continue;
            for(k=0;k<parent_count;k++)if(parents[k]==o->parent)break;
            if(k<parent_count)continue;
        }
        for(j=0;j<bounds_count;j++) {
            const rf_group_wake_bounds *b=bounds+j;
            if(o->minimum[0]<b->maximum[0] && o->minimum[1]<b->maximum[1] &&
                o->minimum[2]<b->maximum[2] && b->minimum[0]<o->maximum[0] &&
                b->minimum[1]<o->maximum[1] && b->minimum[2]<o->maximum[2]) {
                o->physics_flags|=0x80000000u;o->flags|=0x6000000u;
            }
        }
    }
    return RF_OK;
}
int rf_group_wake_bounds_collect(const rf_object_registry *registry,
    const uint32_t *handles,uint32_t handle_count,rf_group_wake_bounds output[32],uint32_t *count)
{
    rf_group_wake_bounds values[32];uint32_t i,n=handle_count>32?32:handle_count;
    if(!registry || !output || !count || (n && !handles))return RF_RANGE;
    memset(values,0,sizeof(values));
    for(i=0;i<n;i++) {
        rf_group_registered_mover *m=rf_object_registry_lookup(registry,handles[i]);uint32_t kind;
        if(!m)continue;memcpy(&kind,m,4);if(kind!=9)continue;
        if(!m->pose)return RF_RANGE;
        memcpy(values[i].minimum,m->pose->minimum,12);memcpy(values[i].maximum,m->pose->maximum,12);
    }
    if(n)memcpy(output,values,n*sizeof(*values));*count=n;return RF_OK;
}
int rf_group_activation_run(rf_group_activation_context *c,uint32_t controller,
    uint32_t key_count,uint32_t source,uint32_t actor,uint32_t *actor_controller,uint32_t *started)
{
    rf_group_activation_actor facts;const rf_entity_view *object;
    rf_group_wake_bounds bounds[32];uint32_t count,request;int status;
    if(!c || !c->motion || !c->pose || !c->sounds || !c->source || !c->entities ||
        !c->registry || !c->play || !c->alert || !actor_controller || !started)return RF_RANGE;
    object=rf_object_lookup(c->entities,(int32_t)actor);
    facts.present=object!=NULL;facts.flags=object?object->flags_7c:0;
    facts.entity_present=rf_entity_lookup(c->entities,(int32_t)actor)!=NULL;facts.controller_handle=*actor_controller;
    status=rf_group_activation_begin(c->motion,key_count,controller,&facts,started);if(status)return status;
    *actor_controller=facts.controller_handle;if(!*started)return RF_OK;
    status=rf_group_sound_start(c->sounds,c->motion->flags,c->motion->next_key,c->pose->public_position,c->play,c->context);if(status)return status;
    status=rf_entity_controller_alert(c->entities,(int32_t)actor,c->local,c->gate_7cabd4,c->gate_7cabb0,&request);if(status)return status;
    if(request)c->alert(c->context,actor,c->pose->public_position,10.0f);
    *c->source=source;
    status=rf_group_wake_bounds_collect(c->registry,c->movers,c->mover_count,bounds,&count);if(status)return status;
    return rf_group_wake_objects(c->objects,c->object_count,bounds,count,c->attached,c->attached_count,c->parents,c->parent_count);
}
int rf_group_translation_arrive(rf_group_motion_state *state,uint32_t key_count,
    uint32_t *sound_requests)
{
    int32_t last;uint32_t sound=0;
    if(!state || !sound_requests || key_count<2 || key_count>INT32_MAX ||
        state->next_key<0 || (uint32_t)state->next_key>=key_count ||
        state->current_key!=state->next_key || state->mode>5 || (state->flags&4))return RF_RANGE;
    last=(int32_t)key_count-1;
    if(state->terminal_key==state->next_key) {
        state->current_key=state->next_key;state->next_key=-1;state->phase=0;
        if(!(state->flags&1))sound=RF_GROUP_SOUND_END;
        if(state->current_key==last)state->flags&=~0x2000u;
        else if(state->current_key==0)state->flags|=0x2000;
    } else {
        int forward=(state->flags&0x2000)!=0;
        state->next_key+=forward?1:-1;
        if(state->next_key<0 || state->next_key>last) {
            switch(state->mode) {
            case 1:
                state->current_key=forward?last:0;state->next_key=-1;
                state->flags^=0x2000;break;
            case 2:case 3:
                state->current_key=forward?last:0;state->next_key=forward?last-1:1;
                state->flags^=0x2000;
                if(state->mode==2)state->terminal_key=forward?0:last;
                break;
            case 4:case 5:
                state->current_key=forward?last:0;state->next_key=forward?0:last;
                state->terminal_key=state->mode==4?state->next_key:-1;break;
            }
        }
        if(state->flags&1) {sound=RF_GROUP_SOUND_START;state->flags&=~1u;}
        state->phase=0;
    }
    *sound_requests=sound;return RF_OK;
}
int rf_group_translation_integrate(const rf_group_translation_step *step,
    rf_group_translation_progress *result)
{
    rf_group_translation_progress out;float delta[3],target,braking;
    double length,acceleration=0,threshold;uint32_t i,bits;
    if(!step || !result)return RF_RANGE;
    for(i=0;i<14;i++)if(i!=10) {
        memcpy(&bits,(const unsigned char *)step+4*i,4);
        if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
    }
    for(i=0;i<3;i++)delta[i]=step->from[i]-step->to[i];
    length=sqrt((double)delta[0]*delta[0]+(double)delta[1]*delta[1]+(double)delta[2]*delta[2]);
    out.length=(float)length;
    /* Authored instantaneous keys (e.g. L2S3 PONR Block) must reach the
     * existing timing==0 arrival branch without dividing by zero first. */
    if(step->timing==0) {
        out.speed=0;out.elapsed=(float)((double)step->dt+step->elapsed);out.distance=out.length;
        if(!isfinite(out.length) || !isfinite(out.elapsed))return RF_FORMAT;
        *result=out;return RF_OK;
    }
    target=(step->flags&0x400)?step->timing:(float)(length/step->timing);
    if(step->acceleration_time>0 && step->elapsed<=step->acceleration_time)
        acceleration=(double)target/step->acceleration_time;
    if(step->deceleration_time>0) {
        braking=(float)((double)target/step->deceleration_time);
        threshold=(double)out.length-(double)step->deceleration_time*step->deceleration_time*braking*.5;
        if((!(step->flags&0x2000) || threshold>0) && threshold<=step->distance)acceleration=-(double)braking;
    }
    if(acceleration==0 && step->elapsed==0)out.speed=target;
    else {
        out.speed=(float)((double)step->dt*acceleration+step->speed);
        if(out.speed<.4f)out.speed=.4f;
        else if(out.speed>target)out.speed=target;
    }
    out.elapsed=(float)((double)step->dt+step->elapsed);
    out.distance=(float)((double)step->dt*out.speed+step->distance);
    for(i=0;i<4;i++) {memcpy(&bits,(const unsigned char *)&out+4*i,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;}
    *result=out;return RF_OK;
}
int rf_group_translation_position(const rf_group_translation_step *step,
    const rf_group_translation_progress *progress,const float position[3],
    float pending[3],uint32_t *arrival)
{
    float out[3],direction[3],velocity,displacement;double inverse;
    uint32_t i,bits,due;
    if(!step || !progress || !position || !pending || !arrival)return RF_RANGE;
    for(i=0;i<14;i++)if(i!=10) {
        memcpy(&bits,(const unsigned char *)step+4*i,4);
        if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
    }
    for(i=0;i<4;i++) {memcpy(&bits,(const unsigned char *)progress+4*i,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;}
    for(i=0;i<3;i++) {memcpy(&bits,position+i,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;}
    due=step->timing==0 || (step->flags&1) || step->distance>=progress->length;
    if(due || progress->distance>=progress->length)memcpy(out,step->to,sizeof(out));
    else {
        for(i=0;i<3;i++)direction[i]=step->to[i]-step->from[i];
        inverse=1./sqrt((double)direction[0]*direction[0]+(double)direction[1]*direction[1]+(double)direction[2]*direction[2]);
        for(i=0;i<3;i++) {
            direction[i]=(float)(direction[i]*inverse);
            velocity=direction[i]*progress->speed;displacement=velocity*step->dt;
            out[i]=position[i]+displacement;
        }
    }
    for(i=0;i<3;i++) {memcpy(&bits,out+i,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;}
    memcpy(pending,out,sizeof(out));*arrival=due;return RF_OK;
}
int rf_group_translation_reverse(rf_group_translation_runtime *runtime,
    const rf_level_group_key *keys,uint32_t key_count)
{
    rf_group_translation_runtime next;const rf_level_group_key *from,*to;
    float delta[3],length,timing;uint32_t i;int32_t swap;
    if(!runtime)return RF_RANGE;
    if(runtime->motion.current_key==-1 || runtime->motion.next_key==-1)return RF_OK;
    if(!keys || (runtime->motion.flags&4) || runtime->motion.current_key<0 || runtime->motion.next_key<0 ||
       (uint32_t)runtime->motion.current_key>=key_count || (uint32_t)runtime->motion.next_key>=key_count)return RF_RANGE;
    next=*runtime;from=keys+next.motion.current_key;to=keys+next.motion.next_key;
    timing=(next.motion.flags&0x2000)?from->timing[1]:to->timing[2];
    if(!isfinite(timing) || !isfinite(next.distance))return RF_FORMAT;
    for(i=0;i<3;i++) {
        if(!isfinite(from->position[i]) || !isfinite(to->position[i]))return RF_FORMAT;
        delta[i]=from->position[i]-to->position[i];if(!isfinite(delta[i]))return RF_FORMAT;
    }
    length=(float)sqrt((double)delta[0]*delta[0]+(double)delta[1]*delta[1]+(double)delta[2]*delta[2]);
    if(!isfinite(length))return RF_FORMAT;
    next.distance=length-next.distance;next.motion.phase=0;
    if(next.motion.phase>timing)next.motion.phase=timing;
    if(next.distance<0)next.distance=0;else if(next.distance>length)next.distance=length;
    next.motion.flags^=0x2000;swap=next.motion.current_key;
    next.motion.current_key=next.motion.next_key;next.motion.next_key=swap;
    next.speed=0;memset(next.velocity,0,sizeof(next.velocity));*runtime=next;return RF_OK;
}
int rf_group_translation_tick_begin(rf_group_translation_runtime *runtime,
    const rf_level_group_key *keys,uint32_t key_count,float dt,int32_t now_ms,
    rf_group_translation_frame *frame)
{
    rf_group_translation_runtime next;rf_group_translation_frame f={0};
    const rf_level_group_key *from,*to;int status,expired;
    if(!runtime || !frame || (runtime->motion.flags&4))return RF_RANGE;
    next=*runtime;memset(next.velocity,0,sizeof(next.velocity));f.now_ms=now_ms;
    if((next.motion.flags&0x80) || next.motion.next_key==-1) {
        f.stage=RF_GROUP_TICK_IDLE;*runtime=next;*frame=f;return RF_OK;
    }
    if(!keys || next.motion.current_key<0 || next.motion.next_key<0 ||
        (uint32_t)next.motion.current_key>=key_count || (uint32_t)next.motion.next_key>=key_count)return RF_RANGE;
    from=keys+next.motion.current_key;to=keys+next.motion.next_key;
    next.motion.flags|=0x4008;next.object_flags|=0x4000000;
    memcpy(f.step.from,from->position,12);memcpy(f.step.to,to->position,12);
    f.step.timing=(next.motion.flags&0x2000)?from->timing[1]:to->timing[2];
    f.step.acceleration_time=from->timing[3];f.step.deceleration_time=from->timing[4];
    f.step.dt=dt;f.step.flags=next.motion.flags;f.step.speed=next.speed;
    f.step.elapsed=next.motion.phase;f.step.distance=next.distance;f.dwell=to->timing[0];
    status=rf_group_translation_integrate(&f.step,&f.progress);if(status)return status;
    next.speed=f.progress.speed;next.motion.phase=f.progress.elapsed;next.distance=f.progress.distance;
    status=rf_timer_expired(next.deadline,now_ms,&expired);if(status)return status;
    f.stage=expired?RF_GROUP_TICK_GATES:RF_GROUP_TICK_WAIT;
    *runtime=next;*frame=f;return RF_OK;
}
int rf_group_translation_tick_move(rf_group_translation_runtime *runtime,
    rf_group_translation_frame *frame)
{
    rf_group_translation_runtime next;uint32_t arrival;int status;
    if(!runtime || !frame || frame->stage!=RF_GROUP_TICK_GATES)return RF_RANGE;
    next=*runtime;
    status=rf_group_translation_position(&frame->step,&frame->progress,next.position,next.pending,&arrival);
    if(status)return status;
    if(arrival) {next.speed=0;next.distance=0;next.motion.current_key=next.motion.next_key;}
    *runtime=next;frame->stage=arrival?RF_GROUP_TICK_ARRIVAL:RF_GROUP_TICK_DONE;return RF_OK;
}
int rf_group_translation_tick_finish(rf_group_translation_runtime *runtime,
    rf_group_translation_frame *frame,uint32_t key_count,uint32_t *sounds)
{
    rf_group_translation_runtime next;uint32_t bits,requests;double delay;int status;
    if(!runtime || !frame || !sounds || frame->stage!=RF_GROUP_TICK_ARRIVAL)return RF_RANGE;
    next=*runtime;memcpy(&bits,&frame->dwell,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
    if(!(next.motion.flags&1) && frame->dwell>0) {
        delay=(double)frame->dwell*1000.+.5;
        if(delay>RF_TIMER_PERIOD)return RF_RANGE;
        status=rf_timer_set(&next.deadline,frame->now_ms,(int32_t)delay);if(status)return status;
        next.motion.flags|=1;requests=RF_GROUP_SOUND_END;
    } else {
        status=rf_group_translation_arrive(&next.motion,key_count,&requests);if(status)return status;
    }
    *runtime=next;*sounds=requests;frame->stage=RF_GROUP_TICK_DONE;return RF_OK;
}
static int group_finite(const void *values,uint32_t count)
{
    uint32_t i,bits;
    for(i=0;i<count;i++) {memcpy(&bits,(const unsigned char *)values+4*i,4);if((bits&0x7f800000u)==0x7f800000u)return 0;}
    return 1;
}
int rf_group_pose_set_position(rf_group_attached_pose *pose,const float position[3])
{
    rf_group_attached_pose next;uint32_t j;
    if(!pose || !position)return RF_RANGE;
    if(!group_finite(position,3) || !group_finite(&pose->radius,1))return RF_FORMAT;
    next=*pose;memcpy(next.position,position,12);memcpy(next.public_position,position,12);memcpy(next.pending,position,12);
    for(j=0;j<3;j++) {
        next.minimum[j]=next.radius>0?next.position[j]-next.radius:next.position[j];
        next.maximum[j]=next.radius>0?next.position[j]+next.radius:next.position[j];
    }
    if(!group_finite(next.minimum,6))return RF_FORMAT;
    next.flags|=0x4000000;*pose=next;return RF_OK;
}
int rf_group_controller_pose(const rf_level_group_key *first,rf_group_attached_pose *pose)
{
    rf_group_attached_pose value={0};
    if(!first || !pose)return RF_RANGE;
    if(!group_finite(first->position,12))return RF_FORMAT;
    value.flags=0x6000001;memcpy(value.base_position,first->position,12);memcpy(value.base_matrix,first->orientation,36);
    memcpy(value.position,first->position,12);memcpy(value.public_position,first->position,12);memcpy(value.pending,first->position,12);
    memcpy(value.input_matrix,first->orientation,36);memcpy(value.output_matrix,first->orientation,36);memcpy(value.pending_matrix,first->orientation,36);
    memcpy(value.minimum,first->position,12);memcpy(value.maximum,first->position,12);
    *pose=value;return RF_OK;
}
int rf_group_translation_initialize(rf_group_translation_runtime *runtime,
    rf_group_attached_pose *pose,uint32_t flags,uint32_t mode,
    const rf_level_group_key *selected,uint32_t index,uint32_t key_count,int32_t now_ms)
{
    rf_group_translation_runtime value={0};rf_group_attached_pose next;int status;
    if(!runtime || !pose || !selected || flags&4 || mode>5 || !key_count ||
       key_count>INT32_MAX || index>=key_count)return RF_RANGE;
    status=rf_timer_set(&value.deadline,now_ms,0);if(status)return status;
    next=*pose;status=rf_group_pose_set_position(&next,selected->position);if(status)return status;
    memset(next.velocity,0,12);value.motion.flags=flags;value.motion.mode=mode;
    value.motion.current_key=(int32_t)index;value.motion.next_key=-1;value.motion.terminal_key=-1;
    value.object_flags=next.flags;memcpy(value.position,next.position,12);memcpy(value.pending,next.pending,12);
    *pose=next;*runtime=value;return RF_OK;
}
int rf_group_translation_propagate(rf_group_attached_pose *pose,
    const rf_group_translation_contribution *contributions,uint32_t count,
    float dt,uint32_t force)
{
    rf_group_attached_pose next;float target[3],delta,displacement;uint32_t i,j,dirty=0;
    if(!pose || count>4 || (count && !contributions))return RF_RANGE;
    for(i=0;i<count;i++)dirty|=contributions[i].flags&0x80000008u;
    if(!count || (!force && !dirty))return RF_OK;
    if(!group_finite(&pose->radius,13) || (!force && (!group_finite(pose->position,3) || !group_finite(&dt,1) || dt==0)))return RF_FORMAT;
    for(i=0;i<count;i++) {
        if(contributions[i].flags&0x804)return RF_RANGE;
        if(!group_finite(contributions[i].first_key,6))return RF_FORMAT;
    }
    next=*pose;memcpy(target,pose->base_position,12);
    for(i=0;i<count;i++)for(j=0;j<3;j++) {
        delta=contributions[i].pending[j]-contributions[i].first_key[j];target[j]=target[j]+delta;
    }
    next.flags|=0x4000000;
    memcpy(next.input_matrix,next.base_matrix,36);memcpy(next.output_matrix,next.base_matrix,36);memcpy(next.pending_matrix,next.base_matrix,36);
    if(force) {
        memcpy(next.position,target,12);memcpy(next.public_position,target,12);memcpy(next.pending,target,12);memset(next.velocity,0,12);
    } else for(j=0;j<3;j++) {
        delta=target[j]-next.position[j];next.velocity[j]=delta/dt;
        displacement=next.velocity[j]*dt;next.pending[j]=next.position[j]+displacement;
    }
    for(j=0;j<3;j++) {
        next.minimum[j]=(next.position[j]<next.pending[j]?next.position[j]:next.pending[j])-next.radius;
        next.maximum[j]=(next.position[j]>next.pending[j]?next.position[j]:next.pending[j])+next.radius;
    }
    if(!group_finite(next.pending,6) || !group_finite(next.minimum,6))return RF_FORMAT;
    *pose=next;return RF_OK;
}
int rf_group_commit_positions(uint32_t *flags,rf_group_attached_pose *controller,
    const rf_group_controller_view *bindings,const rf_group_pose_slot *slots,
    uint32_t slot_count)
{
    uint32_t pass,list,j;int status;rf_group_attached_pose test;
    if(!flags)return RF_RANGE;
    if(!(*flags&0x80000008u))return RF_OK;
    if(!controller || !bindings || slot_count>1024 || (slot_count && !slots) ||
       (bindings->mover_count && !bindings->mover_handles) ||
       (bindings->general_count && !bindings->general_handles))return RF_RANGE;
    for(pass=0;pass<2;pass++) {
        rf_group_attached_pose *target=controller;
        if(!pass) {test=*target;target=&test;}
        status=rf_group_pose_set_position(target,target->pending);if(status)return status;
        for(list=0;list<2;list++) {
            const uint32_t *handles=list?bindings->general_handles:bindings->mover_handles;
            uint32_t length=list?bindings->general_count:bindings->mover_count;
            for(j=0;j<length;j++) {
                uint32_t handle=handles[j],index=handle&0xffffu;
                if(handle==UINT32_MAX || index>=slot_count || !slots[index].pose || slots[index].handle!=handle)continue;
                target=slots[index].pose;if(!pass) {test=*target;target=&test;}
                status=rf_group_pose_set_position(target,target->pending);if(status)return status;
                if(bindings->runtime && (bindings->runtime->motion.flags&4)) {
                    memcpy(target->input_matrix,target->pending_matrix,36);
                    memcpy(target->output_matrix,target->pending_matrix,36);
                }
            }
        }
    }
    *flags&=~0x80000008u;return RF_OK;
}
int rf_group_rotation_tick(rf_group_translation_runtime *runtime,
    const rf_level_group_key *key,float dt,int32_t now,uint32_t *sounds)
{
    rf_group_translation_runtime r;float duration,target,scale=1;uint32_t out=0;int status;
    if(!runtime || !key || !sounds)return RF_RANGE;
    if(!isfinite(dt) || dt<=0 || !group_finite(key->timing,5) || !isfinite(key->rotation) ||
       key->timing[3]<0 || key->timing[4]<0)return RF_FORMAT;
    r=*runtime;
    if(!(r.motion.flags&4))return RF_RANGE;
    {int pending;
     status=rf_timer_pending(r.deadline,now,&pending);if(status)return status;
     if((r.motion.flags&0x80) || r.motion.next_key==-1 || pending){*sounds=0;return RF_OK;}}
    duration=key->timing[(r.motion.flags&0x2000)?1:2];
    target=-key->rotation*0.017453292519943295f;
    if(duration<0 || !isfinite(target))return RF_FORMAT;
    r.motion.flags|=0x4008;r.object_flags|=0x4000000;
    r.motion.phase+=dt;
    status=rf_group_rotation_ramp(&r.motion,&r.speed,key->timing[3],key->timing[4],dt,&scale);if(status)return status;
    if(duration>0 && (r.motion.phase<duration || r.motion.mode==5)) {
        float step=scale*target*(dt/duration);
        r.distance+=(r.motion.flags&0x2000)?step:-step;
        if(r.motion.mode==5){r.distance=fmodf(r.distance,6.28318530718f);r.motion.phase=fmodf(r.motion.phase,duration);}
    } else {
        uint32_t forward=r.motion.flags&0x2000;
        r.distance=forward?target:0;r.motion.current_key=0;
        r.motion.phase=0;r.speed=0;out=RF_GROUP_SOUND_END;
        r.motion.flags^=0x2000;
        if(r.motion.terminal_key==0) {r.motion.next_key=-1;r.motion.terminal_key=-1;}
        else switch(r.motion.mode) {
        case 2:r.motion.flags&=~0x2000u; /* first leg always ends at the open pose */
        case 4:r.motion.next_key=0;r.motion.terminal_key=0;break;
        case 3:r.motion.next_key=0;r.motion.flags&=~0x2000u;break;
        case 5:r.motion.next_key=0;break;
        default:r.motion.next_key=-1;break;
        }
        r.deadline=-1;
        if(r.motion.next_key!=-1) {
            out|=RF_GROUP_SOUND_START;
            if(forward && key->timing[0]>0) {
                double delay=(double)key->timing[0]*1000;
                if(delay>RF_TIMER_PERIOD)return RF_RANGE;
                status=rf_timer_set(&r.deadline,now,(int32_t)delay);if(status)return status;
            }
        }
    }
    if(!isfinite(r.distance) || !isfinite(r.motion.phase))return RF_FORMAT;
    *runtime=r;*sounds=out;return RF_OK;
}
static void group_rotate_vector(const float axis[3],float angle,const float in[3],float out[3])
{
    float c=cosf(angle),s=sinf(angle),dot=axis[0]*in[0]+axis[1]*in[1]+axis[2]*in[2];
    uint32_t i;for(i=0;i<3;i++)out[i]=in[i]*c+axis[i]*dot*(1-c)+
        (axis[(i+1)%3]*in[(i+2)%3]-axis[(i+2)%3]*in[(i+1)%3])*s;
}
int rf_group_translation_bind_pose(rf_group_attached_pose *pose,uint32_t handle,
    const rf_group_controller_view *controllers,uint32_t count,float dt,uint32_t force)
{
    const rf_group_controller_view *selected[4];rf_group_translation_contribution values[4];
    uint32_t i,j,list,n=0,dirty=0,rotating=0;
    if(!pose || handle==UINT32_MAX || (handle&0xffffu)>=1024 || (count && !controllers))return RF_RANGE;
    for(i=0;i<count;i++) {
        const rf_group_controller_view *c=controllers+i;
        if(!c->runtime || (c->mover_count && !c->mover_handles) || (c->general_count && !c->general_handles))return RF_RANGE;
        for(list=0;list<2;list++) {
            const uint32_t *handles=list?c->general_handles:c->mover_handles;
            uint32_t length=list?c->general_count:c->mover_count;
            if(list && (pose->flags&0x8000000))continue;
            for(j=0;j<length;j++)if(handles[j]==handle) {
                if(n==4)return RF_RANGE;
                selected[n++]=c;dirty|=c->runtime->motion.flags&0x80000008u;
            }
        }
    }
    if(!n || (!force && !dirty))return RF_OK;
    for(i=0;i<n;i++) {
        const rf_group_controller_view *c=selected[i];if(!c->first_key)return RF_RANGE;
        rotating|=c->runtime->motion.flags&4;
        memcpy(values[i].first_key,c->first_key->position,12);memcpy(values[i].pending,c->runtime->pending,12);values[i].flags=c->runtime->motion.flags;
    }
    if(!rotating)return rf_group_translation_propagate(pose,values,n,dt,force);
    {
        rf_group_attached_pose next=*pose;float position[3],matrix[9];
        if(!isfinite(dt) || dt<=0 || !group_finite(pose->base_position,12) ||
           !isfinite(pose->radius) || pose->radius<0)return RF_FORMAT;
        memcpy(position,pose->base_position,12);memcpy(matrix,pose->base_matrix,36);
        for(i=0;i<n;i++) {
            const rf_group_controller_view *c=selected[i];
            if(c->runtime->motion.flags&4) {
                float axis[3],v[3],out[3],length=0,angle=c->runtime->distance;
                if(c->rotation_sign<0)angle=-angle;
                for(j=0;j<3;j++){axis[j]=c->first_key->orientation[1][j];length+=axis[j]*axis[j];}
                if(!isfinite(length) || length<1e-12f || !isfinite(angle))return RF_FORMAT;
                length=sqrtf(length);for(j=0;j<3;j++){axis[j]/=length;v[j]=position[j]-c->first_key->position[j];}
                group_rotate_vector(axis,angle,v,out);for(j=0;j<3;j++)position[j]=out[j]+c->first_key->position[j];
                for(j=0;j<3;j++){group_rotate_vector(axis,angle,matrix+j*3,out);memcpy(matrix+j*3,out,12);}
            } else for(j=0;j<3;j++)position[j]+=c->runtime->pending[j]-c->first_key->position[j];
        }
        memcpy(next.pending,position,12);memcpy(next.pending_matrix,matrix,36);memcpy(next.output_matrix,matrix,36);
        if(force){memcpy(next.position,position,12);memcpy(next.public_position,position,12);memcpy(next.input_matrix,matrix,36);}
        for(j=0;j<3;j++) {
            next.velocity[j]=force?0:(position[j]-next.position[j])/dt;
            next.minimum[j]=fminf(position[j],next.position[j])-next.radius;
            next.maximum[j]=fmaxf(position[j],next.position[j])+next.radius;
        }
        next.flags|=0x4000000;
        if(!group_finite(next.pending,6) || !group_finite(next.minimum,6) || !group_finite(matrix,9))return RF_FORMAT;
        *pose=next;return RF_OK;
    }
}
int rf_group_attach_movers(rf_group_object *objects,uint32_t object_count,
    uint32_t controller_handle,uint32_t controller_flags,uint32_t global_mode,
    uint32_t *refs,uint32_t *ref_count,uint32_t *handles,uint32_t *handle_count,
    uint32_t handle_capacity,float *rotation)
{
    uint32_t i,accepted=0,bits,at=0,h;
    if(!ref_count || !handle_count || !rotation || (object_count && !objects) ||
        (*ref_count && !refs) || *handle_count>handle_capacity)return RF_RANGE;
    memcpy(&bits,rotation,4);if((bits&0x7f800000u)==0x7f800000u)return RF_FORMAT;
    for(i=0;i<*ref_count;i++) {
        uint32_t index=group_object_find(objects,object_count,refs[i]);
        if(index!=UINT32_MAX && objects[index].type==9)accepted++;
    }
    if(accepted>handle_capacity-*handle_count || (accepted && !handles))return RF_RANGE;
    h=*handle_count;
    for(i=0;i<*ref_count;i++) {
        uint32_t index=group_object_find(objects,object_count,refs[i]);rf_group_object *object;
        if(index==UINT32_MAX || objects[index].type!=9)continue;
        object=objects+index;refs[at++]=refs[i];handles[h++]=object->handle;
        object->parent=controller_handle;if(controller_flags&0x1000)object->flags|=0x40000;
        if((controller_flags&4) && !global_mode && !(controller_flags&0x2100))*rotation=-*rotation;
    }
    *ref_count=at;*handle_count=h;return RF_OK;
}

void rf_group_runtime_close(rf_group_runtime_collection *runtime)
{
    if(runtime) {free(runtime->items);memset(runtime,0,sizeof(*runtime));}
}
int rf_group_runtime_open(const rf_level_owned_groups *source,int32_t now_ms,
    uint32_t budget,rf_group_runtime_collection *result)
{
    rf_group_runtime_collection value={0};uint64_t bytes;uint32_t i;int status;int32_t clock_check;
    if(!source || !result || (source->count && !source->groups))return RF_RANGE;
    status=rf_timer_set(&clock_check,now_ms,0);if(status)return status;
    bytes=sizeof(value)+(uint64_t)source->count*sizeof(*value.items);if(bytes>budget)return RF_RANGE;
    value.count=source->count;value.allocated_bytes=(uint32_t)bytes;
    if(value.count) {value.items=calloc(value.count,sizeof(*value.items));if(!value.items)return RF_RANGE;}
    for(i=0;i<value.count;i++) {
        rf_group_runtime_entry *entry=value.items+i;const rf_level_owned_group *g=source->groups+i;
        entry->source=g;if(!g->record.key_count)continue;
        if(!g->keys) {status=RF_RANGE;goto failed;}
        status=rf_level_group_initial_flags(&g->record,g->keys,&entry->initial_flags);if(status)goto failed;
        status=rf_group_controller_pose(g->keys,&entry->pose);if(status)goto failed;
        if(entry->initial_flags&4) {
            rf_group_translation_runtime *r=&entry->translation;
            entry->kind=RF_GROUP_RUNTIME_ROTATION_PENDING;
            r->motion.flags=entry->initial_flags;r->motion.mode=g->record.mode>5?1:g->record.mode;
            r->motion.current_key=0;r->motion.next_key=-1;r->motion.terminal_key=-1;
            r->deadline=-1;r->object_flags=entry->pose.flags;
            memcpy(r->position,entry->pose.position,12);memcpy(r->pending,r->position,12);
            continue;
        }
        if(g->record.unknown>=g->record.key_count) {status=RF_RANGE;goto failed;}
        status=rf_group_translation_initialize(&entry->translation,&entry->pose,entry->initial_flags,
            g->record.mode>5?1:g->record.mode,g->keys+g->record.unknown,g->record.unknown,g->record.key_count,now_ms);
        if(status)goto failed;entry->kind=RF_GROUP_RUNTIME_TRANSLATION;
    }
    *result=value;return RF_OK;
 failed:
    rf_group_runtime_close(&value);return status;
}

void rf_group_mover_memberships_close(rf_group_mover_memberships *memberships)
{
    if(memberships) {free(memberships->storage);memset(memberships,0,sizeof(*memberships));}
}
int rf_group_mover_memberships_open(const rf_group_runtime_collection *runtime,
    rf_group_object *objects,uint32_t object_count,const uint32_t *controller_handles,
    uint32_t global_mode,uint32_t budget,rf_group_mover_memberships *result)
{
    rf_group_mover_memberships value={0};uint64_t bytes,scratch_bytes,total=0;uint32_t i,max_refs=0,*cursor,*refs=NULL;
    rf_group_object *copy=NULL;void *scratch=NULL;int status;
    if(!runtime || !result || (runtime->count && (!runtime->items || !controller_handles)) || (object_count && !objects))return RF_RANGE;
    for(i=0;i<runtime->count;i++) {
        const rf_group_runtime_entry *e=runtime->items+i;const rf_level_owned_group *g=e->source;uint32_t n;
        if(!g)return RF_RANGE;if(e->kind==RF_GROUP_RUNTIME_EMPTY)continue;
        if(controller_handles[i]==UINT32_MAX || (controller_handles[i]&0xffffu)>=1024)return RF_RANGE;
        n=g->record.ids_count[1];if(n && !g->ids[1])return RF_RANGE;
        total+=n;if(n>max_refs)max_refs=n;
    }
    bytes=sizeof(value)+(uint64_t)runtime->count*sizeof(*value.items)+total*4;
    scratch_bytes=(uint64_t)object_count*sizeof(*objects)+(uint64_t)max_refs*4;
    if(bytes+scratch_bytes>budget)return RF_RANGE;
    value.count=runtime->count;value.allocated_bytes=(uint32_t)bytes;value.peak_bytes=(uint32_t)(bytes+scratch_bytes);
    if(bytes>sizeof(value)) {value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;value.items=value.storage;}
    if(scratch_bytes) {
        scratch=malloc((size_t)scratch_bytes);if(!scratch) {status=RF_RANGE;goto failed;}
        copy=scratch;refs=(uint32_t *)((unsigned char *)scratch+(size_t)object_count*sizeof(*objects));
        if(object_count)memcpy(copy,objects,(size_t)object_count*sizeof(*objects));
    }
    cursor=value.count?(uint32_t *)(value.items+value.count):NULL;
    for(i=0;i<value.count;i++) {
        const rf_group_runtime_entry *e=runtime->items+i;const rf_level_owned_group *g=e->source;
        rf_group_mover_membership *m=value.items+i;uint32_t n;
        m->rotation_sign=1;if(e->kind==RF_GROUP_RUNTIME_EMPTY)continue;
        n=g->record.ids_count[1];m->handles=cursor;cursor+=n;if(n)memcpy(refs,g->ids[1],(size_t)n*4);
        status=rf_group_attach_movers(copy,object_count,controller_handles[i],e->initial_flags,global_mode,
            refs,&n,m->handles,&m->count,g->record.ids_count[1],&m->rotation_sign);if(status)goto failed;
    }
    if(object_count)memcpy(objects,copy,(size_t)object_count*sizeof(*objects));
    free(scratch);*result=value;return RF_OK;
 failed:
    free(scratch);rf_group_mover_memberships_close(&value);return status;
}

void rf_group_registration_close(rf_group_registration *registration)
{
    uint32_t i;if(!registration)return;
    for(i=0;i<registration->count;i++)rf_object_registry_remove(registration->registry,registration->controllers[i].handle);
    free(registration->storage);memset(registration,0,sizeof(*registration));
}
int rf_group_registration_open(rf_group_runtime_collection *runtime,rf_object_registry *registry,
    uint32_t budget,rf_group_registration *result)
{
    rf_group_registration value={0};uint64_t bytes,keys=0;uint32_t i,j,count=0;int status;
    if(!runtime || !registry || !result || result->storage || result->registry || result->count ||
        result->key_count || (runtime->count && !runtime->items))return RF_RANGE;
    for(i=0;i<runtime->count;i++) {
        rf_group_runtime_entry *entry=runtime->items+i;
        if(entry->kind==RF_GROUP_RUNTIME_EMPTY)continue;
        if(entry->kind!=RF_GROUP_RUNTIME_TRANSLATION && entry->kind!=RF_GROUP_RUNTIME_ROTATION_PENDING)return RF_FORMAT;
        if(!entry->source || !entry->source->keys || !entry->source->record.key_count)return RF_FORMAT;
        ++count;keys+=entry->source->record.key_count;
    }
    bytes=sizeof(value)+(uint64_t)count*(sizeof(*value.controllers)+sizeof(*value.objects))+keys*sizeof(*value.keys);
    if(bytes>budget || keys>UINT32_MAX || count>registry->count)return RF_RANGE;
    if(count) {
        value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;
        value.controllers=value.storage;value.objects=(rf_level_uid_object *)(value.controllers+count);
        value.keys=(rf_level_uid_key *)(value.objects+count);
    }
    value.registry=registry;value.allocated_bytes=(uint32_t)bytes;
    for(i=0;i<runtime->count;i++) {
        rf_group_runtime_entry *entry=runtime->items+i;rf_group_registered_controller *controller;
        if(entry->kind==RF_GROUP_RUNTIME_EMPTY)continue;
        controller=value.controllers+value.count;controller->object_kind=8;controller->runtime=entry;
        status=rf_object_registry_insert(registry,controller,&controller->handle);if(status){rf_group_registration_close(&value);return status;}
        value.objects[value.count]=(rf_level_uid_object){entry->source->keys[0].uid,controller->handle,entry->pose.flags};
        ++value.count;
        for(j=0;j<entry->source->record.key_count;j++)value.keys[value.key_count++]=
            (rf_level_uid_key){entry->source->keys[j].uid,controller->handle};
    }
    *result=value;return RF_OK;
}

int rf_level_link_resolve(uint32_t uid,const rf_level_uid_object *objects,uint32_t object_count,
    const rf_level_uid_key *keys,uint32_t key_count,rf_level_link_target *target)
{
    rf_level_link_target result;uint32_t i;
    if(!target || (object_count && !objects) || (key_count && !keys))return RF_RANGE;
    result.value=uid;result.kind=0;result.index=UINT32_MAX;
    if(uid!=UINT32_MAX)for(i=0;i<object_count;++i) {
        if(objects[i].uid==uid && (uid!=(uint32_t)-999 || !(objects[i].flags&2))) {
            result.value=objects[i].handle;result.kind=1;result.index=i;
            *target=result;return RF_OK;
        }
    }
    for(i=0;i<key_count;++i)if(keys[i].uid==uid) {
        result.value=keys[i].handle;result.kind=2;result.index=i;break;
    }
    *target=result;return RF_OK;
}

void rf_level_owned_triggers_close(rf_level_owned_triggers *triggers)
{
    if(triggers) {free(triggers->storage);memset(triggers,0,sizeof(*triggers));}
}
int rf_level_owned_triggers_open(const rf_level *level,uint32_t budget,rf_level_owned_triggers *result)
{
    rf_level_owned_triggers value={0};rf_level_trigger_reader reader;rf_level_trigger record;
    uint64_t bytes;uint32_t i,j;unsigned char *cursor,*end;int status;
    if(!level || !result)return RF_RANGE;
    status=rf_level_triggers_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    while((status=rf_level_trigger_next(&reader,&record))==RF_OK) {
        bytes+=(uint64_t)record.link_count*4;if(bytes>budget)return RF_RANGE;
    }
    if(status!=RF_NOT_FOUND)return status;
    value.allocated_bytes=(uint32_t)bytes;
    if(!value.count) {*result=value;return RF_OK;}
    value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;
    value.items=(rf_level_owned_trigger *)value.storage;
    cursor=(unsigned char *)(value.items+value.count);end=(unsigned char *)value.storage+bytes-sizeof(value);
    status=rf_level_triggers_begin(level,&reader);if(status)goto failed;
    if(reader.count!=value.count) {status=RF_FORMAT;goto failed;}
    for(i=0;i<value.count;++i) {
        rf_level_owned_trigger *item=value.items+i;
        status=rf_level_trigger_next(&reader,&item->record);if(status)goto failed;
        if((uint64_t)item->record.link_count*4>(uint64_t)(end-cursor)) {status=RF_FORMAT;goto failed;}
        item->links=(uint32_t *)cursor;cursor+=item->record.link_count*4;
        for(j=0;j<item->record.link_count;++j)
            if((status=rf_level_trigger_link(level,&item->record,j,item->links+j)))goto failed;
    }
    if(cursor!=end) {status=RF_FORMAT;goto failed;}
    *result=value;return RF_OK;
 failed:
    rf_level_owned_triggers_close(&value);return status;
}

static int event_name_equal(const char *a,const char *b)
{
    unsigned char x,y;
    do {
        x=(unsigned char)*a++;y=(unsigned char)*b++;
        if(x>='A' && x<='Z')x+=32;
        if(y>='A' && y<='Z')y+=32;
        if(x!=y)return 0;
    } while(x);
    return 1;
}
int rf_level_events_begin(const rf_level *level,rf_level_event_reader *reader)
{
    rf_level_event_reader next={0};const rf_level_section *section;int status;
    if(!level || !reader)return RF_RANGE;
    if(level->version!=180)return RF_FORMAT;
    section=rf_level_find(level,0x600);if(!section)return RF_NOT_FOUND;
    next.level=level;next.section=*section;
    status=group_number(&next,&next.count);if(status)return status;
    if((uint64_t)next.count*4>section->size-next.cursor || (!next.count && next.cursor!=section->size))return RF_FORMAT;
    *reader=next;return RF_OK;
}
int rf_level_event_next(rf_level_event_reader *reader,rf_level_event *event)
{
    rf_level_event_reader next;rf_level_event value={0};uint32_t i;int status;
    if(!reader || !event || !reader->level || reader->section.type!=0x600)return RF_RANGE;
    if(reader->index>=reader->count)return reader->index==reader->count && reader->cursor==reader->section.size?RF_NOT_FOUND:RF_FORMAT;
    next=*reader;value.offset=next.cursor;
    if((status=group_number(&next,&value.uid)) || (status=group_string(&next,value.type)) ||
        (status=group_floats(&next,value.position,3)) || (status=group_string(&next,value.name)) ||
        (status=trigger_byte(&next,&value.header_byte)) || (status=group_floats(&next,&value.delay,1)))return status;
    for(i=0;i<2;++i)if((status=trigger_byte(&next,value.flags+i)))return status;
    for(i=0;i<2;++i)if((status=group_number(&next,value.words+i)))return status;
    if((status=group_floats(&next,value.values,2)))return status;
    for(i=0;i<2;++i)if((status=group_string(&next,value.texts[i])))return status;
    if((status=group_number(&next,&value.link_count)))return status;
    value.link_offset=next.cursor;
    if((uint64_t)value.link_count*4>next.section.size-next.cursor)return RF_FORMAT;
    next.cursor+=value.link_count*4;
    value.has_orientation=event_name_equal(value.type,"Teleport") || event_name_equal(value.type,"Teleport_Player") ||
        event_name_equal(value.type,"Play_Vclip") || event_name_equal(value.type,"Alarm");
    if(value.has_orientation && (status=group_floats(&next,value.orientation_disk,9)))return status;
    for(i=0;i<4;++i)if((status=trigger_byte(&next,value.color_bytes+i)))return status;
    value.bytes=next.cursor-value.offset;++next.index;
    if(next.index==next.count && next.cursor!=next.section.size)return RF_FORMAT;
    *reader=next;*event=value;return RF_OK;
}
int rf_level_event_link(const rf_level *level,const rf_level_event *event,uint32_t index,uint32_t *uid)
{
    const rf_level_section *section;unsigned char raw[4];uint64_t offset;int status;
    if(!level || !event || !uid || index>=event->link_count)return RF_RANGE;
    section=rf_level_find(level,0x600);if(!section)return RF_NOT_FOUND;
    offset=(uint64_t)event->link_offset+(uint64_t)index*4;
    if(offset>section->size || section->size-offset<4)return RF_RANGE;
    status=rf_level_read(level,section,(uint32_t)offset,raw,4);if(!status)*uid=le32(raw);return status;
}

void rf_level_owned_events_close(rf_level_owned_events *events)
{
    if(events) {free(events->storage);memset(events,0,sizeof(*events));}
}
int rf_level_owned_events_open(const rf_level *level,uint32_t budget,rf_level_owned_events *result)
{
    rf_level_owned_events value={0};rf_level_event_reader reader;rf_level_event record;
    uint64_t bytes;uint32_t i,j;unsigned char *cursor,*end;int status;
    if(!level || !result)return RF_RANGE;
    status=rf_level_events_begin(level,&reader);if(status)return status;
    value.count=reader.count;bytes=sizeof(value)+(uint64_t)value.count*sizeof(*value.items);
    if(bytes>budget)return RF_RANGE;
    while((status=rf_level_event_next(&reader,&record))==RF_OK) {
        bytes+=(uint64_t)record.link_count*4;if(bytes>budget)return RF_RANGE;
    }
    if(status!=RF_NOT_FOUND)return status;
    value.allocated_bytes=(uint32_t)bytes;
    if(!value.count) {*result=value;return RF_OK;}
    value.storage=calloc(1,(size_t)(bytes-sizeof(value)));if(!value.storage)return RF_RANGE;
    value.items=(rf_level_owned_event *)value.storage;
    cursor=(unsigned char *)(value.items+value.count);end=(unsigned char *)value.storage+bytes-sizeof(value);
    status=rf_level_events_begin(level,&reader);if(status)goto failed;
    if(reader.count!=value.count) {status=RF_FORMAT;goto failed;}
    for(i=0;i<value.count;++i) {
        rf_level_owned_event *item=value.items+i;
        status=rf_level_event_next(&reader,&item->record);if(status)goto failed;
        if((uint64_t)item->record.link_count*4>(uint64_t)(end-cursor)) {status=RF_FORMAT;goto failed;}
        item->links=(uint32_t *)cursor;cursor+=item->record.link_count*4;
        for(j=0;j<item->record.link_count;++j)
            if((status=rf_level_event_link(level,&item->record,j,item->links+j)))goto failed;
    }
    if(cursor!=end) {status=RF_FORMAT;goto failed;}
    *result=value;return RF_OK;
 failed:
    rf_level_owned_events_close(&value);return status;
}

int rf_level_light_activate(const rf_level_light *record,uint32_t loader_default,uint32_t random_draw,rf_level_light_activation *out)
{
    rf_level_light_activation value;rf_vfx_light_definition *d=&value.definition;rf_vfx_light_candidate check;
    uint32_t shape,cycle,j;int status;
    if(!record || !out || loader_default>1)return RF_RANGE;
    shape=(record->flags>>4)&15;cycle=(record->flags>>8)&15;if(shape<1 || shape>3 || cycle<1 || cycle>4)return RF_RANGE;
    memset(&value,0,sizeof(value));d->type=shape+1;d->profile=record->profile;d->light_class=loader_default?0:record->flags&1;
    d->radius=record->radius;d->intensity=record->cycle[cycle==1 || cycle==3?3:0];
    value.enabled=(record->flags>>3)&1;value.phase=cycle==2 || cycle==4;
    value.visibility=record->flags&0x2000?2:(record->flags&4?1:0);
    /*45f260 stores x87 byte*reciprocal results; keep the intermediate in
     * double so NXDK does not substitute scalar SSE rounding here. */
    for(j=0;j<3;++j){d->position[j]=record->position[j];d->color[j]=(float)((double)record->color[j]*(double)0.003921568859368563f);}
    if(shape==2) {
        d->inner_angle=record->inner_angle*0.01745329238474369f;
        d->outer_angle=(float)(((double)record->inner_angle+record->outer_delta)*0.01745329238474369f);
        d->cone_scale=record->cone_scale;for(j=0;j<3;++j)d->axis[j]=record->orientation_disk[j];
    }
    if(shape==3) {
        float half=record->length*0.5f;
        if(!isfinite(half))return RF_RANGE;
        for(j=0;j<3;++j){float offset=record->orientation_disk[j+3]*half;d->position[j]=record->position[j]+offset;d->end[j]=record->position[j]-offset;}
    }
    if(cycle>=3) {
        uint32_t at=cycle==3?4:1;double r,t;
        if(random_draw>32767 || !isfinite(record->cycle[at]) || !isfinite(record->cycle[at+1]))return RF_RANGE;
        r=(random_draw*0.000030517578125)*record->cycle[at+1];t=((double)record->cycle[at]-record->cycle[at+1])+r+r;
        value.delay=t<0.1f?0.1f:(float)t;if(!isfinite(value.delay))return RF_RANGE;
    }
    status=rf_vfx_light_create(d,&check);if(status)return status;*out=value;return RF_OK;
}

int rf_level_owned_lights_open(const rf_level *level,uint32_t budget,uint32_t world,uint32_t loader_default,
    rf_random_state *random,rf_level_owned_lights **out)
{
    rf_level_light_reader reader;rf_level_light record;rf_level_owned_lights *value;
    rf_random_state rng={0};rf_vfx_light_candidate *sources;rf_vfx_light_link *links;
    uint64_t bytes;uint32_t i,draw,cycle;int status;
    if(!out || *out || world>1 || loader_default>1)return RF_RANGE;
    status=rf_level_lights_begin(level,&reader);if(status)return status;if(reader.count>1100)return RF_RANGE;
    bytes=sizeof(*value)+(uint64_t)reader.count*(sizeof(*value->items)+sizeof(*value->clocks))+1100u*(sizeof(*sources)+sizeof(*links));
    if(bytes>budget || bytes>SIZE_MAX || bytes>UINT32_MAX)return RF_RANGE;
    value=malloc((size_t)bytes);if(!value)return RF_IO;memset(value,0,sizeof(*value));
    value->count=reader.count;value->allocated_bytes=(uint32_t)bytes;value->items=(rf_level_light_runtime *)(value+1);
    sources=(rf_vfx_light_candidate *)(value->items+value->count);links=(rf_vfx_light_link *)(sources+1100);value->clocks=(rf_level_light_clock *)(links+1100);
    status=rf_vfx_light_pool_init(&value->pool,sources,links,1100);if(status)goto failed;
    if(random)rng=*random;
    for(i=0;i<value->count;++i) {
        rf_level_light_runtime *item=value->items+i;
        status=rf_level_light_next(&reader,&record);if(status)goto failed;
        draw=0;cycle=(record.flags>>8)&15;
        if(cycle==3 || cycle==4){if(!random){status=RF_RANGE;goto failed;}status=rf_random_next(&rng,&draw);if(status)goto failed;}
        status=rf_level_light_activate(&record,loader_default,draw,&item->activation);if(status)goto failed;
        status=rf_vfx_light_pool_create(&value->pool,&item->activation.definition,world,&item->id);if(status)goto failed;
        status=rf_vfx_light_pool_enable(&value->pool,item->id,(unsigned char)item->activation.enabled);if(status)goto failed;
        item->uid=record.uid;item->flags=record.flags;memcpy(item->cycle,record.cycle,sizeof(item->cycle));
        memset(value->clocks+i,0,sizeof(*value->clocks));
        value->clocks[i].phase=item->activation.phase;value->clocks[i].delay=item->activation.delay;
        value->clocks[i].intensity=item->activation.definition.intensity;
    }
    if(random)*random=rng;*out=value;return RF_OK;
failed:
    free(value);return status;
}
int rf_level_owned_light_shadow_modes(const rf_level_owned_lights *owner,const uint32_t *ids,
    uint32_t count,uint32_t *modes,uint32_t capacity)
{
    uint32_t result[63],i,j;
    if(!owner || count>63 || count>capacity || (count && (!ids || !modes)) ||
       owner->count>1100 || (owner->count && !owner->items) ||
       !owner->pool.sources || !owner->pool.capacity || owner->pool.capacity>1100)return RF_RANGE;
    for(i=0;i<count;i++) {
        if(ids[i]>=owner->pool.capacity || !owner->pool.sources[ids[i]].source.type)return RF_RANGE;
        for(j=0;j<owner->count;j++)if(owner->items[j].id==ids[i])break;
        if(j==owner->count)return RF_NOT_FOUND;
        result[i]=owner->items[j].activation.visibility;
        if(result[i]>2)return RF_RANGE;
    }
    if(count)memcpy(modes,result,count*sizeof(*modes));return RF_OK;
}

void rf_level_owned_lights_close(rf_level_owned_lights **owner)
{
    if(owner && *owner){free(*owner);*owner=NULL;}
}

int rf_level_light_clock_step(uint32_t flags,uint32_t enabled,const float cycle[6],float seconds,
    uint32_t random_draw,const rf_level_light_clock *state,rf_level_light_clock *out)
{
    rf_level_light_clock value;uint32_t mode=(flags>>8)&15,j;
    if(!state || !out || !cycle || state->phase>1 || mode<1 || mode>4)return RF_RANGE;
    value=*state;value.changed=value.random_used=0;
    if(mode==1 || mode==2 || !enabled){*out=value;return RF_OK;}
    if(!isfinite(seconds) || seconds<0 || !isfinite(state->elapsed) || state->elapsed<0 || !isfinite(state->delay) || state->delay<0)return RF_RANGE;
    for(j=0;j<6;++j)if(!isfinite(cycle[j]))return RF_RANGE;
    value.elapsed=(float)((double)seconds+state->elapsed);if(!isfinite(value.elapsed))return RF_RANGE;
    if(value.elapsed>=value.delay) {
        uint32_t at;double r;
        if(random_draw>32767)return RF_RANGE;value.elapsed=0;value.phase=!state->phase;at=value.phase?1:4;
        r=(random_draw*0.000030517578125)*cycle[at+1];value.delay=(float)((r+r)+((double)cycle[at]-cycle[at+1]));
        if(!isfinite(value.delay))return RF_RANGE;if(value.delay<0.1f)value.delay=0.1f;
        value.intensity=cycle[value.phase?0:3];value.changed=value.random_used=1;
    } else if(flags&2) {
        double ramp=(((double)cycle[0]-cycle[3])*value.elapsed)/value.delay;
        value.intensity=(float)(value.phase?(double)cycle[0]-ramp:ramp+cycle[3]);
        if(!isfinite(value.intensity))return RF_RANGE;value.changed=1;
    }
    *out=value;return RF_OK;
}

int rf_level_light_tick(const rf_level_light_runtime *record,rf_level_light_clock *clock,rf_vfx_light_pool *pool,
    float seconds,rf_random_state *random,uint32_t *visibility_update)
{
    rf_level_light_clock next;rf_random_state rng={0};uint32_t draw,visibility=0;int status;
    if(!record || !clock || !pool || !pool->sources || !pool->links || !pool->capacity || pool->capacity>1100 ||
        pool->count>pool->capacity || record->id>=pool->capacity || !pool->sources[record->id].source.type || !visibility_update)return RF_RANGE;
    status=rf_level_light_clock_step(record->flags,pool->sources[record->id].enabled,record->cycle,seconds,0,clock,&next);if(status)return status;
    if(next.random_used) {
        if(!random)return RF_RANGE;rng=*random;status=rf_random_next(&rng,&draw);if(status)return status;
        status=rf_level_light_clock_step(record->flags,pool->sources[record->id].enabled,record->cycle,seconds,draw,clock,&next);if(status)return status;
    }
    if(next.changed) {
        status=rf_vfx_light_pool_color(pool,record->id,next.intensity,record->activation.definition.color,&visibility);if(status)return status;
    }
    if(next.random_used)*random=rng;*clock=next;*visibility_update=visibility;return RF_OK;
}

int rf_level_campaign_open(rf_level *level,rf_vpp *archive,const char *directory,const char *name)
{
    static const char *archives[]={"levels1.vpp","levels2.vpp","levels3.vpp"};
    rf_vpp candidate={0};rf_level next;char path[1024];unsigned i;int n,status;size_t length;const char *separator;
    if(!level || !archive || archive->stream || !directory || !directory[0] || !name || !name[0])return RF_RANGE;
    length=strlen(directory);
    separator=(directory[length-1]=='/' || directory[length-1]=='\\')?"":(strchr(directory,'\\')?"\\":"/");
    for(i=0;i<3;i++) {
        n=snprintf(path,sizeof(path),"%s%s%s",directory,separator,archives[i]);
        if(n<0 || (unsigned)n>=sizeof(path))return RF_RANGE;
        status=rf_vpp_open(&candidate,path);if(status)return status;
        status=rf_level_open(&next,&candidate,name);
        if(!status) {*archive=candidate;next.archive=archive;*level=next;return RF_OK;}
        rf_vpp_close(&candidate);
        if(status!=RF_NOT_FOUND)return status;
    }
    return RF_NOT_FOUND;
}

/* Section200 format lead: rf-reversed/rfl.ksy (see docs/GEOMOD.md).
 * Independent bounded byte decoding; no CSG or region policy is inferred. */
static int geo_region_record(const unsigned char *p,uint32_t bytes,uint32_t *used,rf_geo_region *out)
{
    rf_geo_region v={0};uint32_t i,n=20,at=8;float values[16];
    if(bytes<20)return RF_FORMAT;
    memcpy(&v.uid,p,4);memcpy(&v.flags,p+4,2);memcpy(&v.hardness,p+6,2);
    if((v.flags&6)!=2 && (v.flags&6)!=4)return RF_FORMAT;
    if(v.hardness>100)return RF_FORMAT;
    if(v.flags&32)n+=4;
    if(v.flags&(4|32))n+=36;
    n+=(v.flags&4)?12:4;
    if(bytes<n)return RF_FORMAT;
    for(i=0;i<(n-8)/4;i++) {memcpy(values+i,p+8+i*4,4);if(!isfinite(values[i]))return RF_FORMAT;}
    if(v.flags&32){memcpy(&v.shallow_depth,p+at,4);at+=4;if(v.shallow_depth<0)return RF_FORMAT;}
    memcpy(v.position,p+at,12);at+=12;
    if(v.flags&(4|32)){memcpy(v.file_basis,p+at,36);at+=36;}
    if(v.flags&4) {
        memcpy(v.dimensions,p+at,12);
        for(i=0;i<3;i++)if(v.dimensions[i]<0)return RF_FORMAT;
    } else {memcpy(&v.radius,p+at,4);if(v.radius<0)return RF_FORMAT;}
    *out=v;*used=n;return RF_OK;
}
int rf_level_geo_regions_decode(const void *data,uint32_t bytes,
    rf_geo_region *out,uint32_t capacity,uint32_t *count)
{
    const unsigned char *p=data;uint32_t n,i,at=4,used;rf_geo_region v;int status;
    if(!data || !count)return RF_RANGE;
    if(bytes<4)return RF_FORMAT;
    memcpy(&n,p,4);if(n>(bytes-4)/24)return RF_FORMAT;
    if(out && capacity<n)return RF_RANGE;
    for(i=0;i<n;i++) {status=geo_region_record(p+at,bytes-at,&used,&v);if(status)return status;at+=used;}
    if(at!=bytes)return RF_FORMAT;
    if(out)for(i=0,at=4;i<n;i++) {geo_region_record(p+at,bytes-at,&used,&v);out[i]=v;at+=used;}
    *count=n;return RF_OK;
}
