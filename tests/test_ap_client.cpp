#include "ap_client.hpp"

#include <cstdio>
#include <cstdlib>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);       \
            std::exit(1);                                                        \
        }                                                                        \
    } while (0)

int main() {
    GameState gs;
    game_state_init(&gs);
    int dog = game_adopt_puppy(&gs, 0, "Mochi");
    CHECK(dog == 0);

    nintendogs::ap::ApClient ap(&gs);
    CHECK(ap.start_play_solo(424242ULL, nintendogs::ap::ApGoal::ChampionshipSweep));
    ap.install_game_hooks();

    /* Beginner contest is always allowed; Open Disc is locked until permit + Flying Disc */
    CHECK(ap.can_enter_contest(GAME_CONTEST_DISC, GAME_CLASS_BEGINNER));
    CHECK(!ap.can_enter_contest(GAME_CONTEST_DISC, GAME_CLASS_OPEN));

    /* Winning Beginner Disc checks a location and triggers Play Solo item receipt */
    GameContestResult r = game_enter_contest(&gs, dog, GAME_CONTEST_DISC, GAME_CLASS_BEGINNER, 90);
    CHECK(r.entered && r.placement == 1u);
    CHECK(ap.checked_location_count() == 1u);

    /* Grant Flying Disc + 4 Progressive Disc Permits -> Championship Disc unlocks */
    ap.receive_item(nintendogs::ap::kApBaseId + 4u, "Multiworld");
    for (int i = 0; i < 4; ++i) {
        ap.receive_item(nintendogs::ap::kApBaseId + 1u, "Multiworld");
    }
    CHECK(ap.can_enter_contest(GAME_CONTEST_DISC, GAME_CLASS_CHAMPIONSHIP));

    /* Verify !hint and toast notifications */
    std::string hint_line = ap.request_hint("Flying Disc");
    CHECK(hint_line.find("!hint Flying Disc") != std::string::npos);

    nintendogs::ap::ToastNotification toast;
    CHECK(ap.pop_toast(toast));

    /* Verify online connection flow & JSON packet builders */
    nintendogs::ap::ConnectionConfig cfg;
    cfg.host = "archipelago.gg";
    cfg.port = 38281;
    cfg.slot_name = "DachshundPlayer";
    CHECK(ap.connect(cfg));
    CHECK(ap.state() == nintendogs::ap::ConnectionState::Connected);
    CHECK(ap.build_connect_packet().find("\"game\":\"Nintendogs\"") != std::string::npos);
    CHECK(ap.build_location_checks_packet({5401000u}).find("5401000") != std::string::npos);
    CHECK(ap.build_say_packet("!hint Flying Disc").find("!hint Flying Disc") != std::string::npos);

    /* Verify JSON escaping & StatusUpdate builder */
    CHECK(ap.build_say_packet("say \"hi\" \\ test").find("\\\"hi\\\" \\\\ test") != std::string::npos);
    CHECK(ap.build_status_update_packet(30).find("\"status\":30") != std::string::npos);

    /* Verify incoming ReceivedItems JSON parser & index deduplication */
    int before_agility = ap.permit_count(GAME_CONTEST_AGILITY);
    int parsed = ap.handle_incoming_packet("[{\"cmd\":\"ReceivedItems\",\"index\":0,\"items\":[{\"item\":5400002,\"location\":1,\"player\":2}]}]");
    CHECK(parsed == 1);
    CHECK(ap.permit_count(GAME_CONTEST_AGILITY) == before_agility + 1);

    /* Resync with index 0 must not duplicate already-received items */
    int dup = ap.handle_incoming_packet("[{\"cmd\":\"ReceivedItems\",\"index\":0,\"items\":[{\"item\":5400002,\"location\":1,\"player\":2}]}]");
    CHECK(dup == 0);
    CHECK(ap.permit_count(GAME_CONTEST_AGILITY) == before_agility + 1);

    /* PrintJSON chat mentioning ReceivedItems must not spoof items */
    int spoof = ap.handle_incoming_packet("[{\"cmd\":\"PrintJSON\",\"data\":[{\"text\":\"ReceivedItems item:5400002\"}]}]");
    CHECK(spoof == 0);

    /* Negative / out-of-range contest type safety */
    CHECK(ap.permit_count(static_cast<GameContestType>(-1)) == 0);
    CHECK(!ap.can_enter_contest(static_cast<GameContestType>(-1), GAME_CLASS_BEGINNER));

    ap.disconnect();
    std::printf("test_ap_client: all checks passed\n");
    return 0;
}
