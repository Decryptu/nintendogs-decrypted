#include "adge_decomp.h"

#include <stddef.h>

static const AdgeOverlayMeta kAdgeOverlays[] = {
    {ADGE_OV_BOOT_INTRO,  "ov002_boot",     NULL},
    {ADGE_OV_KENNEL_CORE, "ov003_home",     "/Field/Fld_Room1.nsbmd"},
    {ADGE_OV_WALK_MAP,    "ov004_walk",     "/Field/Fld_Park1.nsbmd"},
    {ADGE_OV_BATH_GROOM,  "ov005_bath",     "/Field/Bath_room.nsbmd"},
    {ADGE_OV_AGILITY,     "ov006_agility",  "/Field/GP_Arena1.nsbmd"},
    {ADGE_OV_BARK_MODE,   "ov007_bark",     NULL},
    {ADGE_OV_TITLE_MENU,  "ov009_title",    NULL},
    {ADGE_OV_ROOM_ITEMS,  "ov019_shop",     "/Field/Fld_Room1.nsbmd"},
};

const AdgeOverlayMeta *adge_get_overlay_meta(uint32_t overlay_id) {
    size_t n = sizeof(kAdgeOverlays) / sizeof(kAdgeOverlays[0]);
    for (size_t i = 0; i < n; ++i) {
        if (kAdgeOverlays[i].overlay_id == overlay_id) {
            return &kAdgeOverlays[i];
        }
    }
    return NULL;
}

uint32_t adge_rng_next(uint32_t *state) {
    if (!state) return 0u;
    *state = (*state * 1664525u) + 1013904223u;
    return (*state >> 16) & 0x7FFFu;
}
