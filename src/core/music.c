#include "rf/music.h"
#include <math.h>
#include <string.h>

static uint32_t u16(const unsigned char *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8);}
static uint32_t u32(const unsigned char *p){return u16(p)|(u16(p+2)<<16);}
static int16_t s16(const unsigned char *p){uint32_t v=u16(p);return v<32768?(int16_t)v:(int16_t)((int32_t)v-65536);}
static int16_t clamp16(int64_t v){return (int16_t)(v>32767?32767:v< -32768?-32768:v);}

static int music_header(rf_music_stream *s)
{
    unsigned char header[12],chunk[8],fmt[50],fact[4];uint32_t at=12,seen_fmt=0,seen_fact=0,seen_data=0,i;
    int status=rf_vpp_read(s->archive,&s->entry,0,header,sizeof(header));if(status)return status;
    if(memcmp(header,"RIFF",4)||memcmp(header+8,"WAVE",4)||u32(header+4)!=s->entry.size-8)return RF_FORMAT;
    while(at<s->entry.size) {
        uint32_t length,padded;
        if(s->entry.size-at<8)return RF_FORMAT;
        status=rf_vpp_read(s->archive,&s->entry,at,chunk,8);if(status)return status;
        length=u32(chunk+4);padded=length+(length&1u);
        if(length==UINT32_MAX||padded> s->entry.size-at-8)return RF_FORMAT;
        if(!memcmp(chunk,"fmt ",4)) {
            if(seen_fmt++ || (length!=16 && length!=18 && length!=50))return RF_FORMAT;
            status=rf_vpp_read(s->archive,&s->entry,at+8,fmt,length);if(status)return status;
            s->format=u16(fmt);s->source_rate=u32(fmt+4);
            if(s->format==2){
                /* Keep the installed ADPCM format and coefficient rules exact. */
                s->block_bytes=u16(fmt+12);s->block_frames=u16(fmt+18);
                if(length!=50||u16(fmt+2)!=2||(s->source_rate!=22050&&s->source_rate!=44100)||
                   (s->block_bytes!=1024&&s->block_bytes!=2048)||u16(fmt+14)!=4||u16(fmt+16)!=32||
                   s->block_frames!=s->block_bytes-12||u16(fmt+20)!=7)return RF_FORMAT;
                for(i=0;i<7;i++){
                    s->coefficients[i][0]=s16(fmt+22+i*4);
                    s->coefficients[i][1]=s16(fmt+24+i*4);
                }
            }else if(s->format==1){
                if((length!=16 && length!=18) || (length==18 && u16(fmt+16)) ||
                   u16(fmt+2)!=2 || (s->source_rate!=44100 && s->source_rate!=48000) ||
                   u16(fmt+12)!=4 || u16(fmt+14)!=16 ||
                   u32(fmt+8)!=s->source_rate*4)return RF_FORMAT;
            }else return RF_FORMAT;
        } else if(!memcmp(chunk,"fact",4)) {
            if(seen_fact++||length!=4)return RF_FORMAT;
            status=rf_vpp_read(s->archive,&s->entry,at+8,fact,4);if(status)return status;
            s->total_frames=u32(fact);
        } else if(!memcmp(chunk,"data",4)) {
            if(seen_data++)return RF_FORMAT;
            s->data_offset=at+8;s->data_bytes=length;
        }
        at+=8+padded;
    }
    if(!seen_fmt || !seen_data || !s->data_bytes)return RF_FORMAT;
    if(s->format==1){
        if(s->data_bytes%4 || (seen_fact && s->total_frames!=s->data_bytes/4))return RF_FORMAT;
        s->total_frames=s->data_bytes/4;return RF_OK;
    }
    if(!seen_fact||!s->total_frames||
       !s->data_bytes||s->data_bytes%s->block_bytes||
       (uint64_t)s->total_frames>(uint64_t)(s->data_bytes/s->block_bytes)*s->block_frames||
       s->total_frames<=((s->data_bytes/s->block_bytes)-1)*s->block_frames)return RF_FORMAT;
    return RF_OK;
}

static uint32_t music_blocks(const rf_music_stream *s)
{
    return s->format==1?s->total_frames/1012u+!!(s->total_frames%1012u):s->data_bytes/s->block_bytes;
}

static int music_pcm_block(rf_music_stream *s)
{
    uint32_t base,frames,i;unsigned char *raw=(unsigned char *)s->decoded;int status;
    if(s->block_index>=music_blocks(s))return RF_NOT_FOUND;
    base=s->block_index*1012u;frames=s->total_frames-base;
    if(frames>1012u)frames=1012u;
    /* Entry validation bounds total_frames*4 by data_bytes. Decode in place:
     * writing one int16 never overwrites the following unread source pair. */
    status=rf_vpp_read(s->archive,&s->entry,s->data_offset+base*4u,raw,frames*4u);
    if(status)return status;
    for(i=0;i<frames*2u;i++)s->decoded[i]=s16(raw+i*2u);
    ++s->block_index;s->decoded_frames=frames;s->decoded_at=0;return RF_OK;
}

