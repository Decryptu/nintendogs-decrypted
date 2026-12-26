#ifndef NINTENDOGS_GAME_ADGE_DECOMP_H
#define NINTENDOGS_GAME_ADGE_DECOMP_H

#include <stdbool.h>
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

/* ov003 Home Room Dog AI Behavior State Machine */
typedef enum AdgeDogAiState {
    ADGE_DOG_AI_IDLE = 0,
    ADGE_DOG_AI_WANDER,
    ADGE_DOG_AI_SIT_WAIT,
    ADGE_DOG_AI_HAPPY_JUMP,
    ADGE_DOG_AI_PLAY_EXCITED,
    ADGE_DOG_AI_LIE_REST
} AdgeDogAiState;

typedef struct AdgeDogAi {
    AdgeDogAiState state;
    float state_timer;
    float target_yaw_deg;
    float current_yaw_deg;
    float pet_stroke_accum;
    uint16_t last_touch_x;
    uint16_t last_touch_y;
    bool was_touching;
    uint32_t rng_state;
} AdgeDogAi;

const AdgeOverlayMeta *adge_get_overlay_meta(uint32_t overlay_id);

/* Retail ADGE linear-congruential RNG helper (deterministic 32-bit state). */
uint32_t adge_rng_next(uint32_t *state);

/* Dog AI lifecycle & per-frame tick (returns recommended NSBCA clip index 0..8). */
void adge_dog_ai_init(AdgeDogAi *ai, uint32_t seed);
int  adge_dog_ai_step(AdgeDogAi *ai, float dt_sec, int hunger, int affection,
                      bool toy_active, bool being_petted);

/* Petting stroke physics: returns true when a continuous gentle stylus/mouse stroke
 * completes a happiness burst (rewards affection & sparkle). */
bool adge_dog_ai_pet_stroke(AdgeDogAi *ai, bool touch_down, uint16_t tx, uint16_t ty);

const char *adge_dog_ai_state_name(AdgeDogAiState st);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_ADGE_DECOMP_H */
