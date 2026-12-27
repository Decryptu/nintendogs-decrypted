#include "pc_options.h"
#include "nitro/card.h"
#include "nitro/rtc.h"

#include <string.h>

void pc_options_default(PcEnhancementConfig *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->aspect_mode = PC_ASPECT_WIDESCREEN_16_9;
    cfg->internal_res_scale = 3;
    cfg->target_fps = 60;
    cfg->hud_keep_4_3_safe_zone = true;
    cfg->rolling_save_backups = 3;
    cfg->rtc_offset_seconds = 0;
    ds_compositor_default_config(&cfg->compositor);
    cfg->tex_upscaler = DS_UPSCALE_XBR_2X;
    cfg->anti_aliasing = true;
    cfg->frame_interpolation = true;
    cfg->vsync = false;
    cfg->no_mic_fallback = true;

    /* Default keyboard bindings (ASCII / virtual key codes) */
    const PcKeyBinding defaults[12] = {
        {PLATFORM_KEY_A,      'Z'},
        {PLATFORM_KEY_B,      'X'},
        {PLATFORM_KEY_X,      'A'},
        {PLATFORM_KEY_Y,      'S'},
        {PLATFORM_KEY_L,      'Q'},
        {PLATFORM_KEY_R,      'W'},
        {PLATFORM_KEY_START,  13}, /* Enter */
        {PLATFORM_KEY_SELECT, 8},  /* Backspace */
        {PLATFORM_KEY_UP,     38}, /* Up Arrow */
        {PLATFORM_KEY_DOWN,   40}, /* Down Arrow */
        {PLATFORM_KEY_LEFT,   37}, /* Left Arrow */
        {PLATFORM_KEY_RIGHT,  39}, /* Right Arrow */
    };
    memcpy(cfg->bindings, defaults, sizeof(defaults));
}

float pc_options_get_aspect(const PcEnhancementConfig *cfg, int window_w, int window_h) {
    if (!cfg) return 4.0f / 3.0f;
    switch (cfg->aspect_mode) {
    case PC_ASPECT_WIDESCREEN_16_9:
        return 16.0f / 9.0f;
    case PC_ASPECT_ULTRAWIDE_21_9:
        return 21.0f / 9.0f;
    case PC_ASPECT_AUTO_WINDOW:
        if (window_w > 0 && window_h > 0) return (float)window_w / (float)window_h;
        return 16.0f / 9.0f;
    case PC_ASPECT_NATIVE_4_3:
    default:
        return 4.0f / 3.0f;
    }
}

void pc_options_apply(const PcEnhancementConfig *cfg, int window_w, int window_h) {
    if (!cfg) return;
    Ds3dContext *ctx3d = ds3d_get_context();
    float aspect = pc_options_get_aspect(cfg, window_w, window_h);
    if (cfg->aspect_mode == PC_ASPECT_NATIVE_4_3) {
        ds3d_set_widescreen_aspect(ctx3d, 0.0f);
    } else {
        ds3d_set_widescreen_aspect(ctx3d, aspect);
    }

    int scale = cfg->internal_res_scale;
    if (scale < 1) scale = 1;
    if (scale > 8) scale = 8;
    int fb_h = DS_SCREEN_HEIGHT * scale;
    int fb_w = (int)((float)fb_h * aspect + 0.5f);
    ds3d_resize_framebuffer(ctx3d, fb_w, fb_h);

    nsbmd_set_tex_upscaler(cfg->tex_upscaler);
    nsbmd_set_tex_filter(cfg->compositor.filter != DS_FILTER_NEAREST);
    nsbmd_set_msaa_enabled(cfg->anti_aliasing);

    CARD_HostSetRollingBackups(cfg->rolling_save_backups);
    RTC_HostSetTimeOffsetSeconds(cfg->rtc_offset_seconds);
    ds_mic_set_fallback_mode(ds_mic_get_state(), cfg->no_mic_fallback);
}

