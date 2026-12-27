#include "nsbmd.h"
#include "nsbca.h"
#include "ds_2d.h"
#include "upscaler.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#elif defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

static DsUpscalerMode g_nsbmd_tex_upscaler = DS_UPSCALE_XBR_2X;
static bool g_nsbmd_tex_linear_mipmap = true;
static bool g_nsbmd_msaa_enabled = true;
static uint32_t g_nsbmd_tex_gen = 1u;

void nsbmd_set_tex_upscaler(DsUpscalerMode mode) {
    if (mode >= DS_UPSCALE_MODE_COUNT) mode = DS_UPSCALE_NONE;
    if (g_nsbmd_tex_upscaler != mode) {
        g_nsbmd_tex_upscaler = mode;
        g_nsbmd_tex_gen++;
    }
}

DsUpscalerMode nsbmd_get_tex_upscaler(void) {
    return g_nsbmd_tex_upscaler;
}

void nsbmd_set_tex_filter(bool linear_mipmap) {
    if (g_nsbmd_tex_linear_mipmap != linear_mipmap) {
        g_nsbmd_tex_linear_mipmap = linear_mipmap;
        g_nsbmd_tex_gen++;
    }
}

bool nsbmd_get_tex_filter(void) {
    return g_nsbmd_tex_linear_mipmap;
}

void nsbmd_set_msaa_enabled(bool enabled) {
    g_nsbmd_msaa_enabled = enabled;
}

bool nsbmd_get_msaa_enabled(void) {
    return g_nsbmd_msaa_enabled;
}

/* Upload an RGBA8888 texture with optional pixel-art upscaling and full mipmap pyramid. */
static void nsbmd_upload_gl_texture(NsbmdTexture *tex) {
    if (!tex || !tex->rgba || tex->width <= 0 || tex->height <= 0) return;

    GLuint id = (GLuint)tex->gl_tex_id;
    if (id == 0u) {
        glGenTextures(1, &id);
        tex->gl_tex_id = (uint32_t)id;
    }
    glBindTexture(GL_TEXTURE_2D, id);

    const uint32_t *base_ptr = tex->rgba;
    int cur_w = tex->width;
    int cur_h = tex->height;
    uint32_t *upscaled = NULL;

    if (g_nsbmd_tex_upscaler != DS_UPSCALE_NONE && cur_w <= 512 && cur_h <= 512) {
        int factor = ds_upscaler_factor(g_nsbmd_tex_upscaler);
        size_t up_count = (size_t)cur_w * (size_t)factor * (size_t)cur_h * (size_t)factor;
        upscaled = (uint32_t *)malloc(up_count * sizeof(uint32_t));
        if (upscaled) {
            int uw = cur_w, uh = cur_h;
            if (ds_upscale_apply(g_nsbmd_tex_upscaler, tex->rgba, cur_w, cur_h, upscaled, &uw, &uh)) {
                base_ptr = upscaled;
                cur_w = uw;
                cur_h = uh;
            }
        }
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    if (g_nsbmd_tex_linear_mipmap) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        /* Upload mip level 0 and iteratively box-filter down to 1x1 (OpenGL 1.1 compatible). */
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cur_w, cur_h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, base_ptr);

        int level = 1;
        int mw = cur_w;
        int mh = cur_h;
        uint32_t *prev_buf = NULL;
        const uint32_t *src_lvl = base_ptr;
        while (mw > 1 || mh > 1) {
            int nw = (mw > 1) ? (mw / 2) : 1;
            int nh = (mh > 1) ? (mh / 2) : 1;
            uint32_t *next_buf = (uint32_t *)malloc((size_t)nw * (size_t)nh * sizeof(uint32_t));
            if (!next_buf) break;
            ds_downsample_2x_box(src_lvl, mw, mh, next_buf);
            glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA, nw, nh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, next_buf);
            free(prev_buf);
            prev_buf = next_buf;
            src_lvl = prev_buf;
            mw = nw;
            mh = nh;
            level++;
        }
        free(prev_buf);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cur_w, cur_h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, base_ptr);
    }

    free(upscaled);
    tex->tex_upload_gen = g_nsbmd_tex_gen;
}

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

static int32_t sign_extend(uint32_t val, int bits) {
    uint32_t mask = 1u << (bits - 1);
    return (int32_t)((val ^ mask) - mask);
}

/* Nitro 3D dictionary header helper: returns entry count, data array ptr, entry_size, and names ptr. */
typedef struct NitroDict {
    uint8_t count;
    uint16_t entry_size;
    const uint8_t *data_entries;
    const uint8_t *name_entries; /* 16 bytes each */
} NitroDict;

static bool parse_nitro_dict(const uint8_t *base, size_t max_len, NitroDict *out) {
    if (!base || !out || max_len < 12u) return false;
    uint8_t count = base[1];
    uint16_t dict_size = rd_u16(base + 2);
    if (dict_size > max_len || dict_size < 12u) return false;
    uint16_t ofs_entry = rd_u16(base + 6);
    if ((size_t)ofs_entry + 4u > dict_size) return false;
    uint16_t entry_size = rd_u16(base + ofs_entry);
    const uint8_t *data_ptr = base + ofs_entry + 4u;
    size_t data_bytes = (size_t)count * (size_t)entry_size;
    if ((size_t)ofs_entry + 4u + data_bytes + (size_t)count * 16u > dict_size) return false;

    out->count = count;
    out->entry_size = entry_size;
    out->data_entries = data_ptr;
    out->name_entries = data_ptr + data_bytes;
    return true;
}

static bool push_vertex(NsbmdModel *m, const NsbmdVertex *v) {
    if (m->vertex_count >= m->vertex_capacity) {
        uint32_t new_cap = m->vertex_capacity ? (m->vertex_capacity * 2u) : 1024u;
        NsbmdVertex *nv = (NsbmdVertex *)realloc(m->vertices, (size_t)new_cap * sizeof(NsbmdVertex));
        if (!nv) return false;
        m->vertices = nv;
        m->vertex_capacity = new_cap;
    }
    m->vertices[m->vertex_count++] = *v;
    if (m->vertex_count == 1u) {
        m->bbox_min[0] = m->bbox_max[0] = v->x;
        m->bbox_min[1] = m->bbox_max[1] = v->y;
        m->bbox_min[2] = m->bbox_max[2] = v->z;
    } else {
        if (v->x < m->bbox_min[0]) m->bbox_min[0] = v->x;
        if (v->y < m->bbox_min[1]) m->bbox_min[1] = v->y;
        if (v->z < m->bbox_min[2]) m->bbox_min[2] = v->z;
        if (v->x > m->bbox_max[0]) m->bbox_max[0] = v->x;
        if (v->y > m->bbox_max[1]) m->bbox_max[1] = v->y;
        if (v->z > m->bbox_max[2]) m->bbox_max[2] = v->z;
    }
    return true;
}

/* Number of 32-bit parameter words for each DS GX hardware command opcode. */
static int gx_cmd_param_count(uint8_t cmd) {
    switch (cmd) {
    case 0x00: return 0; /* NOP */
    case 0x10: return 1; /* MTX_MODE */
    case 0x11: return 0; /* MTX_PUSH */
    case 0x12: return 1; /* MTX_POP */
    case 0x13: return 1; /* MTX_STORE */
    case 0x14: return 1; /* MTX_RESTORE */
    case 0x15: return 0; /* MTX_IDENTITY */
    case 0x16: return 16;
    case 0x17: return 12;
    case 0x18: return 16;
    case 0x19: return 12;
    case 0x1A: return 9;
    case 0x1B: return 3; /* MTX_SCALE */
    case 0x1C: return 3; /* MTX_TRANS */
    case 0x20: return 1; /* COLOR */
    case 0x21: return 1; /* NORMAL */
    case 0x22: return 1; /* TEXCOORD */
    case 0x23: return 2; /* VTX_16 */
    case 0x24: return 1; /* VTX_10 */
    case 0x25: return 1; /* VTX_XY */
    case 0x26: return 1; /* VTX_XZ */
    case 0x27: return 1; /* VTX_YZ */
    case 0x28: return 1; /* VTX_DIFF */
    case 0x29: return 1; /* POLYGON_ATTR */
    case 0x2A: return 1; /* TEXIMAGE_PARAM */
    case 0x2B: return 1; /* PLTT_BASE */
    case 0x30: return 1; /* DIF_AMB */
    case 0x31: return 1; /* SPE_EMI */
    case 0x32: return 1; /* LIGHT_VECTOR */
    case 0x33: return 1; /* LIGHT_COLOR */
    case 0x34: return 32;
    case 0x40: return 1; /* BEGIN_VTXS */
    case 0x41: return 0; /* END_VTXS */
    case 0x50: return 1;
    case 0x60: return 1;
    case 0x70: return 3;
    case 0x71: return 2;
    case 0x72: return 1;
    default:   return 0;
    }
}

