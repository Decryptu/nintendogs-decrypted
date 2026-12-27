#include "nsbca.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static int16_t rd_s16(const uint8_t *p) {
    return (int16_t)rd_u16(p);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_s32(const uint8_t *p) {
    return (int32_t)rd_u32(p);
}

/* Decode a Nitro JNT0 rot3 (pivot) or rot5 (packed 3x3) rotation index into a 3x3 row-major matrix. */
static void decode_jnt0_rot(const NsbcaAnim *anim, uint16_t ridx, float rot[3][3]) {
    rot[0][0] = 1.0f; rot[0][1] = 0.0f; rot[0][2] = 0.0f;
    rot[1][0] = 0.0f; rot[1][1] = 1.0f; rot[1][2] = 0.0f;
    rot[2][0] = 0.0f; rot[2][1] = 0.0f; rot[2][2] = 1.0f;
    if (!anim || !anim->anim_block) return;

    const uint8_t *ab = anim->anim_block;
    size_t arem = anim->anim_block_size;
    uint16_t idx = ridx & 0x7FFFu;

    if (ridx & 0x8000u) {
        /* Pivot rotation (rot3): 6 bytes per entry (param u16, a s16, b s16) */
        size_t off = (size_t)anim->ofs_rot3 + (size_t)idx * 6u;
        if (off + 6u > arem) return;
        uint16_t param = rd_u16(ab + off);
        float a = (float)rd_s16(ab + off + 2u) / 4096.0f;
        float b = (float)rd_s16(ab + off + 4u) / 4096.0f;
        int piv = param & 0x0F;
        float one = (param & 0x10u) ? -1.0f : 1.0f;
        float c = (param & 0x20u) ? -b : b;
        float d = (param & 0x40u) ? -a : a;
        memset(rot, 0, sizeof(float) * 9u);
        int pr = piv / 3;
        int pc = piv % 3;
        if (pr < 3 && pc < 3) {
            rot[pr][pc] = one;
            int r1 = (pr == 0) ? 1 : 0;
            int r2 = (pr == 2) ? 1 : 2;
            int c1 = (pc == 0) ? 1 : 0;
            int c2 = (pc == 2) ? 1 : 2;
            rot[r1][c1] = a; rot[r1][c2] = b;
            rot[r2][c1] = c; rot[r2][c2] = d;
        }
    } else {
        /* Full 3x3 rotation (rot5): 10 bytes per entry (5 x int16).
         * Upper 13 bits of d0..d4 are s0.12 for r00, r01, r02, r10, r11.
         * r12 (13-bit signed s0.12) is packed across the low bits:
         *   bit 12 (sign) = d4 & 1
         *   bits 11..9    = d0 & 7
         *   bits  8..6    = d1 & 7
         *   bits  5..3    = d2 & 7
         *   bits  2..0    = d3 & 7 */
        size_t off = (size_t)anim->ofs_rot5 + (size_t)idx * 10u;
        if (off + 10u > arem) return;
        int16_t d0 = rd_s16(ab + off + 0u);
        int16_t d1 = rd_s16(ab + off + 2u);
        int16_t d2 = rd_s16(ab + off + 4u);
        int16_t d3 = rd_s16(ab + off + 6u);
        int16_t d4 = rd_s16(ab + off + 8u);

        rot[0][0] = (float)(d0 >> 3) / 4096.0f;
        rot[0][1] = (float)(d1 >> 3) / 4096.0f;
        rot[0][2] = (float)(d2 >> 3) / 4096.0f;
        rot[1][0] = (float)(d3 >> 3) / 4096.0f;
        rot[1][1] = (float)(d4 >> 3) / 4096.0f;

        uint32_t r12_raw = ((uint32_t)(d4 & 1) << 12) |
                           ((uint32_t)(d0 & 7) << 9)  |
                           ((uint32_t)(d1 & 7) << 6)  |
                           ((uint32_t)(d2 & 7) << 3)  |
                           ((uint32_t)(d3 & 7));
        int32_t r12_s = (r12_raw & 0x1000u) ? (int32_t)(r12_raw | 0xFFFFE000u) : (int32_t)r12_raw;
        rot[1][2] = (float)r12_s / 4096.0f;

        /* Row 2 = Row 0 x Row 1 */
        rot[2][0] = rot[0][1] * rot[1][2] - rot[0][2] * rot[1][1];
        rot[2][1] = rot[0][2] * rot[1][0] - rot[0][0] * rot[1][2];
        rot[2][2] = rot[0][0] * rot[1][1] - rot[0][1] * rot[1][0];
    }
}

