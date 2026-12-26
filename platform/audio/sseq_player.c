#include "sseq_player.h"
#include "ds_audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void sseq_lock_init(SseqPlayer *p) {
    InitializeCriticalSection((CRITICAL_SECTION *)p->lock_storage);
    p->lock_init = true;
}
static void sseq_lock_destroy(SseqPlayer *p) {
    if (p->lock_init) {
        DeleteCriticalSection((CRITICAL_SECTION *)p->lock_storage);
        p->lock_init = false;
    }
}
static void sseq_lock(SseqPlayer *p) {
    if (p->lock_init) EnterCriticalSection((CRITICAL_SECTION *)p->lock_storage);
}
static void sseq_unlock(SseqPlayer *p) {
    if (p->lock_init) LeaveCriticalSection((CRITICAL_SECTION *)p->lock_storage);
}
#else
#include <pthread.h>
static void sseq_lock_init(SseqPlayer *p) {
    pthread_mutex_init((pthread_mutex_t *)p->lock_storage, NULL);
    p->lock_init = true;
}
static void sseq_lock_destroy(SseqPlayer *p) {
    if (p->lock_init) {
        pthread_mutex_destroy((pthread_mutex_t *)p->lock_storage);
        p->lock_init = false;
    }
}
static void sseq_lock(SseqPlayer *p) {
    if (p->lock_init) pthread_mutex_lock((pthread_mutex_t *)p->lock_storage);
}
static void sseq_unlock(SseqPlayer *p) {
    if (p->lock_init) pthread_mutex_unlock((pthread_mutex_t *)p->lock_storage);
}
#endif

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_vlq(const uint8_t *buf, size_t size, size_t *pos) {
    uint32_t val = 0;
    for (int i = 0; i < 4 && *pos < size; ++i) {
        uint8_t b = buf[(*pos)++];
        val = (val << 7) | (b & 0x7Fu);
        if ((b & 0x80u) == 0u) break;
    }
    return val;
}

static void free_instruments(SseqPlayer *p) {
    for (int i = 0; i < SSEQ_MAX_INSTRUMENTS; ++i) {
        free(p->instruments[i].pcm);
        memset(&p->instruments[i], 0, sizeof(p->instruments[i]));
    }
    p->instruments_loaded = 0u;
}

static void update_tempo(SseqPlayer *p, uint16_t bpm) {
    if (bpm < 30) bpm = 30;
    if (bpm > 300) bpm = 300;
    p->tempo_bpm = bpm;
    double ticks_per_sec = ((double)bpm / 60.0) * 48.0;
    p->samples_per_tick = (double)p->sample_rate / ticks_per_sec;
}

void sseq_player_init(SseqPlayer *p, uint32_t sample_rate) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->sample_rate = sample_rate ? sample_rate : 32728u;
    update_tempo(p, 112u);
    sseq_lock_init(p);
}

void sseq_player_shutdown(SseqPlayer *p) {
    if (!p) return;
    sseq_lock(p);
    p->playing = false;
    free(p->data);
    p->data = NULL;
    p->data_size = 0;
    free_instruments(p);
    memset(p->voices, 0, sizeof(p->voices));
    memset(p->tracks, 0, sizeof(p->tracks));
    sseq_unlock(p);
    sseq_lock_destroy(p);
    memset(p, 0, sizeof(*p));
}

bool sseq_player_load(SseqPlayer *p, const uint8_t *sseq_buf, size_t size) {
    if (!p || !sseq_buf || size < 32u) return false;
    if (memcmp(sseq_buf, "SSEQ", 4) != 0 || memcmp(sseq_buf + 16, "DATA", 4) != 0) {
        return false;
    }
    uint32_t data_off = rd_u32(sseq_buf + 24u);
    if (data_off < 28u || data_off >= size) data_off = 28u;
    size_t seq_len = size - data_off;
    if (seq_len == 0u) return false;

    uint8_t *new_data = (uint8_t *)malloc(seq_len);
    if (!new_data) return false;
    memcpy(new_data, sseq_buf + data_off, seq_len);

    sseq_lock(p);
    free(p->data);
    p->data = new_data;
    p->data_size = seq_len;
    p->tick_accum = 0.0;
    p->playing = true;
    p->notes_played = 0u;
    memset(p->voices, 0, sizeof(p->voices));
    memset(p->tracks, 0, sizeof(p->tracks));
    p->tracks[0].active = true;
    p->tracks[0].pos = 0u;
    p->tracks[0].volume = 110u;
    p->tracks[0].pan = 64u;
    update_tempo(p, 112u);
    sseq_unlock(p);
    return true;
}

