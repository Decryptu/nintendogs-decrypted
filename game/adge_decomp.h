#ifndef NINTENDOGS_GAME_ADGE_DECOMP_H
#define NINTENDOGS_GAME_ADGE_DECOMP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clean-room 64-bit-safe descriptors matching the ADGE ARM9 overlay map (ov000..ov029). */
typedef enum AdgeOverlayId {
    ADGE_OV_BOOT_INTRO   = 2,  /* ov002: Boot / Nintendo logo / save check */
    ADGE_OV_KENNEL_CORE  = 3,  /* ov003: Kennel / Home room / dog AI / care (255 KB) */
    ADGE_OV_WALK_MAP     = 4,  /* ov004: Neighborhood walk & map route (81 KB) */
    ADGE_OV_BATH_GROOM   = 5,  /* ov005: Bathing & shampoo minigame (48 KB) */
    ADGE_OV_AGILITY      = 6,  /* ov006: Agility trial arena (40 KB) */
    ADGE_OV_BARK_MODE    = 7,  /* ov007: Wireless Bark Mode (17 KB, replaced by AP) */
    ADGE_OV_TITLE_MENU   = 9,  /* ov009: Title screen & main menu */
    ADGE_OV_ROOM_ITEMS   = 19, /* ov019: Interior renovations & supplies shop (20 KB) */
} AdgeOverlayId;

typedef struct AdgeOverlayMeta {
    uint32_t overlay_id;
    const char *name;
    const char *primary_field_nsbmd;
} AdgeOverlayMeta;

const AdgeOverlayMeta *adge_get_overlay_meta(uint32_t overlay_id);

/* Retail ADGE linear-congruential RNG helper (deterministic 32-bit state). */
uint32_t adge_rng_next(uint32_t *state);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_ADGE_DECOMP_H */