typedef struct NsbMat4 {
    float m[16]; /* Column-major */
} NsbMat4;

static void nsb_mat4_identity(NsbMat4 *out) {
    memset(out->m, 0, sizeof(out->m));
    out->m[0] = out->m[5] = out->m[10] = out->m[15] = 1.0f;
}

static void nsb_mat4_mul(NsbMat4 *out, const NsbMat4 *a, const NsbMat4 *b) {
    NsbMat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            r.m[col * 4 + row] =
                a->m[0 * 4 + row] * b->m[col * 4 + 0] +
                a->m[1 * 4 + row] * b->m[col * 4 + 1] +
                a->m[2 * 4 + row] * b->m[col * 4 + 2] +
                a->m[3 * 4 + row] * b->m[col * 4 + 3];
        }
    }
    *out = r;
}

static void nsb_mat4_mul_pos(const NsbMat4 *m, float x, float y, float z, float out[3]) {
    out[0] = m->m[0] * x + m->m[4] * y + m->m[8]  * z + m->m[12];
    out[1] = m->m[1] * x + m->m[5] * y + m->m[9]  * z + m->m[13];
    out[2] = m->m[2] * x + m->m[6] * y + m->m[10] * z + m->m[14];
}

static void nsb_mat4_mul_dir(const NsbMat4 *m, float x, float y, float z, float out[3]) {
    out[0] = m->m[0] * x + m->m[4] * y + m->m[8]  * z;
    out[1] = m->m[1] * x + m->m[5] * y + m->m[9]  * z;
    out[2] = m->m[2] * x + m->m[6] * y + m->m[10] * z;
}

