#include "ds_3d.h"
#include "ds_2d.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Ds3dContext g_ds3d_ctx;
static bool g_ds3d_initialized = false;

static void mat4_identity(Ds3dMat4 *m) {
    memset(m->m, 0, sizeof(m->m));
    m->m[0] = m->m[5] = m->m[10] = m->m[15] = 1.0f;
}

static void mat4_mul(Ds3dMat4 *out, const Ds3dMat4 *a, const Ds3dMat4 *b) {
    Ds3dMat4 r;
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

static void mat4_mul_vec4(const Ds3dMat4 *m, float x, float y, float z, float w, float out[4]) {
    out[0] = m->m[0] * x + m->m[4] * y + m->m[8] * z + m->m[12] * w;
    out[1] = m->m[1] * x + m->m[5] * y + m->m[9] * z + m->m[13] * w;
    out[2] = m->m[2] * x + m->m[6] * y + m->m[10] * z + m->m[14] * w;
    out[3] = m->m[3] * x + m->m[7] * y + m->m[11] * z + m->m[15] * w;
}

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

bool ds3d_resize_framebuffer(Ds3dContext *ctx, int width, int height) {
    if (!ctx || width <= 0 || height <= 0) return false;
    if (ctx->fb_width == width && ctx->fb_height == height && ctx->color_buf && ctx->depth_buf) {
        return true;
    }
    Ds2dEngine *eng0 = ds2d_get_engine(0);
    if (eng0 && eng0->bg0_3d_rgba == ctx->color_buf) {
        eng0->bg0_3d_rgba = NULL;
    }
    free(ctx->color_buf);
    free(ctx->depth_buf);
    size_t count = (size_t)width * (size_t)height;
    ctx->color_buf = (uint32_t *)calloc(count, sizeof(uint32_t));
    ctx->depth_buf = (float *)malloc(count * sizeof(float));
    if (!ctx->color_buf || !ctx->depth_buf) {
        free(ctx->color_buf);
        free(ctx->depth_buf);
        ctx->color_buf = NULL;
        ctx->depth_buf = NULL;
        ctx->fb_width = 0;
        ctx->fb_height = 0;
        return false;
    }
    ctx->fb_width = width;
    ctx->fb_height = height;
    return true;
}

void ds3d_init(Ds3dContext *ctx) {
    if (!ctx) return;
    uint32_t *old_c = ctx->color_buf;
    float *old_d = ctx->depth_buf;
    int old_w = ctx->fb_width;
    int old_h = ctx->fb_height;

    memset(ctx, 0, sizeof(*ctx));
    ctx->color_buf = old_c;
    ctx->depth_buf = old_d;
    ctx->fb_width = old_w;
    ctx->fb_height = old_h;

    mat4_identity(&ctx->proj_mtx);
    mat4_identity(&ctx->pos_mtx);
    mat4_identity(&ctx->vec_mtx);
    mat4_identity(&ctx->tex_mtx);
    mat4_identity(&ctx->mvp_mtx);
    ctx->mvp_dirty = true;
    ctx->cur_r = ctx->cur_g = ctx->cur_b = 1.0f;
    ctx->poly_alpha = 1.0f;
    ctx->cull_mode = GX_CULL_BACK;
    ctx->clear_rgba = 0x00000000u;
    ctx->clear_depth = 1.0f;
    ctx->vp_x1 = 0;
    ctx->vp_y1 = 0;
    ctx->vp_x2 = 255;
    ctx->vp_y2 = 191;

    if (!ctx->color_buf) {
        ds3d_resize_framebuffer(ctx, DS_SCREEN_WIDTH, DS_SCREEN_HEIGHT);
    }
}

void ds3d_shutdown(Ds3dContext *ctx) {
    if (!ctx) return;
    Ds2dEngine *eng0 = ds2d_get_engine(0);
    if (eng0 && eng0->bg0_3d_rgba == ctx->color_buf) {
        eng0->bg0_3d_rgba = NULL;
    }
    free(ctx->color_buf);
    free(ctx->depth_buf);
    ctx->color_buf = NULL;
    ctx->depth_buf = NULL;
    ctx->fb_width = 0;
    ctx->fb_height = 0;
}

Ds3dContext *ds3d_get_context(void) {
    if (!g_ds3d_initialized) {
        ds3d_init(&g_ds3d_ctx);
        g_ds3d_initialized = true;
    }
    return &g_ds3d_ctx;
}

void ds3d_set_widescreen_aspect(Ds3dContext *ctx, float aspect) {
    if (!ctx) return;
    ctx->aspect_override = aspect;
}

void ds3d_load_tex_vram(Ds3dContext *ctx, const void *src, uint32_t offset, uint32_t size) {
    if (!ctx || !src || offset >= DS3D_TEX_VRAM_SIZE) return;
    if (size > DS3D_TEX_VRAM_SIZE - offset) size = DS3D_TEX_VRAM_SIZE - offset;
    memcpy(ctx->tex_vram + offset, src, size);
}

void ds3d_load_pltt_vram(Ds3dContext *ctx, const void *src, uint32_t offset, uint32_t size) {
    if (!ctx || !src || offset >= DS3D_PLTT_VRAM_SIZE) return;
    if (size > DS3D_PLTT_VRAM_SIZE - offset) size = DS3D_PLTT_VRAM_SIZE - offset;
    memcpy(ctx->pltt_vram + offset, src, size);
}

static uint16_t read_pltt_color(const Ds3dContext *ctx, uint32_t pltt_addr, uint32_t index) {
    size_t addr = (size_t)pltt_addr + (size_t)index * 2u;
    if (addr > DS3D_PLTT_VRAM_SIZE || DS3D_PLTT_VRAM_SIZE - addr < 2u) return 0u;
    return read_u16_le(ctx->pltt_vram + addr);
}

bool ds3d_decode_texture(const Ds3dContext *ctx, GXTexFmt fmt,
                         uint32_t tex_addr, uint32_t pltt_addr,
                         int width, int height, bool pltt0_transparent,
                         uint32_t *out_rgba) {
    if (!ctx || !out_rgba || width <= 0 || height <= 0) return false;
    int count = width * height;

    switch (fmt) {
    case GX_TEXFMT_A3I5:
        for (int i = 0; i < count; ++i) {
            if (tex_addr + (uint32_t)i >= DS3D_TEX_VRAM_SIZE) break;
            uint8_t b = ctx->tex_vram[tex_addr + (uint32_t)i];
            uint32_t ci = b & 0x1Fu;
            uint8_t a3 = (b >> 5) & 7u;
            uint8_t a8 = (uint8_t)((a3 * 255u) / 7u);
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_pltt_color(ctx, pltt_addr, ci), a8);
        }
        return true;

    case GX_TEXFMT_PLTT4:
        for (int i = 0; i < count; ++i) {
            uint32_t byte_off = tex_addr + (uint32_t)(i >> 2);
            if (byte_off >= DS3D_TEX_VRAM_SIZE) break;
            uint32_t ci = (ctx->tex_vram[byte_off] >> ((i & 3) * 2)) & 3u;
            uint8_t a = (pltt0_transparent && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_pltt_color(ctx, pltt_addr, ci), a);
        }
        return true;

    case GX_TEXFMT_PLTT16:
        for (int i = 0; i < count; ++i) {
            uint32_t byte_off = tex_addr + (uint32_t)(i >> 1);
            if (byte_off >= DS3D_TEX_VRAM_SIZE) break;
            uint32_t ci = (i & 1) ? (ctx->tex_vram[byte_off] >> 4) : (ctx->tex_vram[byte_off] & 0x0Fu);
            uint8_t a = (pltt0_transparent && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_pltt_color(ctx, pltt_addr, ci), a);
        }
        return true;

    case GX_TEXFMT_PLTT256:
        for (int i = 0; i < count; ++i) {
            if (tex_addr + (uint32_t)i >= DS3D_TEX_VRAM_SIZE) break;
            uint32_t ci = ctx->tex_vram[tex_addr + (uint32_t)i];
            uint8_t a = (pltt0_transparent && ci == 0u) ? 0u : 255u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_pltt_color(ctx, pltt_addr, ci), a);
        }
        return true;

    case GX_TEXFMT_A5I3:
        for (int i = 0; i < count; ++i) {
            if (tex_addr + (uint32_t)i >= DS3D_TEX_VRAM_SIZE) break;
            uint8_t b = ctx->tex_vram[tex_addr + (uint32_t)i];
            uint32_t ci = b & 7u;
            uint8_t a5 = (b >> 3) & 0x1Fu;
            uint8_t a8 = (uint8_t)((a5 << 3) | (a5 >> 2));
            out_rgba[i] = ds2d_rgb555_to_rgba8888(read_pltt_color(ctx, pltt_addr, ci), a8);
        }
        return true;

    case GX_TEXFMT_DIRECT:
        for (int i = 0; i < count; ++i) {
            uint32_t off = tex_addr + (uint32_t)i * 2u;
            if (off + 2u > DS3D_TEX_VRAM_SIZE) break;
            uint16_t px = read_u16_le(ctx->tex_vram + off);
            uint8_t a = (px & 0x8000u) ? 255u : 0u;
            out_rgba[i] = ds2d_rgb555_to_rgba8888(px, a);
        }
        return true;

    case GX_TEXFMT_COMP4x4: {
        /* 4x4 block texel decode (2 bits/pixel index into 4-color block palette). */
        int blocks_x = width / 4;
        int blocks_y = height / 4;
        for (int by = 0; by < blocks_y; ++by) {
            for (int bx = 0; bx < blocks_x; ++bx) {
                uint32_t block_idx = (uint32_t)(by * blocks_x + bx);
                uint32_t off = tex_addr + block_idx * 4u;
                if (off + 4u > DS3D_TEX_VRAM_SIZE) continue;
                uint32_t bits = read_u32_le(ctx->tex_vram + off);
                for (int py = 0; py < 4; ++py) {
                    for (int px = 0; px < 4; ++px) {
                        uint32_t ci = (bits >> ((py * 4 + px) * 2)) & 3u;
                        uint16_t c = read_pltt_color(ctx, pltt_addr, ci);
                        out_rgba[(by * 4 + py) * width + (bx * 4 + px)] = ds2d_rgb555_to_rgba8888(c, 255u);
                    }
                }
            }
        }
        return true;
    }

    default:
        return false;
    }
}

