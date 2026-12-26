#include "ds_audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void mixer_lock_init(DsAudioMixer *m) {
    InitializeCriticalSection((CRITICAL_SECTION *)m->lock_storage);
    m->lock_init = true;
}
static void mixer_lock_destroy(DsAudioMixer *m) {
    if (m->lock_init) {
        DeleteCriticalSection((CRITICAL_SECTION *)m->lock_storage);
        m->lock_init = false;
    }
}
static void mixer_lock(DsAudioMixer *m) {
    if (m->lock_init) EnterCriticalSection((CRITICAL_SECTION *)m->lock_storage);
}
static void mixer_unlock(DsAudioMixer *m) {
    if (m->lock_init) LeaveCriticalSection((CRITICAL_SECTION *)m->lock_storage);
}
#else
#include <pthread.h>
static void mixer_lock_init(DsAudioMixer *m) {
    pthread_mutex_init((pthread_mutex_t *)m->lock_storage, NULL);
    m->lock_init = true;
}
static void mixer_lock_destroy(DsAudioMixer *m) {
    if (m->lock_init) {
        pthread_mutex_destroy((pthread_mutex_t *)m->lock_storage);
        m->lock_init = false;
    }
}
static void mixer_lock(DsAudioMixer *m) {
    if (m->lock_init) pthread_mutex_lock((pthread_mutex_t *)m->lock_storage);
}
static void mixer_unlock(DsAudioMixer *m) {
    if (m->lock_init) pthread_mutex_unlock((pthread_mutex_t *)m->lock_storage);
}
#endif

static bool range_ok(size_t off, size_t len, size_t total) {
    return off <= total && len <= total - off;
}

static DsAudioMixer g_mixer;
static bool g_mixer_init = false;
static DsMicState g_mic;
static bool g_mic_init = false;

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int16_t read_s16_le(const uint8_t *p) {
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t clamp_s16(int32_t v) {
    if (v < -32768) return -32768;
    if (v > 32767) return 32767;
    return (int16_t)v;
}

bool ds_parse_sdat(const uint8_t *buf, size_t size, DsSdatInfo *out) {
    if (!buf || !out || size < 64u) return false;
    if (memcmp(buf, "SDAT", 4) != 0) return false;
    memset(out, 0, sizeof(*out));
    out->file_size   = read_u32_le(buf + 8);
    out->symb_offset = read_u32_le(buf + 16);
    out->info_offset = read_u32_le(buf + 24);
    out->fat_offset  = read_u32_le(buf + 32);
    out->file_offset = read_u32_le(buf + 40);

    if (range_ok((size_t)out->fat_offset, 12u, size) && memcmp(buf + out->fat_offset, "FAT ", 4) == 0) {
        out->fat_entry_count = read_u32_le(buf + out->fat_offset + 8);
    }
    return true;
}

bool ds_sdat_get_fat_entry(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                           uint32_t file_id, DsSdatFatEntry *out) {
    if (!buf || !info || !out || file_id >= info->fat_entry_count) return false;
    if ((size_t)file_id > (size / 16u)) return false;
    size_t entry_off = (size_t)info->fat_offset + 12u + (size_t)file_id * 16u;
    if (!range_ok(entry_off, 8u, size)) return false;
    out->offset = read_u32_le(buf + entry_off);
    out->size   = read_u32_le(buf + entry_off + 4);
    return range_ok((size_t)out->offset, (size_t)out->size, size);
}

uint32_t ds_sdat_get_swar_count(const uint8_t *buf, size_t size, const DsSdatInfo *info) {
    if (!buf || !info || !range_ok((size_t)info->info_offset, 40u, size)) return 0u;
    if (memcmp(buf + info->info_offset, "INFO", 4) != 0) return 0u;
    uint32_t swar_rel = read_u32_le(buf + info->info_offset + 8u + 3u * 4u);
    if (!range_ok((size_t)info->info_offset, (size_t)swar_rel, size)) return 0u;
    size_t tbl = (size_t)info->info_offset + swar_rel;
    if (!range_ok(tbl, 4u, size)) return 0u;
    return read_u32_le(buf + tbl);
}

bool ds_sdat_get_swar_fat_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                             uint32_t swar_idx, uint32_t *out_fat_id) {
    if (!buf || !info || !out_fat_id) return false;
    uint32_t cnt = ds_sdat_get_swar_count(buf, size, info);
    if (swar_idx >= cnt) return false;
    uint32_t swar_rel = read_u32_le(buf + info->info_offset + 8u + 3u * 4u);
    size_t entry_ptr_off = (size_t)info->info_offset + swar_rel + 4u + (size_t)swar_idx * 4u;
    if (entry_ptr_off + 4u > size) return false;
    uint32_t entry_rel = read_u32_le(buf + entry_ptr_off);
    if (entry_rel == 0u) return false;
    size_t entry_off = (size_t)info->info_offset + entry_rel;
    if (entry_off + 2u > size) return false;
    *out_fat_id = (uint32_t)((uint16_t)buf[entry_off] | ((uint16_t)buf[entry_off + 1] << 8));
    return true;
}