static float sample_scalar_track(const uint8_t *ab, size_t arem, uint32_t info, uint32_t data_off,
                                 uint16_t f0, uint16_t f1, float alpha) {
    uint32_t last_frame = (info >> 16) & 0x1FFFu;
    uint32_t step_shift = (info >> 30) & 3u; /* 0 -> 1, 1 -> 2, 2 -> 4 */
    bool is_fx16 = ((info >> 29) & 1u) != 0u;
    uint32_t step = 1u << step_shift;

    uint32_t idx0 = (last_frame > 0u && f0 >= last_frame) ? (last_frame / step) : (f0 / step);
    uint32_t idx1 = (last_frame > 0u && f1 >= last_frame) ? (last_frame / step) : (f1 / step);
    size_t elem_sz = is_fx16 ? 2u : 4u;
    size_t o0 = (size_t)data_off + (size_t)idx0 * elem_sz;
    size_t o1 = (size_t)data_off + (size_t)idx1 * elem_sz;
    if (o0 + elem_sz > arem) return 0.0f;
    float v0 = is_fx16 ? ((float)rd_s16(ab + o0) / 4096.0f) : ((float)rd_s32(ab + o0) / 4096.0f);
    if (o1 + elem_sz > arem) return v0;
    float v1 = is_fx16 ? ((float)rd_s16(ab + o1) / 4096.0f) : ((float)rd_s32(ab + o1) / 4096.0f);
    return v0 + (v1 - v0) * alpha;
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
        if ((size_t)off > size || size - (size_t)off < 8u) return false;
        uint32_t bsz = rd_u32(buf + off + 4u);
        if ((size_t)bsz > size - (size_t)off) return false;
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
    if (cnt == 0u || (size_t)oe > drem || drem - (size_t)oe < 8u) return false;
    uint16_t esz = rd_u16(dict + oe);
    uint32_t aoff = rd_u32(dict + oe + 4u);
    size_t name_off = (size_t)oe + 4u + (size_t)cnt * (size_t)esz;
    if (name_off <= drem && drem - name_off >= 16u) {
        memcpy(out->name, dict + name_off, 16u);
        out->name[16] = '\0';
    }

    if ((size_t)aoff > jnt0_sz || jnt0_sz - (size_t)aoff < 20u) return false;
    const uint8_t *ab = jnt0 + aoff;
    size_t arem = jnt0_sz - aoff;
    out->num_frames = rd_u16(ab + 4u);
    out->num_nodes  = rd_u16(ab + 6u);
    out->ofs_rot3   = rd_u32(ab + 12u);
    out->ofs_rot5   = rd_u32(ab + 16u);
    if (out->num_frames == 0u) return false;

    out->anim_block = (uint8_t *)malloc(arem);
    out->root_y_track = (float *)calloc(out->num_frames, sizeof(float));
    out->root_z_track = (float *)calloc(out->num_frames, sizeof(float));
    if (!out->anim_block || !out->root_y_track || !out->root_z_track) {
        nsbca_free(out);
        return false;
    }
    memcpy(out->anim_block, ab, arem);
    out->anim_block_size = arem;

    uint16_t capped_nodes = (out->num_nodes < NSBCA_MAX_NODES) ? out->num_nodes : NSBCA_MAX_NODES;
    for (uint16_t i = 0; i < capped_nodes; ++i) {
        if (20u + (size_t)i * 2u + 2u <= arem) {
            out->node_tag_ofs[i] = rd_u16(ab + 20u + (size_t)i * 2u);
        }
    }

    /* Pre-sample root node Y/Z tracks for fast root-motion queries */
    float ident[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    float base_m[16];
    bool has_root = nsbca_sample_node_matrix(out, 0, 0.0f, ident, base_m);
    if (has_root) {
        float base_y = base_m[13];
        float base_z = base_m[14];
        for (uint16_t f = 0; f < out->num_frames; ++f) {
            float fm[16];
            nsbca_sample_node_matrix(out, 0, (float)f, ident, fm);
            out->root_y_track[f] = (fm[13] - base_y) * 0.25f;
            out->root_z_track[f] = (fm[14] - base_z) * 0.25f;
        }
    } else {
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
    free(anim->anim_block);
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

bool nsbca_sample_node_matrix(const NsbcaAnim *anim, int node_idx, float frame_f,
                              const float rest_mat[16], float out_mat[16]) {
    if (!out_mat) return false;
    if (rest_mat) {
        memcpy(out_mat, rest_mat, sizeof(float) * 16u);
    } else {
        memset(out_mat, 0, sizeof(float) * 16u);
        out_mat[0] = out_mat[5] = out_mat[10] = out_mat[15] = 1.0f;
    }
    if (!anim || !anim->anim_block || anim->num_frames == 0u) return false;
    if (node_idx < 0 || node_idx >= (int)anim->num_nodes || node_idx >= NSBCA_MAX_NODES) return false;

    uint16_t noff = anim->node_tag_ofs[node_idx];
    if (noff == 0u || (size_t)noff + 4u > anim->anim_block_size) return false;

    const uint8_t *ab = anim->anim_block;
    size_t arem = anim->anim_block_size;
    uint16_t tag = rd_u16(ab + noff);
    size_t pos = (size_t)noff + 4u;

    if (tag & 0x0001u) {
        /* IDENTITY */
        memset(out_mat, 0, sizeof(float) * 16u);
        out_mat[0] = out_mat[5] = out_mat[10] = out_mat[15] = 1.0f;
        return true;
    }

    float wrapped = fmodf(frame_f, (float)anim->num_frames);
    if (wrapped < 0.0f) wrapped += (float)anim->num_frames;
    uint16_t f0 = (uint16_t)wrapped;
    uint16_t f1 = (uint16_t)((f0 + 1u) % anim->num_frames);
    float alpha = wrapped - (float)f0;

    /* Extract rest T, R, S from rest_mat in case BASE_* flags are set */
    float tx = rest_mat ? rest_mat[12] : 0.0f;
    float ty = rest_mat ? rest_mat[13] : 0.0f;
    float tz = rest_mat ? rest_mat[14] : 0.0f;

    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    float rot[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    if (rest_mat) {
        sx = sqrtf(rest_mat[0]*rest_mat[0] + rest_mat[1]*rest_mat[1] + rest_mat[2]*rest_mat[2]);
        sy = sqrtf(rest_mat[4]*rest_mat[4] + rest_mat[5]*rest_mat[5] + rest_mat[6]*rest_mat[6]);
        sz = sqrtf(rest_mat[8]*rest_mat[8] + rest_mat[9]*rest_mat[9] + rest_mat[10]*rest_mat[10]);
        if (sx < 1e-5f) sx = 1.0f;
        if (sy < 1e-5f) sy = 1.0f;
        if (sz < 1e-5f) sz = 1.0f;
        rot[0][0] = rest_mat[0] / sx; rot[0][1] = rest_mat[1] / sx; rot[0][2] = rest_mat[2] / sx;
        rot[1][0] = rest_mat[4] / sy; rot[1][1] = rest_mat[5] / sy; rot[1][2] = rest_mat[6] / sy;
        rot[2][0] = rest_mat[8] / sz; rot[2][1] = rest_mat[9] / sz; rot[2][2] = rest_mat[10] / sz;
    }

    /* Translation */
    if (tag & 0x0002u) {
        tx = ty = tz = 0.0f;
    } else if ((tag & 0x0004u) == 0u) {
        float *tc[3] = {&tx, &ty, &tz};
        uint16_t cbits[3] = {0x0008u, 0x0010u, 0x0020u};
        for (int axis = 0; axis < 3; ++axis) {
            if (tag & cbits[axis]) {
                if (pos + 4u <= arem) {
                    *tc[axis] = (float)rd_s32(ab + pos) / 4096.0f;
                }
                pos += 4u;
            } else {
                if (pos + 8u <= arem) {
                    uint32_t info = rd_u32(ab + pos);
                    uint32_t doff = rd_u32(ab + pos + 4u);
                    *tc[axis] = sample_scalar_track(ab, arem, info, doff, f0, f1, alpha);
                }
                pos += 8u;
            }
        }
    }

    /* Rotation */
    if (tag & 0x0040u) {
        rot[0][0] = 1.0f; rot[0][1] = 0.0f; rot[0][2] = 0.0f;
        rot[1][0] = 0.0f; rot[1][1] = 1.0f; rot[1][2] = 0.0f;
        rot[2][0] = 0.0f; rot[2][1] = 0.0f; rot[2][2] = 1.0f;
    } else if ((tag & 0x0080u) == 0u) {
        if (tag & 0x0100u) {
            if (pos + 4u <= arem) {
                uint16_t ridx = rd_u16(ab + pos);
                decode_jnt0_rot(anim, ridx, rot);
            }
            pos += 4u;
        } else {
            if (pos + 8u <= arem) {
                uint32_t info = rd_u32(ab + pos);
                uint32_t doff = rd_u32(ab + pos + 4u);
                uint32_t last_frame = (info >> 16) & 0x1FFFu;
                uint32_t step = 1u << ((info >> 30) & 3u);
                uint32_t idx0 = (last_frame > 0u && f0 >= last_frame) ? (last_frame / step) : (f0 / step);
                uint32_t idx1 = (last_frame > 0u && f1 >= last_frame) ? (last_frame / step) : (f1 / step);
                size_t o0 = (size_t)doff + (size_t)idx0 * 2u;
                size_t o1 = (size_t)doff + (size_t)idx1 * 2u;
                if (o0 + 2u <= arem) {
                    float r0[3][3], r1[3][3];
                    decode_jnt0_rot(anim, rd_u16(ab + o0), r0);
                    if (o1 + 2u <= arem && idx1 != idx0 && alpha > 1e-4f) {
                        decode_jnt0_rot(anim, rd_u16(ab + o1), r1);
                        for (int r = 0; r < 3; ++r) {
                            for (int c = 0; c < 3; ++c) {
                                rot[r][c] = r0[r][c] + (r1[r][c] - r0[r][c]) * alpha;
                            }
                        }
                        /* Re-orthonormalize interpolated rotation matrix (Gram-Schmidt) */
                        float n0 = sqrtf(rot[0][0]*rot[0][0] + rot[0][1]*rot[0][1] + rot[0][2]*rot[0][2]);
                        if (n0 > 1e-5f) { rot[0][0] /= n0; rot[0][1] /= n0; rot[0][2] /= n0; }
                        float dot01 = rot[0][0]*rot[1][0] + rot[0][1]*rot[1][1] + rot[0][2]*rot[1][2];
                        rot[1][0] -= dot01 * rot[0][0];
                        rot[1][1] -= dot01 * rot[0][1];
                        rot[1][2] -= dot01 * rot[0][2];
                        float n1 = sqrtf(rot[1][0]*rot[1][0] + rot[1][1]*rot[1][1] + rot[1][2]*rot[1][2]);
                        if (n1 > 1e-5f) { rot[1][0] /= n1; rot[1][1] /= n1; rot[1][2] /= n1; }
                        rot[2][0] = rot[0][1]*rot[1][2] - rot[0][2]*rot[1][1];
                        rot[2][1] = rot[0][2]*rot[1][0] - rot[0][0]*rot[1][2];
                        rot[2][2] = rot[0][0]*rot[1][1] - rot[0][1]*rot[1][0];
                    } else {
                        memcpy(rot, r0, sizeof(rot));
                    }
                }
            }
            pos += 8u;
        }
    }

    /* Scale */
    if (tag & 0x0200u) {
        sx = sy = sz = 1.0f;
    } else if ((tag & 0x0400u) == 0u) {
        float *sc[3] = {&sx, &sy, &sz};
        uint16_t sbits[3] = {0x0800u, 0x1000u, 0x2000u};
        for (int axis = 0; axis < 3; ++axis) {
            if (tag & sbits[axis]) {
                if (pos + 8u <= arem) {
                    *sc[axis] = (float)rd_s32(ab + pos) / 4096.0f;
                }
                pos += 8u;
            } else {
                if (pos + 8u <= arem) {
                    uint32_t info = rd_u32(ab + pos);
                    uint32_t doff = rd_u32(ab + pos + 4u);
                    /* Scale tracks store pairs of (scale, inv_scale) */
                    uint32_t last_frame = (info >> 16) & 0x1FFFu;
                    uint32_t step = 1u << ((info >> 30) & 3u);
                    bool is_fx16 = ((info >> 29) & 1u) != 0u;
                    size_t stride = is_fx16 ? 4u : 8u;
                    uint32_t idx0 = (last_frame > 0u && f0 >= last_frame) ? (last_frame / step) : (f0 / step);
                    size_t o0 = (size_t)doff + (size_t)idx0 * stride;
                    if (o0 + (is_fx16 ? 2u : 4u) <= arem) {
                        *sc[axis] = is_fx16 ? ((float)rd_s16(ab + o0) / 4096.0f)
                                            : ((float)rd_s32(ab + o0) / 4096.0f);
                    }
                }
                pos += 8u;
            }
        }
    }

    /* Compose column-major OpenGL matrix matching Nitro row-vector convention */
    out_mat[0]  = rot[0][0] * sx; out_mat[1]  = rot[0][1] * sx; out_mat[2]  = rot[0][2] * sx; out_mat[3]  = 0.0f;
    out_mat[4]  = rot[1][0] * sy; out_mat[5]  = rot[1][1] * sy; out_mat[6]  = rot[1][2] * sy; out_mat[7]  = 0.0f;
    out_mat[8]  = rot[2][0] * sz; out_mat[9]  = rot[2][1] * sz; out_mat[10] = rot[2][2] * sz; out_mat[11] = 0.0f;
    out_mat[12] = tx;             out_mat[13] = ty;             out_mat[14] = tz;             out_mat[15] = 1.0f;
    return true;
}