static float edge_fn(float ax, float ay, float bx, float by, float cx, float cy) {
    return (cx - ax) * (by - ay) - (cy - ay) * (bx - ax);
}

void ds3d_flush_software(Ds3dContext *ctx) {
    if (!ctx || !ctx->color_buf || !ctx->depth_buf) return;
    int w = ctx->fb_width;
    int h = ctx->fb_height;
    int total = w * h;

    for (int i = 0; i < total; ++i) {
        ctx->color_buf[i] = ctx->clear_rgba;
        ctx->depth_buf[i] = ctx->clear_depth;
    }

    uint32_t *cached_tex = NULL;
    size_t cached_tex_cap = 0;
    GXTexFmt cached_fmt = GX_TEXFMT_NONE;
    uint32_t cached_tex_addr = 0;
    uint32_t cached_pltt_addr = 0;
    int cached_w = 0, cached_h = 0;
    bool cached_pltt0 = false;
    bool cached_valid = false;

    for (int ti = 0; ti < ctx->triangle_count; ++ti) {
        const Ds3dTriangle *tri = &ctx->triangles[ti];
        if (tri->cull_mode == GX_CULL_ALL) continue;

        /* Clip-space to NDC to screen-space */
        float sx[3], sy[3], sz[3];
        bool behind = false;
        for (int k = 0; k < 3; ++k) {
            if (tri->v[k].w <= 1e-5f) {
                behind = true;
                break;
            }
            float inv_w = 1.0f / tri->v[k].w;
            float nx = tri->v[k].x * inv_w;
            float ny = tri->v[k].y * inv_w;
            float nz = tri->v[k].z * inv_w;
            sx[k] = (nx * 0.5f + 0.5f) * (float)w;
            sy[k] = (0.5f - ny * 0.5f) * (float)h;
            sz[k] = nz * 0.5f + 0.5f;
        }
        if (behind) continue;

        float area = edge_fn(sx[0], sy[0], sx[1], sy[1], sx[2], sy[2]);
        if (fabsf(area) < 1e-6f) continue;
        if (tri->cull_mode == GX_CULL_BACK && area > 0.0f) continue;
        if (tri->cull_mode == GX_CULL_FRONT && area < 0.0f) continue;

        int min_x = (int)floorf(fminf(sx[0], fminf(sx[1], sx[2])));
        int max_x = (int)ceilf(fmaxf(sx[0], fmaxf(sx[1], sx[2])));
        int min_y = (int)floorf(fminf(sy[0], fminf(sy[1], sy[2])));
        int max_y = (int)ceilf(fmaxf(sy[0], fmaxf(sy[1], sy[2])));
        if (min_x < 0) min_x = 0;
        if (min_y < 0) min_y = 0;
        if (max_x >= w) max_x = w - 1;
        if (max_y >= h) max_y = h - 1;

        uint32_t *tex_rgba = NULL;
        if (tri->tex_fmt != GX_TEXFMT_NONE && tri->tex_w > 0 && tri->tex_h > 0 &&
            tri->tex_w <= 1024 && tri->tex_h <= 1024) {
            if (cached_valid && cached_fmt == tri->tex_fmt &&
                cached_tex_addr == tri->tex_addr && cached_pltt_addr == tri->pltt_addr &&
                cached_w == tri->tex_w && cached_h == tri->tex_h &&
                cached_pltt0 == tri->pltt0_transparent) {
                tex_rgba = cached_tex;
            } else {
                size_t need = (size_t)tri->tex_w * (size_t)tri->tex_h;
                if (need > cached_tex_cap) {
                    uint32_t *nb = (uint32_t *)realloc(cached_tex, need * sizeof(uint32_t));
                    if (nb) {
                        cached_tex = nb;
                        cached_tex_cap = need;
                    }
                }
                if (cached_tex && need <= cached_tex_cap &&
                    ds3d_decode_texture(ctx, tri->tex_fmt, tri->tex_addr, tri->pltt_addr,
                                        tri->tex_w, tri->tex_h, tri->pltt0_transparent, cached_tex)) {
                    cached_fmt = tri->tex_fmt;
                    cached_tex_addr = tri->tex_addr;
                    cached_pltt_addr = tri->pltt_addr;
                    cached_w = tri->tex_w;
                    cached_h = tri->tex_h;
                    cached_pltt0 = tri->pltt0_transparent;
                    cached_valid = true;
                    tex_rgba = cached_tex;
                } else {
                    cached_valid = false;
                }
            }
        }

        float inv_area = 1.0f / area;
        for (int py = min_y; py <= max_y; ++py) {
            float fy = (float)py + 0.5f;
            for (int px = min_x; px <= max_x; ++px) {
                float fx = (float)px + 0.5f;
                float w0 = edge_fn(sx[1], sy[1], sx[2], sy[2], fx, fy) * inv_area;
                float w1 = edge_fn(sx[2], sy[2], sx[0], sy[0], fx, fy) * inv_area;
                float w2 = edge_fn(sx[0], sy[0], sx[1], sy[1], fx, fy) * inv_area;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

                float z = w0 * sz[0] + w1 * sz[1] + w2 * sz[2];
                if (z < 0.0f || z > 1.0f) continue;
                int idx = py * w + px;
                if (z >= ctx->depth_buf[idx]) continue;

                float r = clamp01(w0 * tri->v[0].r + w1 * tri->v[1].r + w2 * tri->v[2].r);
                float g = clamp01(w0 * tri->v[0].g + w1 * tri->v[1].g + w2 * tri->v[2].g);
                float b = clamp01(w0 * tri->v[0].b + w1 * tri->v[1].b + w2 * tri->v[2].b);
                float a = clamp01(w0 * tri->v[0].a + w1 * tri->v[1].a + w2 * tri->v[2].a);

                if (tex_rgba) {
                    float u = w0 * tri->v[0].u + w1 * tri->v[1].u + w2 * tri->v[2].u;
                    float v = w0 * tri->v[0].v + w1 * tri->v[1].v + w2 * tri->v[2].v;
                    int tx = ((int)floorf(u * (float)tri->tex_w)) & (tri->tex_w - 1);
                    int ty = ((int)floorf(v * (float)tri->tex_h)) & (tri->tex_h - 1);
                    uint32_t tc = tex_rgba[ty * tri->tex_w + tx];
                    float tr = (float)(tc & 0xFFu) / 255.0f;
                    float tg = (float)((tc >> 8) & 0xFFu) / 255.0f;
                    float tb = (float)((tc >> 16) & 0xFFu) / 255.0f;
                    float ta = (float)((tc >> 24) & 0xFFu) / 255.0f;
                    r *= tr;
                    g *= tg;
                    b *= tb;
                    a *= ta;
                }

                if (ctx->alpha_test && (int)(a * 31.0f) <= ctx->alpha_ref) continue;
                if (a <= 0.0f) continue;

                ctx->depth_buf[idx] = z;
                if (ctx->alpha_blend && a < 0.999f) {
                    uint32_t dst = ctx->color_buf[idx];
                    float dr = (float)(dst & 0xFFu) / 255.0f;
                    float dg = (float)((dst >> 8) & 0xFFu) / 255.0f;
                    float db = (float)((dst >> 16) & 0xFFu) / 255.0f;
                    float inv_a = 1.0f - a;
                    r = clamp01(r * a + dr * inv_a);
                    g = clamp01(g * a + dg * inv_a);
                    b = clamp01(b * a + db * inv_a);
                    a = 1.0f;
                }
                uint32_t cr = (uint32_t)(r * 255.0f);
                uint32_t cg = (uint32_t)(g * 255.0f);
                uint32_t cb = (uint32_t)(b * 255.0f);
                uint32_t ca = (uint32_t)(a * 255.0f);
                ctx->color_buf[idx] = cr | (cg << 8) | (cb << 16) | (ca << 24);
            }
        }
    }
    free(cached_tex);

    ctx->triangle_count = 0;
}