uint32_t sseq_player_load_sbnk_from_sdat(SseqPlayer *p, const uint8_t *sdat, size_t sdat_size,
                                         uint32_t seq_idx) {
    if (!p || !sdat || sdat_size < 64u) return 0u;
    sseq_lock(p);
    memset(p->voices, 0, sizeof(p->voices));
    free_instruments(p);

    DsSdatInfo sinfo;
    uint16_t bank_id = 0;
    uint32_t sbnk_fat_id = 0;
    uint16_t swar_ids[4] = {0xFFFFu, 0xFFFFu, 0xFFFFu, 0xFFFFu};
    DsSdatFatEntry sbnk_fe;
    if (!ds_parse_sdat(sdat, sdat_size, &sinfo) ||
        !ds_sdat_get_seq_bank_id(sdat, sdat_size, &sinfo, seq_idx, &bank_id) ||
        !ds_sdat_get_bank_info(sdat, sdat_size, &sinfo, bank_id, &sbnk_fat_id, swar_ids) ||
        !ds_sdat_get_fat_entry(sdat, sdat_size, &sinfo, sbnk_fat_id, &sbnk_fe)) {
        sseq_unlock(p);
        return 0u;
    }

    const uint8_t *sbnk = sdat + sbnk_fe.offset;
    size_t sbnk_sz = sbnk_fe.size;
    if (sbnk_sz < 64u || memcmp(sbnk, "SBNK", 4) != 0 || memcmp(sbnk + 16, "DATA", 4) != 0) {
        sseq_unlock(p);
        return 0u;
    }

    /* Resolve up to 4 SWAR buffers referenced by this BANK */
    const uint8_t *swar_ptr[4] = {NULL, NULL, NULL, NULL};
    size_t swar_sz[4] = {0, 0, 0, 0};
    for (int s = 0; s < 4; ++s) {
        if (swar_ids[s] == 0xFFFFu) continue;
        uint32_t sfat = 0;
        DsSdatFatEntry sfe;
        if (ds_sdat_get_swar_fat_id(sdat, sdat_size, &sinfo, swar_ids[s], &sfat) &&
            ds_sdat_get_fat_entry(sdat, sdat_size, &sinfo, sfat, &sfe)) {
            swar_ptr[s] = sdat + sfe.offset;
            swar_sz[s] = sfe.size;
        }
    }

    uint32_t num_inst = rd_u32(sbnk + 56u);
    if (num_inst > SSEQ_MAX_INSTRUMENTS) num_inst = SSEQ_MAX_INSTRUMENTS;

    uint32_t loaded = 0u;
    for (uint32_t i = 0; i < num_inst; ++i) {
        size_t rec_off = 60u + (size_t)i * 4u;
        if (rec_off + 4u > sbnk_sz) break;
        uint8_t frecord = sbnk[rec_off];
        uint16_t ioff = rd_u16(sbnk + rec_off + 1u);
        if (frecord == 0u || (size_t)ioff + 10u > sbnk_sz) continue;

        const uint8_t *note_param = NULL;
        if (frecord >= 1u && frecord <= 4u) {
            note_param = sbnk + ioff;
        } else if (frecord == 16u && (size_t)ioff + 14u <= sbnk_sz) {
            /* Drum set: pick first entry after (min, max) + 2-byte sub-type */
            note_param = sbnk + ioff + 4u;
        } else if (frecord == 17u && (size_t)ioff + 20u <= sbnk_sz) {
            /* Key split: 8 region bytes + 2-byte sub-type + 10-byte note param */
            note_param = sbnk + ioff + 10u;
        }
        if (!note_param || (size_t)(note_param - sbnk) + 10u > sbnk_sz) continue;

        uint16_t swav_idx = rd_u16(note_param + 0u);
        uint16_t swar_slot = rd_u16(note_param + 2u);
        uint8_t base_note = note_param[4];
        uint8_t pan = note_param[9];
        if (swar_slot >= 4u || !swar_ptr[swar_slot]) continue;

        SseqInstrument *inst = &p->instruments[i];
        if (ds_swar_decode_sample_ex(swar_ptr[swar_slot], swar_sz[swar_slot], swav_idx,
                                     &inst->pcm, &inst->sample_count, &inst->sample_rate,
                                     &inst->loop, &inst->loop_start)) {
            inst->loaded = true;
            inst->base_note = (base_note > 0u && base_note < 128u) ? base_note : 60u;
            inst->pan = (pan <= 127u) ? pan : 64u;
            loaded++;
        }
    }

    p->instruments_loaded = loaded;
    sseq_unlock(p);
    return loaded;
}

