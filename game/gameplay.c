#include "gameplay.h"
#include "nitro/card.h"

#include <string.h>

static GameEventHooks g_hooks = {0};

/* Location ID bases (aligned with M5 Archipelago spec) */
#define LOC_BASE_CONTEST      1000u
#define LOC_BASE_WALK_BOX     2000u
#define LOC_BASE_TRICK        3000u
#define LOC_BASE_TP_MILESTONE 4000u
#define LOC_BASE_SHOP         4100u
#define GAME_MAX_WALK_BOX_LOCS 15u
#define GAME_MAX_SHOP_LOCS     6u

static void emit_location(uint32_t loc_id) {
    if (g_hooks.on_location_checked) {
        g_hooks.on_location_checked(loc_id, g_hooks.userdata);
    }
}

static void add_trainer_points(GameState *gs, uint32_t pts) {
    uint32_t before = gs->trainer_points;
    gs->trainer_points += pts;

    /* Check TP milestones (1000, 2000, 4000, 8000, 14000, 20000) and unlock all 20 breeds */
    static const uint32_t kMilestones[6] = {1000u, 2000u, 4000u, 8000u, 14000u, 20000u};
    static const uint32_t kMilestoneBreedMasks[6] = {
        (1u << 6)  | (1u << 7),
        (1u << 8)  | (1u << 9),
        (1u << 10) | (1u << 11),
        (1u << 12) | (1u << 13) | (1u << 14),
        (1u << 15) | (1u << 16) | (1u << 17),
        (1u << 18) | (1u << 19)
    };
    for (uint32_t i = 0; i < 6u; ++i) {
        if (before < kMilestones[i] && gs->trainer_points >= kMilestones[i]) {
            emit_location(LOC_BASE_TP_MILESTONE + i);
            gs->unlocked_breeds_mask |= kMilestoneBreedMasks[i];
        }
    }
}

void game_set_hooks(const GameEventHooks *hooks) {
    if (hooks) g_hooks = *hooks;
    else memset(&g_hooks, 0, sizeof(g_hooks));
}

void game_state_sanitize(GameState *gs) {
    if (!gs) return;
    gs->magic = GAME_SAVE_MAGIC;
    gs->version = GAME_SAVE_VERSION;
    if (gs->active_interior >= 8u) gs->active_interior = 0u;
    if (gs->unlocked_breeds_mask == 0u) gs->unlocked_breeds_mask = 0x3Fu;
    int first_active = -1;
    for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
        GameDog *d = &gs->dogs[i];
        d->name[GAME_MAX_DOG_NAME - 1] = '\0';
        if (d->breed_id >= GAME_BREED_COUNT) d->breed_id = (uint8_t)(d->breed_id % GAME_BREED_COUNT);
        if (d->hunger < 0) d->hunger = 0; else if (d->hunger > 100) d->hunger = 100;
        if (d->thirst < 0) d->thirst = 0; else if (d->thirst > 100) d->thirst = 100;
        if (d->cleanliness < 0) d->cleanliness = 0; else if (d->cleanliness > 100) d->cleanliness = 100;
        if (d->affection < 0) d->affection = 0; else if (d->affection > 1000) d->affection = 1000;
        if (d->stamina < 0) d->stamina = 0; else if (d->stamina > 100) d->stamina = 100;
        if (d->active && first_active < 0) first_active = i;
    }
    if (gs->selected_dog < 0 || gs->selected_dog >= GAME_MAX_HOME_DOGS ||
        !gs->dogs[gs->selected_dog].active) {
        gs->selected_dog = first_active;
    }
}

void game_state_init(GameState *gs) {
    if (!gs) return;
    memset(gs, 0, sizeof(*gs));
    gs->magic = GAME_SAVE_MAGIC;
    gs->version = GAME_SAVE_VERSION;
    gs->cash = 1000u; /* Standard starter funds */
    gs->unlocked_breeds_mask = 0x3Fu; /* 6 starter breeds for Dachshund & Friends (ADGE) */
    gs->inventory[0] = 5u; /* Dry Food */
    gs->inventory[1] = 5u; /* Water */
    gs->inventory[10] = 1u; /* Tennis Ball */
    gs->inventory[11] = 1u; /* Flying Disc */
    gs->selected_dog = -1;
}