/* Decode a single Nitro MDL0 node's local SRT matrix. */
static void decode_node_srt(const uint8_t *p, size_t max_len, NsbMat4 *out) {
    nsb_mat4_identity(out);
    if (!p || max_len < 4u) return;

    uint16_t flag = rd_u16(p);
    int16_t r00_fx = rd_s16(p + 2u);
    size_t off = 4u;

    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
    if ((flag & 1u) == 0u) {
        if (off + 12u > max_len) return;
        tx = (float)rd_s32(p + off) / 4096.0f;
        ty = (float)rd_s32(p + off + 4u) / 4096.0f;
        tz = (float)rd_s32(p + off + 8u) / 4096.0f;
        off += 12u;
    }

    float rot[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    if (flag & 8u) {
        /* Compact pivot rotation (flag bits 4..7 = pivot index 0..8) */
        if (off + 4u > max_len) return;
        float a = (float)rd_s16(p + off) / 4096.0f;
        float b = (float)rd_s16(p + off + 2u) / 4096.0f;
        off += 4u;
        int piv = (flag >> 4) & 0x0F;
        float one = (flag & (1u << 8)) ? -1.0f : 1.0f;
        float c = (flag & (1u << 9)) ? -b : b;
        float d = (flag & (1u << 10)) ? -a : a;
        memset(rot, 0, sizeof(rot));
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
    } else if ((flag & 2u) == 0u) {
        /* Full 3x3 rotation matrix (row-major in Nitro) */
        if (off + 16u > max_len) return;
        rot[0][0] = (float)r00_fx / 4096.0f;
        rot[0][1] = (float)rd_s16(p + off + 0u) / 4096.0f;
        rot[0][2] = (float)rd_s16(p + off + 2u) / 4096.0f;
        rot[1][0] = (float)rd_s16(p + off + 4u) / 4096.0f;
        rot[1][1] = (float)rd_s16(p + off + 6u) / 4096.0f;
        rot[1][2] = (float)rd_s16(p + off + 8u) / 4096.0f;
        rot[2][0] = (float)rd_s16(p + off + 10u) / 4096.0f;
        rot[2][1] = (float)rd_s16(p + off + 12u) / 4096.0f;
        rot[2][2] = (float)rd_s16(p + off + 14u) / 4096.0f;
        off += 16u;
    }

    float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    if ((flag & 4u) == 0u && off + 12u <= max_len) {
        sx = (float)rd_s32(p + off) / 4096.0f;
        sy = (float)rd_s32(p + off + 4u) / 4096.0f;
        sz = (float)rd_s32(p + off + 8u) / 4096.0f;
    }

    /* Nitro uses row-vector convention (v * M): column-major translation is in m[12..14],
     * and row i of Nitro's rot becomes column i in OpenGL column-major. */
    out->m[0]  = rot[0][0] * sx; out->m[1]  = rot[0][1] * sx; out->m[2]  = rot[0][2] * sx; out->m[3]  = 0.0f;
    out->m[4]  = rot[1][0] * sy; out->m[5]  = rot[1][1] * sy; out->m[6]  = rot[1][2] * sy; out->m[7]  = 0.0f;
    out->m[8]  = rot[2][0] * sz; out->m[9]  = rot[2][1] * sz; out->m[10] = rot[2][2] * sz; out->m[11] = 0.0f;
    out->m[12] = tx;             out->m[13] = ty;             out->m[14] = tz;             out->m[15] = 1.0f;
}

/* Invert a general 4x4 affine matrix (column-major). Falls back to identity if singular. */
static void nsb_mat4_invert_affine(NsbMat4 *out, const NsbMat4 *in) {
    const float *m = in->m;
    float a00 = m[0], a01 = m[4], a02 = m[8];
    float a10 = m[1], a11 = m[5], a12 = m[9];
    float a20 = m[2], a21 = m[6], a22 = m[10];

    float c00 =  (a11 * a22 - a12 * a21);
    float c01 = -(a10 * a22 - a12 * a20);
    float c02 =  (a10 * a21 - a11 * a20);
    float c10 = -(a01 * a22 - a02 * a21);
    float c11 =  (a00 * a22 - a02 * a20);
    float c12 = -(a00 * a21 - a01 * a20);
    float c20 =  (a01 * a12 - a02 * a11);
    float c21 = -(a00 * a12 - a02 * a10);
    float c22 =  (a00 * a11 - a01 * a10);

    float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (fabsf(det) < 1e-7f) {
        nsb_mat4_identity(out);
        return;
    }
    float inv_det = 1.0f / det;
    NsbMat4 r;
    r.m[0] = c00 * inv_det; r.m[4] = c10 * inv_det; r.m[8]  = c20 * inv_det;
    r.m[1] = c01 * inv_det; r.m[5] = c11 * inv_det; r.m[9]  = c21 * inv_det;
    r.m[2] = c02 * inv_det; r.m[6] = c12 * inv_det; r.m[10] = c22 * inv_det;
    r.m[3] = 0.0f;          r.m[7] = 0.0f;          r.m[11] = 0.0f;

    float tx = m[12], ty = m[13], tz = m[14];
    r.m[12] = -(r.m[0] * tx + r.m[4] * ty + r.m[8]  * tz);
    r.m[13] = -(r.m[1] * tx + r.m[5] * ty + r.m[9]  * tz);
    r.m[14] = -(r.m[2] * tx + r.m[6] * ty + r.m[10] * tz);
    r.m[15] = 1.0f;
    *out = r;
}

static size_t evaluate_sbc_with_locals(const uint8_t *sbc, size_t sbc_max,
                                       const NsbMat4 *node_local, int node_cnt,
                                       NsbMat4 mtx_stack[32],
                                       int shp_init_mtx[256]) {
    for (int i = 0; i < 32; ++i) nsb_mat4_identity(&mtx_stack[i]);
    if (shp_init_mtx) {
        for (int i = 0; i < 256; ++i) shp_init_mtx[i] = 0;
    }
    if (!sbc || sbc_max == 0u) return 0u;

    NsbMat4 cur;
    nsb_mat4_identity(&cur);
    int cur_mtx_idx = 0;
    size_t pos = 0;
    while (pos < sbc_max) {
        uint8_t cmd = sbc[pos++];
        uint8_t op = cmd & 0x1Fu;
        uint8_t opt = (cmd >> 5) & 7u;
        if (op == 0x01u) break;
        switch (op) {
        case 0x00u: break;
        case 0x02u: pos += 2u; break;
        case 0x03u:
            if (pos < sbc_max) {
                uint8_t idx = sbc[pos++] & 31u;
                cur = mtx_stack[idx];
                cur_mtx_idx = (int)idx;
            }
            break;
        case 0x04u: pos += 1u; break;
        case 0x05u:
            if (pos < sbc_max) {
                uint8_t sid = sbc[pos++];
                if (shp_init_mtx) shp_init_mtx[sid] = cur_mtx_idx;
            }
            break;
        case 0x06u: { /* NODEDESC: node_id, parent_id, dummy, [dest_idx], [src_idx] */
            if (pos + 3u > sbc_max) { pos = sbc_max; break; }
            uint8_t node_id = sbc[pos++];
            pos += 2u; /* parent_id, flags */
            int dest_idx = -1, src_idx = -1;
            if (opt & 1u) { if (pos < sbc_max) dest_idx = (int)(sbc[pos++] & 31u); }
            if (opt & 2u) { if (pos < sbc_max) src_idx  = (int)(sbc[pos++] & 31u); }
            if (src_idx >= 0) {
                cur = mtx_stack[src_idx];
                cur_mtx_idx = src_idx;
            }
            if (node_id < node_cnt) {
                NsbMat4 next;
                nsb_mat4_mul(&next, &cur, &node_local[node_id]);
                cur = next;
            }
            if (dest_idx >= 0) {
                mtx_stack[dest_idx] = cur;
                cur_mtx_idx = dest_idx;
            }
            break;
        }
        case 0x07u:
        case 0x08u:
            pos += 1u;
            if (opt & 1u) pos += 1u;
            if (opt & 2u) pos += 1u;
            break;
        case 0x09u: { /* NODEMIX: dest_idx, num_weights, {src_idx, inv_idx, weight}... */
            if (pos + 2u > sbc_max) { pos = sbc_max; break; }
            uint8_t dest_idx = sbc[pos++] & 31u;
            uint8_t num_w = sbc[pos++];
            if (pos + (size_t)num_w * 3u > sbc_max) { pos = sbc_max; break; }
            NsbMat4 blended;
            memset(&blended, 0, sizeof(blended));
            for (uint8_t k = 0; k < num_w; ++k) {
                uint8_t src = sbc[pos++] & 31u;
                pos++; /* inv_idx */
                float w = (float)sbc[pos++] / 256.0f;
                for (int e = 0; e < 16; ++e) blended.m[e] += mtx_stack[src].m[e] * w;
            }
            blended.m[15] = 1.0f;
            mtx_stack[dest_idx] = blended;
            cur = blended;
            cur_mtx_idx = (int)dest_idx;
            break;
        }
        case 0x0Bu: break;
        case 0x0Cu: pos += 2u; break;
        case 0x0Du: pos += 2u; break;
        default: pos = sbc_max; break;
        }
    }
    return pos;
}

static void evaluate_bone_matrices(const uint8_t *mbase, size_t mrem, uint32_t sbc_off,
                                   NsbMat4 mtx_stack[32], int shp_init_mtx[256],
                                   NsbmdModel *out_model) {
    for (int i = 0; i < 32; ++i) nsb_mat4_identity(&mtx_stack[i]);
    if (shp_init_mtx) {
        for (int i = 0; i < 256; ++i) shp_init_mtx[i] = 0;
    }
    if (!mbase || mrem <= 0x40u) return;

    NitroDict node_dict;
    if (!parse_nitro_dict(mbase + 0x40u, mrem - 0x40u, &node_dict) || node_dict.count == 0) {
        return;
    }

    NsbMat4 node_local[64];
    int node_cnt = (node_dict.count < 64) ? node_dict.count : 64;
    for (int i = 0; i < node_cnt; ++i) {
        uint32_t noff = rd_u32(node_dict.data_entries + (size_t)i * node_dict.entry_size);
        if (0x40u + noff < mrem) {
            decode_node_srt(mbase + 0x40u + noff, mrem - (0x40u + noff), &node_local[i]);
        } else {
            nsb_mat4_identity(&node_local[i]);
        }
        if (out_model) {
            memcpy(out_model->node_rest_local[i], node_local[i].m, sizeof(float) * 16u);
        }
    }
    if (out_model) {
        out_model->node_count = (uint8_t)node_cnt;
    }

    if (sbc_off >= mrem) return;
    size_t sbc_used = evaluate_sbc_with_locals(mbase + sbc_off, mrem - sbc_off,
                                               node_local, node_cnt, mtx_stack, shp_init_mtx);
    if (out_model) {
        if (sbc_used > 0u) {
            out_model->sbc_bytes = (uint8_t *)malloc(sbc_used);
            if (out_model->sbc_bytes) {
                memcpy(out_model->sbc_bytes, mbase + sbc_off, sbc_used);
                out_model->sbc_size = (uint32_t)sbc_used;
            }
        }
        for (int b = 0; b < 32; ++b) {
            NsbMat4 inv;
            nsb_mat4_invert_affine(&inv, &mtx_stack[b]);
            memcpy(out_model->inv_bind_pose[b], inv.m, sizeof(float) * 16u);
        }
    }
}

static void parse_gx_display_list(NsbmdModel *model, const uint8_t *dl, size_t dl_size,
                                  float pos_scale, const NsbMat4 mtx_stack[32], int init_mtx) {
    float cur_x = 0.0f, cur_y = 0.0f, cur_z = 0.0f;
    float cur_nx = 0.0f, cur_ny = 1.0f, cur_nz = 0.0f;
    float cur_u = 0.0f, cur_v = 0.0f;
    float cur_r = 0.85f, cur_g = 0.72f, cur_b = 0.58f; /* Warm default tint if no vertex colors */
    int cur_mtx = init_mtx & 31;

    int prim_mode = -1;
    NsbmdVertex ring[4];
    int ring_cnt = 0;
    int strip_parity = 0;

    size_t pos = 0;
    while (pos + 4u <= dl_size) {
        uint8_t cmds[4] = {dl[pos], dl[pos + 1], dl[pos + 2], dl[pos + 3]};
        pos += 4u;

        for (int ci = 0; ci < 4; ++ci) {
            uint8_t op = cmds[ci];
            if (op == 0x00u) continue;
            int nparams = gx_cmd_param_count(op);
            if (pos + (size_t)nparams * 4u > dl_size) return;

            const uint8_t *p = dl + pos;
            pos += (size_t)nparams * 4u;

            bool emit_vtx = false;
            switch (op) {
            case 0x14u: { /* MTX_RESTORE */
                cur_mtx = (int)(rd_u32(p) & 31u);
                break;
            }
            case 0x20u: { /* COLOR */
                uint32_t c = rd_u32(p);
                cur_r = (float)(c & 0x1Fu) / 31.0f;
                cur_g = (float)((c >> 5) & 0x1Fu) / 31.0f;
                cur_b = (float)((c >> 10) & 0x1Fu) / 31.0f;
                break;
            }
            case 0x21u: { /* NORMAL (3x 10-bit signed 1.9 fixed point) */
                uint32_t w = rd_u32(p);
                cur_nx = (float)sign_extend(w & 0x3FFu, 10) / 512.0f;
                cur_ny = (float)sign_extend((w >> 10) & 0x3FFu, 10) / 512.0f;
                cur_nz = (float)sign_extend((w >> 20) & 0x3FFu, 10) / 512.0f;
                break;
            }
            case 0x22u: { /* TEXCOORD (2x 16-bit 12.4 fixed point) */
                uint32_t w = rd_u32(p);
                cur_u = (float)(int16_t)(w & 0xFFFFu) / 16.0f;
                cur_v = (float)(int16_t)((w >> 16) & 0xFFFFu) / 16.0f;
                break;
            }
            case 0x23u: { /* VTX_16 (4.12 fixed point) */
                uint32_t w0 = rd_u32(p);
                uint32_t w1 = rd_u32(p + 4);
                cur_x = (float)(int16_t)(w0 & 0xFFFFu) / 4096.0f;
                cur_y = (float)(int16_t)((w0 >> 16) & 0xFFFFu) / 4096.0f;
                cur_z = (float)(int16_t)(w1 & 0xFFFFu) / 4096.0f;
                emit_vtx = true;
                break;
            }
            case 0x24u: { /* VTX_10 (4.6 fixed point) */
                uint32_t w = rd_u32(p);
                cur_x = (float)sign_extend(w & 0x3FFu, 10) / 64.0f;
                cur_y = (float)sign_extend((w >> 10) & 0x3FFu, 10) / 64.0f;
                cur_z = (float)sign_extend((w >> 20) & 0x3FFu, 10) / 64.0f;
                emit_vtx = true;
                break;
            }
            case 0x25u: { /* VTX_XY */
                uint32_t w = rd_u32(p);
                cur_x = (float)(int16_t)(w & 0xFFFFu) / 4096.0f;
                cur_y = (float)(int16_t)((w >> 16) & 0xFFFFu) / 4096.0f;
                emit_vtx = true;
                break;
            }
            case 0x26u: { /* VTX_XZ */
                uint32_t w = rd_u32(p);
                cur_x = (float)(int16_t)(w & 0xFFFFu) / 4096.0f;
                cur_z = (float)(int16_t)((w >> 16) & 0xFFFFu) / 4096.0f;
                emit_vtx = true;
                break;
            }
            case 0x27u: { /* VTX_YZ */
                uint32_t w = rd_u32(p);
                cur_y = (float)(int16_t)(w & 0xFFFFu) / 4096.0f;
                cur_z = (float)(int16_t)((w >> 16) & 0xFFFFu) / 4096.0f;
                emit_vtx = true;
                break;
            }
            case 0x28u: { /* VTX_DIFF (10-bit delta / 4096) */
                uint32_t w = rd_u32(p);
                cur_x += (float)sign_extend(w & 0x3FFu, 10) / 4096.0f;
                cur_y += (float)sign_extend((w >> 10) & 0x3FFu, 10) / 4096.0f;
                cur_z += (float)sign_extend((w >> 20) & 0x3FFu, 10) / 4096.0f;
                emit_vtx = true;
                break;
            }
            case 0x40u: { /* BEGIN_VTXS */
                prim_mode = (int)(rd_u32(p) & 3u);
                ring_cnt = 0;
                strip_parity = 0;
                break;
            }
            case 0x41u: { /* END_VTXS */
                prim_mode = -1;
                ring_cnt = 0;
                break;
            }
            default:
                break;
            }

            if (emit_vtx && prim_mode >= 0) {
                NsbmdVertex v;
                float lx = cur_x * pos_scale;
                float ly = cur_y * pos_scale;
                float lz = cur_z * pos_scale;
                if (mtx_stack) {
                    float wp[3], wn[3];
                    nsb_mat4_mul_pos(&mtx_stack[cur_mtx], lx, ly, lz, wp);
                    nsb_mat4_mul_dir(&mtx_stack[cur_mtx], cur_nx, cur_ny, cur_nz, wn);
                    v.x = wp[0]; v.y = wp[1]; v.z = wp[2];
                    v.nx = wn[0]; v.ny = wn[1]; v.nz = wn[2];
                } else {
                    v.x = lx; v.y = ly; v.z = lz;
                    v.nx = cur_nx; v.ny = cur_ny; v.nz = cur_nz;
                }
                v.u = cur_u; v.v = cur_v;
                v.r = cur_r; v.g = cur_g; v.b = cur_b;
                v.bone_idx = (uint8_t)(cur_mtx & 31);

                if (prim_mode == 0) { /* TRIANGLES */
                    ring[ring_cnt++] = v;
                    if (ring_cnt == 3) {
                        push_vertex(model, &ring[0]);
                        push_vertex(model, &ring[1]);
                        push_vertex(model, &ring[2]);
                        ring_cnt = 0;
                    }
                } else if (prim_mode == 1) { /* QUADS */
                    ring[ring_cnt++] = v;
                    if (ring_cnt == 4) {
                        push_vertex(model, &ring[0]);
                        push_vertex(model, &ring[1]);
                        push_vertex(model, &ring[2]);
                        push_vertex(model, &ring[0]);
                        push_vertex(model, &ring[2]);
                        push_vertex(model, &ring[3]);
                        ring_cnt = 0;
                    }
                } else if (prim_mode == 2) { /* TRIANGLE_STRIP */
                    if (ring_cnt < 3) {
                        ring[ring_cnt++] = v;
                        if (ring_cnt == 3) {
                            push_vertex(model, &ring[0]);
                            push_vertex(model, &ring[1]);
                            push_vertex(model, &ring[2]);
                            strip_parity = 1;
                        }
                    } else {
                        ring[0] = ring[1];
                        ring[1] = ring[2];
                        ring[2] = v;
                        if (strip_parity & 1) {
                            push_vertex(model, &ring[1]);
                            push_vertex(model, &ring[0]);
                            push_vertex(model, &ring[2]);
                        } else {
                            push_vertex(model, &ring[0]);
                            push_vertex(model, &ring[1]);
                            push_vertex(model, &ring[2]);
                        }
                        strip_parity++;
                    }
                } else if (prim_mode == 3) { /* QUAD_STRIP */
                    ring[ring_cnt++] = v;
                    if (ring_cnt == 4) {
                        push_vertex(model, &ring[0]);
                        push_vertex(model, &ring[1]);
                        push_vertex(model, &ring[3]);
                        push_vertex(model, &ring[0]);
                        push_vertex(model, &ring[3]);
                        push_vertex(model, &ring[2]);
                        ring[0] = ring[2];
                        ring[1] = ring[3];
                        ring_cnt = 2;
                    }
                }
            }
        }
    }
}

static uint16_t read_tex_pltt(const uint8_t *pltt_base, size_t pltt_max, uint32_t pltt_off, uint32_t idx) {
    uint32_t a = pltt_off + idx * 2u;
    if (a + 2u > pltt_max) return 0x7FFFu;
    return rd_u16(pltt_base + a);
}

static uint32_t blend_rgb555(uint16_t c0, uint16_t c1, int w0, int w1, int div) {
    int r0 = c0 & 0x1F, g0 = (c0 >> 5) & 0x1F, b0 = (c0 >> 10) & 0x1F;
    int r1 = c1 & 0x1F, g1 = (c1 >> 5) & 0x1F, b1 = (c1 >> 10) & 0x1F;
    uint16_t r = (uint16_t)((r0 * w0 + r1 * w1) / div);
    uint16_t g = (uint16_t)((g0 * w0 + g1 * w1) / div);
    uint16_t b = (uint16_t)((b0 * w0 + b1 * w1) / div);
    return ds2d_rgb555_to_rgba8888((uint16_t)(r | (g << 5) | (b << 10)), 255u);
}

static bool decode_tex0_image(const uint8_t *tex_base, size_t tex_max,
                              const uint8_t *tex4x4_base, size_t tex4x4_max,
                              const uint8_t *pltt_idx_base, size_t pltt_idx_max,
                              const uint8_t *pltt_base, size_t pltt_max,
                              uint32_t tex_off, uint32_t pltt_off,
                              int fmt, int w, int h, bool pltt0_trans,
                              uint32_t *out_rgba) {
    int count = w * h;
    switch (fmt) {
    case 1: /* A3I5 */
        for (int i = 0; i < count; ++i) {
            if (tex_off + (uint32_t)i >= tex_max) break;
            uint8_t b = tex_base[tex_off + (uint32_t)i];
            uint8_t a8 = (uint8_t)(((b >> 5) & 7u) * 255u / 7u);
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_tex_pltt(pltt_base, pltt_max, pltt_off, b & 0x1Fu), a8);
        }
        return true;
    case 2: /* PLTT4 */
        for (int i = 0; i < count; ++i) {
            uint32_t bo = tex_off + (uint32_t)(i >> 2);
            if (bo >= tex_max) break;
            uint32_t ci = (tex_base[bo] >> ((i & 3) * 2)) & 3u;
            uint8_t a = (pltt0_trans && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_tex_pltt(pltt_base, pltt_max, pltt_off, ci), a);
        }
        return true;
    case 3: /* PLTT16 */
        for (int i = 0; i < count; ++i) {
            uint32_t bo = tex_off + (uint32_t)(i >> 1);
            if (bo >= tex_max) break;
            uint32_t ci = (i & 1) ? (tex_base[bo] >> 4) : (tex_base[bo] & 0x0Fu);
            uint8_t a = (pltt0_trans && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_tex_pltt(pltt_base, pltt_max, pltt_off, ci), a);
        }
        return true;
    case 4: /* PLTT256 */
        for (int i = 0; i < count; ++i) {
            if (tex_off + (uint32_t)i >= tex_max) break;
            uint32_t ci = tex_base[tex_off + (uint32_t)i];
            uint8_t a = (pltt0_trans && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_tex_pltt(pltt_base, pltt_max, pltt_off, ci), a);
        }
        return true;
    case 5: { /* COMP4x4 (DS hardware 4x4 block compression with 4 interpolation modes) */
        const uint8_t *src = tex4x4_base ? tex4x4_base : tex_base;
        size_t src_max = tex4x4_base ? tex4x4_max : tex_max;
        int bx_cnt = w / 4;
        int by_cnt = h / 4;
        for (int by = 0; by < by_cnt; ++by) {
            for (int bx = 0; bx < bx_cnt; ++bx) {
                uint32_t blk = (uint32_t)(by * bx_cnt + bx);
                uint32_t bo = tex_off + blk * 4u;
                if (bo + 4u > src_max) continue;
                uint32_t bits = rd_u32(src + bo);

                uint16_t pidx_word = 0;
                uint32_t pio = (tex_off / 2u) + blk * 2u;
                if (pltt_idx_base && pio + 2u <= pltt_idx_max) {
                    pidx_word = rd_u16(pltt_idx_base + pio);
                }
                uint32_t base_p = pltt_off + (uint32_t)(pidx_word & 0x3FFFu) * 4u;
                int mode = (pidx_word >> 14) & 3;
                uint16_t c0 = read_tex_pltt(pltt_base, pltt_max, base_p, 0);
                uint16_t c1 = read_tex_pltt(pltt_base, pltt_max, base_p, 1);
                uint16_t c2 = read_tex_pltt(pltt_base, pltt_max, base_p, 2);
                uint16_t c3 = read_tex_pltt(pltt_base, pltt_max, base_p, 3);

                uint32_t pal[4];
                pal[0] = ds2d_rgb555_to_rgba8888(c0, 255u);
                pal[1] = ds2d_rgb555_to_rgba8888(c1, 255u);
                if (mode == 0) {
                    pal[2] = ds2d_rgb555_to_rgba8888(c2, 255u);
                    pal[3] = 0u; /* Transparent */
                } else if (mode == 1) {
                    pal[2] = blend_rgb555(c0, c1, 1, 1, 2);
                    pal[3] = 0u; /* Transparent */
                } else if (mode == 2) {
                    pal[2] = ds2d_rgb555_to_rgba8888(c2, 255u);
                    pal[3] = ds2d_rgb555_to_rgba8888(c3, 255u);
                } else {
                    pal[2] = blend_rgb555(c0, c1, 5, 3, 8);
                    pal[3] = blend_rgb555(c0, c1, 3, 5, 8);
                }

                for (int py = 0; py < 4; ++py) {
                    for (int px = 0; px < 4; ++px) {
                        uint32_t ci = (bits >> ((py * 4 + px) * 2)) & 3u;
                        out_rgba[(by * 4 + py) * w + (bx * 4 + px)] = pal[ci];
                    }
                }
            }
        }
        return true;
    }
    case 6: /* A5I3 */
        for (int i = 0; i < count; ++i) {
            if (tex_off + (uint32_t)i >= tex_max) break;
            uint8_t b = tex_base[tex_off + (uint32_t)i];
            uint8_t a5 = (b >> 3) & 0x1Fu;
            uint8_t a8 = (uint8_t)((a5 << 3) | (a5 >> 2));
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_tex_pltt(pltt_base, pltt_max, pltt_off, b & 7u), a8);
        }
        return true;
    case 7: /* DIRECT16 */
        for (int i = 0; i < count; ++i) {
            uint32_t bo = tex_off + (uint32_t)i * 2u;
            if (bo + 2u > tex_max) break;
            uint16_t px = rd_u16(tex_base + bo);
            out_rgba[i] = ds2d_rgb555_to_rgba8888(px, (px & 0x8000u) ? 255u : 0u);
        }
        return true;
    default:
        return false;
    }
}

