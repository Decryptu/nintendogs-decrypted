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

struct ConnectionConfig {
    std::string host = "archipelago.gg";
    uint16_t port = 38281;
    std::string slot_name = "Trainer1";
    std::string password;
};

struct ToastNotification {
    std::string title;
    std::string detail;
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
    void receive_item(uint32_t ap_item_id, const std::string &sender_name);
    std::string send_chat(const std::string &message);
    std::string request_hint(const std::string &item_or_location);

    /* Archipelago WebSocket JSON protocol packet builders & incoming parser */
    std::string build_connect_packet() const;
    std::string build_location_checks_packet(const std::vector<uint32_t> &ap_loc_ids) const;
    std::string build_say_packet(const std::string &text) const;
    std::string build_status_update_packet(int status) const;
    int handle_incoming_packet(const std::string &json_packet);

    /* Queries */
    ConnectionState state() const { return state_; }
    bool is_goal_completed() const;
    bool can_enter_contest(GameContestType type, GameContestClass cls) const;
    int permit_count(GameContestType type) const;
    size_t checked_location_count() const { return checked_locations_.size(); }
    const std::vector<std::string> &chat_log() const { return chat_log_; }
    bool pop_toast(ToastNotification &out);

private:
    static void hook_on_location_checked(uint32_t loc_id, void *userdata);
    static bool hook_can_enter_contest(GameContestType type, GameContestClass cls, void *userdata);

    void apply_item_to_game(uint32_t ap_item_id, const std::string &sender);
    void check_and_send_goal();
    void ws_recv_loop();

    GameState *gs_ = nullptr;
    ConnectionState state_ = ConnectionState::Disconnected;
    ConnectionConfig cfg_;
    ApGoal goal_ = ApGoal::ChampionshipSweep;

    int permits_[GAME_CONTEST_COUNT] = {0, 0, 0};
    bool has_flying_disc_ = false;
    int trick_books_ = 0;
    size_t last_received_index_ = 0;
    bool goal_sent_ = false;

    std::unordered_set<uint32_t> checked_locations_;
    std::unordered_map<uint32_t, uint32_t> solo_placement_;
    std::vector<std::string> chat_log_;
    std::deque<ToastNotification> toasts_;

    /* Opaque WinHTTP WebSocket handles & async receiver thread (Windows live transport) */
    void *ws_session_ = nullptr;
    void *ws_connect_ = nullptr;
    void *ws_socket_  = nullptr;
    std::atomic<bool> ws_stop_{false};
    std::thread ws_recv_thread_;
    std::mutex ws_recv_mtx_;
    std::deque<std::string> ws_recv_queue_;
};

} // namespace nintendogs::ap

#endif /* NINTENDOGS_AP_CLIENT_HPP */
