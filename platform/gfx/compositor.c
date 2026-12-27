#include "compositor.h"

#include <stddef.h>
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#elif defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

void ds_compositor_default_config(DsCompositorConfig *cfg) {
    if (!cfg) return;
    cfg->layout = PLATFORM_LAYOUT_WIDESCREEN_PIP;
    cfg->pip_corner = DS_PIP_TOP_RIGHT;
    cfg->pip_scale = 0.28f;
    cfg->filter = DS_FILTER_LINEAR;
    cfg->upscaler = DS_UPSCALE_MMPX_2X;
    cfg->swap_screens = false;
}

static DsScreenRect fit_aspect(int area_x, int area_y, int area_w, int area_h, int src_w, int src_h) {
    DsScreenRect r = {area_x, area_y, area_w, area_h};
    if (area_w <= 0 || area_h <= 0 || src_w <= 0 || src_h <= 0) {
        r.w = 0;
        r.h = 0;
        return r;
    }
    if (area_w * src_h > area_h * src_w) {
        r.h = area_h;
        r.w = (area_h * src_w) / src_h;
        r.x = area_x + (area_w - r.w) / 2;
        r.y = area_y;
    } else {
        r.w = area_w;
        r.h = (area_w * src_h) / src_w;
        r.x = area_x;
        r.y = area_y + (area_h - r.h) / 2;
    }
    return r;
}

void ds_compositor_compute_layout(const DsCompositorConfig *cfg,
                                  int window_w, int window_h,
                                  DsCompositorLayout *out) {
    if (!out) return;
    DsCompositorConfig def;
    if (!cfg) {
        ds_compositor_default_config(&def);
        cfg = &def;
    }

    DsScreenRect primary = {0, 0, window_w, window_h};
    DsScreenRect secondary = {0, 0, 0, 0};

    switch (cfg->layout) {
    case PLATFORM_LAYOUT_STACKED: {
        DsScreenRect full = fit_aspect(0, 0, window_w, window_h, DS_SCREEN_WIDTH, DS_SCREEN_HEIGHT * 2);
        int half_h = full.h / 2;
        primary.x = full.x;
        primary.y = full.y;
        primary.w = full.w;
        primary.h = half_h;
        secondary.x = full.x;
        secondary.y = full.y + half_h;
        secondary.w = full.w;
        secondary.h = full.h - half_h;
        break;
    }
    case PLATFORM_LAYOUT_SIDE_BY_SIDE: {
        DsScreenRect full = fit_aspect(0, 0, window_w, window_h, DS_SCREEN_WIDTH * 2, DS_SCREEN_HEIGHT);
        int half_w = full.w / 2;
        primary.x = full.x;
        primary.y = full.y;
        primary.w = half_w;
        primary.h = full.h;
        secondary.x = full.x + half_w;
        secondary.y = full.y;
        secondary.w = full.w - half_w;
        secondary.h = full.h;
        break;
    }
    case PLATFORM_LAYOUT_WIDESCREEN_PIP:
    default: {
        /* Primary (bottom interactive touch/3D screen in Nintendogs) fills the 16:9 viewport;
         * Secondary (top info screen) sits as a clean 4:3 Picture-in-Picture overlay. */
        primary.x = 0;
        primary.y = 0;
        primary.w = window_w;
        primary.h = window_h;

        float scale = cfg->pip_scale;
        if (scale < 0.15f) scale = 0.15f;
        if (scale > 0.45f) scale = 0.45f;
        int pip_h = (int)((float)window_h * scale);
        int pip_w = (pip_h * DS_SCREEN_WIDTH) / DS_SCREEN_HEIGHT;
        int margin = window_h / 40;
        if (margin < 8) margin = 8;

        secondary.w = pip_w;
        secondary.h = pip_h;
        switch (cfg->pip_corner) {
        case DS_PIP_TOP_LEFT:
            secondary.x = margin;
            secondary.y = margin;
            break;
        case DS_PIP_BOTTOM_LEFT:
            secondary.x = margin;
            secondary.y = window_h - pip_h - margin;
            break;
        case DS_PIP_BOTTOM_RIGHT:
            secondary.x = window_w - pip_w - margin;
            secondary.y = window_h - pip_h - margin;
            break;
        case DS_PIP_TOP_RIGHT:
        default:
            secondary.x = window_w - pip_w - margin;
            secondary.y = margin;
            break;
        }
        /* In Nintendogs, the Bottom screen is the primary 3D/touch canvas. */
        if (!cfg->swap_screens) {
            out->bottom_rect = primary;
            out->top_rect = secondary;
        } else {
            out->top_rect = primary;
            out->bottom_rect = secondary;
        }
        return;
    }
    }

    if (cfg->swap_screens) {
        out->top_rect = secondary;
        out->bottom_rect = primary;
    } else {
        out->top_rect = primary;
        out->bottom_rect = secondary;
    }
}