static void parse_tex0_block(const uint8_t *tex0, size_t tex0_size, NsbmdModel *out) {
    if (!tex0 || tex0_size < 64u) return;
    uint16_t tex_dict_off   = rd_u16(tex0 + 14u);
    uint32_t tex_data_off   = rd_u32(tex0 + 20u);
    uint32_t tex4x4_off     = rd_u32(tex0 + 36u);
    uint32_t pltt_idx_off   = rd_u32(tex0 + 40u);
    uint16_t pltt_dict_off  = rd_u16(tex0 + 52u);
    uint32_t pltt_data_off  = rd_u32(tex0 + 56u);

    if (tex_dict_off >= tex0_size || tex_data_off >= tex0_size ||
        pltt_dict_off >= tex0_size || pltt_data_off >= tex0_size) {
        return;
    }

    NitroDict tex_dict, pltt_dict;
    if (!parse_nitro_dict(tex0 + tex_dict_off, tex0_size - tex_dict_off, &tex_dict) || tex_dict.count == 0) {
        return;
    }
    bool have_pltt_dict = parse_nitro_dict(tex0 + pltt_dict_off, tex0_size - pltt_dict_off, &pltt_dict);

    out->textures = (NsbmdTexture *)calloc(tex_dict.count, sizeof(NsbmdTexture));
    if (!out->textures) return;
    out->texture_count = tex_dict.count;

    const uint8_t *tex_base = tex0 + tex_data_off;
    size_t tex_max = tex0_size - tex_data_off;
    const uint8_t *tex4x4_base = (tex4x4_off < tex0_size) ? (tex0 + tex4x4_off) : NULL;
    size_t tex4x4_max = (tex4x4_off < tex0_size) ? (tex0_size - tex4x4_off) : 0u;
    const uint8_t *pltt_idx_base = (pltt_idx_off < tex0_size) ? (tex0 + pltt_idx_off) : NULL;
    size_t pltt_idx_max = (pltt_idx_off < tex0_size) ? (tex0_size - pltt_idx_off) : 0u;
    const uint8_t *pltt_base = tex0 + pltt_data_off;
    size_t pltt_max = tex0_size - pltt_data_off;

    for (uint8_t i = 0; i < tex_dict.count; ++i) {
        NsbmdTexture *nt = &out->textures[i];
        memcpy(nt->name, tex_dict.name_entries + (size_t)i * 16u, 16);
        nt->name[16] = '\0';

        uint32_t param = rd_u32(tex_dict.data_entries + (size_t)i * tex_dict.entry_size);
        uint32_t t_off = (param & 0xFFFFu) * 8u;
        int w = 8 << ((param >> 20) & 7u);
        int h = 8 << ((param >> 23) & 7u);
        int fmt = (int)((param >> 26) & 7u);
        bool pltt0_trans = ((param >> 29) & 1u) != 0;

        if (w <= 0 || h <= 0 || w > 1024 || h > 1024) continue;

        uint32_t p_off = 0;
        if (have_pltt_dict && pltt_dict.count > 0) {
            int matched_pi = -1;
            /* First try exact palette name match or <tex_name>_pl prefix match */
            for (uint8_t pi = 0; pi < pltt_dict.count; ++pi) {
                char pname[17];
                memcpy(pname, pltt_dict.name_entries + (size_t)pi * 16u, 16);
                pname[16] = '\0';
                if (strncmp(pname, nt->name, 16) == 0) {
                    matched_pi = (int)pi;
                    break;
                }
                size_t tlen = strlen(nt->name);
                if (tlen > 0 && strncmp(pname, nt->name, tlen) == 0) {
                    matched_pi = (int)pi;
                }
            }
            if (matched_pi < 0) matched_pi = (i < pltt_dict.count) ? (int)i : 0;
            p_off = (uint32_t)rd_u16(pltt_dict.data_entries + (size_t)matched_pi * pltt_dict.entry_size) * 8u;
        }

        nt->rgba = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        if (!nt->rgba) continue;
        nt->width = w;
        nt->height = h;
        decode_tex0_image(tex_base, tex_max, tex4x4_base, tex4x4_max,
                          pltt_idx_base, pltt_idx_max, pltt_base, pltt_max,
                          t_off, p_off, fmt, w, h, pltt0_trans, nt->rgba);
    }
}

