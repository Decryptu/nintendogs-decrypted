#include "game_boot.h"
#include "nds_rom.h"
#include "nitro.h"
#include "platform_app.h"

#include <stdio.h>
#include <string.h>

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
            return 1;                                                                    \
        }                                                                                \
    } while (0)

static u32 g_hook_calls = 0;

static BOOL boot_test_frame_hook(const GameEngineStats *stats, void *userdata) {
    (void)userdata;
    g_hook_calls++;
    CHECK(stats->initialized);
    return TRUE;
}

int main(void) {
    PlatformAppConfig cfg = {0};
    cfg.title = "Boot Test";
    cfg.width = 640;
    cfg.height = 480;
    cfg.headless = true;

    PlatformApp *app = platform_app_create(&cfg);
    CHECK(app != NULL);
    NITRO_HostBindPlatformApp(app);

    /* Run NitroMain for 5 frames:
     * Frame 1: ov002 (boot warning)
     * Frame 2: ov009 (Nintendo logo)
     * Frames 3..5: Title screen state machine
     */
    game_set_host_frame_hook(boot_test_frame_hook, NULL);
    game_set_max_frames(5);
    NitroMain();

    const GameEngineStats *st = game_get_stats();
    CHECK(st->initialized == TRUE);
    CHECK(st->frame_count == 5);
    CHECK(g_hook_calls == 5);
    CHECK(st->vblank_irq_count == 10); /* 5 frames * 2 VBlanks/frame (30 FPS vanilla divider) */
    CHECK(st->overlays_loaded_total == 2); /* ov002 + ov009 */
    CHECK(st->phase == GAME_PHASE_TITLE_SCREEN);
    CHECK(GX_HostGetState()->main_disp_on == TRUE);
    CHECK(GX_HostGetState()->sub_disp_on == TRUE);
    CHECK(GX_HostGetState()->swap_buffers_count == 5);

    NITRO_HostBindPlatformApp(NULL);
    platform_app_destroy(app);
    printf("M2.3 First Boot test passed (5 frames, %u VBlanks, reached TITLE_SCREEN)!\n", st->vblank_irq_count);
    return 0;
}
