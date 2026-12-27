#ifndef NINTENDOGS_PLATFORM_GFX_COMPOSITOR_H
#define NINTENDOGS_PLATFORM_GFX_COMPOSITOR_H

#include <stdbool.h>
#include <stdint.h>

#include "platform_app.h"
#include "upscaler.h"
#include "nitro/g2.h"
#include "nitro/gx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DsScreenRect {
    int x;
    int y;
    int w;
    int h;
} DsScreenRect;

typedef enum DsPipCorner {
    DS_PIP_TOP_RIGHT = 0,
    DS_PIP_BOTTOM_RIGHT = 1,
    DS_PIP_TOP_LEFT = 2,
    DS_PIP_BOTTOM_LEFT = 3
} DsPipCorner;

typedef enum DsScreenFilter {
    DS_FILTER_NEAREST = 0,
    DS_FILTER_LINEAR = 1
} DsScreenFilter;

typedef struct DsCompositorConfig {
    PlatformScreenLayout layout;
    DsPipCorner pip_corner;
    float pip_scale; /* 0.15 .. 0.45, default 0.28 */
    DsScreenFilter filter;
    DsUpscalerMode upscaler;
    bool swap_screens;
} DsCompositorConfig;

typedef struct DsCompositorLayout {
    DsScreenRect top_rect;
    DsScreenRect bottom_rect;
} DsCompositorLayout;

void ds_compositor_default_config(DsCompositorConfig *cfg);

/* Compute Top and Bottom DS screen rectangles inside a window_w x window_h viewport. */
void ds_compositor_compute_layout(const DsCompositorConfig *cfg,
                                  int window_w, int window_h,
                                  DsCompositorLayout *out);

/* Map a window pixel (wx, wy) to DS touch coordinates (0..255, 0..191) on the Bottom screen.
 * Returns true if the point falls inside the Bottom screen rect. */
bool ds_compositor_window_to_touch(const DsCompositorLayout *layout,
                                   int wx, int wy,
                                   uint16_t *out_ds_x, uint16_t *out_ds_y);

/* Present Top and Bottom RGBA8888 framebuffers to the active OpenGL context (no-op if headless). */
void ds_compositor_present_gl(const DsCompositorConfig *cfg,
                              int window_w, int window_h,
                              const uint32_t *top_rgba, int top_w, int top_h,
                              const uint32_t *bot_rgba, int bot_w, int bot_h);

/* Release cached GPU textures and CPU upscaler scratch buffers. */
void ds_compositor_shutdown_gl(void);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_COMPOSITOR_H */
