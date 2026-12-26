#include "adge_decomp.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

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

void adge_dog_ai_init(AdgeDogAi *ai, uint32_t seed) {
    if (!ai) return;
    memset(ai, 0, sizeof(*ai));
    ai->state = ADGE_DOG_AI_IDLE;
    ai->state_timer = 3.5f;
    ai->rng_state = seed ? seed : 0x51A7F00Du;
}

int adge_dog_ai_step(AdgeDogAi *ai, float dt_sec, int hunger, int affection,
                     bool toy_active, bool being_petted) {
    if (!ai) return 0;

    if (being_petted) {
        ai->state = ADGE_DOG_AI_HAPPY_JUMP;
        ai->state_timer = 1.6f;
        ai->target_yaw_deg = 0.0f;
    } else if (toy_active) {
        ai->state = ADGE_DOG_AI_PLAY_EXCITED;
        ai->state_timer = 2.0f;
    } else {
        ai->state_timer -= dt_sec;
        if (ai->state_timer <= 0.0f) {
            uint32_t r = adge_rng_next(&ai->rng_state) % 100u;
            if (hunger < 30 && r < 45u) {
                ai->state = ADGE_DOG_AI_LIE_REST;
                ai->state_timer = 4.5f;
            } else if (r < 30u) {
                ai->state = ADGE_DOG_AI_SIT_WAIT;
                ai->state_timer = 4.0f;
                ai->target_yaw_deg = 0.0f;
            } else if (r < 60u) {
                ai->state = ADGE_DOG_AI_WANDER;
                ai->state_timer = 3.2f;
                ai->target_yaw_deg = (float)((int)(adge_rng_next(&ai->rng_state) % 90u) - 45);
            } else if (affection >= 200 && r < 80u) {
                ai->state = ADGE_DOG_AI_HAPPY_JUMP;
                ai->state_timer = 2.4f;
                ai->target_yaw_deg = 0.0f;
            } else {
                ai->state = ADGE_DOG_AI_IDLE;
                ai->state_timer = 3.0f;
            }
        }
    }

    /* Critically-damped yaw turn toward target_yaw_deg */
    float diff = ai->target_yaw_deg - ai->current_yaw_deg;
    ai->current_yaw_deg += diff * (dt_sec * 3.5f > 1.0f ? 1.0f : dt_sec * 3.5f);

    /* Map AI state to our 9 retail NSBCA clips (0..5 hop/jump, 6 sit, 7 down, 8 lie) */
    switch (ai->state) {
    case ADGE_DOG_AI_SIT_WAIT:     return 6;
    case ADGE_DOG_AI_LIE_REST:     return 8;
    case ADGE_DOG_AI_HAPPY_JUMP:   return 1;
    case ADGE_DOG_AI_PLAY_EXCITED: return 2;
    case ADGE_DOG_AI_WANDER:       return 0;
    default:                       return 0;
    }
}

bool adge_dog_ai_pet_stroke(AdgeDogAi *ai, bool touch_down, uint16_t tx, uint16_t ty) {
    if (!ai) return false;
    if (!touch_down) {
        ai->was_touching = false;
        ai->pet_stroke_accum *= 0.85f;
        return false;
    }
    bool burst = false;
    if (ai->was_touching) {
        float dx = (float)tx - (float)ai->last_touch_x;
        float dy = (float)ty - (float)ai->last_touch_y;
        float dist = sqrtf(dx * dx + dy * dy);
        /* Reward gentle continuous strokes (ignore wild jumps) */
        if (dist >= 1.5f && dist <= 40.0f) {
            ai->pet_stroke_accum += dist;
            if (ai->pet_stroke_accum >= 42.0f) {
                ai->pet_stroke_accum = 0.0f;
                burst = true;
            }
        }
    }
    ai->last_touch_x = tx;
    ai->last_touch_y = ty;
    ai->was_touching = true;
    return burst;
}

const char *adge_dog_ai_state_name(AdgeDogAiState st) {
    switch (st) {
    case ADGE_DOG_AI_IDLE:         return "CURIOUS";
    case ADGE_DOG_AI_WANDER:       return "EXPLORING";
    case ADGE_DOG_AI_SIT_WAIT:     return "SITTING";
    case ADGE_DOG_AI_HAPPY_JUMP:   return "EXCITED!";
    case ADGE_DOG_AI_PLAY_EXCITED: return "PLAYFUL!";
    case ADGE_DOG_AI_LIE_REST:     return "RESTING";
    default:                       return "HAPPY";
    }
}