uint32_t ds_sdat_get_seq_count(const uint8_t *buf, size_t size, const DsSdatInfo *info) {
    if (!buf || !info || !range_ok((size_t)info->info_offset, 16u, size)) return 0u;
    if (memcmp(buf + info->info_offset, "INFO", 4) != 0) return 0u;
    uint32_t seq_rel = read_u32_le(buf + info->info_offset + 8u);
    if (!range_ok((size_t)info->info_offset, (size_t)seq_rel, size)) return 0u;
    size_t tbl = (size_t)info->info_offset + seq_rel;
    if (!range_ok(tbl, 4u, size)) return 0u;
    return read_u32_le(buf + tbl);
}

bool ds_sdat_get_seq_fat_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                            uint32_t seq_idx, uint32_t *out_fat_id) {
    if (!buf || !info || !out_fat_id) return false;
    uint32_t cnt = ds_sdat_get_seq_count(buf, size, info);
    if (seq_idx >= cnt) return false;
    uint32_t seq_rel = read_u32_le(buf + info->info_offset + 8u);
    size_t entry_ptr_off = (size_t)info->info_offset + seq_rel + 4u + (size_t)seq_idx * 4u;
    if (entry_ptr_off + 4u > size) return false;
    uint32_t entry_rel = read_u32_le(buf + entry_ptr_off);
    if (entry_rel == 0u) return false;
    size_t entry_off = (size_t)info->info_offset + entry_rel;
    if (entry_off + 2u > size) return false;
    *out_fat_id = (uint32_t)((uint16_t)buf[entry_off] | ((uint16_t)buf[entry_off + 1] << 8));
    return true;
}

bool ds_sdat_get_seq_bank_id(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                             uint32_t seq_idx, uint16_t *out_bank_id) {
    if (!buf || !info || !out_bank_id) return false;
    uint32_t cnt = ds_sdat_get_seq_count(buf, size, info);
    if (seq_idx >= cnt) return false;
    uint32_t seq_rel = read_u32_le(buf + info->info_offset + 8u);
    size_t entry_ptr_off = (size_t)info->info_offset + seq_rel + 4u + (size_t)seq_idx * 4u;
    if (entry_ptr_off + 4u > size) return false;
    uint32_t entry_rel = read_u32_le(buf + entry_ptr_off);
    if (entry_rel == 0u) return false;
    size_t entry_off = (size_t)info->info_offset + entry_rel;
    if (entry_off + 6u > size) return false;
    *out_bank_id = (uint16_t)buf[entry_off + 4] | ((uint16_t)buf[entry_off + 5] << 8);
    return true;
}