bool ds_compositor_window_to_touch(const DsCompositorLayout *layout,
                                   int wx, int wy,
                                   uint16_t *out_ds_x, uint16_t *out_ds_y) {
    if (!layout || !out_ds_x || !out_ds_y) return false;
    const DsScreenRect *r = &layout->bottom_rect;
    if (r->w <= 0 || r->h <= 0) return false;
    if (wx < r->x || wy < r->y || wx >= r->x + r->w || wy >= r->y + r->h) return false;

    int dx = ((wx - r->x) * DS_SCREEN_WIDTH) / r->w;
    int dy = ((wy - r->y) * DS_SCREEN_HEIGHT) / r->h;
    if (dx < 0) dx = 0;
    if (dx >= DS_SCREEN_WIDTH) dx = DS_SCREEN_WIDTH - 1;
    if (dy < 0) dy = 0;
    if (dy >= DS_SCREEN_HEIGHT) dy = DS_SCREEN_HEIGHT - 1;

    *out_ds_x = (uint16_t)dx;
    *out_ds_y = (uint16_t)dy;
    return true;
}

typedef struct DsCompositorTexCache {
    GLuint tex_id;
    int cached_w;
    int cached_h;
    int last_src_w;
    int last_src_h;
    DsUpscalerMode last_mode;
    uint64_t last_hash;
    bool has_hash;
    uint32_t *up_buf;
    size_t up_cap;
} DsCompositorTexCache;

static DsCompositorTexCache g_cache_top = {0};
static DsCompositorTexCache g_cache_bot = {0};

static void destroy_tex_cache(DsCompositorTexCache *c) {
    if (c->tex_id != 0) {
        glDeleteTextures(1, &c->tex_id);
        c->tex_id = 0;
    }
    free(c->up_buf);
    c->up_buf = NULL;
    c->up_cap = 0;
    c->cached_w = c->cached_h = 0;
    c->last_src_w = c->last_src_h = 0;
    c->has_hash = false;
}

void ds_compositor_shutdown_gl(void) {
    destroy_tex_cache(&g_cache_top);
    destroy_tex_cache(&g_cache_bot);
}