int game_adopt_puppy(GameState *gs, uint8_t breed_id, const char *name) {
    if (!gs || !name || name[0] == '\0' || breed_id >= GAME_BREED_COUNT) return -1;
    if ((gs->unlocked_breeds_mask & (1u << breed_id)) == 0u) return -1;

    int slot = -1;
    for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
        if (!gs->dogs[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return -1;

    GameDog *d = &gs->dogs[slot];
    memset(d, 0, sizeof(*d));
    d->active = true;
    d->breed_id = breed_id;
    strncpy(d->name, name, GAME_MAX_DOG_NAME - 1);
    d->name[GAME_MAX_DOG_NAME - 1] = '\0';
    d->hunger = 75;
    d->thirst = 75;
    d->cleanliness = 90;
    d->affection = 100;
    d->stamina = 100;

    if (gs->selected_dog < 0) gs->selected_dog = slot;
    add_trainer_points(gs, 50u);
    return slot;
}

static GameDog *get_dog(GameState *gs, int idx) {
    if (!gs || idx < 0 || idx >= GAME_MAX_HOME_DOGS) return NULL;
    if (!gs->dogs[idx].active) return NULL;
    return &gs->dogs[idx];
}

bool game_pet_dog(GameState *gs, int dog_idx, float intensity) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d) return false;
    int gain = (intensity > 0.5f) ? 15 : 8;
    d->affection += (int16_t)gain;
    if (d->affection > 1000) d->affection = 1000;
    add_trainer_points(gs, 10u);
    return true;
}

bool game_feed_dog(GameState *gs, int dog_idx, uint8_t item_id) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d || item_id >= GAME_ITEM_SLOTS || gs->inventory[item_id] == 0u) return false;
    gs->inventory[item_id]--;
    d->hunger += 35;
    if (d->hunger > 100) d->hunger = 100;
    d->affection += 10;
    if (d->affection > 1000) d->affection = 1000;
    add_trainer_points(gs, 15u);
    return true;
}

bool game_give_water(GameState *gs, int dog_idx) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d) return false;
    d->thirst = 100;
    add_trainer_points(gs, 10u);
    return true;
}

bool game_brush_dog(GameState *gs, int dog_idx) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d) return false;
    d->cleanliness += 20;
    if (d->cleanliness > 100) d->cleanliness = 100;
    d->affection += 12;
    if (d->affection > 1000) d->affection = 1000;
    add_trainer_points(gs, 12u);
    return true;
}

bool game_wash_dog(GameState *gs, int dog_idx) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d) return false;
    d->cleanliness = 100;
    d->affection += 15;
    if (d->affection > 1000) d->affection = 1000;
    add_trainer_points(gs, 20u);
    return true;
}

bool game_play_toy(GameState *gs, int dog_idx, uint8_t toy_item_id) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d || toy_item_id >= GAME_ITEM_SLOTS || gs->inventory[toy_item_id] == 0u) return false;
    d->affection += 20;
    if (d->affection > 1000) d->affection = 1000;
    d->stamina = (d->stamina > 10) ? (int16_t)(d->stamina - 10) : 0;
    add_trainer_points(gs, 25u);
    return true;
}

bool game_perform_trick(GameState *gs, int dog_idx, DsVoiceCommand cmd) {
    GameDog *d = get_dog(gs, dog_idx);
    if (!d || cmd <= DS_VOICE_CMD_NONE || cmd >= DS_VOICE_CMD_COUNT) return false;
    int trick_idx = (int)cmd - 1;
    if (trick_idx < 0 || trick_idx >= GAME_TRICK_COUNT) return false;

    uint8_t prev = d->trick_level[trick_idx];
    if (d->trick_level[trick_idx] < 3u) {
        d->trick_level[trick_idx]++;
    }
    d->affection += 15;
    if (d->affection > 1000) d->affection = 1000;
    add_trainer_points(gs, 30u);

    if (prev < 3u && d->trick_level[trick_idx] == 3u) {
        emit_location(LOC_BASE_TRICK + (uint32_t)trick_idx);
    }
    return true;
}

bool game_poll_mic_trick(GameState *gs, int dog_idx) {
    DsVoiceCommand cmd = ds_mic_consume_voice_command(ds_mic_get_state());
    if (cmd == DS_VOICE_CMD_NONE) return false;
    return game_perform_trick(gs, dog_idx, cmd);
}

GameWalkResult game_go_walk(GameState *gs, int dog_idx, uint32_t route_seed) {
    GameWalkResult res = {0};
    GameDog *d = get_dog(gs, dog_idx);
    if (!d || d->stamina < 20) return res;

    d->stamina -= 20;
    d->hunger = (d->hunger > 15) ? (int16_t)(d->hunger - 15) : 0;
    d->thirst = (d->thirst > 20) ? (int16_t)(d->thirst - 20) : 0;
    d->cleanliness = (d->cleanliness > 15) ? (int16_t)(d->cleanliness - 15) : 0;

    gs->walks_completed++;
    uint32_t boxes = 1u + (route_seed % 3u);
    res.completed = true;
    res.presents_found = boxes;
    res.cash_earned = boxes * 75u;
    res.trainer_points_earned = 60u + boxes * 20u;

    for (uint32_t i = 0; i < boxes; ++i) {
        gs->presents_found++;
        if (gs->presents_found <= GAME_MAX_WALK_BOX_LOCS) {
            emit_location(LOC_BASE_WALK_BOX + gs->presents_found);
        }
    }
    gs->cash += res.cash_earned;
    add_trainer_points(gs, res.trainer_points_earned);
    return res;
}

