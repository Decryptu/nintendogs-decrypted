#ifndef NINTENDOGS_PLATFORM_FS_EDITIONS_H
#define NINTENDOGS_PLATFORM_FS_EDITIONS_H

#include <stdbool.h>
#include <stdint.h>

#include "nds_rom.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum NintendogsEditionId {
    EDITION_UNKNOWN = 0,
    EDITION_DACHSHUND,
    EDITION_CHIHUAHUA,
    EDITION_LABRADOR,
    EDITION_SHIBA,
    EDITION_DALMATIAN,
    EDITION_BEST_FRIENDS
} NintendogsEditionId;

typedef enum NintendogsRegion {
    REGION_UNKNOWN = 0,
    REGION_USA,
    REGION_EUR,
    REGION_JPN
} NintendogsRegion;

typedef struct NintendogsEditionInfo {
    NintendogsEditionId id;
    NintendogsRegion region;
    const char *game_code;
    const char *display_name;
    const char *starter_breeds[6];
} NintendogsEditionInfo;

/* Detect edition from a 4-char DS game code (e.g. "ADGE", "AD3E", "AD2E", "AD5E", "AD6E"). */
bool nds_detect_edition_by_code(const char game_code[4], NintendogsEditionInfo *out);

/* Detect edition from a parsed NdsRomHeader. */
bool nds_detect_edition(const NdsRomHeader *hdr, NintendogsEditionInfo *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_FS_EDITIONS_H */
