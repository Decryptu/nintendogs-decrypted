#include "compositor.h"
#include "ds_2d.h"
#include "ds_3d.h"
#include "ds_audio.h"
#include "editions.h"
#include "game_boot.h"
#include "nds_rom.h"
#include "nitro.h"
#include "pc_config_io.h"
#include "pc_options.h"
#include "platform_app.h"
#include "rom_scene_loader.h"
#include "scene_runtime.h"
#include "sseq_player.h"
#ifdef NINTENDOGS_AP
#include "ap_bridge.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_usage(const char *argv0) {
    printf("Usage: %s [--rom <path.nds>] [--headless] [--frames <N>] [--list-fs <dir>] [--layout stacked|side|pip]\n", argv0);
}

typedef struct HostLoopCtx {
    PlatformApp *app;
    PcEnhancementConfig pc_cfg;
    PcFramePacer pacer;
    SceneRuntime runtime;
    int active_sseq_idx;
    bool rom_mounted;
#ifdef NINTENDOGS_AP
    ApBridgeHandle *ap;
#endif
    uint64_t last_time_us;
    int width;
    int height;
    bool headless;
} HostLoopCtx;

static SseqPlayer g_bgm_player;

static void host_audio_callback(int16_t *stereo_frames, size_t frame_count, void *userdata) {
    ds_audio_mix((DsAudioMixer *)userdata, stereo_frames, frame_count);
    sseq_player_mix_additive(&g_bgm_player, stereo_frames, frame_count);
}

static void host_mic_callback(const int16_t *mono_samples, size_t sample_count, void *userdata) {
    ds_mic_push_samples((DsMicState *)userdata, mono_samples, sample_count);
}

#ifdef NINTENDOGS_AP
static void ap_toast_cb(const char *text, void *ud) {
    scene_runtime_show_toast((SceneRuntime *)ud, text);
}
#endif

static BOOL host_frame_callback(const GameEngineStats *stats, void *userdata) {
    (void)stats;
    HostLoopCtx *ctx = (HostLoopCtx *)userdata;
    if (!platform_app_poll(ctx->app)) {
        return FALSE;
    }

    uint64_t now = platform_time_us();
    double dt = (ctx->last_time_us > 0) ? ((double)(now - ctx->last_time_us) / 1000000.0) : (1.0 / 60.0);
    ctx->last_time_us = now;
    pc_pacer_advance(&ctx->pacer, dt);

    PlatformInputState in;
    platform_app_get_input(ctx->app, &in);
    scene_runtime_update(&ctx->runtime, &in, &ctx->pc_cfg, (float)dt);
    if (ctx->runtime.bgm_mute_dirty) {
        sseq_player_set_muted(&g_bgm_player, ctx->runtime.bgm_muted);
        ctx->runtime.bgm_mute_dirty = false;
    }
    if (ctx->rom_mounted && ctx->runtime.requested_sseq_idx != ctx->active_sseq_idx) {
        ctx->active_sseq_idx = ctx->runtime.requested_sseq_idx;
        rom_load_sdat_sseq((uint32_t)ctx->active_sseq_idx, &g_bgm_player);
    }
#ifdef NINTENDOGS_AP
    if (ctx->ap) {
        if (ctx->runtime.ap_hint_requested) {
            ap_bridge_request_hint(ctx->ap, "Flying Disc");
            ctx->runtime.ap_hint_requested = false;
        }
        ap_bridge_poll(ctx->ap, ap_toast_cb, &ctx->runtime);
        ApHudStatus ahs;
        ap_bridge_get_hud_status(ctx->ap, &ahs);
        scene_runtime_set_ap_hud(&ctx->runtime, ahs.active, ahs.is_solo,
                                 ahs.disc_permits, ahs.agility_permits,
                                 ahs.obedience_permits, ahs.checked_locations,
                                 ahs.goal_done);
    }
#endif

    /* Render both DS 2D engines (with BG0 3D composited when active). */
    Ds2dEngine *eng_main = ds2d_get_engine(0);
    Ds2dEngine *eng_sub = ds2d_get_engine(1);
    ds2d_engine_render(eng_main);
    ds2d_engine_render(eng_sub);

    if (!ctx->headless) {
        /* Engine 0 = Primary/Bottom screen, Engine 1 = Secondary/Top screen. */
        ds_compositor_present_gl(&ctx->pc_cfg.compositor,
                                 ctx->width, ctx->height,
                                 eng_sub->framebuffer, DS_SCREEN_WIDTH, DS_SCREEN_HEIGHT,
                                 eng_main->framebuffer, DS_SCREEN_WIDTH, DS_SCREEN_HEIGHT);
        DsCompositorLayout lay;
        ds_compositor_compute_layout(&ctx->pc_cfg.compositor, ctx->width, ctx->height, &lay);
        float asp = pc_options_get_aspect(&ctx->pc_cfg, ctx->width, ctx->height);
        scene_runtime_render_gl_3d(&ctx->runtime, &lay, ctx->height, asp);
        scene_runtime_render_gl_hud(&ctx->runtime, ctx->width, ctx->height);
        platform_app_present(ctx->app);
        platform_sleep_ms(ctx->pc_cfg.target_fps >= 60 ? 16u : 33u);
    }
    return TRUE;
}

