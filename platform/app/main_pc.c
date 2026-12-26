#include "game_boot.h"
#include "nds_rom.h"
#include "nitro.h"
#include "platform_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *argv0) {
    printf("Usage: %s [--rom <path.nds>] [--headless] [--frames <N>]\n", argv0);
}

typedef struct HostLoopCtx {
    PlatformApp *app;
    bool headless;
} HostLoopCtx;

static BOOL host_frame_callback(const GameEngineStats *stats, void *userdata) {
    (void)stats;
    HostLoopCtx *ctx = (HostLoopCtx *)userdata;
    if (!platform_app_poll(ctx->app)) {
        return FALSE;
    }
    if (!ctx->headless) {
        platform_app_present(ctx->app);
        platform_sleep_ms(16);
    }
    return TRUE;
}

int main(int argc, char **argv) {
    const char *rom_path = "assets/nintendogs-dachshund-usa.nds";
    bool headless = false;
    u32 max_frames = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = true;
            if (max_frames == 0) {
                max_frames = 5;
            }
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = (u32)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    PlatformAppConfig cfg = {0};
#ifdef NINTENDOGS_RELEASE_BUILD
    cfg.title = "Nintendogs Decrypted";
#elif defined(NINTENDOGS_AP)
    cfg.title = "Nintendogs Decrypted (AP) | Dev";
#else
    cfg.title = "Nintendogs Decrypted | Dev";
#endif
    cfg.width = 1280;
    cfg.height = 720;
    cfg.layout = PLATFORM_LAYOUT_WIDESCREEN_PIP;
    cfg.headless = headless;

    PlatformApp *app = platform_app_create(&cfg);
    if (!app) {
        fprintf(stderr, "Failed to initialize platform shell.\n");
        return 1;
    }

    NITRO_HostBindPlatformApp(app);

    NdsRom *rom = nds_rom_open_file(rom_path);
    if (rom) {
        FS_HostMountRom(rom);
        const NdsRomHeader *h = nds_rom_header(rom);
        printf("Loaded ROM: '%s' [%s] (CRC16 %s, %u files, %u ARM9 overlays)\n",
               h->game_title, h->game_code,
               nds_rom_verify_header_crc(rom) ? "OK" : "MISMATCH",
               nds_rom_file_count(rom),
               nds_rom_arm9_overlay_count(rom));
    } else {
        printf("No retail .nds ROM found at '%s' (supply your own dump to boot).\n", rom_path);
    }

    HostLoopCtx ctx = {app, headless};
    game_set_host_frame_hook(host_frame_callback, &ctx);
    game_set_max_frames(max_frames);
    NitroMain();

    const GameEngineStats *st = game_get_stats();
    printf("NitroMain exited cleanly after %u frames (%u VBlanks, phase=%d).\n",
           st->frame_count, st->vblank_irq_count, (int)st->phase);

    FS_HostMountRom(NULL);
    NITRO_HostBindPlatformApp(NULL);
    if (rom) {
        nds_rom_close(rom);
    }
    platform_app_destroy(app);
    return 0;
}
