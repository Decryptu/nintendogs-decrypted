#ifndef NINTENDOGS_AP_CLIENT_HPP
#define NINTENDOGS_AP_CLIENT_HPP

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gameplay.h"

namespace nintendogs::ap {

constexpr uint32_t kApBaseId = 5400000u;

enum class ConnectionState {
    Disconnected,
    Connecting,
    Connected,
    SoloOffline,
};

enum class ApGoal {
    ChampionshipSweep,
    TrainerPoints,
    TrophyHunt,
};

enum class ToastKind : uint8_t {
    Info = 0,
    Progression = 1,
    Useful = 2,
    Filler = 3,
    Trap = 4,
    Sent = 5,
    Hint = 6,
    Goal = 7,
    Chat = 8,
    Error = 9,
};

struct ConnectionConfig {
    std::string host = "archipelago.gg";
    uint16_t port = 38281;
    std::string slot_name = "Trainer1";
    std::string password;
};

struct ToastNotification {
    std::string title;
    std::string detail;
    ToastKind kind = ToastKind::Info;
};

struct ScoutedLocation {
    int64_t item_id = 0;
    int receiver_slot = 0;
    int flags = 0;
};

class ApClient {
public:
    explicit ApClient(GameState *gs);
    ~ApClient();

    /* Online multiworld lifecycle (connect() = state/protocol init, connect_live() = real WebSocket) */
    bool connect(const ConnectionConfig &cfg);
    bool connect_live(const ConnectionConfig &cfg, bool use_tls = true);
    bool send_live_packet(const std::string &json_packet);
    bool poll_live_packet(std::string &out_json);
    void disconnect();

    /* Play Solo: deterministic offline randomized seed without any server */
    bool start_play_solo(uint64_t seed, ApGoal goal = ApGoal::ChampionshipSweep);

    /* Install/uninstall hooks directly into game/gameplay.c */
    void install_game_hooks();
    void uninstall_game_hooks();

    /* Protocol & UI actions */
    void send_location_check(uint32_t raw_game_loc_id);
    void receive_item(uint32_t ap_item_id, const std::string &sender_name, int flags = 0);
    std::string send_chat(const std::string &message);
    std::string request_hint(const std::string &item_or_location);

    /* Archipelago WebSocket JSON protocol packet builders & incoming parser */
    std::string build_connect_packet() const;
    std::string build_location_checks_packet(const std::vector<uint32_t> &ap_loc_ids) const;
    std::string build_location_scouts_packet(const std::vector<uint32_t> &ap_loc_ids,
                                             int create_as_hint = 0) const;
    std::string build_get_data_package_packet(const std::vector<std::string> &games) const;
    std::string build_say_packet(const std::string &text) const;
    std::string build_status_update_packet(int status) const;
    std::string build_sync_packet() const;
    int handle_incoming_packet(const std::string &json_packet);

    /* Queries */
    ConnectionState state() const { return state_.load(); }
    ApGoal goal() const { return goal_; }
    int required_trophies() const { return required_trophies_; }
    uint32_t trainer_points_goal() const { return trainer_points_goal_; }
    int own_slot() const { return own_slot_; }
    std::string player_name(int slot) const;
    std::string resolve_item_name(int64_t item_id, int for_slot) const;
    std::string resolve_location_name(int64_t loc_id, int for_slot) const;
    bool is_goal_completed() const;
    bool can_enter_contest(GameContestType type, GameContestClass cls) const;
    int permit_count(GameContestType type) const;
    bool has_flying_disc() const { return has_flying_disc_; }
    int trick_book_count() const { return trick_books_; }
    size_t checked_location_count() const { return checked_locations_.size(); }
    const std::vector<std::string> &chat_log() const { return chat_log_; }
    const std::vector<std::string> &hints() const { return hints_; }
    bool pop_toast(ToastNotification &out);

private:
    static void hook_on_location_checked(uint32_t loc_id, void *userdata);
    static bool hook_can_enter_contest(GameContestType type, GameContestClass cls, void *userdata);

    void apply_item_to_game(uint32_t ap_item_id, const std::string &sender,
                            int flags, bool suppress_toast);
    void push_toast(const std::string &title, const std::string &detail, ToastKind kind);
    void check_and_send_goal();
    void ws_recv_loop();
    bool try_open_ws(const ConnectionConfig &cfg, bool use_tls);

    GameState *gs_ = nullptr;
    std::atomic<ConnectionState> state_{ConnectionState::Disconnected};
    ConnectionConfig cfg_;
    ApGoal goal_ = ApGoal::ChampionshipSweep;
    int required_trophies_ = 10;
    uint32_t trainer_points_goal_ = 14000u;

    int team_ = 0;
    int own_slot_ = 0;
    std::string seed_name_;
    bool connect_sent_ = false;
    bool initial_sync_pending_ = false;

    int permits_[GAME_CONTEST_COUNT] = {0, 0, 0};
    bool has_flying_disc_ = false;
    int trick_books_ = 0;
    size_t last_received_index_ = 0;
    bool goal_sent_ = false;

    std::unordered_map<int, std::string> player_names_;
    std::unordered_map<int, std::string> slot_games_;
    std::unordered_map<std::string, std::unordered_map<int64_t, std::string>> game_item_names_;
    std::unordered_map<std::string, std::unordered_map<int64_t, std::string>> game_loc_names_;
    std::unordered_map<uint32_t, ScoutedLocation> scouted_locations_;
    std::unordered_set<uint32_t> sent_toasted_locations_;

    std::unordered_set<uint32_t> checked_locations_;
    std::unordered_map<uint32_t, uint32_t> solo_placement_;
    std::vector<std::string> chat_log_;
    std::vector<std::string> hints_;
    std::deque<ToastNotification> toasts_;

    /* Opaque WinHTTP WebSocket handles & async receiver thread (Windows live transport) */
    void *ws_session_ = nullptr;
    void *ws_connect_ = nullptr;
    void *ws_socket_  = nullptr;
    std::atomic<bool> ws_stop_{false};
    std::thread ws_recv_thread_;
    std::mutex ws_recv_mtx_;
    std::mutex ws_send_mtx_;
    std::deque<std::string> ws_recv_queue_;
};

} // namespace nintendogs::ap

#endif /* NINTENDOGS_AP_CLIENT_HPP */
