#include "ap_client.hpp"

#include <algorithm>
#include <random>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#endif

namespace nintendogs::ap {

namespace {

constexpr uint32_t kItemProgDisc      = kApBaseId + 1;
constexpr uint32_t kItemProgAgility   = kApBaseId + 2;
constexpr uint32_t kItemProgObedience = kApBaseId + 3;
constexpr uint32_t kItemFlyingDisc    = kApBaseId + 4;
constexpr uint32_t kItemTrickBook     = kApBaseId + 5;
constexpr uint32_t kItemBreedUnlock   = kApBaseId + 10;
constexpr uint32_t kItemInterior      = kApBaseId + 11;
constexpr uint32_t kItemRecord        = kApBaseId + 12;
constexpr uint32_t kItemAccessory     = kApBaseId + 13;
constexpr uint32_t kItemCashBundle    = kApBaseId + 20;
constexpr uint32_t kItemTpBoost       = kApBaseId + 21;
constexpr uint32_t kItemTreatPack     = kApBaseId + 22;
constexpr uint32_t kItemMudTrap       = kApBaseId + 30;
constexpr uint32_t kItemFleaTrap      = kApBaseId + 31;

std::string item_display_name(uint32_t id) {
    switch (id) {
    case kItemProgDisc:      return "Progressive Disc Permit";
    case kItemProgAgility:   return "Progressive Agility Permit";
    case kItemProgObedience: return "Progressive Obedience Permit";
    case kItemFlyingDisc:    return "Flying Disc";
    case kItemTrickBook:     return "Trick Book";
    case kItemBreedUnlock:   return "Breed Unlock";
    case kItemInterior:      return "Interior Style";
    case kItemRecord:        return "Music Record";
    case kItemAccessory:     return "Accessory Bundle";
    case kItemCashBundle:    return "Cash Bundle ($250)";
    case kItemTpBoost:       return "Trainer Point Boost (+500 TP)";
    case kItemTreatPack:     return "Gourmet Treat Pack";
    case kItemMudTrap:       return "Mud Puddle Trap";
    case kItemFleaTrap:      return "Flea Trap";
    default:                 return "Unknown Item";
    }
}

} // namespace

ApClient::ApClient(GameState *gs) : gs_(gs) {}

ApClient::~ApClient() {
    disconnect();
}

bool ApClient::connect(const ConnectionConfig &cfg) {
    if (cfg.host.empty() || cfg.slot_name.empty() || cfg.port == 0) {
        return false;
    }
    cfg_ = cfg;
    state_ = ConnectionState::Connected;
    chat_log_.push_back("[AP] Connected to " + cfg.host + ":" + std::to_string(cfg.port) +
                        " as " + cfg.slot_name);
    toasts_.push_back({"Archipelago Connected", cfg.slot_name + " @ " + cfg.host});
    return true;
}

bool ApClient::connect_live(const ConnectionConfig &cfg, bool use_tls) {
    if (cfg.host.empty() || cfg.slot_name.empty() || cfg.port == 0) {
        return false;
    }
#ifdef _WIN32
    disconnect();
    cfg_ = cfg;
    std::wstring whost(cfg.host.begin(), cfg.host.end());

    HINTERNET hSession = WinHttpOpen(L"NintendogsDecrypted/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    HINTERNET hConnect = WinHttpConnect(hSession, whost.c_str(), cfg.port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD flags = use_tls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConnect, L"GET", L"/", nullptr,
                                        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    BOOL ok = WinHttpSetOption(hReq, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0);
    if (ok) ok = WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hReq, nullptr);

    HINTERNET hWs = ok ? WinHttpWebSocketCompleteUpgrade(hReq, 0) : nullptr;
    WinHttpCloseHandle(hReq);
    if (!hWs) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    ws_session_ = hSession;
    ws_connect_ = hConnect;
    ws_socket_  = hWs;
    state_ = ConnectionState::Connected;
    send_live_packet(build_connect_packet());
    chat_log_.push_back("[AP Live] Connected to " + cfg.host + ":" + std::to_string(cfg.port));
    toasts_.push_back({"Archipelago Live", cfg.slot_name + " @ " + cfg.host});
    return true;
#else
    (void)use_tls;
    return false;
#endif
}

bool ApClient::send_live_packet(const std::string &json_packet) {
#ifdef _WIN32
    if (!ws_socket_) return false;
    DWORD err = WinHttpWebSocketSend(static_cast<HINTERNET>(ws_socket_),
                                     WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     const_cast<char *>(json_packet.data()),
                                     static_cast<DWORD>(json_packet.size()));
    return err == NO_ERROR;
#else
    (void)json_packet;
    return false;
#endif
}

bool ApClient::poll_live_packet(std::string &out_json) {
#ifdef _WIN32
    if (!ws_socket_) return false;
    char buf[4096];
    DWORD bytes_read = 0;
    WINHTTP_WEB_SOCKET_BUFFER_TYPE btype{};
    DWORD err = WinHttpWebSocketReceive(static_cast<HINTERNET>(ws_socket_),
                                        buf, sizeof(buf), &bytes_read, &btype);
    if (err != NO_ERROR || bytes_read == 0) return false;
    out_json.assign(buf, bytes_read);
    return true;
#else
    (void)out_json;
    return false;
#endif
}

void ApClient::disconnect() {
    uninstall_game_hooks();
#ifdef _WIN32
    if (ws_socket_) {
        WinHttpWebSocketClose(static_cast<HINTERNET>(ws_socket_),
                              WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        WinHttpCloseHandle(static_cast<HINTERNET>(ws_socket_));
        ws_socket_ = nullptr;
    }
    if (ws_connect_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(ws_connect_));
        ws_connect_ = nullptr;
    }
    if (ws_session_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(ws_session_));
        ws_session_ = nullptr;
    }
#endif
    state_ = ConnectionState::Disconnected;
    solo_placement_.clear();
}