bool ds_sdat_get_bank_info(const uint8_t *buf, size_t size, const DsSdatInfo *info,
                           uint32_t bank_idx, uint32_t *out_sbnk_fat_id, uint16_t out_swar_ids[4]) {
    if (!buf || !info || !out_sbnk_fat_id || !out_swar_ids) return false;
    if (!range_ok((size_t)info->info_offset, 24u, size) || memcmp(buf + info->info_offset, "INFO", 4) != 0) return false;
    uint32_t bank_rel = read_u32_le(buf + info->info_offset + 8u + 2u * 4u);
    if (!range_ok((size_t)info->info_offset, (size_t)bank_rel, size)) return false;
    size_t tbl = (size_t)info->info_offset + bank_rel;
    if (!range_ok(tbl, 4u, size)) return false;
    uint32_t cnt = read_u32_le(buf + tbl);
    if (bank_idx >= cnt) return false;
    size_t entry_ptr_off = tbl + 4u + (size_t)bank_idx * 4u;
    if (!range_ok(entry_ptr_off, 4u, size)) return false;
    uint32_t entry_rel = read_u32_le(buf + entry_ptr_off);
    if (entry_rel == 0u || !range_ok((size_t)info->info_offset, (size_t)entry_rel, size)) return false;
    size_t entry_off = (size_t)info->info_offset + entry_rel;
    if (!range_ok(entry_off, 12u, size)) return false;
    *out_sbnk_fat_id = (uint32_t)((uint16_t)buf[entry_off] | ((uint16_t)buf[entry_off + 1] << 8));
    for (int i = 0; i < 4; ++i) {
        size_t o = entry_off + 4u + (size_t)i * 2u;
        out_swar_ids[i] = (uint16_t)buf[o] | ((uint16_t)buf[o + 1] << 8);
    }
    return true;
}

uint32_t ds_swar_get_sample_count(const uint8_t *swar, size_t swar_size) {
    if (!swar || swar_size < 60u) return 0u;
    if (memcmp(swar, "SWAR", 4) != 0 || memcmp(swar + 16, "DATA", 4) != 0) return 0u;
    return read_u32_le(swar + 56u);
}

bool ds_swar_decode_sample(const uint8_t *swar, size_t swar_size, uint32_t sample_idx,
                           int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate) {
    return ds_swar_decode_sample_ex(swar, swar_size, sample_idx, out_pcm,
                                    out_sample_count, out_rate, NULL, NULL);
}