/* Advance past a Nitro MDL0 SBC bytecode instruction, recording MAT->SHP bindings. */
static void bind_materials_via_sbc(const uint8_t *mbase, size_t mrem,
                                   uint32_t sbc_off, uint32_t mat_off,
                                   NsbmdModel *out) {
    if (!mbase || !out || out->texture_count == 0 || out->submesh_count == 0) return;

    int mat_to_tex[256];
    int shp_to_mat[256];
    for (int i = 0; i < 256; ++i) {
        mat_to_tex[i] = -1;
        shp_to_mat[i] = -1;
    }

    /* Step 1: Parse TexToMat dictionary at mbase + mat_off + ofs_t2m */
    if (mat_off + 4u <= mrem) {
        uint16_t ofs_t2m = rd_u16(mbase + mat_off);
        if (mat_off + ofs_t2m + 12u <= mrem) {
            NitroDict t2m;
            if (parse_nitro_dict(mbase + mat_off + ofs_t2m, mrem - (mat_off + ofs_t2m), &t2m)) {
                for (uint8_t i = 0; i < t2m.count; ++i) {
                    char tname[17];
                    memcpy(tname, t2m.name_entries + (size_t)i * 16u, 16);
                    tname[16] = '\0';

                    /* Find matching TEX0 texture by exact name */
                    int tex_idx = -1;
                    for (uint32_t ti = 0; ti < out->texture_count; ++ti) {
                        if (strncmp(out->textures[ti].name, tname, 16) == 0) {
                            tex_idx = (int)ti;
                            break;
                        }
                    }
                    if (tex_idx < 0) continue;

                    const uint8_t *ent = t2m.data_entries + (size_t)i * t2m.entry_size;
                    uint16_t mlist_off = rd_u16(ent);
                    uint8_t nmats = ent[2];
                    if (mat_off + mlist_off + nmats <= mrem) {
                        for (uint8_t k = 0; k < nmats; ++k) {
                            uint8_t mid = mbase[mat_off + mlist_off + k];
                            mat_to_tex[mid] = tex_idx;
                        }
                    }
                }
            }
        }
    }

    /* Step 2: Walk SBC bytecode (0x04 = MAT, 0x05 = SHP, 0x01 = RET) */
    if (sbc_off < mrem) {
        size_t pos = sbc_off;
        int cur_mat = -1;
        while (pos < mrem) {
            uint8_t cmd = mbase[pos++];
            uint8_t op = cmd & 0x1Fu;
            uint8_t opt = (cmd >> 5) & 7u;
            if (op == 0x01u) break; /* RET */
            switch (op) {
            case 0x00u: break; /* NOP */
            case 0x02u: pos += 2u; break; /* NODE */
            case 0x03u: pos += 1u; break; /* MTX */
            case 0x04u: /* MAT */
                if (pos < mrem) cur_mat = (int)mbase[pos++];
                break;
            case 0x05u: /* SHP */
                if (pos < mrem) {
                    uint8_t sid = mbase[pos++];
                    if (cur_mat >= 0) shp_to_mat[sid] = cur_mat;
                }
                break;
            case 0x06u: /* NODEDESC */
                pos += 3u;
                if (opt & 1u) pos += 1u;
                if (opt & 2u) pos += 1u;
                break;
            case 0x07u: /* BB */
            case 0x08u: /* BBY */
                pos += 1u;
                if (opt & 1u) pos += 1u;
                if (opt & 2u) pos += 1u;
                break;
            case 0x09u: /* NODEMIX */
                if (pos + 2u <= mrem) {
                    uint8_t num_w = mbase[pos + 1u];
                    pos += 2u + (size_t)num_w * 3u;
                } else {
                    pos = mrem;
                }
                break;
            case 0x0Bu: break; /* POS_SCALE */
            case 0x0Cu: pos += 2u; break; /* ENVMAP */
            case 0x0Du: pos += 2u; break; /* PRJMAP */
            default:
                pos = mrem;
                break;
            }
        }
    }

    /* Step 3: Apply resolved texture_index to each submesh */
    for (uint32_t si = 0; si < out->submesh_count && si < 256u; ++si) {
        int mid = (shp_to_mat[si] >= 0) ? shp_to_mat[si] : (int)si;
        if (mid >= 0 && mid < 256 && mat_to_tex[mid] >= 0) {
            out->submeshes[si].texture_index = mat_to_tex[mid];
        }
    }
}