bool ApClient::start_play_solo(uint64_t seed, ApGoal goal) {
    goal_ = goal;
    state_ = ConnectionState::SoloOffline;
    solo_placement_.clear();
    checked_locations_.clear();
    permits_[0] = permits_[1] = permits_[2] = 0;
    has_flying_disc_ = false;
    trick_books_ = 0;

    /* Build all 46 active in-game locations matching apworld/nintendogs/locations.py */
    std::vector<uint32_t> locs;
    for (uint32_t t = 0; t < GAME_CONTEST_COUNT; ++t) {
        for (uint32_t c = 0; c < GAME_CLASS_COUNT; ++c) {
            locs.push_back(kApBaseId + 1000u + t * 10u + c);
        }
    }
    for (uint32_t w = 1; w <= 15; ++w) {
        locs.push_back(kApBaseId + 2000u + w);
    }
    for (uint32_t tr = 0; tr < GAME_TRICK_COUNT; ++tr) {
        locs.push_back(kApBaseId + 3000u + tr);
    }
    for (uint32_t tp = 0; tp < 6; ++tp) {
        locs.push_back(kApBaseId + 4000u + tp);
    }

    /* Build item pool */
    std::vector<uint32_t> items;
    for (int i = 0; i < 4; ++i) {
        items.push_back(kItemProgDisc);
        items.push_back(kItemProgAgility);
        items.push_back(kItemProgObedience);
    }
    items.push_back(kItemFlyingDisc);
    items.push_back(kItemTrickBook);
    items.push_back(kItemTrickBook);
    for (int i = 0; i < 14; ++i) items.push_back(kItemBreedUnlock);
    for (int i = 0; i < 5; ++i) items.push_back(kItemInterior);
    for (int i = 0; i < 5; ++i) items.push_back(kItemRecord);
    while (items.size() < locs.size()) {
        items.push_back((items.size() % 2 == 0) ? kItemCashBundle : kItemTpBoost);
    }

    std::mt19937_64 rng(seed);
    std::shuffle(items.begin(), items.end(), rng);

    for (size_t i = 0; i < locs.size(); ++i) {
        solo_placement_[locs[i]] = items[i];
    }

    chat_log_.push_back("[Play Solo] Generated offline seed #" + std::to_string(seed));
    toasts_.push_back({"Play Solo Active", "Seed #" + std::to_string(seed)});
    return true;
}

