#ifndef NINTENDOGS_PLATFORM_GFX_HUD_OVERLAY_H
#define NINTENDOGS_PLATFORM_GFX_HUD_OVERLAY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void hud_begin_gl(int window_w, int window_h);
void hud_end_gl(void);

void hud_draw_rect(float x, float y, float w, float h, float r, float g, float b, float a);
void hud_draw_bar(float x, float y, float w, float h, float fraction,
                  float r, float g, float b);
void hud_draw_text(float x, float y, float scale, const char *text,
                   float r, float g, float b, float a);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_HUD_OVERLAY_H */