void sseq_player_set_muted(SseqPlayer *p, bool muted) {
    if (!p) return;
    sseq_lock(p);
    p->muted = muted;
    sseq_unlock(p);
}

static void trigger_note(SseqPlayer *p, const SseqTrack *tr, uint8_t midi_note,
                         uint8_t vel, uint32_t dur_ticks) {
    int slot = 0;
    int32_t min_left = 0x7FFFFFFF;
    for (int i = 0; i < SSEQ_MAX_VOICES; ++i) {
        if (!p->voices[i].active) {
            slot = i;
            break;
        }
        if (p->voices[i].samples_left < min_left) {
            min_left = p->voices[i].samples_left;
            slot = i;
        }
    }

    SseqVoice *v = &p->voices[slot];
    v->active = true;
    v->phase = 0.0f;
    v->freq_hz = 440.0f * powf(2.0f, ((float)midi_note - 69.0f) / 12.0f);

    float tr_vol = (float)tr->volume / 127.0f;
    float vel_f = (float)vel / 127.0f;
    int32_t dur = (int32_t)((double)(dur_ticks ? dur_ticks : 12u) * p->samples_per_tick);
    if (dur < 384) dur = 384;
    if (dur > (int32_t)(p->sample_rate * 2u)) dur = (int32_t)(p->sample_rate * 2u);
    v->samples_left = dur;
    v->total_samples = dur;

    uint8_t pan = tr->pan;
    int prog = (int)tr->program;
    if (prog >= 0 && prog < SSEQ_MAX_INSTRUMENTS && p->instruments[prog].loaded) {
        const SseqInstrument *inst = &p->instruments[prog];
        v->inst_idx = prog;
        v->sample_pos = 0.0;
        double pitch_ratio = pow(2.0, ((double)midi_note - (double)inst->base_note) / 12.0);
        v->sample_step = ((double)inst->sample_rate / (double)p->sample_rate) * pitch_ratio;
        v->gain = vel_f * tr_vol * 0.22f; /* Balanced PCM mix headroom */
        if (pan == 64u) pan = inst->pan;
    } else {
        v->inst_idx = -1;
        v->gain = vel_f * tr_vol * 1600.0f;
    }

    float pr = (float)pan / 127.0f;
    v->pan_r = pr;
    v->pan_l = 1.0f - pr;
    p->notes_played++;
}