bool ds_swar_decode_sample_ex(const uint8_t *swar, size_t swar_size, uint32_t sample_idx,
                              int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate,
                              bool *out_loop, uint32_t *out_loop_start) {
    if (!swar || !out_pcm || !out_sample_count || !out_rate) return false;
    uint32_t count = ds_swar_get_sample_count(swar, swar_size);
    if (sample_idx >= count) return false;
    size_t tbl_off = 60u + (size_t)sample_idx * 4u;
    if (tbl_off + 4u > swar_size) return false;
    uint32_t wav_off = read_u32_le(swar + tbl_off);
    uint32_t next_off = (uint32_t)swar_size;
    if (sample_idx + 1u < count && tbl_off + 8u <= swar_size) {
        uint32_t no = read_u32_le(swar + tbl_off + 4u);
        if (no > wav_off && no <= swar_size) next_off = no;
    }
    if ((size_t)wav_off >= swar_size || (size_t)next_off > swar_size ||
        (size_t)next_off <= (size_t)wav_off + 12u) return false;

    const uint8_t *hdr = swar + wav_off;
    uint8_t wave_type = hdr[0];
    bool loop_flag = (hdr[1] != 0u);
    uint16_t rate = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);
    uint16_t loop_off_words = (uint16_t)hdr[6] | ((uint16_t)hdr[7] << 8);
    const uint8_t *data = hdr + 12u;
    size_t data_bytes = (size_t)(next_off - wav_off - 12u);

    int16_t *pcm = NULL;
    uint32_t num_samples = 0;
    uint32_t loop_start_samples = 0;

    if (wave_type == DS_WAVE_PCM8) {
        num_samples = (uint32_t)data_bytes;
        loop_start_samples = (uint32_t)loop_off_words * 4u;
        pcm = (int16_t *)malloc((size_t)num_samples * sizeof(int16_t));
        if (!pcm) return false;
        for (uint32_t i = 0; i < num_samples; ++i) {
            pcm[i] = (int16_t)((int8_t)data[i]) << 8;
        }
    } else if (wave_type == DS_WAVE_PCM16) {
        num_samples = (uint32_t)(data_bytes / 2u);
        loop_start_samples = (uint32_t)loop_off_words * 2u;
        pcm = (int16_t *)malloc((size_t)num_samples * sizeof(int16_t));
        if (!pcm) return false;
        for (uint32_t i = 0; i < num_samples; ++i) {
            pcm[i] = read_s16_le(data + (size_t)i * 2u);
        }
    } else if (wave_type == DS_WAVE_ADPCM && data_bytes > 4u) {
        uint32_t max_s = (uint32_t)((data_bytes - 4u) * 2u);
        loop_start_samples = (loop_off_words > 1u) ? (uint32_t)(loop_off_words - 1u) * 8u : 0u;
        pcm = (int16_t *)malloc((size_t)max_s * sizeof(int16_t));
        if (!pcm) return false;
        num_samples = (uint32_t)ds_decode_ima_adpcm(data, data_bytes, pcm, max_s);
    } else {
        return false;
    }

    if (num_samples == 0u) {
        free(pcm);
        return false;
    }

    if (loop_start_samples >= num_samples) loop_start_samples = 0u;
    *out_pcm = pcm;
    *out_sample_count = num_samples;
    *out_rate = rate ? (uint32_t)rate : DS_AUDIO_SAMPLE_RATE;
    if (out_loop) *out_loop = loop_flag;
    if (out_loop_start) *out_loop_start = loop_start_samples;
    return true;
}