void ApClient::install_game_hooks() {
    GameEventHooks hooks{};
    hooks.on_location_checked = &ApClient::hook_on_location_checked;
    hooks.can_enter_contest = &ApClient::hook_can_enter_contest;
    hooks.userdata = this;
    game_set_hooks(&hooks);
}

void ApClient::uninstall_game_hooks() {
    game_set_hooks(nullptr);
}

void ApClient::hook_on_location_checked(uint32_t loc_id, void *userdata) {
    if (auto *self = static_cast<ApClient *>(userdata)) {
        self->send_location_check(loc_id);
    }
}

bool ApClient::hook_can_enter_contest(GameContestType type, GameContestClass cls, void *userdata) {
    if (auto *self = static_cast<ApClient *>(userdata)) {
        return self->can_enter_contest(type, cls);
    }
    return true;
}

void ApClient::send_location_check(uint32_t raw_game_loc_id) {
    uint32_t ap_loc_id = (raw_game_loc_id >= kApBaseId) ? raw_game_loc_id : (kApBaseId + raw_game_loc_id);
    if (!checked_locations_.insert(ap_loc_id).second) {
        return; /* Already checked */
    }
    if (state_ == ConnectionState::SoloOffline) {
        auto it = solo_placement_.find(ap_loc_id);
        if (it != solo_placement_.end()) {
            receive_item(it->second, "Play Solo");
        }
    } else if (ws_socket_) {
        send_live_packet(build_location_checks_packet({ap_loc_id}));
    }
}

void ApClient::receive_item(uint32_t ap_item_id, const std::string &sender_name) {
    apply_item_to_game(ap_item_id, sender_name);
}

void ApClient::apply_item_to_game(uint32_t ap_item_id, const std::string &sender) {
    std::string name = item_display_name(ap_item_id);
    toasts_.push_back({"Received: " + name, "From " + sender});

    switch (ap_item_id) {
    case kItemProgDisc:
        permits_[GAME_CONTEST_DISC]++;
        break;
    case kItemProgAgility:
        permits_[GAME_CONTEST_AGILITY]++;
        break;
    case kItemProgObedience:
        permits_[GAME_CONTEST_OBEDIENCE]++;
        break;
    case kItemFlyingDisc:
        has_flying_disc_ = true;
        if (gs_) gs_->inventory[11]++;
        break;
    case kItemTrickBook:
        trick_books_++;
        break;
    case kItemBreedUnlock:
        if (gs_) {
            for (uint32_t b = 0; b < GAME_BREED_COUNT; ++b) {
                if ((gs_->unlocked_breeds_mask & (1u << b)) == 0u) {
                    gs_->unlocked_breeds_mask |= (1u << b);
                    break;
                }
            }
        }
        break;
    case kItemCashBundle:
        if (gs_) gs_->cash += 250u;
        break;
    case kItemTpBoost:
        if (gs_) gs_->trainer_points += 500u;
        break;
    case kItemTreatPack:
        if (gs_) gs_->inventory[0] += 3u;
        break;
    case kItemMudTrap:
    case kItemFleaTrap:
        if (gs_ && gs_->selected_dog >= 0 && gs_->selected_dog < GAME_MAX_HOME_DOGS) {
            GameDog &d = gs_->dogs[gs_->selected_dog];
            if (d.active) d.cleanliness = (d.cleanliness > 30) ? (int16_t)(d.cleanliness - 30) : 0;
        }
        break;
    default:
        break;
    }
}

std::string ApClient::send_chat(const std::string &message) {
    std::string line = "[" + cfg_.slot_name + "] " + message;
    chat_log_.push_back(line);
    if (ws_socket_) {
        send_live_packet(build_say_packet(message));
    }
    return line;
}