bool nsbmd_load_from_memory(const uint8_t *buf, size_t size, NsbmdModel *out) {
    if (!buf || !out || size < 24u) return false;
    if (memcmp(buf, "BMD0", 4) != 0) return false;
    memset(out, 0, sizeof(*out));

    uint16_t num_blocks = rd_u16(buf + 14);
    if (16u + (size_t)num_blocks * 4u > size) return false;

    const uint8_t *mdl0 = NULL;
    size_t mdl0_size = 0;
    const uint8_t *tex0 = NULL;
    size_t tex0_size = 0;
    for (uint16_t i = 0; i < num_blocks; ++i) {
        uint32_t off = rd_u32(buf + 16u + (size_t)i * 4u);
        if ((size_t)off > size || size - (size_t)off < 8u) return false;
        uint32_t bsz = rd_u32(buf + off + 4u);
        if ((size_t)bsz > size - (size_t)off) return false;
        if (memcmp(buf + off, "MDL0", 4) == 0) {
            mdl0 = buf + off;
            mdl0_size = bsz;
        } else if (memcmp(buf + off, "TEX0", 4) == 0) {
            tex0 = buf + off;
            tex0_size = bsz;
        }
    }
    if (!mdl0 || mdl0_size < 20u) return false;

    if (tex0) {
        parse_tex0_block(tex0, tex0_size, out);
    }

    /* Parse model dictionary at mdl0 + 8 */
    NitroDict model_dict;
    if (!parse_nitro_dict(mdl0 + 8u, mdl0_size - 8u, &model_dict) || model_dict.count == 0 || model_dict.entry_size < 4u) {
        nsbmd_free(out);
        return false;
    }
    memcpy(out->name, model_dict.name_entries, 16);
    out->name[16] = '\0';

    uint32_t model_off = rd_u32(model_dict.data_entries);
    if ((size_t)model_off > mdl0_size || mdl0_size - (size_t)model_off < 64u) {
        nsbmd_free(out);
        return false;
    }
    const uint8_t *mbase = mdl0 + model_off;
    size_t mrem = mdl0_size - model_off;

    uint32_t shp_off = rd_u32(mbase + 12u);
    int32_t pos_scale_fx = rd_s32(mbase + 0x1Cu); /* NNSG3dResMdlInfo.posScale */
    float pos_scale = (pos_scale_fx > 0) ? ((float)pos_scale_fx / 4096.0f) : 1.0f;
    out->pos_scale = pos_scale;

    if ((size_t)shp_off > mrem || mrem - (size_t)shp_off < 16u) {
        nsbmd_free(out);
        return false;
    }
    const uint8_t *shp_set = mbase + shp_off;
    size_t shp_rem = mrem - shp_off;

    NitroDict shp_dict;
    if (!parse_nitro_dict(shp_set, shp_rem, &shp_dict) || shp_dict.count == 0 || shp_dict.entry_size < 4u) {
        nsbmd_free(out);
        return false;
    }

    out->submeshes = (NsbmdSubmesh *)calloc(shp_dict.count, sizeof(NsbmdSubmesh));
    if (!out->submeshes) {
        nsbmd_free(out);
        return false;
    }
    out->submesh_count = shp_dict.count;

    uint32_t sbc_off = rd_u32(mbase + 4u);
    uint32_t mat_off = rd_u32(mbase + 8u);
    NsbMat4 bone_stack[32];
    int shp_init_mtx[256];
    evaluate_bone_matrices(mbase, mrem, sbc_off, bone_stack, shp_init_mtx, out);

    for (uint8_t si = 0; si < shp_dict.count; ++si) {
        uint32_t entry_off = rd_u32(shp_dict.data_entries + (size_t)si * shp_dict.entry_size);
        NsbmdSubmesh *sm = &out->submeshes[si];
        memcpy(sm->name, shp_dict.name_entries + (size_t)si * 16u, 16);
        sm->name[16] = '\0';
        sm->texture_index = (out->texture_count > 0) ? (int)(si % out->texture_count) : -1;
        sm->first_vertex = out->vertex_count;

        if ((size_t)entry_off > shp_rem || shp_rem - (size_t)entry_off < 20u) continue;
        const uint8_t *shpd = shp_set + entry_off;
        uint32_t ofs_dl = rd_u32(shpd + 8u);
        uint32_t size_dl = rd_u32(shpd + 12u);
        size_t rem_from_entry = shp_rem - (size_t)entry_off;
        if ((size_t)ofs_dl > rem_from_entry || (size_t)size_dl > rem_from_entry - (size_t)ofs_dl) continue;

        parse_gx_display_list(out, shpd + ofs_dl, size_dl, pos_scale, bone_stack, shp_init_mtx[si]);
        sm->vertex_count = out->vertex_count - sm->first_vertex;
    }

    bind_materials_via_sbc(mbase, mrem, sbc_off, mat_off, out);

    if (out->vertex_count == 0u) {
        nsbmd_free(out);
        return false;
    }
    return true;
}