static void draw_textured_rect(DsCompositorTexCache *c,
                               const DsScreenRect *r, int window_w, int window_h,
                               const uint32_t *rgba, int src_w, int src_h,
                               DsScreenFilter filter, DsUpscalerMode upscaler) {
    if (!rgba || r->w <= 0 || r->h <= 0 || src_w <= 0 || src_h <= 0) return;

    bool newly_created = false;
    if (c->tex_id == 0) {
        glGenTextures(1, &c->tex_id);
        newly_created = true;
    }
    glBindTexture(GL_TEXTURE_2D, c->tex_id);
    GLint gl_filter = (filter == DS_FILTER_NEAREST) ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, gl_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, gl_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    uint64_t frame_hash = ds_upscale_hash_rgba(rgba, src_w, src_h);
    bool dirty = newly_created || !c->has_hash ||
                 c->last_hash != frame_hash ||
                 c->last_mode != upscaler ||
                 c->last_src_w != src_w || c->last_src_h != src_h;

    if (dirty) {
        const uint32_t *upload_ptr = rgba;
        int upload_w = src_w;
        int upload_h = src_h;

        if (upscaler != DS_UPSCALE_NONE) {
            int factor = ds_upscaler_factor(upscaler);
            size_t needed = (size_t)src_w * (size_t)factor * (size_t)src_h * (size_t)factor;
            if (needed > c->up_cap) {
                uint32_t *nb = (uint32_t *)realloc(c->up_buf, needed * sizeof(uint32_t));
                if (nb) {
                    c->up_buf = nb;
                    c->up_cap = needed;
                }
            }
            if (c->up_buf && needed <= c->up_cap &&
                ds_upscale_apply(upscaler, rgba, src_w, src_h, c->up_buf, &upload_w, &upload_h)) {
                upload_ptr = c->up_buf;
            }
        }

        if (newly_created || c->cached_w != upload_w || c->cached_h != upload_h) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, upload_w, upload_h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, upload_ptr);
            c->cached_w = upload_w;
            c->cached_h = upload_h;
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, upload_w, upload_h,
                            GL_RGBA, GL_UNSIGNED_BYTE, upload_ptr);
        }
        c->last_hash = frame_hash;
        c->last_mode = upscaler;
        c->last_src_w = src_w;
        c->last_src_h = src_h;
        c->has_hash = true;
    }

    float x0 = (2.0f * (float)r->x / (float)window_w) - 1.0f;
    float x1 = (2.0f * (float)(r->x + r->w) / (float)window_w) - 1.0f;
    float y0 = 1.0f - (2.0f * (float)r->y / (float)window_h);
    float y1 = 1.0f - (2.0f * (float)(r->y + r->h) / (float)window_h);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(x1, y0);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(x1, y1);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(x0, y1);
    glEnd();
}

void ds_compositor_present_gl(const DsCompositorConfig *cfg,
                              int window_w, int window_h,
                              const uint32_t *top_rgba, int top_w, int top_h,
                              const uint32_t *bot_rgba, int bot_w, int bot_h) {
    if (window_w <= 0 || window_h <= 0) return;

    DsCompositorLayout layout;
    ds_compositor_compute_layout(cfg, window_w, window_h, &layout);
    DsScreenFilter filter = cfg ? cfg->filter : DS_FILTER_LINEAR;
    DsUpscalerMode upscaler = cfg ? cfg->upscaler : DS_UPSCALE_MMPX_2X;

    glViewport(0, 0, window_w, window_h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    if (cfg && cfg->layout == PLATFORM_LAYOUT_WIDESCREEN_PIP) {
        if (!cfg->swap_screens) {
            draw_textured_rect(&g_cache_bot, &layout.bottom_rect, window_w, window_h, bot_rgba, bot_w, bot_h, filter, upscaler);
            draw_textured_rect(&g_cache_top, &layout.top_rect, window_w, window_h, top_rgba, top_w, top_h, filter, upscaler);
        } else {
            draw_textured_rect(&g_cache_top, &layout.top_rect, window_w, window_h, top_rgba, top_w, top_h, filter, upscaler);
            draw_textured_rect(&g_cache_bot, &layout.bottom_rect, window_w, window_h, bot_rgba, bot_w, bot_h, filter, upscaler);
        }
    } else {
        draw_textured_rect(&g_cache_top, &layout.top_rect, window_w, window_h, top_rgba, top_w, top_h, filter, upscaler);
        draw_textured_rect(&g_cache_bot, &layout.bottom_rect, window_w, window_h, bot_rgba, bot_w, bot_h, filter, upscaler);
    }

    glDisable(GL_TEXTURE_2D);
}