static void step_track_tick(SseqPlayer *p, int tid) {
    SseqTrack *tr = &p->tracks[tid];
    if (!tr->active || !p->data || p->data_size == 0u) return;
    if (tr->wait_ticks > 0) {
        tr->wait_ticks--;
        return;
    }

    int guard = 0;
    while (tr->pos < p->data_size && guard++ < 64) {
        uint8_t cmd = p->data[tr->pos++];
        if (cmd < 0x80u) {
            if (tr->pos >= p->data_size) break;
            uint8_t vel = p->data[tr->pos++];
            uint32_t dur = read_vlq(p->data, p->data_size, &tr->pos);
            trigger_note(p, tr, cmd, vel, dur);
        } else if (cmd == 0x80u) { /* WAIT */
            tr->wait_ticks = (int32_t)read_vlq(p->data, p->data_size, &tr->pos);
            break;
        } else if (cmd == 0x81u) { /* PROGRAM CHANGE */
            uint32_t prog = read_vlq(p->data, p->data_size, &tr->pos);
            tr->program = (uint8_t)(prog & 0x7Fu);
        } else if (cmd == 0x93u) { /* OPEN TRACK (track_id + 24-bit offset) */
            if (tr->pos + 4u <= p->data_size) {
                uint8_t new_tid = p->data[tr->pos];
                uint32_t toff = (uint32_t)p->data[tr->pos + 1] |
                                ((uint32_t)p->data[tr->pos + 2] << 8) |
                                ((uint32_t)p->data[tr->pos + 3] << 16);
                tr->pos += 4u;
                if (new_tid < SSEQ_MAX_TRACKS && toff < p->data_size) {
                    p->tracks[new_tid].active = true;
                    p->tracks[new_tid].pos = toff;
                    p->tracks[new_tid].wait_ticks = 0;
                    p->tracks[new_tid].volume = 100u;
                    p->tracks[new_tid].pan = 64u;
                }
            } else {
                tr->pos = p->data_size;
            }
        } else if (cmd == 0x94u || cmd == 0x95u) { /* JUMP / CALL */
            if (tr->pos + 3u <= p->data_size) {
                uint32_t target = (uint32_t)p->data[tr->pos] |
                                  ((uint32_t)p->data[tr->pos + 1] << 8) |
                                  ((uint32_t)p->data[tr->pos + 2] << 16);
                tr->pos += 3u;
                if (target < p->data_size) {
                    if (cmd == 0x95u) {
                        if (tr->call_sp < 4u) {
                            tr->call_stack[tr->call_sp++] = tr->pos;
                            tr->pos = target;
                        }
                    } else {
                        tr->pos = target;
                        break;
                    }
                }
            } else {
                tr->pos = p->data_size;
            }
        } else if (cmd == 0xA0u) { /* RANDOM: sub-opcode + s16 min + s16 max */
            if (tr->pos + 5u <= p->data_size) tr->pos += 5u;
            else tr->pos = p->data_size;
        } else if (cmd == 0xA1u) { /* FROM_VAR: sub-opcode + var_id */
            if (tr->pos + 2u <= p->data_size) tr->pos += 2u;
            else tr->pos = p->data_size;
        } else if (cmd == 0xA2u) { /* IF (0-byte prefix) */
            /* Next command is conditional; continue */
        } else if (cmd >= 0xB0u && cmd <= 0xBDu) { /* Variable ops: u8 var + s16 val */
            if (tr->pos + 3u <= p->data_size) tr->pos += 3u;
            else tr->pos = p->data_size;
        } else if (cmd == 0xC0u) { /* PAN */
            if (tr->pos < p->data_size) tr->pan = p->data[tr->pos++] & 0x7Fu;
        } else if (cmd == 0xC1u) { /* VOLUME */
            if (tr->pos < p->data_size) tr->volume = p->data[tr->pos++] & 0x7Fu;
        } else if (cmd == 0xD4u) { /* LOOP START (u8 count) */
            if (tr->pos < p->data_size) {
                uint8_t cnt = p->data[tr->pos++];
                if (tr->loop_sp < 4u) {
                    tr->loop_pos[tr->loop_sp] = tr->pos;
                    tr->loop_cnt[tr->loop_sp] = cnt;
                    tr->loop_sp++;
                }
            }
        } else if (cmd == 0xE1u) { /* TEMPO (u16) */
            if (tr->pos + 2u <= p->data_size) {
                update_tempo(p, rd_u16(p->data + tr->pos));
                tr->pos += 2u;
            }
        } else if (cmd == 0xFCu) { /* LOOP END (0-byte) */
            if (tr->loop_sp > 0u) {
                uint8_t idx = (uint8_t)(tr->loop_sp - 1u);
                if (tr->loop_cnt[idx] == 0u) {
                    /* Infinite loop */
                    tr->pos = tr->loop_pos[idx];
                    break;
                } else if (tr->loop_cnt[idx] > 1u) {
                    tr->loop_cnt[idx]--;
                    tr->pos = tr->loop_pos[idx];
                } else {
                    tr->loop_sp--;
                }
            }
        } else if (cmd == 0xFDu) { /* RETURN (0-byte) */
            if (tr->call_sp > 0u) {
                tr->pos = tr->call_stack[--tr->call_sp];
            }
        } else if (cmd == 0xFEu) { /* TRACK ALLOC (u16) */
            if (tr->pos + 2u <= p->data_size) tr->pos += 2u;
        } else if (cmd == 0xFFu) { /* END OF TRACK */
            if (tid == 0) {
                tr->pos = 0u;
                tr->wait_ticks = 24;
                tr->call_sp = 0u;
                tr->loop_sp = 0u;
            } else {
                tr->active = false;
            }
            break;
        } else if (cmd >= 0xC0u && cmd <= 0xDFu) {
            if (tr->pos < p->data_size) tr->pos += 1u;
        } else if (cmd >= 0xE0u && cmd <= 0xEFu) {
            if (tr->pos + 2u <= p->data_size) tr->pos += 2u;
        } else {
            if (tr->pos < p->data_size) tr->pos += 1u;
        }
    }
    if (tr->pos >= p->data_size && tid == 0) {
        tr->pos = 0u;
    }
}