bool ds3d_screen_to_ray(const Ds3dContext *ctx, float sx, float sy,
                        float out_origin[3], float out_dir[3]) {
    if (!ctx || !out_origin || !out_dir || ctx->fb_width <= 0 || ctx->fb_height <= 0) return false;
    float ndc_x = (2.0f * sx / (float)ctx->fb_width) - 1.0f;
    float ndc_y = 1.0f - (2.0f * sy / (float)ctx->fb_height);

    float px_scale = ctx->proj_mtx.m[0];
    float py_scale = ctx->proj_mtx.m[5];
    if (fabsf(px_scale) < 1e-6f || fabsf(py_scale) < 1e-6f) return false;

    /* View-space ray direction from camera origin (0,0,0) */
    float vx = ndc_x / px_scale;
    float vy = ndc_y / py_scale;
    float vz = -1.0f;
    float len = sqrtf(vx * vx + vy * vy + vz * vz);
    if (len < 1e-6f) return false;

    out_origin[0] = 0.0f;
    out_origin[1] = 0.0f;
    out_origin[2] = 0.0f;
    out_dir[0] = vx / len;
    out_dir[1] = vy / len;
    out_dir[2] = vz / len;
    return true;
}

/* --- Clean-room NSBMD (BMD0) & NSBTX (BTX0) container parsers --- */

