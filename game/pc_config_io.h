#ifndef NINTENDOGS_GAME_PC_CONFIG_IO_H
#define NINTENDOGS_GAME_PC_CONFIG_IO_H

#include <stdbool.h>
#include "pc_options.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PcRuntimePrefs {
    PcEnhancementConfig enh;
    bool bgm_muted;
} PcRuntimePrefs;

void pc_prefs_default(PcRuntimePrefs *prefs);
bool pc_prefs_load_ini(const char *path, PcRuntimePrefs *prefs);
bool pc_prefs_save_ini(const char *path, const PcRuntimePrefs *prefs);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_PC_CONFIG_IO_H */
