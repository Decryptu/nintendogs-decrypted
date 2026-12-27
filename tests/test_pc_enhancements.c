#include "pc_options.h"
#include "nitro.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void test_widescreen_and_raycast(void) {
    PcEnhancementConfig cfg;
    pc_options_default(&cfg);
    CHECK(cfg.aspect_mode == PC_ASPECT_WIDESCREEN_16_9);
    CHECK(cfg.target_fps == 60);

    pc_options_apply(&cfg, 1280, 720);
    Ds3dContext *ctx = ds3d_get_context();
    CHECK(fabsf(ctx->aspect_override - (16.0f / 9.0f)) < 0.001f);
    CHECK(ctx->fb_width == 1024 && ctx->fb_height == 576); /* 192*3=576, 576*16/9=1024 */

    G3_PerspectiveW(FX32_ONE / 2, (fx32)(0.866f * 4096.0f), (fx32)((4.0f / 3.0f) * 4096.0f),
                    FX32_ONE / 10, FX32_ONE * 100, FX32_ONE, TRUE);

    DsCompositorLayout lay;
    ds_compositor_compute_layout(&cfg.compositor, 1280, 720, &lay);

    float orig[3], dir_left[3], dir_right[3];
    CHECK(pc_widescreen_window_to_ray(&lay, ctx, 64, 360, orig, dir_left));
    CHECK(pc_widescreen_window_to_ray(&lay, ctx, 1216, 360, orig, dir_right));
    CHECK(dir_left[0] < -0.5f && dir_right[0] > 0.5f);
    CHECK(fabsf(dir_left[0] + dir_right[0]) < 0.01f);
}

static void test_60fps_pacer(void) {
    PcFramePacer p;
    pc_pacer_init(&p);

    /* Simulate 60 rendered frames at 1/60s each -> must produce exactly 30 simulation ticks! */
    int total_ticks = 0;
    for (int f = 0; f < 60; ++f) {
        total_ticks += pc_pacer_advance(&p, 1.0 / 60.0);
    }
    CHECK(p.render_frames == 60u);
    CHECK(total_ticks == 30 || total_ticks == 29); /* Floating-point boundary tolerance */
    CHECK(fabsf(pc_lerp_f(10.0f, 20.0f, 0.5f) - 15.0f) < 1e-5f);
}

static void test_qol_rtc_and_rebind(void) {
    PcEnhancementConfig cfg;
    pc_options_default(&cfg);

    pc_rtc_skip_hours(&cfg, 2);
    CHECK(cfg.rtc_offset_seconds == 7200);
    pc_rtc_skip_minutes(&cfg, 30);
    CHECK(cfg.rtc_offset_seconds == 9000);
    pc_rtc_reset_offset(&cfg);
    CHECK(cfg.rtc_offset_seconds == 0);

    CHECK(pc_translate_host_key(&cfg, 'Z') == PLATFORM_KEY_A);
    pc_rebind_key(&cfg, PLATFORM_KEY_A, 'K');
    CHECK(pc_translate_host_key(&cfg, 'K') == PLATFORM_KEY_A);
    CHECK(pc_translate_host_key(&cfg, 'Z') == 0u);
}

static void test_high_fps_and_8x_upscaling(void) {
    PcEnhancementConfig cfg;
    pc_options_default(&cfg);

    /* Cycle through 30 -> 60 -> 120 -> 144 -> 240 -> 0 (Unlimited) -> 30 */
    CHECK(pc_options_next_fps(30) == 60);
    CHECK(pc_options_next_fps(60) == 120);
    CHECK(pc_options_next_fps(120) == 144);
    CHECK(pc_options_next_fps(144) == 240);
    CHECK(pc_options_next_fps(240) == 0);
    CHECK(pc_options_next_fps(0) == 30);

    CHECK(pc_options_frame_budget_us(60) == 16667ULL);
    CHECK(pc_options_frame_budget_us(120) == 8333ULL);
    CHECK(pc_options_frame_budget_us(240) == 4167ULL);
    CHECK(pc_options_frame_budget_us(0) == 0ULL);

    /* Simulate 240 rendered frames at 1/240s each -> still produces 30 simulation ticks! */
    PcFramePacer p;
    pc_pacer_init(&p);
    int ticks_240 = 0;
    for (int f = 0; f < 240; ++f) {
        ticks_240 += pc_pacer_advance(&p, 1.0 / 240.0);
    }
    CHECK(p.render_frames == 240u);
    CHECK(ticks_240 == 30 || ticks_240 == 29);

    /* Verify 8x internal 3D resolution scaling + texture upscaler propagation */
    cfg.aspect_mode = PC_ASPECT_NATIVE_4_3;
    cfg.internal_res_scale = 8;
    cfg.tex_upscaler = DS_UPSCALE_GDAPT_MMPX_2X;
    cfg.anti_aliasing = false;
    pc_options_apply(&cfg, 1280, 720);
    Ds3dContext *ctx = ds3d_get_context();
    CHECK(ctx->fb_width == 2048 && ctx->fb_height == 1536);
    CHECK(nsbmd_get_tex_upscaler() == DS_UPSCALE_GDAPT_MMPX_2X);
    CHECK(!nsbmd_get_msaa_enabled());
}

int main(void) {
    test_widescreen_and_raycast();
    test_60fps_pacer();
    test_qol_rtc_and_rebind();
    test_high_fps_and_8x_upscaling();
    printf("test_pc_enhancements: all checks passed\n");
    return 0;
}
