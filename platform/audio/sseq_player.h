#ifndef NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H
#define NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SSEQ_MAX_VOICES      16
#define SSEQ_MAX_TRACKS      8
#define SSEQ_MAX_INSTRUMENTS 64

typedef struct SseqInstrument {
    bool loaded;
    int16_t *pcm;
    uint32_t sample_count;
    uint32_t sample_rate;
    uint8_t base_note;
    bool loop;
    uint32_t loop_start;
    uint8_t pan; /* 0..127 */
} SseqInstrument;

typedef struct SseqTrack {
    bool active;
    size_t pos;
    int32_t wait_ticks;
    uint8_t program;
    uint8_t volume;
    uint8_t pan;
    size_t call_stack[4];
    uint8_t call_sp;
    size_t loop_pos[4];
    uint8_t loop_cnt[4];
    uint8_t loop_sp;
} SseqTrack;

typedef struct SseqVoice {
    bool active;
    int inst_idx; /* >=0 if backed by SBNK/SWAR PCM sample, -1 for synth fallback */
    double sample_pos;
    double sample_step;
    float phase;
    float freq_hz;
    float gain;
    float pan_l;
    float pan_r;
    int32_t samples_left;
    int32_t total_samples;
} SseqVoice;

typedef struct SseqPlayer {
    uint8_t *data;
    size_t data_size;
    uint32_t sample_rate;
    uint16_t tempo_bpm;
    double samples_per_tick;
    double tick_accum;
    bool playing;
    bool muted;
    bool lock_init;
    uint64_t lock_storage[12];
    uint32_t notes_played;
    uint32_t instruments_loaded;
    SseqTrack tracks[SSEQ_MAX_TRACKS];
    SseqVoice voices[SSEQ_MAX_VOICES];
    SseqInstrument instruments[SSEQ_MAX_INSTRUMENTS];
} SseqPlayer;

void sseq_player_init(SseqPlayer *p, uint32_t sample_rate);
void sseq_player_shutdown(SseqPlayer *p);
bool sseq_player_load(SseqPlayer *p, const uint8_t *sseq_buf, size_t size);
/* Load SBNK + SWAR instrument samples for seq_idx from an SDAT buffer for authentic DS BGM. */
uint32_t sseq_player_load_sbnk_from_sdat(SseqPlayer *p, const uint8_t *sdat, size_t sdat_size,
                                         uint32_t seq_idx);
void sseq_player_set_muted(SseqPlayer *p, bool muted);

/* Mix SSEQ background music additively into stereo 16-bit PCM frames. */
void sseq_player_mix_additive(SseqPlayer *p, int16_t *io_stereo, size_t frame_count);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_AUDIO_SSEQ_PLAYER_H */