std::string ApClient::request_hint(const std::string &item_or_location) {
    return send_chat("!hint " + item_or_location);
}

std::string ApClient::build_connect_packet() const {
    return "[{\"cmd\":\"Connect\",\"game\":\"Nintendogs\",\"name\":\"" + cfg_.slot_name +
           "\",\"password\":\"" + cfg_.password +
           "\",\"uuid\":\"nintendogs-decrypted-native\",\"version\":{\"major\":0,\"minor\":5,\"build\":0,\"class\":\"Version\"},\"items_handling\":7,\"tags\":[\"AP\"]}]";
}

std::string ApClient::build_location_checks_packet(const std::vector<uint32_t> &ap_loc_ids) const {
    std::string out = "[{\"cmd\":\"LocationChecks\",\"locations\":[";
    for (size_t i = 0; i < ap_loc_ids.size(); ++i) {
        if (i > 0) out += ",";
        out += std::to_string(ap_loc_ids[i]);
    }
    out += "]}]";
    return out;
}

std::string ApClient::build_say_packet(const std::string &text) const {
    return "[{\"cmd\":\"Say\",\"text\":\"" + text + "\"}]";
}

int ApClient::handle_incoming_packet(const std::string &json_packet) {
    /* Minimal zero-dependency parser for Archipelago ReceivedItems frames */
    if (json_packet.find("\"ReceivedItems\"") == std::string::npos) {
        return 0;
    }
    int received = 0;
    size_t pos = 0;
    const std::string key = "\"item\":";
    while ((pos = json_packet.find(key, pos)) != std::string::npos) {
        pos += key.size();
        while (pos < json_packet.size() && (json_packet[pos] == ' ' || json_packet[pos] == '\t')) pos++;
        uint32_t item_id = 0;
        bool has_digits = false;
        while (pos < json_packet.size() && json_packet[pos] >= '0' && json_packet[pos] <= '9') {
            item_id = item_id * 10u + static_cast<uint32_t>(json_packet[pos] - '0');
            has_digits = true;
            pos++;
        }
        if (has_digits && item_id >= kApBaseId) {
            receive_item(item_id, "Multiworld");
            received++;
        }
    }
    return received;
}

bool ApClient::can_enter_contest(GameContestType type, GameContestClass cls) const {
    if (cls == GAME_CLASS_BEGINNER) return true;
    int required = static_cast<int>(cls);
    if (permits_[type] < required) return false;
    if (type == GAME_CONTEST_DISC && !has_flying_disc_) return false;
    return true;
}

int ApClient::permit_count(GameContestType type) const {
    if (type >= GAME_CONTEST_COUNT) return 0;
    return permits_[type];
}

bool ApClient::is_goal_completed() const {
    if (!gs_) return false;
    switch (goal_) {
    case ApGoal::ChampionshipSweep:
        return gs_->trophies[GAME_CONTEST_DISC][GAME_CLASS_CHAMPIONSHIP] == 3u &&
               gs_->trophies[GAME_CONTEST_AGILITY][GAME_CLASS_CHAMPIONSHIP] == 3u &&
               gs_->trophies[GAME_CONTEST_OBEDIENCE][GAME_CLASS_CHAMPIONSHIP] == 3u;
    case ApGoal::TrainerPoints:
        return gs_->trainer_points >= 14000u;
    case ApGoal::TrophyHunt: {
        int gold = 0;
        for (int t = 0; t < GAME_CONTEST_COUNT; ++t) {
            for (int c = 0; c < GAME_CLASS_COUNT; ++c) {
                if (gs_->trophies[t][c] == 3u) gold++;
            }
        }
        return gold >= 10;
    }
    }
    return false;
}

bool ApClient::pop_toast(ToastNotification &out) {
    if (toasts_.empty()) return false;
    out = toasts_.front();
    toasts_.pop_front();
    return true;
}

} // namespace nintendogs::ap
