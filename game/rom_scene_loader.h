#ifndef NINTENDOGS_GAME_ROM_SCENE_LOADER_H
#define NINTENDOGS_GAME_ROM_SCENE_LOADER_H

#include <stdbool.h>
#include <stdint.h>

#include "nsbca.h"
#include "nsbmd.h"
#include "sseq_player.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RomSceneSummary {
    bool title_main_loaded;
    bool title_sub_loaded;
    bool sdat_loaded;
    uint32_t sdat_fat_entries;
    uint32_t title_main_colors;
    uint32_t title_sub_colors;
} RomSceneSummary;

/* Load a Nitro 2D NARC (containing NCLR + NCGR + NSCR, optionally LZ77-compressed)
 * directly into DS 2D Engine A (engine_id=0) or Engine B (engine_id=1) on BG1. */
bool rom_load_2d_narc_to_engine(const char *nitrofs_path, int engine_id, uint32_t *out_color_count);

/* Load a Nitro 3D NSBMD directly from NitroFS (either a standalone .nsbmd or a BMD0 inside a .narc). */
bool rom_load_nsbmd_model(const char *nitrofs_path, NsbmdModel *out_model);

/* Load a Nitro NSBCA animation from a NARC subfile (e.g. /Dog/Anm/Keep.narc subfile 4 = 'hop_h'). */
bool rom_load_nsbca_from_narc(const char *narc_path, uint32_t subfile_idx, NsbcaAnim *out_anim);

/* Load a standalone Nitro NSBCA animation directly from NitroFS (e.g. /Dog/Anm/Load/A_L_sit_a.nsbca). */
bool rom_load_nsbca_file(const char *nitrofs_path, NsbcaAnim *out_anim);

/* Extract and decode a real SWAV audio sample from /Audio/sound_data.sdat (caller frees *out_pcm). */
bool rom_load_sdat_swav(uint32_t swar_idx, uint32_t sample_idx,
                        int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate);

/* Load a real SSEQ music sequence from /Audio/sound_data.sdat into an SseqPlayer. */
bool rom_load_sdat_sseq(uint32_t seq_idx, SseqPlayer *out_player);

/* Load the retail Nintendogs Title Screen 2D assets and verify /Audio/sound_data.sdat. */
RomSceneSummary rom_load_title_scene(void);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_ROM_SCENE_LOADER_H */
