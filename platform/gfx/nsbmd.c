#include "nsbmd.h"
#include "ds_2d.h"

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

static void parse_gx_display_list(NsbmdModel *model, const uint8_t *dl, size_t dl_size, float pos_scale) {
    float cur_x = 0.0f, cur_y = 0.0f, cur_z = 0.0f;
    float cur_nx = 0.0f, cur_ny = 1.0f, cur_nz = 0.0f;
    float cur_u = 0.0f, cur_v = 0.0f;
    float cur_r = 0.85f, cur_g = 0.72f, cur_b = 0.58f; /* Warm default tint if no vertex colors */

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
                v.x = cur_x * pos_scale;
                v.y = cur_y * pos_scale;
                v.z = cur_z * pos_scale;
                v.nx = cur_nx; v.ny = cur_ny; v.nz = cur_nz;
                v.u = cur_u; v.v = cur_v;
                v.r = cur_r; v.g = cur_g; v.b = cur_b;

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

bool nsbmd_load_from_memory(const uint8_t *buf, size_t size, NsbmdModel *out) {
    if (!buf || !out || size < 24u) return false;
    if (memcmp(buf, "BMD0", 4) != 0) return false;
    memset(out, 0, sizeof(*out));

    uint16_t num_blocks = rd_u16(buf + 14);
    if (16u + (size_t)num_blocks * 4u > size) return false;

    const uint8_t *mdl0 = NULL;
    size_t mdl0_size = 0;
    for (uint16_t i = 0; i < num_blocks; ++i) {
        uint32_t off = rd_u32(buf + 16u + (size_t)i * 4u);
        if (off + 8u > size) return false;
        uint32_t bsz = rd_u32(buf + off + 4u);
        if (off + bsz > size) return false;
        if (memcmp(buf + off, "MDL0", 4) == 0) {
            mdl0 = buf + off;
            mdl0_size = bsz;
        }
    }
    if (!mdl0 || mdl0_size < 20u) return false;

    /* Parse model dictionary at mdl0 + 8 */
    NitroDict model_dict;
    if (!parse_nitro_dict(mdl0 + 8u, mdl0_size - 8u, &model_dict) || model_dict.count == 0) {
        return false;
    }
    memcpy(out->name, model_dict.name_entries, 16);
    out->name[16] = '\0';

    uint32_t model_off = rd_u32(model_dict.data_entries);
    if (model_off + 64u > mdl0_size) return false;
    const uint8_t *mbase = mdl0 + model_off;
    size_t mrem = mdl0_size - model_off;

    uint32_t shp_off = rd_u32(mbase + 12u);
    int32_t pos_scale_fx = rd_s32(mbase + 0x24u);
    float pos_scale = (pos_scale_fx != 0) ? ((float)pos_scale_fx / 4096.0f) : 1.0f;
    out->pos_scale = pos_scale;

    if (shp_off + 16u > mrem) return false;
    const uint8_t *shp_set = mbase + shp_off;
    size_t shp_rem = mrem - shp_off;

    NitroDict shp_dict;
    if (!parse_nitro_dict(shp_set, shp_rem, &shp_dict) || shp_dict.count == 0) {
        return false;
    }

    out->submeshes = (NsbmdSubmesh *)calloc(shp_dict.count, sizeof(NsbmdSubmesh));
    if (!out->submeshes) return false;
    out->submesh_count = shp_dict.count;

    for (uint8_t si = 0; si < shp_dict.count; ++si) {
        uint32_t entry_off = rd_u32(shp_dict.data_entries + (size_t)si * shp_dict.entry_size);
        NsbmdSubmesh *sm = &out->submeshes[si];
        memcpy(sm->name, shp_dict.name_entries + (size_t)si * 16u, 16);
        sm->name[16] = '\0';
        sm->texture_index = -1;
        sm->first_vertex = out->vertex_count;

        if (entry_off + 20u > shp_rem) continue;
        const uint8_t *shpd = shp_set + entry_off;
        uint32_t ofs_dl = rd_u32(shpd + 8u);
        uint32_t size_dl = rd_u32(shpd + 12u);
        if (entry_off + ofs_dl + size_dl > shp_rem) continue;

        parse_gx_display_list(out, shpd + ofs_dl, size_dl, pos_scale);
        sm->vertex_count = out->vertex_count - sm->first_vertex;
    }

    return out->vertex_count > 0u;
}

void nsbmd_free(NsbmdModel *model) {
    if (!model) return;
    free(model->vertices);
    free(model->submeshes);
    if (model->textures) {
        for (uint32_t i = 0; i < model->texture_count; ++i) {
            free(model->textures[i].rgba);
        }
        free(model->textures);
    }
    memset(model, 0, sizeof(*model));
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

void nsbmd_draw_gl(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                   float aspect, float yaw_deg, float pitch_deg, float zoom,
                   float offset_y, bool highlight_pet, bool clear_depth) {
    if (!model || !model->vertices || model->vertex_count < 3u || vp_w <= 0 || vp_h <= 0) return;

    glViewport(vp_x, vp_y, vp_w, vp_h);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    if (clear_depth) {
        glClear(GL_DEPTH_BUFFER_BIT);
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

    /* Simple warm directional lighting computed per vertex against normals */
    const float lx = 0.45f, ly = 0.80f, lz = 0.39f;

    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES);
    for (uint32_t i = 0; i < model->vertex_count; ++i) {
        const NsbmdVertex *v = &model->vertices[i];
        float ndotl = v->nx * lx + v->ny * ly + v->nz * lz;
        if (ndotl < 0.0f) ndotl = 0.0f;
        float shade = 0.42f + 0.58f * ndotl;
        float r = v->r * shade + (highlight_pet ? 0.15f : 0.0f);
        float g = v->g * shade + (highlight_pet ? 0.10f : 0.0f);
        float b = v->b * shade;
        if (r > 1.0f) r = 1.0f;
        if (g > 1.0f) g = 1.0f;
        if (b > 1.0f) b = 1.0f;
        glColor3f(r, g, b);
        glVertex3f(v->x, v->y, v->z);
    }
    glEnd();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glDisable(GL_DEPTH_TEST);
}