static bool parse_nsb_blocks(const uint8_t *buf, size_t size, const char expected_magic[4], DsNsbmdInfo *out) {
    if (!buf || !out || size < 16u) return false;
    if (memcmp(buf, expected_magic, 4) != 0) return false;
    memset(out, 0, sizeof(*out));
    out->file_size = read_u32_le(buf + 8);
    uint16_t num_blocks = read_u16_le(buf + 14);
    if (16u + (size_t)num_blocks * 4u > size) return false;

    for (uint16_t i = 0; i < num_blocks; ++i) {
        uint32_t off = read_u32_le(buf + 16u + (size_t)i * 4u);
        if ((size_t)off > size || size - (size_t)off < 8u) return false;
        if (memcmp(buf + off, "MDL0", 4) == 0) {
            out->has_mdl0 = true;
            out->mdl0_offset = off;
        } else if (memcmp(buf + off, "TEX0", 4) == 0) {
            out->has_tex0 = true;
            out->tex0_offset = off;
        }
    }
    return true;
}

bool ds_parse_nsbmd(const uint8_t *buf, size_t size, DsNsbmdInfo *out) {
    return parse_nsb_blocks(buf, size, "BMD0", out);
}

bool ds_parse_nsbtx(const uint8_t *buf, size_t size, DsNsbmdInfo *out) {
    return parse_nsb_blocks(buf, size, "BTX0", out);
}

/* Internal matrix helpers exposed for nitro_g3.c */
void ds3d_mat4_identity(Ds3dMat4 *m) { mat4_identity(m); }
void ds3d_mat4_mul(Ds3dMat4 *out, const Ds3dMat4 *a, const Ds3dMat4 *b) { mat4_mul(out, a, b); }
void ds3d_mat4_mul_vec4(const Ds3dMat4 *m, float x, float y, float z, float w, float out[4]) {
    mat4_mul_vec4(m, x, y, z, w, out);
}