bool pc_widescreen_window_to_ray(const DsCompositorLayout *layout,
                                 const Ds3dContext *ctx3d,
                                 int wx, int wy,
                                 float out_origin[3], float out_dir[3]) {
    if (!layout || !ctx3d) return false;
    const DsScreenRect *r = &layout->bottom_rect;
    if (r->w <= 0 || r->h <= 0) return false;
    if (wx < r->x || wy < r->y || wx >= r->x + r->w || wy >= r->y + r->h) return false;

    /* Preserve full horizontal precision across widened 16:9 / 21:9 framebuffer */
    float norm_x = (float)(wx - r->x) / (float)r->w;
    float norm_y = (float)(wy - r->y) / (float)r->h;
    float sx = norm_x * (float)ctx3d->fb_width;
    float sy = norm_y * (float)ctx3d->fb_height;
    return ds3d_screen_to_ray(ctx3d, sx, sy, out_origin, out_dir);
}

void pc_pacer_init(PcFramePacer *p) {
    if (!p) return;
    memset(p, 0, sizeof(*p));
    p->sim_dt = 1.0 / 30.0;
}

int pc_pacer_advance(PcFramePacer *p, double frame_dt_sec) {
    if (!p) return 0;
    if (frame_dt_sec < 0.0) frame_dt_sec = 0.0;
    if (frame_dt_sec > 0.25) frame_dt_sec = 0.25; /* Clamp hitches */

    p->accumulator += frame_dt_sec;
    int ticks = 0;
    while (p->accumulator >= p->sim_dt) {
        p->accumulator -= p->sim_dt;
        p->sim_ticks++;
        ticks++;
    }
    p->interp_alpha = (float)(p->accumulator / p->sim_dt);
    p->render_frames++;
    return ticks;
}

float pc_lerp_f(float prev, float curr, float alpha) {
    return prev + (curr - prev) * alpha;
}

int pc_options_sanitize_fps(int fps) {
    if (fps <= 0) return 0; /* Unlimited */
    if (fps <= 30) return 30;
    if (fps <= 60) return 60;
    if (fps <= 120) return 120;
    if (fps <= 144) return 144;
    return 240;
}

int pc_options_next_fps(int cur_fps) {
    static const int kFpsPresets[6] = {30, 60, 120, 144, 240, 0};
    int s = pc_options_sanitize_fps(cur_fps);
    for (int i = 0; i < 6; ++i) {
        if (kFpsPresets[i] == s) return kFpsPresets[(i + 1) % 6];
    }
    return 60;
}

uint64_t pc_options_frame_budget_us(int target_fps) {
    int s = pc_options_sanitize_fps(target_fps);
    if (s <= 0) return 0ULL;
    return (1000000ULL + (uint64_t)(s / 2)) / (uint64_t)s;
}

int pc_options_next_res_scale(int cur_scale) {
    static const int kScales[6] = {1, 2, 3, 4, 6, 8};
    for (int i = 0; i < 6; ++i) {
        if (cur_scale <= kScales[i]) {
            return kScales[(i + 1) % 6];
        }
    }
    return 1;
}

void pc_rtc_skip_minutes(PcEnhancementConfig *cfg, int64_t minutes) {
    if (!cfg) return;
    cfg->rtc_offset_seconds += minutes * 60;
    RTC_HostSetTimeOffsetSeconds(cfg->rtc_offset_seconds);
}

void pc_rtc_skip_hours(PcEnhancementConfig *cfg, int64_t hours) {
    pc_rtc_skip_minutes(cfg, hours * 60);
}

void pc_rtc_reset_offset(PcEnhancementConfig *cfg) {
    if (!cfg) return;
    cfg->rtc_offset_seconds = 0;
    RTC_HostSetTimeOffsetSeconds(0);
}

void pc_rebind_key(PcEnhancementConfig *cfg, uint16_t ds_key_mask, uint32_t new_host_keycode) {
    if (!cfg) return;
    for (int i = 0; i < 12; ++i) {
        if (cfg->bindings[i].ds_key_mask == ds_key_mask) {
            cfg->bindings[i].host_keycode = new_host_keycode;
            return;
        }
    }
}

uint16_t pc_translate_host_key(const PcEnhancementConfig *cfg, uint32_t host_keycode) {
    if (!cfg) return 0u;
    for (int i = 0; i < 12; ++i) {
        if (cfg->bindings[i].host_keycode == host_keycode) {
            return cfg->bindings[i].ds_key_mask;
        }
    }
    return 0u;
}
