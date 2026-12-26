#ifndef NINTENDOGS_PLATFORM_AUDIO_DS_AUDIO_H
#define NINTENDOGS_PLATFORM_AUDIO_DS_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DS_AUDIO_CHANNELS      16
#define DS_AUDIO_SAMPLE_RATE   32728
#define DS_MIC_RING_CAPACITY   16384

typedef enum DsWaveFormat {
    DS_WAVE_PCM8  = 0,
    DS_WAVE_PCM16 = 1,
    DS_WAVE_ADPCM = 2
} DsWaveFormat;

typedef struct DsSdatInfo {
    uint32_t file_size;
    uint32_t symb_offset;
    uint32_t info_offset;
    uint32_t fat_offset;
    uint32_t file_offset;
    uint32_t fat_entry_count;
} DsSdatInfo;

typedef struct DsSdatFatEntry {
    uint32_t offset;
    uint32_t size;
} DsSdatFatEntry;

typedef struct DsAudioChannel {
    bool active;
    bool loop;
    const int16_t *pcm16;
    uint32_t length_samples;
    uint32_t loop_start;
    double pos;
    double step;      /* sample_rate_src / sample_rate_out */
    uint8_t volume;   /* 0..127 */
    uint8_t pan;      /* 0 (left) .. 64 (center) .. 127 (right) */
} DsAudioChannel;

typedef struct DsAudioMixer {
    uint32_t output_rate;
    uint8_t master_volume; /* 0..127 */
    bool lock_init;
    uint64_t lock_storage[12];
    DsAudioChannel ch[DS_AUDIO_CHANNELS];
} DsAudioMixer;

/* No-Mic Voice Command Fallback for calling dogs and performing tricks. */
typedef enum DsVoiceCommand {
    DS_VOICE_CMD_NONE = 0,
    DS_VOICE_CMD_CALL_DOG,
    DS_VOICE_CMD_SIT,
    DS_VOICE_CMD_SHAKE,
    DS_VOICE_CMD_LIE_DOWN,
    DS_VOICE_CMD_ROLL_OVER,
    DS_VOICE_CMD_SPIN,
    DS_VOICE_CMD_JUMP,
    DS_VOICE_CMD_SPEAK,
    DS_VOICE_CMD_PLAY_DEAD,
    DS_VOICE_CMD_BEG,
    DS_VOICE_CMD_COUNT
} DsVoiceCommand;

typedef struct DsMicState {
    bool capturing;
    bool no_mic_fallback_enabled;
    int16_t ring[DS_MIC_RING_CAPACITY];
    size_t write_pos;
    DsVoiceCommand pending_command;
    uint32_t command_ttl_frames;
} DsMicState;

/* SDAT container & SWAR/SWAV IMA-ADPCM decoding */
bool ds_parse_sdat(const uint8_t *buf, size_t size, DsSdatInfo *out);
bool ds_sdat_get_fat_entry(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                           uint32_t file_id, DsSdatFatEntry *out);
uint32_t ds_sdat_get_swar_count(const uint8_t *buf, size_t size, const DsSdatInfo *info);
bool ds_sdat_get_swar_fat_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                             uint32_t swar_idx, uint32_t *out_fat_id);
uint32_t ds_sdat_get_seq_count(const uint8_t *buf, size_t size, const DsSdatInfo *info);
bool ds_sdat_get_seq_fat_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                            uint32_t seq_idx, uint32_t *out_fat_id);
bool ds_sdat_get_seq_bank_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                             uint32_t seq_idx, uint16_t *out_bank_id);
bool ds_sdat_get_bank_info(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                           uint32_t bank_idx, uint32_t *out_sbnk_fat_id, uint16_t out_swar_ids[4]);
uint32_t ds_swar_get_sample_count(const uint8_t *swar, size_t swar_size);
bool ds_swar_decode_sample(const uint8_t *swar, size_t swar_size, uint32_t sample_idx,
                           int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate);
bool ds_swar_decode_sample_ex(const uint8_t *swar, size_t swar_size, uint32_t sample_idx,
                              int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate,
                              bool *out_loop, uint32_t *out_loop_start);
size_t ds_decode_ima_adpcm(const uint8_t *src, size_t src_bytes, int16_t *dst_pcm, size_t max_samples);

/* 16-channel mixer */
DsAudioMixer *ds_audio_get_mixer(void);
void ds_audio_mixer_init(DsAudioMixer *m, uint32_t output_rate);
void ds_audio_mixer_shutdown(DsAudioMixer *m);
int  ds_audio_play_pcm16(DsAudioMixer *m, int channel, const int16_t *pcm,
                         uint32_t length_samples, uint32_t sample_rate,
                         uint8_t volume, uint8_t pan, bool loop, uint32_t loop_start);
void ds_audio_stop_channel(DsAudioMixer *m, int channel);
void ds_audio_stop_all(DsAudioMixer *m);
void ds_audio_mix(DsAudioMixer *m, int16_t *out_stereo, size_t frame_count);

/* Microphone & No-Mic Fallback */
DsMicState *ds_mic_get_state(void);
void ds_mic_init(DsMicState *mic);
void ds_mic_set_fallback_mode(DsMicState *mic, bool enabled);
void ds_mic_push_samples(DsMicState *mic, const int16_t *samples, size_t count);
int16_t ds_mic_read_latest(const DsMicState *mic);
float ds_mic_get_rms_level(const DsMicState *mic, size_t window_samples);

/* Trigger a synthetic voice command (fills mic ring buffer + queues semantic command). */
void ds_mic_trigger_voice_command(DsMicState *mic, DsVoiceCommand cmd);
DsVoiceCommand ds_mic_consume_voice_command(DsMicState *mic);
const char *ds_voice_command_name(DsVoiceCommand cmd);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_AUDIO_DS_AUDIO_H */