void nsbmd_free(NsbmdModel *model) {
    if (!model) return;
    free(model->vertices);
    free(model->submeshes);
    free(model->sbc_bytes);
    if (model->textures) {
        for (uint32_t i = 0; i < model->texture_count; ++i) {
            if (model->textures[i].gl_tex_id != 0u) {
                GLuint tid = (GLuint)model->textures[i].gl_tex_id;
                glDeleteTextures(1, &tid);
            }
            free(model->textures[i].rgba);
        }
        free(model->textures);
    }
    memset(model, 0, sizeof(*model));
}

void nsbmd_compute_skin_matrices(const NsbmdModel *model, const NsbcaAnim *anim,
                                 float frame_f, float out_skin[32][16]) {
    if (!out_skin) return;
    for (int b = 0; b < 32; ++b) {
        NsbMat4 id;
        nsb_mat4_identity(&id);
        memcpy(out_skin[b], id.m, sizeof(float) * 16u);
    }
    if (!model || !anim || model->node_count == 0u || !model->sbc_bytes || model->sbc_size == 0u) {
        return;
    }

    NsbMat4 anim_local[64];
    int ncnt = (model->node_count < 64u) ? (int)model->node_count : 64;
    for (int i = 0; i < ncnt; ++i) {
        nsbca_sample_node_matrix(anim, i, frame_f, model->node_rest_local[i], anim_local[i].m);
    }

    NsbMat4 anim_world[32];
    evaluate_sbc_with_locals(model->sbc_bytes, model->sbc_size, anim_local, ncnt, anim_world, NULL);

    for (int b = 0; b < 32; ++b) {
        NsbMat4 inv_b, skin_b;
        memcpy(inv_b.m, model->inv_bind_pose[b], sizeof(float) * 16u);
        nsb_mat4_mul(&skin_b, &anim_world[b], &inv_b);
        memcpy(out_skin[b], skin_b.m, sizeof(float) * 16u);
    }
}

static void gl_perspective(float fovy_deg, float aspect, float znear, float zfar) {
    float f = 1.0f / tanf(fovy_deg * 0.5f * 3.14159265f / 180.0f);
    float m[16] = {0};
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zfar + znear) / (znear - zfar);
    m[11] = -1.0f;
    m[14] = (2.0f * zfar * znear) / (znear - zfar);
    glMultMatrixf(m);
}

static void gl_look_at(const float eye[3], const float target[3], const float up[3]) {
    float fx = target[0] - eye[0];
    float fy = target[1] - eye[1];
    float fz = target[2] - eye[2];
    float fl = sqrtf(fx * fx + fy * fy + fz * fz);
    if (fl > 1e-6f) { fx /= fl; fy /= fl; fz /= fl; }

    float sx = fy * up[2] - fz * up[1];
    float sy = fz * up[0] - fx * up[2];
    float sz = fx * up[1] - fy * up[0];
    float sl = sqrtf(sx * sx + sy * sy + sz * sz);
    if (sl > 1e-6f) { sx /= sl; sy /= sl; sz /= sl; }

    float ux = sy * fz - sz * fy;
    float uy = sz * fx - sx * fz;
    float uz = sx * fy - sy * fx;

    float m[16] = {
        sx,  ux, -fx, 0.0f,
        sy,  uy, -fy, 0.0f,
        sz,  uz, -fz, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    glMultMatrixf(m);
    glTranslatef(-eye[0], -eye[1], -eye[2]);
}

static void nsbmd_draw_mesh_pass(NsbmdModel *model, const struct NsbcaAnim *anim, float frame_f,
                                 float anim_time, bool highlight_pet) {
    bool use_skin = (anim != NULL && model->node_count > 0u && model->sbc_bytes != NULL);
    NsbMat4 skin[32];
    if (use_skin) {
        float skin_raw[32][16];
        nsbmd_compute_skin_matrices(model, anim, frame_f, skin_raw);
        for (int b = 0; b < 32; ++b) memcpy(skin[b].m, skin_raw[b], sizeof(float) * 16u);
    }

    float cz = 0.5f * (model->bbox_min[2] + model->bbox_max[2]);
    float dx = model->bbox_max[0] - model->bbox_min[0];
    float dy = model->bbox_max[1] - model->bbox_min[1];
    float dz = model->bbox_max[2] - model->bbox_min[2];
    float radius = sqrtf(dx * dx + dy * dy + dz * dz) * 0.5f;
    if (radius < 1e-4f) radius = 1.0f;

    /* Simple warm directional lighting computed per vertex against normals.
     * Render opaque submeshes first (pass 0) and eye/decal submeshes second (pass 1)
     * with polygon offset so coplanar puppy eyes always show crisply over fur. */
    const float lx = 0.45f, ly = 0.80f, lz = 0.39f;
    bool is_dog_rig = (model->node_count >= 28u);

    for (int pass = 0; pass < 2; ++pass) {
    for (uint32_t si = 0; si < model->submesh_count; ++si) {
        const NsbmdSubmesh *sm = &model->submeshes[si];
        if (sm->vertex_count < 3u) continue;

        NsbmdTexture *tex = NULL;
        bool is_eye = false;
        if (sm->texture_index >= 0 && (uint32_t)sm->texture_index < model->texture_count) {
            tex = &model->textures[sm->texture_index];
            if (strncmp(tex->name, "eye", 3) == 0) {
                is_eye = true;
                /* Prefer open shiny eye (eye.1) over blink frame (eye.0), with natural periodic blink */
                bool blinking = (anim_time > 0.0f && fmodf(anim_time, 4.2f) > 4.05f);
                if (!blinking && (uint32_t)(sm->texture_index + 1) < model->texture_count &&
                    strncmp(model->textures[sm->texture_index + 1].name, "eye.1", 5) == 0) {
                    tex = &model->textures[sm->texture_index + 1];
                }
            }
        }
        if ((pass == 0 && is_eye) || (pass == 1 && !is_eye)) continue;

        if (is_eye) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-2.0f, -2.0f);
        }

        if (tex) {
            if (tex->rgba && tex->width > 0 && tex->height > 0) {
                if (tex->gl_tex_id == 0u || tex->tex_upload_gen != g_nsbmd_tex_gen) {
                    nsbmd_upload_gl_texture(tex);
                } else {
                    glBindTexture(GL_TEXTURE_2D, (GLuint)tex->gl_tex_id);
                }
                glEnable(GL_TEXTURE_2D);
            } else {
                tex = NULL;
                glDisable(GL_TEXTURE_2D);
            }
        } else {
            glDisable(GL_TEXTURE_2D);
        }

        float inv_w = tex ? (1.0f / (float)tex->width) : 1.0f;
        float inv_h = tex ? (1.0f / (float)tex->height) : 1.0f;

        float wag_amp = (anim_time > 0.0f && is_dog_rig) ? (highlight_pet ? 0.05f : 0.02f) * radius : 0.0f;
        float wag_spd = highlight_pet ? 14.0f : 7.0f;
        float wag_val = sinf(anim_time * wag_spd) * wag_amp;
        float breath_val = (anim_time > 0.0f && is_dog_rig) ? (sinf(anim_time * 3.0f) * 0.010f * radius) : 0.0f;

        glBegin(GL_TRIANGLES);
        for (uint32_t i = sm->first_vertex; i < sm->first_vertex + sm->vertex_count; ++i) {
            const NsbmdVertex *v = &model->vertices[i];
            float vx = v->x, vy = v->y, vz = v->z;
            float nx = v->nx, ny = v->ny, nz = v->nz;

            if (use_skin) {
                uint8_t bi = v->bone_idx & 31u;
                float sp[3], sn[3];
                nsb_mat4_mul_pos(&skin[bi], vx, vy, vz, sp);
                nsb_mat4_mul_dir(&skin[bi], nx, ny, nz, sn);
                vx = sp[0]; vy = sp[1]; vz = sp[2];
                nx = sn[0]; ny = sn[1]; nz = sn[2];
            } else if (is_dog_rig && (v->bone_idx >= 13 && v->bone_idx <= 16)) {
                /* Relax T-pose horizontal ears into a natural floppy resting droop */
                float dz_ear = vz - cz;
                float droop = fabsf(dz_ear) * 0.85f;
                vy -= droop;
                vz = cz + dz_ear * 0.58f;
            }

            if (anim_time > 0.0f && is_dog_rig) {
                vy += breath_val * (v->bone_idx > 0 ? 1.0f : 0.3f);
                if (v->bone_idx >= 27) {
                    vz += wag_val;
                }
            }

            float ndotl = nx * lx + ny * ly + nz * lz;
            if (ndotl < 0.0f) ndotl = 0.0f;
            float shade = 0.50f + 0.50f * ndotl;
            float base_r = tex ? 1.0f : v->r;
            float base_g = tex ? 1.0f : v->g;
            float base_b = tex ? 1.0f : v->b;
            float r = base_r * shade + (highlight_pet ? 0.15f : 0.0f);
            float g = base_g * shade + (highlight_pet ? 0.10f : 0.0f);
            float b = base_b * shade;
            if (r > 1.0f) r = 1.0f;
            if (g > 1.0f) g = 1.0f;
            if (b > 1.0f) b = 1.0f;
            glColor3f(r, g, b);
            if (tex) glTexCoord2f(v->u * inv_w, v->v * inv_h);
            glVertex3f(vx, vy, vz);
        }
        glEnd();

        if (is_eye) {
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
    }
    }
    glDisable(GL_TEXTURE_2D);
}

