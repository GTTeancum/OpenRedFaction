/* The nxaudio voice calls audio.c uses, on XAudio2 (host_audio.c). */
#ifndef RF_HOST_NXAUDIO_H
#define RF_HOST_NXAUDIO_H
#include <stdbool.h>
#include <stdint.h>
#include <xboxkrnl/xboxkrnl.h>
typedef enum {NX_PLAYING,NX_PAUSED,NX_STOPPING,NX_STOPPED} nxAudioVoiceState;
typedef enum {NX_VOICE_TYPE_2D_STATIC,NX_VOICE_TYPE_2D_STREAM} nxAudioVoiceType;
typedef enum {NX_AUDIO_CODEC_PCM} nxAudioCodec;
typedef struct {uint32_t sample_rate;uint8_t channels,bytes_per_sample;nxAudioCodec codec;nxAudioVoiceType type;} nxAudioFormat;
typedef struct {uint32_t unused;} nxAudioInitParams;
typedef struct nxAudioBuffer {const void *buffer;uint32_t size_bytes;} nxAudioBuffer;
struct nxAudioVoice;
typedef void (*nxAudioVoiceCallback)(struct nxAudioVoice *voice,void *user_context);
typedef struct nxAudioVoice {
    nxAudioFormat format;const nxAudioBuffer *buffers_hardware[2];
    nxAudioVoiceCallback callback;void *user_context;bool looping;void *host;
} nxAudioVoice;
bool nxAudioInit(const nxAudioInitParams *parameters);
void nxAudioShutdown(void);
bool nxAudioBufferInitialize(nxAudioBuffer *buffer,const void *data,uint32_t bytes);
bool nxAudioBufferSubmit(nxAudioVoice *voice,const nxAudioBuffer *buffer);
bool nxAudioBufferQueue(nxAudioVoice *voice,const nxAudioBuffer *buffer);
void nxAudioBufferSetCallback(nxAudioVoice *voice,nxAudioVoiceCallback callback,void *context);
bool nxAudioVoiceCreate(nxAudioVoice *voice,const nxAudioFormat *format);
void nxAudioVoiceDestroy(nxAudioVoice *voice);
bool nxAudioVoiceStart(nxAudioVoice *voice);
bool nxAudioVoiceStop(nxAudioVoice *voice);
bool nxAudioVoicePause(nxAudioVoice *voice);
nxAudioVoiceState nxAudioVoiceGetState(const nxAudioVoice *voice);
bool nxAudioVoiceSetChannelGain(nxAudioVoice *voice,float front_left,float front_right,float center,float lfe,float rear_left,float rear_right);
bool nxAudioVoiceSetLooping(nxAudioVoice *voice,bool looping);
#endif
