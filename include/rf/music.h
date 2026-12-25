#ifndef RF_MUSIC_H
#define RF_MUSIC_H

#include "rf/vpp.h"
#include <stdint.h>

/* One bounded, streamed stereo music voice. Installed MS ADPCM retains its
 * exact decoder: 22050 Hz tracks use 1024-byte/1012-frame blocks, the
 * cutscene mixes in audio.vpp 44100 Hz 2048-byte/2036-frame ones. PCM16 at 44100 or 48000 Hz uses
 * the same 1012-frame decoded buffer, including a short final block. Neither
 * path allocates or retains the whole track. Output remains stereo 48000 Hz. */
typedef struct rf_music_stream {
    rf_vpp *archive;
    rf_vpp_entry entry;
    uint32_t data_offset,data_bytes,total_frames,block_index,decoded_frames,decoded_at;
    uint32_t phase,active,fade_remaining,fade_total;
    uint32_t format,source_rate,block_bytes,block_frames;
    /* Whole-track looping follows Bluebeard loop metadata, not event flags.
     * Installed music loop starts are zero. Configure looping after start. */
    uint32_t looping,loops,end_pending;
    int16_t coefficients[7][2];
    int16_t decoded[2036*2],current[2],next[2];
} rf_music_stream;

int rf_music_start(rf_music_stream *stream,rf_vpp *archive,const char *name);
void rf_music_stop(rf_music_stream *stream,float seconds);
int rf_music_mix(rf_music_stream *stream,int16_t *stereo,uint32_t frames);
void rf_music_reset(rf_music_stream *stream);

#endif