static void list_nitrofs_dir(const NdsRom *rom, const char *dir_path) {
    uint16_t dir_id = nds_rom_find_dir(rom, dir_path);
    if (dir_id == 0) {
        printf("NitroFS directory not found: '%s'\n", dir_path);
        return;
    }
    NdsDirEntry entries[256];
    size_t total = nds_rom_list_dir(rom, dir_id, entries, 256);
    printf("NitroFS '%s' (dir_id=0x%04X, %zu entries):\n", dir_path, dir_id, total);
    size_t shown = (total < 256) ? total : 256;
    for (size_t i = 0; i < shown; ++i) {
        if (entries[i].is_directory) {
            printf("  [DIR ] %s/ (0x%04X)\n", entries[i].name, entries[i].id);
        } else {
            NdsFileInfo fi;
            uint32_t sz = nds_rom_get_file_by_id(rom, entries[i].id, &fi) ? fi.size : 0u;
            printf("  [FILE] %-32s (id=%4u, %8u bytes)\n", entries[i].name, entries[i].id, sz);
        }
    }
}

int main(int argc, char **argv) {
    const char *rom_path = "assets/nintendogs-dachshund-usa.nds";
    const char *list_fs_path = NULL;
    bool headless = false;
    u32 max_frames = 0;
#ifdef NINTENDOGS_AP
    bool ap_solo = false;
    uint64_t ap_solo_seed = 424242ULL;
    const char *ap_host_port = NULL;
    const char *ap_slot = NULL;
    const char *ap_pass = NULL;
#endif

    PcRuntimePrefs prefs;
    pc_prefs_default(&prefs);
    pc_prefs_load_ini("nintendogs.ini", &prefs);
    PcEnhancementConfig pc_cfg = prefs.enh;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            headless = true;
            if (max_frames == 0) max_frames = 5;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = (u32)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--list-fs") == 0) {
            list_fs_path = (i + 1 < argc && argv[i + 1][0] != '-') ? argv[++i] : "/";
        } else if (strcmp(argv[i], "--layout") == 0 && i + 1 < argc) {
            const char *lay = argv[++i];
            if (strcmp(lay, "stacked") == 0) pc_cfg.compositor.layout = PLATFORM_LAYOUT_STACKED;
            else if (strcmp(lay, "side") == 0) pc_cfg.compositor.layout = PLATFORM_LAYOUT_SIDE_BY_SIDE;
            else pc_cfg.compositor.layout = PLATFORM_LAYOUT_WIDESCREEN_PIP;
#ifdef NINTENDOGS_AP
        } else if (strcmp(argv[i], "--ap-solo") == 0) {
            ap_solo = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                ap_solo_seed = strtoull(argv[++i], NULL, 10);
            }
        } else if (strcmp(argv[i], "--ap-connect") == 0 && i + 2 < argc) {
            ap_host_port = argv[++i];
            ap_slot = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                ap_pass = argv[++i];
            }