bool game_buy_item(GameState *gs, uint8_t item_id, uint32_t price) {
    if (!gs || item_id >= GAME_ITEM_SLOTS || gs->cash < price) return false;
    if (gs->inventory[item_id] >= 99u) return false;
    gs->cash -= price;
    gs->inventory[item_id]++;
    /* Emit Shop Milestone checks (5404100..5404105) when distinct item slots are purchased */
    uint32_t owned_slots = 0u;
    for (uint32_t i = 0; i < GAME_ITEM_SLOTS; ++i) {
        if (gs->inventory[i] > 0u) owned_slots++;
    }
    for (uint32_t m = 0; m < GAME_MAX_SHOP_LOCS; ++m) {
        if (owned_slots >= 4u + m) {
            emit_location(LOC_BASE_SHOP + m);
        }
    }
    add_trainer_points(gs, 15u);
    return true;
}

GameContestResult game_enter_contest(GameState *gs, int dog_idx,
                                     GameContestType type, GameContestClass cls,
                                     int player_score) {
    GameContestResult res = {0};
    GameDog *d = get_dog(gs, dog_idx);
    if (!d || (int)type < 0 || type >= GAME_CONTEST_COUNT ||
        (int)cls < 0 || cls >= GAME_CLASS_COUNT) return res;

    /* Check custom AP permit hook if installed; otherwise vanilla requires previous class gold/silver */
    if (g_hooks.can_enter_contest) {
        if (!g_hooks.can_enter_contest(type, cls, g_hooks.userdata)) return res;
    } else if (cls > GAME_CLASS_BEGINNER) {
        if (gs->trophies[type][cls - 1] < 2u) return res; /* Need at least Silver in previous class */
    }

    res.entered = true;
    d->contests_entered_today++;

    int threshold_gold   = 50 + (int)cls * 10;
    int threshold_silver = 35 + (int)cls * 10;
    int threshold_bronze = 20 + (int)cls * 10;

    static const uint32_t kGoldPrize[GAME_CLASS_COUNT] = {100u, 250u, 500u, 1000u, 2000u};
    if (player_score >= threshold_gold) {
        res.placement = 1u;
        res.prize_cash = kGoldPrize[cls];
        res.trainer_points_earned = 100u + (uint32_t)cls * 50u;
        if (gs->trophies[type][cls] < 3u) gs->trophies[type][cls] = 3u;
        emit_location(LOC_BASE_CONTEST + (uint32_t)type * 10u + (uint32_t)cls);
    } else if (player_score >= threshold_silver) {
        res.placement = 2u;
        res.prize_cash = kGoldPrize[cls] / 2u;
        res.trainer_points_earned = 60u + (uint32_t)cls * 30u;
        if (gs->trophies[type][cls] < 2u) gs->trophies[type][cls] = 2u;
    } else if (player_score >= threshold_bronze) {
        res.placement = 3u;
        res.prize_cash = kGoldPrize[cls] / 4u;
        res.trainer_points_earned = 30u + (uint32_t)cls * 15u;
        if (gs->trophies[type][cls] < 1u) gs->trophies[type][cls] = 1u;
    } else {
        res.placement = 4u;
        res.prize_cash = 0u;
        res.trainer_points_earned = 10u;
    }

    gs->cash += res.prize_cash;
    add_trainer_points(gs, res.trainer_points_earned);
    return res;
}

static uint32_t compute_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
        }
    }
    return ~crc;
}

typedef struct GameSaveEnvelope {
    uint32_t crc32;
    GameState state;
} GameSaveEnvelope;

bool game_save_to_card(const GameState *gs) {
    if (!gs) return false;
    GameSaveEnvelope env;
    env.state = *gs;
    env.crc32 = compute_crc32((const uint8_t *)&env.state, sizeof(env.state));
    return CARD_WriteAndVerifyBackup(0u, &env, (u32)sizeof(env)) != FALSE;
}

bool game_load_from_card(GameState *gs) {
    if (!gs) return false;
    GameSaveEnvelope env;
    memset(&env, 0, sizeof(env));
    if (!CARD_ReadBackup(0u, &env, (u32)sizeof(env))) return false;
    if (env.state.magic != GAME_SAVE_MAGIC || env.state.version != GAME_SAVE_VERSION) return false;
    uint32_t expected = compute_crc32((const uint8_t *)&env.state, sizeof(env.state));
    if (expected != env.crc32) return false;
    *gs = env.state;
    game_state_sanitize(gs);
    return true;
}
