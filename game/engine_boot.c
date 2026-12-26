#include "game_boot.h"

#include <string.h>

/*
 * 64-bit-clean C port of the ADGE boot chain & core engine loop:
 *   main           (0x02000B24) -> NitroMain()
 *   func_0200303c  (0x0200303C) -> engine_system_init()
 *   func_0200313c  (0x0200313C) -> engine_hw_init()
 *   func_0200347c  (0x0200347C) -> engine_vblank_irq()
 *   func_020033f8  (0x020033F8) -> engine_hblank_irq()
 *   func_02002e60  (0x02002E60) -> engine_scene_run()
 *   func_0200412c  (0x0200412C) -> engine_frame_begin()
 *   func_02003fa4  (0x02003FA4) -> engine_frame_present_vblank()
 *   func_02003eec  (0x02003EEC) -> engine_frame_end()
 *   func_0210dafc  (0x0210DAFC) -> game_root_scene()
 *   func_021125bc  (0x021125BC) -> game_boot_state_machine()
 */

typedef s32 (*SceneEntryFn)(void *arg);

typedef struct SceneContext {
    u32 flags;
    s32 overlay_id; /* -1 if resident in main arm9 */
    SceneEntryFn entry;
    void *heap_main;
    void *heap_ext;
    void *heap_aux;
    struct SceneContext *parent;
} SceneContext;

static GameEngineStats g_stats = {0};
static SceneContext *g_current_scene = NULL;
static SceneContext g_root_scene_ctx = {0};

static GameHostFrameHook g_host_hook = NULL;
static void *g_host_hook_userdata = NULL;
static u32 g_max_frames = 0;
static BOOL g_stop_requested = FALSE;

static s32 g_main_brightness = 0;
static s32 g_sub_brightness = 0;
static s32 g_prev_main_brightness = 0;
static s32 g_prev_sub_brightness = 0;
static u64 g_frame_start_tick = 0;

void game_set_host_frame_hook(GameHostFrameHook hook, void *userdata) {
    g_host_hook = hook;
    g_host_hook_userdata = userdata;
}

void game_set_max_frames(u32 max_frames) {
    g_max_frames = max_frames;
}

const GameEngineStats *game_get_stats(void) {
    return &g_stats;
}

/* ADGE func_0200347c: VBlank IRQ handler */
static void engine_vblank_irq(void) {
    g_stats.vblank_irq_count++;
    OS_SetIrqCheckFlag(OS_IE_V_BLANK);
}

/* ADGE func_020033f8: HBlank IRQ handler */
static void engine_hblank_irq(void) {
    g_stats.hblank_irq_count++;
    OS_SetIrqCheckFlag(OS_IE_H_BLANK);
}

/* ADGE func_02002fc0 */
static void engine_scene_init(SceneContext *ctx, SceneEntryFn entry, s32 overlay_id) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->entry = entry;
    ctx->overlay_id = overlay_id;
}

/* ADGE func_02002f8c */
static void engine_scene_set_entry(SceneContext *ctx, SceneEntryFn entry) {
    ctx->entry = entry;
}

/* ADGE func_02002e60: Push scene context, load overlay, invoke entry, unload overlay */
static s32 engine_scene_run(SceneContext *ctx, void *arg) {
    ctx->parent = g_current_scene;
    g_current_scene = ctx;

    if (ctx->overlay_id >= 0) {
        FS_LoadOverlay(MI_PROCESSOR_ARM9, (u32)ctx->overlay_id);
        g_stats.active_overlay_id = ctx->overlay_id;
        g_stats.overlays_loaded_total++;
    }

    s32 result = 0;
    if (ctx->entry) {
        result = ctx->entry(arg);
    }

    if (ctx->overlay_id >= 0) {
        FS_UnloadOverlay(MI_PROCESSOR_ARM9, (u32)ctx->overlay_id);
        g_stats.active_overlay_id = ctx->parent ? ctx->parent->overlay_id : -1;
    }

    g_current_scene = ctx->parent;
    return result;
}

/* ADGE func_0200313c: NitroSDK hardware & IRQ init */
static void engine_hw_init(void) {
    OS_Init();
    OS_InitTick();
    OS_InitThread();
    g_stats.boot_tick = OS_GetTick();

    GX_Init();
    GX_DispOff();
    GXS_DispOff();
    G3X_Init();
    G3X_InitMtxStack();

    OS_SetIrqFunction(OS_IE_V_BLANK, engine_vblank_irq);
    OS_SetIrqFunction(OS_IE_H_BLANK, engine_hblank_irq);
    OS_EnableIrqMask(OS_IE_V_BLANK);
    OS_EnableIrqMask(OS_IE_H_BLANK);
    OS_EnableIrq();

    GX_VBlankIntr(TRUE);
    GX_HBlankIntr(TRUE);

    PM_Init();
    TP_Init();
    CARD_Init();
    RTC_Init();
    SND_Init();
    MIC_Init();
    FS_Init(FS_DMA_NOT_USE);
    FS_SetDefaultDMA(FS_DMA_NOT_USE);
}

