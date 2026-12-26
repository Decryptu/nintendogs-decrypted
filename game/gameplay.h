#ifndef NINTENDOGS_GAME_GAMEPLAY_H
#define NINTENDOGS_GAME_GAMEPLAY_H

#include <stdbool.h>
#include <stdint.h>
#include "ds_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_MAX_HOME_DOGS     3
#define GAME_MAX_DOG_NAME      16
#define GAME_BREED_COUNT       20
#define GAME_TRICK_COUNT       10
#define GAME_ITEM_SLOTS        64
#define GAME_SAVE_MAGIC        0x47444E4Eu /* "NNDG" */
#define GAME_SAVE_VERSION      1u

typedef enum GameContestType {
    GAME_CONTEST_DISC      = 0,
    GAME_CONTEST_AGILITY   = 1,
    GAME_CONTEST_OBEDIENCE = 2,
    GAME_CONTEST_COUNT     = 3
} GameContestType;

typedef enum GameContestClass {
    GAME_CLASS_BEGINNER     = 0,
    GAME_CLASS_OPEN         = 1,
    GAME_CLASS_EXPERT       = 2,
    GAME_CLASS_MASTER       = 3,
    GAME_CLASS_CHAMPIONSHIP = 4,
    GAME_CLASS_COUNT        = 5
} GameContestClass;

typedef enum GameItemCategory {
    GAME_ITEM_FOOD = 0,
    GAME_ITEM_TOY = 1,
    GAME_ITEM_ACCESSORY = 2,
    GAME_ITEM_RECORD = 3,
    GAME_ITEM_INTERIOR = 4
} GameItemCategory;

typedef struct GameDog {
    bool active;
    uint8_t breed_id;
    char name[GAME_MAX_DOG_NAME];
    int16_t hunger;      /* 0 (starving) .. 100 (full) */
    int16_t thirst;      /* 0 (parched)  .. 100 (hydrated) */
    int16_t cleanliness; /* 0 (filthy)   .. 100 (sparkling) */
    int16_t affection;   /* 0 .. 1000 */
    int16_t stamina;     /* 0 .. 100 */
    uint8_t trick_level[GAME_TRICK_COUNT]; /* 0=unlearned, 1..3=learned, 3=mastered */
    uint8_t contests_entered_today;
} GameDog;

typedef struct GameEventHooks {
    void (*on_location_checked)(uint32_t location_id, void *userdata);
    bool (*can_enter_contest)(GameContestType type, GameContestClass cls, void *userdata);
    void *userdata;
} GameEventHooks;

typedef struct GameState {
    uint32_t magic;
    uint32_t version;
    uint32_t cash;
    uint32_t trainer_points;
    uint32_t unlocked_breeds_mask; /* Bitmask of unlocked breed IDs (0..19) */
    uint32_t walks_completed;
    uint32_t presents_found;
    uint8_t  trophies[GAME_CONTEST_COUNT][GAME_CLASS_COUNT]; /* 0=none, 1=bronze, 2=silver, 3=gold */
    uint8_t  inventory[GAME_ITEM_SLOTS]; /* Quantity per item ID */
    uint8_t  active_interior;
    GameDog  dogs[GAME_MAX_HOME_DOGS];
    int      selected_dog;
} GameState;

void game_state_init(GameState *gs);
void game_state_sanitize(GameState *gs);
void game_set_hooks(const GameEventHooks *hooks);

/* Adoption & Care */
int  game_adopt_puppy(GameState *gs, uint8_t breed_id, const char *name);
bool game_pet_dog(GameState *gs, int dog_idx, float intensity);
bool game_feed_dog(GameState *gs, int dog_idx, uint8_t item_id);
bool game_give_water(GameState *gs, int dog_idx);
bool game_brush_dog(GameState *gs, int dog_idx);
bool game_wash_dog(GameState *gs, int dog_idx);
bool game_play_toy(GameState *gs, int dog_idx, uint8_t toy_item_id);

/* Tricks (works with live MIC or No-Mic Voice Command Fallback) */
bool game_perform_trick(GameState *gs, int dog_idx, DsVoiceCommand cmd);
bool game_poll_mic_trick(GameState *gs, int dog_idx);

/* Walks, Shop, Contests */
typedef struct GameWalkResult {
    bool completed;
    uint32_t presents_found;
    uint32_t cash_earned;
    uint32_t trainer_points_earned;
} GameWalkResult;

GameWalkResult game_go_walk(GameState *gs, int dog_idx, uint32_t route_seed);
bool game_buy_item(GameState *gs, uint8_t item_id, uint32_t price);

typedef struct GameContestResult {
    bool entered;
    uint8_t placement; /* 1=Gold, 2=Silver, 3=Bronze, 4=Unplaced */
    uint32_t prize_cash;
    uint32_t trainer_points_earned;
} GameContestResult;

GameContestResult game_enter_contest(GameState *gs, int dog_idx,
                                     GameContestType type, GameContestClass cls,
                                     int player_score);

/* Persistence via Nitro CARD backup API */
bool game_save_to_card(const GameState *gs);
bool game_load_from_card(GameState *gs);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_GAMEPLAY_H */