void nsbmd_begin_world_pass(const NsbmdCamera *cam, float clear_r, float clear_g, float clear_b) {
    if (!cam || cam->vp_w <= 0 || cam->vp_h <= 0) return;

    glViewport(cam->vp_x, cam->vp_y, cam->vp_w, cam->vp_h);
    if (g_nsbmd_msaa_enabled) {
        glEnable(GL_MULTISAMPLE);
    } else {
        glDisable(GL_MULTISAMPLE);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.08f);

    glEnable(GL_SCISSOR_TEST);
    glScissor(cam->vp_x, cam->vp_y, cam->vp_w, cam->vp_h);
    glClearColor(clear_r, clear_g, clear_b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    float fovy = (cam->fovy_deg > 1.0f) ? cam->fovy_deg : 45.0f;
    float asp = (cam->aspect > 0.1f) ? cam->aspect : (16.0f / 9.0f);
    float zn = (cam->znear > 1e-4f) ? cam->znear : 0.2f;
    float zf = (cam->zfar > zn + 1.0f) ? cam->zfar : 500.0f;
    gl_perspective(fovy, asp, zn, zf);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    gl_look_at(cam->eye, cam->target, cam->up);
}

void nsbmd_end_world_pass(void) {
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void nsbmd_draw_gl_world(NsbmdModel *model, const struct NsbcaAnim *anim, float frame_f,
                         float pos_x, float pos_y, float pos_z,
                         float yaw_deg, float pitch_deg, float roll_deg, float scale,
                         float anim_time, bool highlight_pet) {
    if (!model || !model->vertices || model->vertex_count < 3u) return;

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(pos_x, pos_y, pos_z);
    if (yaw_deg != 0.0f)   glRotatef(yaw_deg,   0.0f, 1.0f, 0.0f);
    if (pitch_deg != 0.0f) glRotatef(pitch_deg, 1.0f, 0.0f, 0.0f);
    if (roll_deg != 0.0f)  glRotatef(roll_deg,  0.0f, 0.0f, 1.0f);
    if (scale != 1.0f)     glScalef(scale, scale, scale);
    nsbmd_draw_mesh_pass(model, anim, frame_f, anim_time, highlight_pet);
    glPopMatrix();
}

void nsbmd_draw_gl(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                   float aspect, float yaw_deg, float pitch_deg, float zoom,
                   float offset_y, bool highlight_pet, bool clear_depth) {
    nsbmd_draw_gl_animated(model, vp_x, vp_y, vp_w, vp_h, aspect, yaw_deg, pitch_deg,
                           zoom, offset_y, 0.0f, highlight_pet, clear_depth);
}

void nsbmd_draw_gl_animated(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                            float aspect, float yaw_deg, float pitch_deg, float zoom,
                            float offset_y, float anim_time, bool highlight_pet, bool clear_depth) {
    nsbmd_draw_gl_with_anim(model, NULL, 0.0f, vp_x, vp_y, vp_w, vp_h,
                            aspect, yaw_deg, pitch_deg, zoom, offset_y,
                            anim_time, highlight_pet, clear_depth);
}

void nsbmd_draw_gl_with_anim(NsbmdModel *model, const struct NsbcaAnim *anim, float frame_f,
                             int vp_x, int vp_y, int vp_w, int vp_h,
                             float aspect, float yaw_deg, float pitch_deg, float zoom,
                             float offset_y, float anim_time, bool highlight_pet, bool clear_depth) {
    if (!model || !model->vertices || model->vertex_count < 3u || vp_w <= 0 || vp_h <= 0) return;

    glViewport(vp_x, vp_y, vp_w, vp_h);
    if (g_nsbmd_msaa_enabled) {
        glEnable(GL_MULTISAMPLE);
    } else {
        glDisable(GL_MULTISAMPLE);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.08f);
    if (clear_depth) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(vp_x, vp_y, vp_w, vp_h);
        glClearColor(0.93f, 0.90f, 0.83f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    }

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gl_perspective(45.0f, aspect > 0.1f ? aspect : (16.0f / 9.0f), 0.05f, 200.0f);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    /* Center & normalize model using its bounding box */
    float cx = 0.5f * (model->bbox_min[0] + model->bbox_max[0]);
    float cy = 0.5f * (model->bbox_min[1] + model->bbox_max[1]);
    float cz = 0.5f * (model->bbox_min[2] + model->bbox_max[2]);
    float dx = model->bbox_max[0] - model->bbox_min[0];
    float dy = model->bbox_max[1] - model->bbox_min[1];
    float dz = model->bbox_max[2] - model->bbox_min[2];
    float radius = sqrtf(dx * dx + dy * dy + dz * dz) * 0.5f;
    if (radius < 1e-4f) radius = 1.0f;
    float norm_scale = 1.0f / radius;

    glTranslatef(0.0f, offset_y, -zoom);
    glRotatef(pitch_deg, 1.0f, 0.0f, 0.0f);
    glRotatef(yaw_deg, 0.0f, 1.0f, 0.0f);
    glScalef(norm_scale, norm_scale, norm_scale);
    glTranslatef(-cx, -cy, -cz);

    nsbmd_draw_mesh_pass(model, anim, frame_f, anim_time, highlight_pet);

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}
