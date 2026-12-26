#include "gameplay.h"
#include "nitro/card.h"
#include "ds_audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static uint32_t g_checked_locations = 0;
static void on_loc(uint32_t loc_id, void *ud) {
    (void)loc_id;
    (void)ud;
    g_checked_locations++;
}

int main(void) {
    CARD_Init();
    CARD_HostSetSavePath(NULL); /* In-memory backup for unit test */

    GameEventHooks hooks = {0};
    hooks.on_location_checked = on_loc;
    game_set_hooks(&hooks);

    GameState gs;
    game_state_init(&gs);

    /* 1. Adopt & name puppy */
    int dog = game_adopt_puppy(&gs, 0, "Biscuit");
    CHECK(dog == 0);
    CHECK(strcmp(gs.dogs[0].name, "Biscuit") == 0);

    /* 2. Pet, feed, water, brush, wash, play toy */
    CHECK(game_pet_dog(&gs, dog, 0.9f));
    CHECK(game_feed_dog(&gs, dog, 0));
    CHECK(game_give_water(&gs, dog));
    CHECK(game_brush_dog(&gs, dog));
    CHECK(game_wash_dog(&gs, dog));
    CHECK(game_play_toy(&gs, dog, 10));

    /* 3. Teach & master a trick via No-Mic Voice Command Fallback */
    DsMicState *mic = ds_mic_get_state();
    ds_mic_init(mic);
    for (int i = 0; i < 3; ++i) {
        ds_mic_trigger_voice_command(mic, DS_VOICE_CMD_SIT);
        CHECK(game_poll_mic_trick(&gs, dog));
    }
    CHECK(gs.dogs[0].trick_level[DS_VOICE_CMD_SIT - 1] == 3u);

    /* 4. Go on a walk */
    GameWalkResult walk = game_go_walk(&gs, dog, 42u);
    CHECK(walk.completed && walk.presents_found >= 1u);

    /* 5. Enter & win Disc Contest Beginner -> Championship */
    for (int cls = GAME_CLASS_BEGINNER; cls < GAME_CLASS_COUNT; ++cls) {
        GameContestResult cr = game_enter_contest(&gs, dog, GAME_CONTEST_DISC, (GameContestClass)cls, 100);
        CHECK(cr.entered && cr.placement == 1u);
        CHECK(gs.trophies[GAME_CONTEST_DISC][cls] == 3u);
    }

    /* 6. Shop purchase */
    CHECK(game_buy_item(&gs, 20, 150u));
    CHECK(gs.inventory[20] == 1u);

    /* 7. Save to CARD, wipe state, reload & verify */
    uint32_t expected_cash = gs.cash;
    uint32_t expected_tp = gs.trainer_points;
    CHECK(game_save_to_card(&gs));

    GameState loaded;
    memset(&loaded, 0, sizeof(loaded));
    CHECK(game_load_from_card(&loaded));
    CHECK(loaded.cash == expected_cash);
    CHECK(loaded.trainer_points == expected_tp);
    CHECK(strcmp(loaded.dogs[0].name, "Biscuit") == 0);
    CHECK(loaded.trophies[GAME_CONTEST_DISC][GAME_CLASS_CHAMPIONSHIP] == 3u);
    CHECK(g_checked_locations >= 6u);

    printf("test_gameplay: all checks passed (locations=%u, tp=%u, cash=%u)\n",
           g_checked_locations, loaded.trainer_points, loaded.cash);
    return 0;
}