/* ADGE func_0200303c: Engine & heap setup */
static void engine_system_init(void) {
    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.phase = GAME_PHASE_SYSTEM_INIT;
    g_stats.active_overlay_id = -1;
    g_stats.vblank_divider = 2; /* Vanilla DS 30 FPS (2 VBlanks per tick) */
    g_stop_requested = FALSE;

    engine_hw_init();

    void *lo = OS_GetMainArenaLo();
    void *hi = OS_GetMainArenaHi();
    OS_InitAlloc(OS_ARENA_MAIN, lo, hi, 4);
    OSHeapHandle h = OS_CreateHeap(OS_ARENA_MAIN, lo, hi);
    OS_SetCurrentHeap(OS_ARENA_MAIN, h);

    engine_scene_init(&g_root_scene_ctx, NULL, -1);
    g_stats.initialized = TRUE;
}

/* ADGE func_0200412c: Per-frame begin */
static void engine_frame_begin(void) {
    g_frame_start_tick = OS_GetTick();
    G3X_Reset();
    (void)PAD_Read();
    TPData tp;
    TP_RequestCalibratedSampling(&tp);
}

/* ADGE func_02003fa4: Flush 3D/2D, swap buffers, wait VBlanks, apply brightness */
static void engine_frame_present_vblank(void) {
    G3_SwapBuffers(GX_SORTMODE_AUTO, GX_BUFFERMODE_Z);
    for (u16 i = 0; i < g_stats.vblank_divider; ++i) {
        OS_WaitIrq(TRUE, OS_IE_V_BLANK);
    }
    if (g_prev_main_brightness != g_main_brightness) {
        GX_SetMasterBrightness(g_main_brightness);
        g_prev_main_brightness = g_main_brightness;
    }
    if (g_prev_sub_brightness != g_sub_brightness) {
        GXS_SetMasterBrightness(g_sub_brightness);
        g_prev_sub_brightness = g_sub_brightness;
    }
}

/* ADGE func_02003eec: Post-VBlank frame counter & host hook */
static void engine_frame_end(void) {
    (void)g_frame_start_tick;
    g_stats.frame_count++;
    if (g_host_hook) {
        if (!g_host_hook(&g_stats, g_host_hook_userdata)) {
            g_stop_requested = TRUE;
        }
    }
    if (g_max_frames > 0 && g_stats.frame_count >= g_max_frames) {
        g_stop_requested = TRUE;
    }
}

static void engine_step_one_frame(void) {
    engine_frame_begin();
    engine_frame_present_vblank();
    engine_frame_end();
}

/* Boot warning overlay scene (ov002) */
static s32 scene_boot_warning(void *arg) {
    (void)arg;
    g_stats.phase = GAME_PHASE_BOOT_WARNING;
    GX_DispOn();
    GXS_DispOn();
    engine_step_one_frame();
    return 0;
}

/* Nintendo logo overlay scene (ov009) */
static s32 scene_nintendo_logo(void *arg) {
    (void)arg;
    g_stats.phase = GAME_PHASE_NINTENDO_LOGO;
    engine_step_one_frame();
    return 0;
}

/* ADGE func_021125bc: Title / boot state machine */
static s32 game_boot_state_machine(void *arg) {
    (void)arg;
    /* Probe NitroFS for /Audio/sound_data.sdat (if a retail ROM is mounted) */
    FSFile f;
    FS_InitFile(&f);
    if (FS_OpenFile(&f, "/Audio/sound_data.sdat")) {
        g_stats.rom_audio_sdat_found = TRUE;
        FS_CloseFile(&f);
    }

    SceneContext sub;
    engine_scene_init(&sub, scene_boot_warning, 2); /* ov002 */
    engine_scene_run(&sub, NULL);
    if (g_stop_requested) {
        return 0;
    }

    engine_scene_init(&sub, scene_nintendo_logo, 9); /* ov009 */
    engine_scene_run(&sub, NULL);
    if (g_stop_requested) {
        return 0;
    }

    g_stats.phase = GAME_PHASE_TITLE_SCREEN;
    while (!g_stop_requested) {
        engine_step_one_frame();
    }
    return 0;
}

/* ADGE func_0210dafc: Top-level game loop */
static s32 game_root_scene(void *arg) {
    (void)arg;
    SceneContext boot_ctx;
    engine_scene_init(&boot_ctx, game_boot_state_machine, -1);
    engine_scene_run(&boot_ctx, NULL);
    return 0;
}

/* ADGE main (0x02000B24) / NitroMain */
void NitroMain(void) {
    engine_system_init();
    engine_scene_set_entry(&g_root_scene_ctx, game_root_scene);
    engine_scene_run(&g_root_scene_ctx, (void *)(uintptr_t)0xBEEF);
}
