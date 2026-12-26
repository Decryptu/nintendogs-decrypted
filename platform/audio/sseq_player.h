#ifndef NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H
#define NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SSEQ_MAX_VOICES 8

typedef struct SseqVoice {
    bool active;
    float phase;
    float freq_hz;
    float gain;
    int32_t samples_left;
    int32_t total_samples;
} SseqVoice;

typedef struct SseqPlayer {
    uint8_t *data;
    size_t data_size;
    size_t pos;
    uint32_t sample_rate;
    uint16_t tempo_bpm;
    double samples_per_tick;
    double tick_accum;
    int32_t wait_ticks;
    bool playing;
    bool muted;
    uint32_t notes_played;
    SseqVoice voices[SSEQ_MAX_VOICES];
} SseqPlayer;

void sseq_player_init(SseqPlayer *p, uint32_t sample_rate);
void sseq_player_shutdown(SseqPlayer *p);
bool sseq_player_load(SseqPlayer *p, const uint8_t *sseq_buf, size_t size);
void sseq_player_set_muted(SseqPlayer *p, bool muted);

/* Mix synthesized SSEQ background music additively into stereo 16-bit PCM frames. */
void sseq_player_mix_additive(SseqPlayer *p, int16_t *io_stereo, size_t frame_count);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H */
