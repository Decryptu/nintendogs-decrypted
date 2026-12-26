#ifndef NINTENDOGS_GAME_BOOT_H
#define NINTENDOGS_GAME_BOOT_H

#include "nitro.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GameBootPhase {
    GAME_PHASE_UNINITIALIZED = 0,
    GAME_PHASE_SYSTEM_INIT = 1,
    GAME_PHASE_BOOT_WARNING = 2, /* ov002 */
    GAME_PHASE_NINTENDO_LOGO = 3, /* ov009 */
    GAME_PHASE_TITLE_SCREEN = 4,
    GAME_PHASE_KENNEL_MAIN = 5   /* ov003 */
} GameBootPhase;

typedef struct GameEngineStats {
    BOOL initialized;
    GameBootPhase phase;
    u32 frame_count;
    u32 vblank_irq_count;
    u32 hblank_irq_count;
    u16 vblank_divider; /* 2 = vanilla 30 FPS, 1 = 60 FPS */
    s32 active_overlay_id;
    u32 overlays_loaded_total;
    u64 boot_tick;
    BOOL rom_audio_sdat_found;
} GameEngineStats;

/* Optional host frame hook called once per frame (return FALSE to stop NitroMain cleanly). */
typedef BOOL (*GameHostFrameHook)(const GameEngineStats *stats, void *userdata);

void game_set_host_frame_hook(GameHostFrameHook hook, void *userdata);
void game_set_max_frames(u32 max_frames); /* 0 = unlimited */
const GameEngineStats *game_get_stats(void);

/* Entry point corresponding to ADGE NitroMain (main @ 0x02000B24). */
void NitroMain(void);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_BOOT_H */