#endif
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    NdsRom *rom = nds_rom_open_file(rom_path);
    if (rom) {
        const NdsRomHeader *h = nds_rom_header(rom);
        NintendogsEditionInfo ed;
        bool known = nds_detect_edition(h, &ed);
        printf("Loaded ROM: '%s' [%s] - %s (CRC16 %s, %u files, %u ARM9 overlays)\n",
               h->game_title, h->game_code,
               known ? ed.display_name : "Unknown Edition",
               nds_rom_verify_header_crc(rom) ? "OK" : "MISMATCH",
               nds_rom_file_count(rom),
               nds_rom_arm9_overlay_count(rom));
        if (list_fs_path) {
            list_nitrofs_dir(rom, list_fs_path);
            nds_rom_close(rom);
            return 0;
        }
    } else {
        printf("No retail .nds ROM found at '%s' (supply your own dump to boot).\n", rom_path);
        if (list_fs_path) return 1;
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
    cfg.layout = pc_cfg.compositor.layout;
    cfg.headless = headless;

    PlatformApp *app = platform_app_create(&cfg);
    if (!app) {
        fprintf(stderr, "Failed to initialize platform shell.\n");
        if (rom) nds_rom_close(rom);
        return 1;
    }

    NITRO_HostBindPlatformApp(app);
    sseq_player_init(&g_bgm_player, DS_AUDIO_SAMPLE_RATE);
    sseq_player_set_muted(&g_bgm_player, prefs.bgm_muted);
    platform_app_audio_start(app, DS_AUDIO_SAMPLE_RATE, host_audio_callback, ds_audio_get_mixer());
    platform_app_mic_start(app, 8000u, host_mic_callback, ds_mic_get_state());
    if (rom) {
        FS_HostMountRom(rom);
        RomSceneSummary rs = rom_load_title_scene();
        bool bgm_ok = rom_load_sdat_sseq(0, &g_bgm_player);
        printf("Retail Assets: title_00=%s (%u colors), title_bg_00=%s (%u colors), sound_data.sdat=%s (%u FAT, BGM SEQ[0]=%s)\n",
               rs.title_main_loaded ? "OK" : "N/A", rs.title_main_colors,
               rs.title_sub_loaded ? "OK" : "N/A", rs.title_sub_colors,
               rs.sdat_loaded ? "OK" : "N/A", rs.sdat_fat_entries,
               bgm_ok ? "OK" : "N/A");
    }
    pc_options_apply(&pc_cfg, cfg.width, cfg.height);

    HostLoopCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.app = app;
    ctx.pc_cfg = pc_cfg;
    ctx.active_sseq_idx = 0;
    ctx.rom_mounted = (rom != NULL);
    pc_pacer_init(&ctx.pacer);
    scene_runtime_init(&ctx.runtime, rom != NULL);
#ifdef NINTENDOGS_AP
    if (ap_solo) {
        ctx.ap = ap_bridge_create(&ctx.runtime.gs);
        if (ctx.ap) ap_bridge_start_solo(ctx.ap, ap_solo_seed);
    } else if (ap_host_port && ap_slot) {
        char host_buf[256];
        uint16_t port = 38281;
        const char *colon = strchr(ap_host_port, ':');
        if (colon) {
            size_t hlen = (size_t)(colon - ap_host_port);
            if (hlen >= sizeof(host_buf)) hlen = sizeof(host_buf) - 1;
            memcpy(host_buf, ap_host_port, hlen);
            host_buf[hlen] = '\0';
            port = (uint16_t)strtoul(colon + 1, NULL, 10);
        } else {
            strncpy(host_buf, ap_host_port, sizeof(host_buf) - 1);
            host_buf[sizeof(host_buf) - 1] = '\0';
        }
        ctx.ap = ap_bridge_create(&ctx.runtime.gs);
        if (ctx.ap && !ap_bridge_connect_live(ctx.ap, host_buf, port, ap_slot, ap_pass, true)) {
            printf("[AP] Live connection to %s:%u failed.\n", host_buf, port);
        }
    }
#endif
    ctx.last_time_us = platform_time_us();
    ctx.width = cfg.width;
    ctx.height = cfg.height;
    ctx.headless = headless;

    game_set_host_frame_hook(host_frame_callback, &ctx);
    game_set_max_frames(max_frames);
    NitroMain();

    const GameEngineStats *st = game_get_stats();
    printf("NitroMain exited cleanly after %u frames (%u VBlanks, phase=%d).\n",
           st->frame_count, st->vblank_irq_count, (int)st->phase);

#ifdef NINTENDOGS_AP
    if (ctx.ap) ap_bridge_destroy(ctx.ap);
#endif
    scene_runtime_shutdown(&ctx.runtime);
    platform_app_mic_stop(app);
    platform_app_audio_stop(app);
    sseq_player_shutdown(&g_bgm_player);
    FS_HostMountRom(NULL);
    NITRO_HostBindPlatformApp(NULL);
    if (rom) nds_rom_close(rom);
    platform_app_destroy(app);
    return 0;
}