static int music_block(rf_music_stream *s)
{
    static const uint16_t adaptation[16]={230,230,230,230,307,409,512,614,768,614,512,409,307,230,230,230};
    unsigned char raw[2048];int32_t delta[2],one[2],two[2];uint32_t pred[2],i,c,frames,base;
    int status;
    if(s->format==1)return music_pcm_block(s);
    if(s->block_index>=s->data_bytes/s->block_bytes)return RF_NOT_FOUND;
    status=rf_vpp_read(s->archive,&s->entry,s->data_offset+s->block_index*s->block_bytes,raw,s->block_bytes);if(status)return status;
    ++s->block_index;
    for(c=0;c<2;c++){
        pred[c]=raw[c];if(pred[c]>=7)return RF_FORMAT;
        delta[c]=(int32_t)u16(raw+2+c*2);if(delta[c]<16)return RF_FORMAT;
        one[c]=s16(raw+6+c*2);two[c]=s16(raw+10+c*2);
        s->decoded[c]=(int16_t)two[c];s->decoded[2+c]=(int16_t)one[c];
    }
    for(i=0;i<s->block_frames-2;i++)for(c=0;c<2;c++){
        uint32_t nibble=c?(raw[14+i]&15u):(raw[14+i]>>4);
        int32_t signed_nibble=nibble<8?(int32_t)nibble:(int32_t)nibble-16;
        int32_t value=(one[c]*s->coefficients[pred[c]][0]+two[c]*s->coefficients[pred[c]][1])/256;
        value=clamp16((int64_t)value+signed_nibble*(int64_t)delta[c]);two[c]=one[c];one[c]=value;
        s->decoded[(i+2)*2+c]=(int16_t)value;
        {int64_t next=(int64_t)delta[c]*adaptation[nibble]/256;
         delta[c]=(int32_t)(next>268435455?268435455:next<16?16:next);}
    }
    base=(s->block_index-1)*s->block_frames;frames=s->total_frames-base;
    s->decoded_frames=frames<s->block_frames?frames:s->block_frames;s->decoded_at=0;return RF_OK;
}

static int music_next(rf_music_stream *s,int16_t out[2])
{
    int status;
    if(s->decoded_at>=s->decoded_frames){
        if(s->looping && s->block_index==music_blocks(s)){s->block_index=0;++s->loops;}
        status=music_block(s);if(status)return status;
    }
    out[0]=s->decoded[s->decoded_at*2];out[1]=s->decoded[s->decoded_at*2+1];++s->decoded_at;
    return RF_OK;
}

int rf_music_start(rf_music_stream *stream,rf_vpp *archive,const char *name)
{
    rf_music_stream next={0};int status;
    if(!stream||!archive||!archive->stream||!name||!name[0])return RF_RANGE;
    next.archive=archive;status=rf_vpp_find(archive,name,&next.entry);if(status)return status;
    if(next.entry.size<44)return RF_FORMAT;
    status=music_header(&next);if(status)return status;
    status=music_next(&next,next.current);if(status)return status;
    status=music_next(&next,next.next);
    if(status==RF_NOT_FOUND){memcpy(next.next,next.current,sizeof(next.next));next.end_pending=1;}
    else if(status)return status;
    next.active=1;*stream=next;return RF_OK;
}

void rf_music_stop(rf_music_stream *stream,float seconds)
{
    uint32_t frames;
    if(!stream||!stream->active)return;
    if(!isfinite(seconds)||seconds<=0){stream->active=0;return;}
    if(seconds>30)seconds=30;
    frames=(uint32_t)(seconds*48000.f);if(!frames)frames=1;
    stream->fade_remaining=stream->fade_total=frames;
}

int rf_music_mix(rf_music_stream *stream,int16_t *stereo,uint32_t frames)
{
    uint32_t i,c;int status;
    if(!stream||!stereo)return RF_RANGE;
    if(!stream->active)return RF_OK;
    for(i=0;i<frames&&stream->active;i++){
        for(c=0;c<2;c++){
            int32_t sample=(int32_t)(((int64_t)stream->current[c]*(48000-stream->phase)+
                (int64_t)stream->next[c]*stream->phase)/48000);
            if(stream->fade_total)sample=(int32_t)((int64_t)sample*stream->fade_remaining/stream->fade_total);
            stereo[i*2+c]=clamp16((int32_t)stereo[i*2+c]+sample);
        }
        if(stream->fade_total&&!--stream->fade_remaining){stream->active=0;break;}
        stream->phase+=stream->source_rate;
        if(stream->phase>=48000){
            stream->phase-=48000;
            if(stream->end_pending){stream->active=0;break;}
            memcpy(stream->current,stream->next,sizeof(stream->current));
            status=music_next(stream,stream->next);
            if(status==RF_NOT_FOUND){
                /* Hold the final source frame for its full resampled interval.
                 * Stopping here would discard it when next-lookahead reaches EOF. */
                memcpy(stream->next,stream->current,sizeof(stream->next));
                stream->end_pending=1;continue;
            }
            if(status){stream->active=0;return status;}
        }
    }
    return RF_OK;
}

void rf_music_reset(rf_music_stream *stream){if(stream)memset(stream,0,sizeof(*stream));}
