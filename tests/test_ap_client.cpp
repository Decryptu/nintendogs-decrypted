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

static void drain_toasts(nintendogs::ap::ApClient &ap) {
    nintendogs::ap::ToastNotification t;
    while (ap.pop_toast(t)) {}
}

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
    ap.receive_item(nintendogs::ap::kApBaseId + 4u, "Multiworld", 1);
    for (int i = 0; i < 4; ++i) {
        ap.receive_item(nintendogs::ap::kApBaseId + 1u, "Multiworld", 1);
    }
    CHECK(ap.can_enter_contest(GAME_CONTEST_DISC, GAME_CLASS_CHAMPIONSHIP));
    CHECK(ap.has_flying_disc());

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
    CHECK(ap.build_location_scouts_packet({5401000u}, 0).find("LocationScouts") != std::string::npos);
    CHECK(ap.build_get_data_package_packet({"Nintendogs"}).find("GetDataPackage") != std::string::npos);
    CHECK(ap.build_say_packet("!hint Flying Disc").find("!hint Flying Disc") != std::string::npos);
    CHECK(ap.build_say_packet("say \"hi\" \\ test").find("\\\"hi\\\" \\\\ test") != std::string::npos);
    CHECK(ap.build_status_update_packet(30).find("\"status\":30") != std::string::npos);
    drain_toasts(ap);

    /* Verify Connected packet: players, slot_info, slot_data, checked_locations */
    const std::string connected_pkt =
        "[{\"cmd\":\"Connected\",\"team\":0,\"slot\":1,"
        "\"players\":[{\"team\":0,\"slot\":1,\"name\":\"DachshundPlayer\",\"alias\":\"DogLover\"},"
        "{\"team\":0,\"slot\":2,\"name\":\"Alice\",\"alias\":\"Alice_Zelda\"}],"
        "\"slot_info\":{\"1\":{\"game\":\"Nintendogs\"},\"2\":{\"game\":\"Ocarina of Time\"}},"
        "\"slot_data\":{\"goal\":\"trophy_hunt\",\"required_trophies\":8,\"trainer_points_goal\":12000},"
        "\"checked_locations\":[5401000],\"missing_locations\":[5401001,5402001]}]";
    ap.handle_incoming_packet(connected_pkt);
    CHECK(ap.own_slot() == 1);
    CHECK(ap.player_name(1) == "DogLover");
    CHECK(ap.player_name(2) == "Alice_Zelda");
    CHECK(ap.goal() == nintendogs::ap::ApGoal::TrophyHunt);
    CHECK(ap.required_trophies() == 8);
    CHECK(ap.trainer_points_goal() == 12000u);
    drain_toasts(ap);

    /* Verify DataPackage + LocationInfo scouting + Sent Check toast with recipient username */
    ap.handle_incoming_packet(
        "[{\"cmd\":\"DataPackage\",\"data\":{\"games\":{\"Ocarina of Time\":{"
        "\"item_name_to_id\":{\"Hookshot\":9901},\"location_name_to_id\":{\"Kokiri Chest\":8801}}}}}]");
    CHECK(ap.resolve_item_name(9901, 2) == "Hookshot");
    CHECK(ap.resolve_location_name(8801, 2) == "Kokiri Chest");

    ap.handle_incoming_packet(
        "[{\"cmd\":\"LocationInfo\",\"locations\":[{\"item\":9901,\"location\":5402001,\"player\":2,\"flags\":1}]}]");
    ap.send_location_check(5402001u);
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Sent);
    CHECK(toast.title == "Sent: Hookshot");
    CHECK(toast.detail == "To Alice_Zelda");

    /* Duplicate PrintJSON ItemSend for same already-scouted location must not double-toast */
    ap.handle_incoming_packet(
        "[{\"cmd\":\"PrintJSON\",\"type\":\"ItemSend\",\"receiving\":2,"
        "\"item\":{\"item\":9901,\"location\":5402001,\"player\":1,\"flags\":1},"
        "\"data\":[{\"text\":\"DogLover sent Hookshot to Alice_Zelda\"}]}]");
    CHECK(!ap.pop_toast(toast));

    /* Unscouted PrintJSON ItemSend from self to another player DOES show sent toast with username */
    ap.handle_incoming_packet(
        "[{\"cmd\":\"PrintJSON\",\"type\":\"ItemSend\",\"receiving\":2,"
        "\"item\":{\"item\":9901,\"location\":5402002,\"player\":1,\"flags\":1},"
        "\"data\":[{\"text\":\"DogLover sent Hookshot to Alice_Zelda\"}]}]");
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Sent);
    CHECK(toast.title == "Sent: Hookshot");
    CHECK(toast.detail == "To Alice_Zelda");

    /* Verify ReceivedItems resolves real sender username & classification kind + index deduplication */
    int before_agility = ap.permit_count(GAME_CONTEST_AGILITY);
    int parsed = ap.handle_incoming_packet(
        "[{\"cmd\":\"ReceivedItems\",\"index\":0,\"items\":[{\"item\":5400002,\"location\":8801,\"player\":2,\"flags\":1}]}]");
    CHECK(parsed == 1);
    CHECK(ap.permit_count(GAME_CONTEST_AGILITY) == before_agility + 1);
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Progression);
    CHECK(toast.title == "Received: Progressive Agility Permit");
    CHECK(toast.detail == "From Alice_Zelda");

    /* Resync with index 0 must not duplicate already-received items */
    int dup = ap.handle_incoming_packet(
        "[{\"cmd\":\"ReceivedItems\",\"index\":0,\"items\":[{\"item\":5400002,\"location\":8801,\"player\":2,\"flags\":1}]}]");
    CHECK(dup == 0);
    CHECK(ap.permit_count(GAME_CONTEST_AGILITY) == before_agility + 1);
    CHECK(!ap.pop_toast(toast));

    /* PrintJSON Hint & Chat & Goal notifications */
    ap.handle_incoming_packet(
        "[{\"cmd\":\"PrintJSON\",\"type\":\"Hint\",\"found\":false,"
        "\"data\":[{\"type\":\"player_id\",\"text\":\"1\"},{\"text\":\"'s \"},"
        "{\"type\":\"item_id\",\"text\":\"5400004\",\"player\":1},{\"text\":\" is at \"},"
        "{\"type\":\"location_id\",\"text\":\"8801\",\"player\":2}]}]");
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Hint);
    CHECK(toast.detail.find("Flying Disc") != std::string::npos);
    CHECK(toast.detail.find("Kokiri Chest") != std::string::npos);

    /* PrintJSON chat mentioning ReceivedItems must not spoof items */
    int spoof = ap.handle_incoming_packet(
        "[{\"cmd\":\"PrintJSON\",\"type\":\"Chat\",\"slot\":2,\"message\":\"ReceivedItems item:5400002\","
        "\"data\":[{\"text\":\"Alice_Zelda: ReceivedItems item:5400002\"}]}]");
    CHECK(spoof == 0);
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Chat);
    CHECK(toast.title == "Chat: Alice_Zelda");

    /* ConnectionRefused maps error code cleanly */
    ap.handle_incoming_packet("[{\"cmd\":\"ConnectionRefused\",\"errors\":[\"InvalidPassword\"]}]");
    CHECK(ap.state() == nintendogs::ap::ConnectionState::Disconnected);
    CHECK(ap.pop_toast(toast));
    CHECK(toast.kind == nintendogs::ap::ToastKind::Error);
    CHECK(toast.detail.find("password") != std::string::npos);

    /* Negative / out-of-range contest type safety */
    CHECK(ap.permit_count(static_cast<GameContestType>(-1)) == 0);
    CHECK(!ap.can_enter_contest(static_cast<GameContestType>(-1), GAME_CLASS_BEGINNER));

    ap.disconnect();
    std::printf("test_ap_client: all checks passed\n");
    return 0;
}
