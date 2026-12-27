#ifndef NINTENDOGS_GAME_PC_OPTIONS_H
#define NINTENDOGS_GAME_PC_OPTIONS_H

#include <stdbool.h>
#include <stdint.h>

#include "compositor.h"
#include "ds_3d.h"
#include "ds_audio.h"
#include "nsbmd.h"
#include "platform_app.h"
#include "upscaler.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PcAspectMode {
    PC_ASPECT_NATIVE_4_3    = 0,
    PC_ASPECT_WIDESCREEN_16_9 = 1,
    PC_ASPECT_ULTRAWIDE_21_9  = 2,
    PC_ASPECT_AUTO_WINDOW     = 3
} PcAspectMode;

typedef struct PcKeyBinding {
    uint16_t ds_key_mask;
    uint32_t host_keycode;
} PcKeyBinding;

typedef struct PcEnhancementConfig {
    PcAspectMode aspect_mode;
    int internal_res_scale;      /* 1..8 (e.g. 4 = 1024x768, 8 = 2048x1536+) */
    int target_fps;              /* 30, 60, 120, 144, 240, or 0 (Unlimited) */
    bool hud_keep_4_3_safe_zone; /* Prevent stretching 2D HUD in widescreen */
    int rolling_save_backups;    /* 0..10 */
    int64_t rtc_offset_seconds;
    DsCompositorConfig compositor;
    DsUpscalerMode tex_upscaler; /* 3D texture upscaler (None / MMPX 2x / xBR 2x / GDAPT+MMPX) */
    bool anti_aliasing;          /* 4x MSAA + trilinear mipmaps */
    bool frame_interpolation;    /* Smooth high-FPS interpolation over 30 Hz sim */
    bool vsync;                  /* OpenGL swap interval (disabled automatically for >60 FPS if false) */
    bool no_mic_fallback;
    PcKeyBinding bindings[12];
} PcEnhancementConfig;

/* 60 FPS interpolation pacer over fixed 30 Hz DS simulation ticks. */
typedef struct PcFramePacer {
    double sim_dt;         /* 1.0 / 30.0 seconds */
    double accumulator;
    uint64_t sim_ticks;
    uint64_t render_frames;
    float interp_alpha;    /* 0.0 .. 1.0 for 60 FPS visual interpolation */
} PcFramePacer;

void pc_options_default(PcEnhancementConfig *cfg);
void pc_options_apply(const PcEnhancementConfig *cfg, int window_w, int window_h);

/* Compute active 3D aspect ratio for the given config and window dimensions. */
float pc_options_get_aspect(const PcEnhancementConfig *cfg, int window_w, int window_h);

/* Map a PC window click/drag directly to a 3D world ray using widened frustum. */
bool pc_widescreen_window_to_ray(const DsCompositorLayout *layout,
                                 const Ds3dContext *ctx3d,
                                 int wx, int wy,
                                 float out_origin[3], float out_dir[3]);

/* Fixed-timestep 30 Hz simulation + high-FPS (60..240 / Unlimited) presentation pacer. */
void pc_pacer_init(PcFramePacer *p);
int  pc_pacer_advance(PcFramePacer *p, double frame_dt_sec);
float pc_lerp_f(float prev, float curr, float alpha);

/* Helpers for supported high-FPS presets (30, 60, 120, 144, 240, 0=Unlimited) and 1x..8x res scale. */
int pc_options_sanitize_fps(int fps);
int pc_options_next_fps(int cur_fps);
uint64_t pc_options_frame_budget_us(int target_fps);
int pc_options_next_res_scale(int cur_scale);

/* QoL: RTC time-skip & control remapping. */
void pc_rtc_skip_minutes(PcEnhancementConfig *cfg, int64_t minutes);
void pc_rtc_skip_hours(PcEnhancementConfig *cfg, int64_t hours);
void pc_rtc_reset_offset(PcEnhancementConfig *cfg);
void pc_rebind_key(PcEnhancementConfig *cfg, uint16_t ds_key_mask, uint32_t new_host_keycode);
uint16_t pc_translate_host_key(const PcEnhancementConfig *cfg, uint32_t host_keycode);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_PC_OPTIONS_H */
