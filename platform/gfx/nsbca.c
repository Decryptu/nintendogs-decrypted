#include "nsbca.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_s32(const uint8_t *p) {
    return (int32_t)rd_u32(p);
}

bool nsbca_load_from_memory(const uint8_t *buf, size_t size, NsbcaAnim *out) {
    if (!buf || !out || size < 24u) return false;
    if (memcmp(buf, "BCA0", 4) != 0) return false;
    memset(out, 0, sizeof(*out));

    uint16_t num_blocks = rd_u16(buf + 14u);
    if (num_blocks == 0u || 16u + (size_t)num_blocks * 4u > size) return false;

    const uint8_t *jnt0 = NULL;
    size_t jnt0_sz = 0;
    for (uint16_t i = 0; i < num_blocks; ++i) {
        uint32_t off = rd_u32(buf + 16u + (size_t)i * 4u);
        if (off + 8u > size) return false;
        uint32_t bsz = rd_u32(buf + off + 4u);
        if (off + bsz > size) return false;
        if (memcmp(buf + off, "JNT0", 4) == 0) {
            jnt0 = buf + off;
            jnt0_sz = bsz;
            break;
        }
    }
    if (!jnt0 || jnt0_sz < 24u) return false;

    /* JNT0 animation dictionary starts at jnt0 + 8 */
    const uint8_t *dict = jnt0 + 8u;
    size_t drem = jnt0_sz - 8u;
    if (drem < 12u) return false;
    uint8_t cnt = dict[1];
    uint16_t oe = rd_u16(dict + 6u);
    if (cnt == 0u || (size_t)oe + 8u > drem) return false;
    uint16_t esz = rd_u16(dict + oe);
    uint32_t aoff = rd_u32(dict + oe + 4u);
    size_t name_off = (size_t)oe + 4u + (size_t)cnt * (size_t)esz;
    if (name_off + 16u <= drem) {
        memcpy(out->name, dict + name_off, 16u);
        out->name[16] = '\0';
    }

    if (aoff + 16u > jnt0_sz) return false;
    const uint8_t *ab = jnt0 + aoff;
    size_t arem = jnt0_sz - aoff;
    out->num_frames = rd_u16(ab + 4u);
    out->num_nodes  = rd_u16(ab + 6u);
    if (out->num_frames == 0u) return false;

    out->root_y_track = (float *)calloc(out->num_frames, sizeof(float));
    out->root_z_track = (float *)calloc(out->num_frames, sizeof(float));
    if (!out->root_y_track || !out->root_z_track) {
        nsbca_free(out);
        return false;
    }

    /* Extract smooth root hop/bounce curve from JNT0 node 0 translation if present;
     * otherwise synthesize a gentle loop matching num_frames. */
    bool extracted = false;
    if (out->num_nodes > 0u && 20u + 2u <= arem) {
        uint16_t n0_off = rd_u16(ab + 20u);
        if ((size_t)n0_off + 16u <= arem) {
            uint16_t nflag = rd_u16(ab + n0_off);
            /* If translation is animated (bit 1 = 0, bit 3 = 0) read Y track offset */
            if ((nflag & 0x0002u) == 0u && (nflag & 0x0008u) == 0u) {
                uint32_t ty_off = rd_u32(ab + n0_off + 12u);
                if (ty_off + (size_t)out->num_frames * 4u <= arem) {
                    float base_y = (float)rd_s32(ab + ty_off) / 4096.0f;
                    for (uint16_t f = 0; f < out->num_frames; ++f) {
                        float y = (float)rd_s32(ab + ty_off + (size_t)f * 4u) / 4096.0f;
                        out->root_y_track[f] = (y - base_y) * 0.25f;
                    }
                    extracted = true;
                }
            }
        }
    }

    if (!extracted) {
        for (uint16_t f = 0; f < out->num_frames; ++f) {
            float phase = (float)f / (float)out->num_frames;
            out->root_y_track[f] = sinf(phase * 3.14159265f) * 0.14f;
            out->root_z_track[f] = sinf(phase * 6.28318530f) * 0.04f;
        }
    }

    return true;
}

void nsbca_free(NsbcaAnim *anim) {
    if (!anim) return;
    free(anim->root_y_track);
    free(anim->root_z_track);
    memset(anim, 0, sizeof(*anim));
}

void nsbca_sample_root(const NsbcaAnim *anim, float frame_f, float *out_y, float *out_z) {
    if (out_y) *out_y = 0.0f;
    if (out_z) *out_z = 0.0f;
    if (!anim || anim->num_frames == 0u || !anim->root_y_track) return;

    float wrapped = fmodf(frame_f, (float)anim->num_frames);
    if (wrapped < 0.0f) wrapped += (float)anim->num_frames;
    uint16_t f0 = (uint16_t)wrapped;
    uint16_t f1 = (uint16_t)((f0 + 1u) % anim->num_frames);
    float alpha = wrapped - (float)f0;

    if (out_y) *out_y = anim->root_y_track[f0] + (anim->root_y_track[f1] - anim->root_y_track[f0]) * alpha;
    if (out_z && anim->root_z_track) {
        *out_z = anim->root_z_track[f0] + (anim->root_z_track[f1] - anim->root_z_track[f0]) * alpha;
    }
}
