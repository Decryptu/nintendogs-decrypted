#include "sseq_player.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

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

static void update_tempo(SseqPlayer *p, uint16_t bpm) {
    if (bpm < 30) bpm = 30;
    if (bpm > 300) bpm = 300;
    p->tempo_bpm = bpm;
    /* Nitro SSEQ uses 48 ticks per quarter note */
    double ticks_per_sec = ((double)bpm / 60.0) * 48.0;
    p->samples_per_tick = (double)p->sample_rate / ticks_per_sec;
}

void sseq_player_init(SseqPlayer *p, uint32_t sample_rate) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->sample_rate = sample_rate ? sample_rate : 32728u;
    update_tempo(p, 112u);
}

void sseq_player_shutdown(SseqPlayer *p) {
    if (!p) return;
    free(p->data);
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

    free(p->data);
    p->data = (uint8_t *)malloc(seq_len);
    if (!p->data) return false;
    memcpy(p->data, sseq_buf + data_off, seq_len);
    p->data_size = seq_len;
    p->pos = 0u;
    p->wait_ticks = 0;
    p->tick_accum = 0.0;
    p->playing = true;
    p->notes_played = 0u;
    memset(p->voices, 0, sizeof(p->voices));
    update_tempo(p, 112u);
    return true;
}

void sseq_player_set_muted(SseqPlayer *p, bool muted) {
    if (p) p->muted = muted;
}

static void trigger_note(SseqPlayer *p, uint8_t midi_note, uint8_t vel, uint32_t dur_ticks) {
    int slot = 0;
    for (int i = 0; i < SSEQ_MAX_VOICES; ++i) {
        if (!p->voices[i].active) {
            slot = i;
            break;
        }
    }
    SseqVoice *v = &p->voices[slot];
    v->active = true;
    v->phase = 0.0f;
    v->freq_hz = 440.0f * powf(2.0f, ((float)midi_note - 69.0f) / 12.0f);
    v->gain = ((float)vel / 127.0f) * 1800.0f; /* Soft background volume */
    int32_t dur = (int32_t)((double)(dur_ticks ? dur_ticks : 12u) * p->samples_per_tick);
    if (dur < 256) dur = 256;
    if (dur > (int32_t)(p->sample_rate * 2u)) dur = (int32_t)(p->sample_rate * 2u);
    v->samples_left = dur;
    v->total_samples = dur;
    p->notes_played++;
}

static void step_sequencer_tick(SseqPlayer *p) {
    if (!p->playing || !p->data || p->data_size == 0u) return;
    if (p->wait_ticks > 0) {
        p->wait_ticks--;
        return;
    }

    int guard = 0;
    while (p->pos < p->data_size && guard++ < 64) {
        uint8_t cmd = p->data[p->pos++];
        if (cmd < 0x80u) {
            if (p->pos >= p->data_size) break;
            uint8_t vel = p->data[p->pos++];
            uint32_t dur = read_vlq(p->data, p->data_size, &p->pos);
            trigger_note(p, cmd, vel, dur);
        } else if (cmd == 0x80u) { /* WAIT */
            p->wait_ticks = (int32_t)read_vlq(p->data, p->data_size, &p->pos);
            break;
        } else if (cmd == 0x81u) { /* PROGRAM CHANGE */
            (void)read_vlq(p->data, p->data_size, &p->pos);
        } else if (cmd == 0x93u) { /* OPEN TRACK (track_id + 24-bit offset) */
            if (p->pos + 4u <= p->data_size) p->pos += 4u;
            else p->pos = p->data_size;
        } else if (cmd == 0x94u || cmd == 0x95u) { /* JUMP / CALL (24-bit offset) */
            if (p->pos + 3u <= p->data_size) {
                uint32_t target = (uint32_t)p->data[p->pos] |
                                  ((uint32_t)p->data[p->pos + 1] << 8) |
                                  ((uint32_t)p->data[p->pos + 2] << 16);
                p->pos += 3u;
                if (cmd == 0x94u && target < p->data_size) {
                    p->pos = target;
                    break;
                }
            } else {
                p->pos = p->data_size;
            }
        } else if (cmd == 0xE1u) { /* TEMPO (u16) */
            if (p->pos + 2u <= p->data_size) {
                update_tempo(p, rd_u16(p->data + p->pos));
                p->pos += 2u;
            }
        } else if (cmd == 0xFEu) { /* TRACK ALLOC (u16) */
            if (p->pos + 2u <= p->data_size) p->pos += 2u;
        } else if (cmd == 0xFFu) { /* END OF TRACK -> loop back */
            p->pos = 0u;
            p->wait_ticks = 24;
            break;
        } else if (cmd >= 0xC0u && cmd <= 0xDFu) {
            if (p->pos < p->data_size) p->pos += 1u;
        } else if (cmd >= 0xE0u && cmd <= 0xEFu) {
            if (p->pos + 2u <= p->data_size) p->pos += 2u;
        } else {
            /* Skip unknown 1-byte parameter safely */
            if (p->pos < p->data_size) p->pos += 1u;
        }
    }
    if (p->pos >= p->data_size) {
        p->pos = 0u;
    }
}

void sseq_player_mix_additive(SseqPlayer *p, int16_t *io_stereo, size_t frame_count) {
    if (!p || !io_stereo || !p->playing || p->muted || frame_count == 0u) return;

    for (size_t f = 0; f < frame_count; ++f) {
        p->tick_accum += 1.0;
        while (p->tick_accum >= p->samples_per_tick) {
            p->tick_accum -= p->samples_per_tick;
            step_sequencer_tick(p);
        }

        float mix = 0.0f;
        for (int i = 0; i < SSEQ_MAX_VOICES; ++i) {
            SseqVoice *v = &p->voices[i];
            if (!v->active) continue;
            float env = (float)v->samples_left / (float)v->total_samples;
            /* Warm music-box tone (fundamental + gentle 2nd harmonic) */
            float s = sinf(v->phase) * 0.75f + sinf(v->phase * 2.0f) * 0.25f;
            mix += s * v->gain * env;
            v->phase += (6.28318530f * v->freq_hz) / (float)p->sample_rate;
            if (v->phase > 6.28318530f) v->phase -= 6.28318530f;
            v->samples_left--;
            if (v->samples_left <= 0) v->active = false;
        }

        int32_t l = (int32_t)io_stereo[f * 2 + 0] + (int32_t)mix;
        int32_t r = (int32_t)io_stereo[f * 2 + 1] + (int32_t)mix;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        io_stereo[f * 2 + 0] = (int16_t)l;
        io_stereo[f * 2 + 1] = (int16_t)r;
    }
}