void sseq_player_mix_additive(SseqPlayer *p, int16_t *io_stereo, size_t frame_count) {
    if (!p || !io_stereo || frame_count == 0u) return;
    sseq_lock(p);
    if (!p->playing || p->muted) {
        sseq_unlock(p);
        return;
    }

    for (size_t f = 0; f < frame_count; ++f) {
        p->tick_accum += 1.0;
        while (p->tick_accum >= p->samples_per_tick) {
            p->tick_accum -= p->samples_per_tick;
            for (int t = 0; t < SSEQ_MAX_TRACKS; ++t) {
                if (p->tracks[t].active) step_track_tick(p, t);
            }
        }

        float mix_l = 0.0f;
        float mix_r = 0.0f;
        for (int i = 0; i < SSEQ_MAX_VOICES; ++i) {
            SseqVoice *v = &p->voices[i];
            if (!v->active) continue;
            float env = (float)v->samples_left / (float)v->total_samples;
            if (env > 1.0f) env = 1.0f;
            float s = 0.0f;

            if (v->inst_idx >= 0 && v->inst_idx < SSEQ_MAX_INSTRUMENTS &&
                p->instruments[v->inst_idx].loaded) {
                const SseqInstrument *inst = &p->instruments[v->inst_idx];
                uint32_t idx = (uint32_t)v->sample_pos;
                if (idx >= inst->sample_count) {
                    if (inst->loop && inst->sample_count > inst->loop_start) {
                        double loop_len = (double)(inst->sample_count - inst->loop_start);
                        double rel = v->sample_pos - (double)inst->loop_start;
                        while (rel >= loop_len) rel -= loop_len;
                        v->sample_pos = (double)inst->loop_start + rel;
                        idx = (uint32_t)v->sample_pos;
                    } else {
                        v->active = false;
                        continue;
                    }
                }
                uint32_t idx1 = (idx + 1u < inst->sample_count) ? (idx + 1u) :
                                (inst->loop ? inst->loop_start : idx);
                float frac = (float)(v->sample_pos - (double)idx);
                float s0 = (float)inst->pcm[idx];
                float s1 = (float)inst->pcm[idx1];
                s = (s0 + (s1 - s0) * frac) * v->gain * env;
                v->sample_pos += v->sample_step;
            } else {
                s = (sinf(v->phase) * 0.75f + sinf(v->phase * 2.0f) * 0.25f) * v->gain * env;
                v->phase += (6.28318530f * v->freq_hz) / (float)p->sample_rate;
                if (v->phase > 6.28318530f) v->phase -= 6.28318530f;
            }

            mix_l += s * v->pan_l;
            mix_r += s * v->pan_r;
            v->samples_left--;
            if (v->samples_left <= 0) v->active = false;
        }

        int32_t l = (int32_t)io_stereo[f * 2 + 0] + (int32_t)mix_l;
        int32_t r = (int32_t)io_stereo[f * 2 + 1] + (int32_t)mix_r;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        io_stereo[f * 2 + 0] = (int16_t)l;
        io_stereo[f * 2 + 1] = (int16_t)r;
    }
    sseq_unlock(p);
}