/* Standard IMA-ADPCM tables (DS hardware SWAV/STRM format). */
static const int8_t kImaIndexTable[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int16_t kImaStepTable[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31,
    34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
    157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878,
    2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
    18500, 20350, 22385, 24623, 27086, 29794, 32767
};

size_t ds_decode_ima_adpcm(const uint8_t *src, size_t src_bytes, int16_t *dst_pcm, size_t max_samples) {
    if (!src || !dst_pcm || src_bytes < 4u || max_samples == 0u) return 0u;
    int32_t predictor = read_s16_le(src);
    int32_t step_idx = src[2] & 0x7F;
    if (step_idx > 88) step_idx = 88;

    size_t out_count = 0;
    for (size_t i = 4; i < src_bytes && out_count < max_samples; ++i) {
        uint8_t byte = src[i];
        for (int n = 0; n < 2 && out_count < max_samples; ++n) {
            uint8_t code = (n == 0) ? (byte & 0x0Fu) : (byte >> 4);
            int32_t step = kImaStepTable[step_idx];
            int32_t diff = step >> 3;
            if (code & 1) diff += step >> 2;
            if (code & 2) diff += step >> 1;
            if (code & 4) diff += step;
            if (code & 8) predictor -= diff;
            else          predictor += diff;
            if (predictor > 32767) predictor = 32767;
            if (predictor < -32768) predictor = -32768;
            step_idx += kImaIndexTable[code];
            if (step_idx < 0) step_idx = 0;
            if (step_idx > 88) step_idx = 88;
            dst_pcm[out_count++] = (int16_t)predictor;
        }
    }
    return out_count;
}

DsAudioMixer *ds_audio_get_mixer(void) {
    if (!g_mixer_init) {
        ds_audio_mixer_init(&g_mixer, DS_AUDIO_SAMPLE_RATE);
        g_mixer_init = true;
    }
    return &g_mixer;
}

void ds_audio_mixer_init(DsAudioMixer *m, uint32_t output_rate) {
    if (!m) return;
    memset(m, 0, sizeof(*m));
    m->output_rate = output_rate ? output_rate : DS_AUDIO_SAMPLE_RATE;
    m->master_volume = 127;
    mixer_lock_init(m);
}

void ds_audio_mixer_shutdown(DsAudioMixer *m) {
    if (!m) return;
    ds_audio_stop_all(m);
    mixer_lock_destroy(m);
}

int ds_audio_play_pcm16(DsAudioMixer *m, int channel, const int16_t *pcm,
                        uint32_t length_samples, uint32_t sample_rate,
                        uint8_t volume, uint8_t pan, bool loop, uint32_t loop_start) {
    if (!m || !pcm || length_samples == 0u || sample_rate == 0u) return -1;
    mixer_lock(m);
    if (channel < 0 || channel >= DS_AUDIO_CHANNELS) {
        channel = -1;
        for (int i = 0; i < DS_AUDIO_CHANNELS; ++i) {
            if (!m->ch[i].active) {
                channel = i;
                break;
            }
        }
        if (channel < 0) channel = 0;
    }
    DsAudioChannel *c = &m->ch[channel];
    c->active = false;
    c->loop = loop;
    c->pcm16 = pcm;
    c->length_samples = length_samples;
    c->loop_start = (loop_start < length_samples) ? loop_start : 0u;
    c->pos = 0.0;
    c->step = (double)sample_rate / (double)m->output_rate;
    c->volume = (volume > 127) ? 127 : volume;
    c->pan = (pan > 127) ? 127 : pan;
    c->active = true;
    mixer_unlock(m);
    return channel;
}

void ds_audio_stop_channel(DsAudioMixer *m, int channel) {
    if (!m || channel < 0 || channel >= DS_AUDIO_CHANNELS) return;
    mixer_lock(m);
    m->ch[channel].active = false;
    m->ch[channel].pcm16 = NULL;
    mixer_unlock(m);
}

void ds_audio_stop_all(DsAudioMixer *m) {
    if (!m) return;
    mixer_lock(m);
    for (int i = 0; i < DS_AUDIO_CHANNELS; ++i) {
        m->ch[i].active = false;
        m->ch[i].pcm16 = NULL;
    }
    mixer_unlock(m);
}

void ds_audio_mix(DsAudioMixer *m, int16_t *out_stereo, size_t frame_count) {
    if (!m || !out_stereo || frame_count == 0u) return;
    mixer_lock(m);
    float master = (float)m->master_volume / 127.0f;
    float gain_l[DS_AUDIO_CHANNELS];
    float gain_r[DS_AUDIO_CHANNELS];
    for (int i = 0; i < DS_AUDIO_CHANNELS; ++i) {
        DsAudioChannel *c = &m->ch[i];
        if (c->active && c->pcm16) {
            float vol = ((float)c->volume / 127.0f) * master;
            float pan_r = (float)c->pan / 127.0f;
            gain_l[i] = vol * (1.0f - pan_r);
            gain_r[i] = vol * pan_r;
        } else {
            gain_l[i] = 0.0f;
            gain_r[i] = 0.0f;
        }
    }

    for (size_t f = 0; f < frame_count; ++f) {
        float acc_l = 0.0f;
        float acc_r = 0.0f;

        for (int i = 0; i < DS_AUDIO_CHANNELS; ++i) {
            DsAudioChannel *c = &m->ch[i];
            if (!c->active || !c->pcm16) continue;

            uint32_t idx = (uint32_t)c->pos;
            if (idx >= c->length_samples) {
                if (c->loop) {
                    c->pos = (double)c->loop_start;
                    idx = c->loop_start;
                } else {
                    c->active = false;
                    continue;
                }
            }

            float sample = (float)c->pcm16[idx];
            acc_l += sample * gain_l[i];
            acc_r += sample * gain_r[i];

            c->pos += c->step;
        }

        out_stereo[f * 2 + 0] = clamp_s16((int32_t)acc_l);
        out_stereo[f * 2 + 1] = clamp_s16((int32_t)acc_r);
    }
    mixer_unlock(m);
}

DsMicState *ds_mic_get_state(void) {
    if (!g_mic_init) {
        ds_mic_init(&g_mic);
        g_mic_init = true;
    }
    return &g_mic;
}

void ds_mic_init(DsMicState *mic) {
    if (!mic) return;
    memset(mic, 0, sizeof(*mic));
    mic->no_mic_fallback_enabled = true; /* Enabled by default on PC for accessibility */
}

void ds_mic_set_fallback_mode(DsMicState *mic, bool enabled) {
    if (!mic) return;
    mic->no_mic_fallback_enabled = enabled;
}

void ds_mic_push_samples(DsMicState *mic, const int16_t *samples, size_t count) {
    if (!mic || !samples) return;
    for (size_t i = 0; i < count; ++i) {
        mic->ring[mic->write_pos] = samples[i];
        mic->write_pos = (mic->write_pos + 1u) % DS_MIC_RING_CAPACITY;
    }
}

int16_t ds_mic_read_latest(const DsMicState *mic) {
    if (!mic) return 0;
    size_t idx = (mic->write_pos == 0u) ? (DS_MIC_RING_CAPACITY - 1u) : (mic->write_pos - 1u);
    return mic->ring[idx];
}

float ds_mic_get_rms_level(const DsMicState *mic, size_t window_samples) {
    if (!mic || window_samples == 0u) return 0.0f;
    if (window_samples > DS_MIC_RING_CAPACITY) window_samples = DS_MIC_RING_CAPACITY;
    double sum_sq = 0.0;
    for (size_t i = 0; i < window_samples; ++i) {
        size_t idx = (mic->write_pos + DS_MIC_RING_CAPACITY - 1u - i) % DS_MIC_RING_CAPACITY;
        double s = (double)mic->ring[idx] / 32768.0;
        sum_sq += s * s;
    }
    return (float)sqrt(sum_sq / (double)window_samples);
}

void ds_mic_trigger_voice_command(DsMicState *mic, DsVoiceCommand cmd) {
    if (!mic || cmd <= DS_VOICE_CMD_NONE || cmd >= DS_VOICE_CMD_COUNT) return;
    mic->pending_command = cmd;
    mic->command_ttl_frames = 60u;

    /* Synthesize a brief deterministic 256-sample tone burst into the mic ring buffer
     * so DS microphone level detectors also register voice activity. */
    int16_t burst[256];
    double freq = 220.0 + (double)cmd * 55.0;
    for (size_t i = 0; i < 256u; ++i) {
        double t = (double)i / 8000.0;
        burst[i] = (int16_t)(sin(2.0 * 3.14159265358979323846 * freq * t) * 16000.0);
    }
    ds_mic_push_samples(mic, burst, 256u);
}

DsVoiceCommand ds_mic_consume_voice_command(DsMicState *mic) {
    if (!mic) return DS_VOICE_CMD_NONE;
    DsVoiceCommand cmd = mic->pending_command;
    mic->pending_command = DS_VOICE_CMD_NONE;
    mic->command_ttl_frames = 0u;
    return cmd;
}

const char *ds_voice_command_name(DsVoiceCommand cmd) {
    static const char *kNames[DS_VOICE_CMD_COUNT] = {
        "None",
        "Call Dog",
        "Sit",
        "Shake",
        "Lie Down",
        "Roll Over",
        "Spin",
        "Jump",
        "Speak",
        "Play Dead",
        "Beg"
    };
    if ((int)cmd < 0 || cmd >= DS_VOICE_CMD_COUNT) return "Unknown";
    return kNames[cmd];
}
