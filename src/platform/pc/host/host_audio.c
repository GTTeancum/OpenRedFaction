/* PC host: the Xbox sound chip's voices as XAudio2 voices. audio.c drives
 * them exactly as it drives the APU: one voice per sound, left/right gains
 * in the voice, two queued blocks for music and movies. */
#include "host.h"
#define COBJMACROS
#include <xaudio2.h>
#include <xapo.h>
#include <nxaudio.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib,"xaudio2.lib")
#pragma comment(lib,"ole32.lib")
static int16_t output_monitor[4096];
void *g_hw_ac97_buffer=output_monitor; /* the APU's output ring; not readable here */
typedef struct host_voice {
    IXAudio2VoiceCallback events;IXAudio2SourceVoice *source;nxAudioVoice *owner;volatile LONG state;
} host_voice;
static IXAudio2 *engine;static IXAudio2MasteringVoice *master;
static void STDMETHODCALLTYPE on_pass_start(IXAudio2VoiceCallback *t,UINT32 n){(void)t;(void)n;}
static void STDMETHODCALLTYPE on_none(IXAudio2VoiceCallback *t){(void)t;}
static void STDMETHODCALLTYPE on_context(IXAudio2VoiceCallback *t,void *c){(void)t;(void)c;}
static void STDMETHODCALLTYPE on_error(IXAudio2VoiceCallback *t,void *c,HRESULT e){(void)t;(void)c;host_log("Sound voice error %08lx",e);}
static void STDMETHODCALLTYPE on_end(IXAudio2VoiceCallback *t,void *context)
{
    host_voice *v=(host_voice *)t;nxAudioVoice *voice;int i;KIRQL irql=KeRaiseIrqlToDpcLevel();
    voice=v->owner;
    if(voice) {
        for(i=0;i<2;i++)if(voice->buffers_hardware[i]==(const nxAudioBuffer *)context)voice->buffers_hardware[i]=NULL;
        if(!voice->buffers_hardware[0] && !voice->buffers_hardware[1])v->state=NX_STOPPED;
        if(voice->callback)voice->callback(voice,voice->user_context);
    }
    KfLowerIrql(irql);
}
/* ---- test runs: the finished mix goes to a file instead of the speakers ---- */
static const GUID tap_id={0xA410B984,0x9839,0x4819,{0xA0,0xBE,0x28,0x56,0xAE,0x6B,0x3A,0xDB}};
static FILE *record;static uint32_t recorded;
static HRESULT STDMETHODCALLTYPE tap_query(IXAPO *t,REFIID id,void **out)
{if(IsEqualGUID(id,&IID_IUnknown) || IsEqualGUID(id,&tap_id)){*out=t;return S_OK;}*out=NULL;return E_NOINTERFACE;}
static ULONG STDMETHODCALLTYPE tap_ref(IXAPO *t){(void)t;return 1;}
static HRESULT STDMETHODCALLTYPE tap_properties(IXAPO *t,XAPO_REGISTRATION_PROPERTIES **out)
{
    XAPO_REGISTRATION_PROPERTIES *p=CoTaskMemAlloc(sizeof(*p));(void)t;if(!p)return E_OUTOFMEMORY;
    memset(p,0,sizeof(*p));p->MajorVersion=1;p->Flags=0x3f;
    p->MinInputBufferCount=p->MaxInputBufferCount=p->MinOutputBufferCount=p->MaxOutputBufferCount=1;*out=p;return S_OK;
}
static HRESULT STDMETHODCALLTYPE tap_format(IXAPO *t,const WAVEFORMATEX *a,const WAVEFORMATEX *b,WAVEFORMATEX **c){(void)t;(void)a;(void)b;if(c)*c=NULL;return S_OK;}
static HRESULT STDMETHODCALLTYPE tap_initialize(IXAPO *t,const void *d,UINT32 n){(void)t;(void)d;(void)n;return S_OK;}
static void STDMETHODCALLTYPE tap_none(IXAPO *t){(void)t;}
static HRESULT STDMETHODCALLTYPE tap_lock(IXAPO *t,UINT32 a,const XAPO_LOCKFORPROCESS_PARAMETERS *b,UINT32 c,const XAPO_LOCKFORPROCESS_PARAMETERS *d){(void)t;(void)a;(void)b;(void)c;(void)d;return S_OK;}
static void STDMETHODCALLTYPE tap_process(IXAPO *t,UINT32 a,const XAPO_PROCESS_BUFFER_PARAMETERS *in,UINT32 b,XAPO_PROCESS_BUFFER_PARAMETERS *out,BOOL on)
{
    static float quiet[8192];UINT32 n=in->ValidFrameCount;(void)t;(void)a;(void)b;(void)on;if(n>4096)n=4096;
    fwrite(in->BufferFlags==XAPO_BUFFER_VALID?in->pBuffer:(void *)quiet,8,n,record);recorded+=n;if(!(recorded&0xffff))fflush(record);
    memset(out->pBuffer,0,n*8);out->ValidFrameCount=in->ValidFrameCount;out->BufferFlags=XAPO_BUFFER_VALID;
}
static UINT32 STDMETHODCALLTYPE tap_frames(IXAPO *t,UINT32 n){(void)t;return n;}
/* xapo.h leaves the IUnknown entries out of its C declaration. */
static const void *const tap_calls[]={tap_query,tap_ref,tap_ref,tap_properties,tap_format,tap_format,tap_initialize,tap_none,tap_lock,tap_none,tap_process,tap_frames,tap_frames};
static const void *const *tap=tap_calls;
static void record_open(void)
{
    XAUDIO2_EFFECT_DESCRIPTOR d={(IUnknown *)&tap,TRUE,2};XAUDIO2_EFFECT_CHAIN chain={1,&d};
    if(!host_sound_file[0] || !master)return;
    if(!record)record=fopen(host_sound_file,"wb"); /* 48 kHz stereo 32-bit float, no header */
    if(!record || FAILED(IXAudio2MasteringVoice_SetEffectChain(master,&chain))){host_log("Sound recording failed");IXAudio2MasteringVoice_SetVolume(master,0,XAUDIO2_COMMIT_NOW);}
}
static IXAudio2VoiceCallbackVtbl events={on_pass_start,on_none,on_none,on_context,on_end,on_context,on_error};
bool nxAudioInit(const nxAudioInitParams *parameters)
{
    (void)parameters;
    if(engine)return true;
    CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if(FAILED(XAudio2Create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))){engine=NULL;return false;}
    if(FAILED(IXAudio2_CreateMasteringVoice(engine,&master,2,48000,0,NULL,NULL,AudioCategory_GameEffects))) {
        /* No sound device: keep the game running, silent. */
        host_log("No sound output device");master=NULL;
    }
    record_open();return true;
}
void nxAudioShutdown(void)
{
    if(master)IXAudio2MasteringVoice_DestroyVoice(master);
    if(engine)IXAudio2_Release(engine);
    master=NULL;engine=NULL;
}
bool nxAudioBufferInitialize(nxAudioBuffer *b,const void *data,uint32_t bytes){b->buffer=data;b->size_bytes=bytes;return data && bytes;}
bool nxAudioVoiceCreate(nxAudioVoice *voice,const nxAudioFormat *format)
{
    host_voice *v;WAVEFORMATEX w={0};
    memset(voice,0,sizeof(*voice));voice->format=*format;
    v=calloc(1,sizeof(*v));if(!v)return false;
    v->events.lpVtbl=&events;v->owner=voice;v->state=NX_STOPPED;voice->host=v;
    w.wFormatTag=WAVE_FORMAT_PCM;w.nChannels=format->channels;w.nSamplesPerSec=format->sample_rate;
    w.wBitsPerSample=(WORD)(format->bytes_per_sample*8);w.nBlockAlign=(WORD)(w.nChannels*format->bytes_per_sample);
    w.nAvgBytesPerSec=w.nSamplesPerSec*w.nBlockAlign;
    if(master && FAILED(IXAudio2_CreateSourceVoice(engine,&v->source,&w,XAUDIO2_VOICE_NOPITCH,1.f,&v->events,NULL,NULL)))v->source=NULL;
    if(master && !v->source){free(v);voice->host=NULL;return false;}
    return true;
}
void nxAudioVoiceDestroy(nxAudioVoice *voice)
{
    host_voice *v=voice->host;
    if(!v)return;
    /* DestroyVoice waits for running callbacks, so never hold their lock here. */
    if(v->source)IXAudio2SourceVoice_DestroyVoice(v->source);
    free(v);voice->host=NULL;voice->buffers_hardware[0]=voice->buffers_hardware[1]=NULL;
}
static bool submit(nxAudioVoice *voice,const nxAudioBuffer *buffer)
{
    host_voice *v=voice->host;XAUDIO2_BUFFER b={0};int i;bool ok=false;KIRQL irql=KeRaiseIrqlToDpcLevel();
    for(i=0;i<2;i++)if(!voice->buffers_hardware[i])break;
    if(v && i<2) {
        b.AudioBytes=buffer->size_bytes;b.pAudioData=buffer->buffer;b.pContext=(void *)buffer;
        if(voice->looping)b.LoopCount=XAUDIO2_LOOP_INFINITE;
        voice->buffers_hardware[i]=buffer;ok=true;
        if(v->source && FAILED(IXAudio2SourceVoice_SubmitSourceBuffer(v->source,&b,NULL))){voice->buffers_hardware[i]=NULL;ok=false;}
    }
    KfLowerIrql(irql);return ok;
}
/* A static voice's block is handed over at start, when looping is known. */
bool nxAudioBufferSubmit(nxAudioVoice *voice,const nxAudioBuffer *buffer){voice->user_context=(void *)buffer;return true;}
bool nxAudioBufferQueue(nxAudioVoice *voice,const nxAudioBuffer *buffer){return submit(voice,buffer);}
void nxAudioBufferSetCallback(nxAudioVoice *voice,nxAudioVoiceCallback callback,void *context){voice->user_context=context;voice->callback=callback;}
bool nxAudioVoiceSetLooping(nxAudioVoice *voice,bool looping){voice->looping=looping;return true;}
bool nxAudioVoiceStart(nxAudioVoice *voice)
{
    host_voice *v=voice->host;
    if(!v)return false;
    if(voice->format.type==NX_VOICE_TYPE_2D_STATIC && v->state==NX_STOPPED && !submit(voice,voice->user_context))return false;
    if(!voice->buffers_hardware[0] && !voice->buffers_hardware[1])return false;
    v->state=NX_PLAYING;
    if(!v->source) { /* silent output: a one-shot ends at once */
        if(!voice->looping){voice->buffers_hardware[0]=voice->buffers_hardware[1]=NULL;v->state=NX_STOPPED;}
        return true;
    }
    return SUCCEEDED(IXAudio2SourceVoice_Start(v->source,0,XAUDIO2_COMMIT_NOW));
}
bool nxAudioVoiceStop(nxAudioVoice *voice)
{
    host_voice *v=voice->host;KIRQL irql;
    if(!v)return false;
    if(v->source){IXAudio2SourceVoice_Stop(v->source,0,XAUDIO2_COMMIT_NOW);IXAudio2SourceVoice_FlushSourceBuffers(v->source);}
    /* The mixer lets go of a flushed block at its next pass; callers destroy
     * the voice (which waits for that) before they reuse the samples. */
    irql=KeRaiseIrqlToDpcLevel();v->state=NX_STOPPED;KfLowerIrql(irql);return true;
}
bool nxAudioVoicePause(nxAudioVoice *voice)
{
    host_voice *v=voice->host;
    if(!v || v->state!=NX_PLAYING)return false;
    if(v->source)IXAudio2SourceVoice_Stop(v->source,0,XAUDIO2_COMMIT_NOW);
    v->state=NX_PAUSED;return true;
}
nxAudioVoiceState nxAudioVoiceGetState(const nxAudioVoice *voice){const host_voice *v=voice->host;return v?(nxAudioVoiceState)v->state:NX_STOPPED;}
bool nxAudioVoiceSetChannelGain(nxAudioVoice *voice,float left,float right,float center,float lfe,float rear_left,float rear_right)
{
    host_voice *v=voice->host;float m[4]={0};(void)center;(void)lfe;(void)rear_left;(void)rear_right;
    if(!v)return false;
    if(!v->source)return true;
    if(voice->format.channels==1){m[0]=left;m[1]=right;}else{m[0]=left;m[3]=right;}
    return SUCCEEDED(IXAudio2SourceVoice_SetOutputMatrix(v->source,(IXAudio2Voice *)master,voice->format.channels,2,m,XAUDIO2_COMMIT_NOW));
}
