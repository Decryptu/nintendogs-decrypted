#include "ap_client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <random>
#include <set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace nintendogs::ap {

#ifndef NINTENDOGS_VERSION
#define NINTENDOGS_VERSION "0.3.0"
#endif

namespace {

/* --------------------------------------------------------------------------
 * Minimal zero-dependency RFC 8259 JSON parser for Archipelago protocol frames
 * -------------------------------------------------------------------------- */
struct JsonVal {
    enum Type { Null, Bool, Int, Double, String, Array, Object } type = Null;
    bool b = false;
    int64_t i = 0;
    double d = 0.0;
    std::string s;
    std::vector<JsonVal> arr;
    std::map<std::string, JsonVal> obj;

    bool is_object() const { return type == Object; }
    bool is_array() const { return type == Array; }
    bool is_string() const { return type == String; }
    bool is_int() const { return type == Int; }
    bool is_bool() const { return type == Bool; }

    const JsonVal *get(const std::string &k) const {
        if (type != Object) return nullptr;
        auto it = obj.find(k);
        return (it != obj.end()) ? &it->second : nullptr;
    }

    std::string str(const std::string &k, const std::string &def = "") const {
        const JsonVal *v = get(k);
        return (v && v->type == String) ? v->s : def;
    }

    int64_t integer(const std::string &k, int64_t def = 0) const {
        const JsonVal *v = get(k);
        if (!v) return def;
        if (v->type == Int) return v->i;
        if (v->type == Double) return static_cast<int64_t>(v->d);
        return def;
    }

    bool boolean(const std::string &k, bool def = false) const {
        const JsonVal *v = get(k);
        return (v && v->type == Bool) ? v->b : def;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string &src) : src_(src) {}

    bool parse(JsonVal &out) {
        skip_ws();
        return parse_value(out, 0);
    }

private:
    static constexpr int kMaxDepth = 32;
    const std::string &src_;
    size_t pos_ = 0;

    void skip_ws() {
        while (pos_ < src_.size() &&
               (src_[pos_] == ' ' || src_[pos_] == '\t' || src_[pos_] == '\n' || src_[pos_] == '\r')) {
            ++pos_;
        }
    }

    bool parse_value(JsonVal &out, int depth) {
        if (depth > kMaxDepth) return false;
        skip_ws();
        if (pos_ >= src_.size()) return false;
        char c = src_[pos_];
        if (c == '{') return parse_object(out, depth + 1);
        if (c == '[') return parse_array(out, depth + 1);
        if (c == '"') {
            out = JsonVal{};
            out.type = JsonVal::String;
            return parse_string(out.s);
        }
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out = JsonVal{};
            out.type = JsonVal::Bool;
            out.b = true;
            return true;
        }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out = JsonVal{};
            out.type = JsonVal::Bool;
            out.b = false;
            return true;
        }
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out = JsonVal{};
            out.type = JsonVal::Null;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number(out);
        }
        return false;
    }

    bool parse_string(std::string &out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                char esc = src_[pos_++];
                switch (esc) {
                case '"':  out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                case 'u': {
                    if (pos_ + 4 > src_.size()) return false;
                    unsigned code = 0;
                    for (int k = 0; k < 4; ++k) {
                        char h = src_[pos_++];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(10 + h - 'a');
                        else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(10 + h - 'A');
                        else return false;
                    }
                    if (code < 0x80u) {
                        out.push_back(static_cast<char>(code));
                    } else if (code < 0x800u) {
                        out.push_back(static_cast<char>(0xC0u | (code >> 6)));
                        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
                    } else {
                        out.push_back(static_cast<char>(0xE0u | (code >> 12)));
                        out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
                        out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
                    }
                    break;
                }
                default:
                    out.push_back(esc);
                    break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_number(JsonVal &out) {
        size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        bool is_float = false;
        while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            is_float = true;
            ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        std::string tok = src_.substr(start, pos_ - start);
        out = JsonVal{};
        if (is_float) {
            out.type = JsonVal::Double;
            out.d = std::strtod(tok.c_str(), nullptr);
        } else {
            out.type = JsonVal::Int;
            out.i = std::strtoll(tok.c_str(), nullptr, 10);
        }
        return true;
    }

    bool parse_array(JsonVal &out, int depth) {
        ++pos_; /* '[' */
        out = JsonVal{};
        out.type = JsonVal::Array;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < src_.size()) {
            JsonVal elem;
            if (!parse_value(elem, depth)) return false;
            out.arr.push_back(std::move(elem));
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    bool parse_object(JsonVal &out, int depth) {
        ++pos_; /* '{' */
        out = JsonVal{};
        out.type = JsonVal::Object;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < src_.size()) {
            skip_ws();
            std::string key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (pos_ >= src_.size() || src_[pos_] != ':') return false;
            ++pos_;
            JsonVal val;
            if (!parse_value(val, depth)) return false;
            out.obj[std::move(key)] = std::move(val);
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }
};

std::string json_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20u) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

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
    default:                 return "Item #" + std::to_string(id);
    }
}

ToastKind classify_item_toast_kind(uint32_t ap_item_id, int flags) {
    if (flags & 4) return ToastKind::Trap;
    if (flags & 1) return ToastKind::Progression;
    if (flags & 2) return ToastKind::Useful;
    switch (ap_item_id) {
    case kItemProgDisc:
    case kItemProgAgility:
    case kItemProgObedience:
    case kItemFlyingDisc:
    case kItemTrickBook:
        return ToastKind::Progression;
    case kItemBreedUnlock:
    case kItemInterior:
    case kItemRecord:
    case kItemAccessory:
        return ToastKind::Useful;
    case kItemMudTrap:
    case kItemFleaTrap:
        return ToastKind::Trap;
    default:
        return ToastKind::Filler;
    }
}

std::string nintendogs_location_name(uint32_t loc_id) {
    if (loc_id < kApBaseId) return "Location #" + std::to_string(loc_id);
    uint32_t rel = loc_id - kApBaseId;
    static const char *kTypes[3] = {"Disc", "Agility", "Obedience"};
    static const char *kClasses[5] = {"Beginner", "Open", "Expert", "Master", "Championship"};
    static const char *kTricks[10] = {
        "Call Dog", "Sit", "Shake", "Lie Down", "Roll Over",
        "Spin", "Jump", "Speak", "Play Dead", "Beg"
    };
    static const uint32_t kTps[6] = {1000, 2000, 4000, 8000, 14000, 20000};
    static const char *kShops[6] = {
        "First Toy Purchase", "First Accessory Purchase", "First Record Purchase",
        "Gourmet Food Restock", "First Interior Renovation", "VIP Kennel Member"
    };
    if (rel >= 1000u && rel < 2000u) {
        uint32_t t = (rel - 1000u) / 10u;
        uint32_t c = (rel - 1000u) % 10u;
        if (t < 3u && c < 5u) return std::string(kTypes[t]) + " " + kClasses[c] + " Gold";
    }
    if (rel >= 2001u && rel <= 2015u) {
        return "Walk Present #" + std::to_string(rel - 2000u);
    }
    if (rel >= 3000u && rel < 3010u) {
        return std::string("Master Trick: ") + kTricks[rel - 3000u];
    }
    if (rel >= 4000u && rel < 4006u) {
        return "Trainer Points: " + std::to_string(kTps[rel - 4000u]);
    }
    if (rel >= 4100u && rel < 4106u) {
        return kShops[rel - 4100u];
    }
    return "Location #" + std::to_string(loc_id);
}

std::string refusal_message(const std::string &err) {
    if (err == "InvalidSlot") return "Slot name not found in room (case-sensitive)";
    if (err == "InvalidGame") return "Slot is not a Nintendogs game";
    if (err == "InvalidPassword") return "Incorrect room password";
    if (err == "IncompatibleVersion") return "Incompatible Archipelago version";
    if (err == "InvalidItemsHandling") return "Server refused items_handling";
    return err;
}

bool is_local_host_name(const std::string &host) {
    return host == "localhost" || host == "127.0.0.1" || host == "::1";
}

} // namespace

ApClient::ApClient(GameState *gs) : gs_(gs) {}

ApClient::~ApClient() {
    disconnect();
}

void ApClient::push_toast(const std::string &title, const std::string &detail, ToastKind kind) {
    if (toasts_.size() >= 32u) {
        toasts_.pop_front();
    }
    toasts_.push_back({title, detail, kind});
}

bool ApClient::connect(const ConnectionConfig &cfg) {
    if (cfg.host.empty() || cfg.slot_name.empty() || cfg.port == 0) {
        return false;
    }
    disconnect();
    cfg_ = cfg;
    last_received_index_ = 0;
    goal_sent_ = false;
    connect_sent_ = false;
    initial_sync_pending_ = false;
    state_.store(ConnectionState::Connected);
    chat_log_.push_back("[AP] Connected to " + cfg.host + ":" + std::to_string(cfg.port) +
                        " as " + cfg.slot_name);
    push_toast("Archipelago Connected", cfg.slot_name + " @ " + cfg.host, ToastKind::Info);
    return true;
}

bool ApClient::try_open_ws(const ConnectionConfig &cfg, bool use_tls) {
#ifdef _WIN32
    std::wstring whost(cfg.host.begin(), cfg.host.end());
    std::string ua = std::string("NintendogsDecrypted/") + NINTENDOGS_VERSION;
    std::wstring wua(ua.begin(), ua.end());

    HINTERNET hSession = WinHttpOpen(wua.c_str(),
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
    return true;
#else
    (void)cfg;
    (void)use_tls;
    return false;
#endif
}

bool ApClient::connect_live(const ConnectionConfig &cfg, bool use_tls) {
    if (cfg.host.empty() || cfg.slot_name.empty() || cfg.port == 0) {
        return false;
    }
#ifdef _WIN32
    disconnect();
    cfg_ = cfg;
    last_received_index_ = 0;
    goal_sent_ = false;
    connect_sent_ = false;
    initial_sync_pending_ = true;

    bool opened = try_open_ws(cfg, use_tls);
    if (!opened && use_tls && is_local_host_name(cfg.host)) {
        opened = try_open_ws(cfg, false);
    }
    if (!opened) {
        push_toast("AP Connection Failed", "Could not reach " + cfg.host + ":" + std::to_string(cfg.port),
                   ToastKind::Error);
        return false;
    }

    ws_stop_.store(false);
    state_.store(ConnectionState::Connecting);
    ws_recv_thread_ = std::thread(&ApClient::ws_recv_loop, this);
    chat_log_.push_back("[AP Live] Connecting to " + cfg.host + ":" + std::to_string(cfg.port));
    push_toast("Archipelago Connecting", cfg.slot_name + " @ " + cfg.host, ToastKind::Info);
    return true;
#else
    (void)use_tls;
    push_toast("AP Live Unavailable", "WebSocket transport requires Windows build", ToastKind::Error);
    return false;
#endif
}

void ApClient::ws_recv_loop() {
#ifdef _WIN32
    constexpr size_t kMaxFrameBytes = 4u * 1024u * 1024u;
    std::string accum;
    char buf[8192];
    while (!ws_stop_.load() && ws_socket_) {
        DWORD bytes_read = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE btype{};
        DWORD err = WinHttpWebSocketReceive(static_cast<HINTERNET>(ws_socket_),
                                            buf, sizeof(buf), &bytes_read, &btype);
        if (err != NO_ERROR) {
            if (!ws_stop_.load()) {
                state_.store(ConnectionState::Disconnected);
            }
            break;
        }
        if (btype == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            state_.store(ConnectionState::Disconnected);
            break;
        }
        if (bytes_read > 0 && accum.size() + bytes_read <= kMaxFrameBytes) {
            accum.append(buf, bytes_read);
        }
        if (btype == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
            if (!accum.empty()) {
                std::lock_guard<std::mutex> lock(ws_recv_mtx_);
                ws_recv_queue_.push_back(std::move(accum));
                accum.clear();
            }
        }
    }
#endif
}

bool ApClient::send_live_packet(const std::string &json_packet) {
#ifdef _WIN32
    std::lock_guard<std::mutex> lock(ws_send_mtx_);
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
    std::lock_guard<std::mutex> lock(ws_recv_mtx_);
    if (ws_recv_queue_.empty()) return false;
    out_json = std::move(ws_recv_queue_.front());
    ws_recv_queue_.pop_front();
    return true;
}

void ApClient::disconnect() {
    uninstall_game_hooks();
    ws_stop_.store(true);
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(ws_send_mtx_);
        if (ws_socket_) {
            WinHttpWebSocketClose(static_cast<HINTERNET>(ws_socket_),
                                  WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
            WinHttpCloseHandle(static_cast<HINTERNET>(ws_socket_));
            ws_socket_ = nullptr;
        }
    }
    if (ws_recv_thread_.joinable()) {
        ws_recv_thread_.join();
    }
    if (ws_connect_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(ws_connect_));
        ws_connect_ = nullptr;
    }
    if (ws_session_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(ws_session_));
        ws_session_ = nullptr;
    }
#else
    if (ws_recv_thread_.joinable()) {
        ws_recv_thread_.join();
    }
#endif
    {
        std::lock_guard<std::mutex> lock(ws_recv_mtx_);
        ws_recv_queue_.clear();
    }
    state_.store(ConnectionState::Disconnected);
    connect_sent_ = false;
    initial_sync_pending_ = false;
    solo_placement_.clear();
    player_names_.clear();
    slot_games_.clear();
    scouted_locations_.clear();
    sent_toasted_locations_.clear();
}

bool ApClient::start_play_solo(uint64_t seed, ApGoal goal) {
    disconnect();
    goal_ = goal;
    state_.store(ConnectionState::SoloOffline);
    solo_placement_.clear();
    checked_locations_.clear();
    permits_[0] = permits_[1] = permits_[2] = 0;
    has_flying_disc_ = false;
    trick_books_ = 0;
    last_received_index_ = 0;
    goal_sent_ = false;
    own_slot_ = 1;
    player_names_[1] = "Play Solo";

    /* Build all 52 active in-game locations matching apworld/nintendogs/locations.py */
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
    for (uint32_t sh = 0; sh < 6; ++sh) {
        locs.push_back(kApBaseId + 4100u + sh);
    }

    /* Build item pool matching apworld/nintendogs/items.py */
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
    for (int i = 0; i < 4; ++i) items.push_back(kItemAccessory);
    const uint32_t fillers[5] = {kItemCashBundle, kItemTpBoost, kItemTreatPack, kItemMudTrap, kItemFleaTrap};
    size_t fidx = 0;
    while (items.size() < locs.size()) {
        items.push_back(fillers[fidx++ % 5]);
    }

    /* Verify beatability via sphere solver so Play Solo never softlocks */
    auto can_reach_solo = [](uint32_t loc_id, const int p[3], bool disc, int tb) -> bool {
        uint32_t rel = loc_id - kApBaseId;
        if (rel >= 1000u && rel < 2000u) {
            uint32_t t = (rel - 1000u) / 10u;
            uint32_t c = (rel - 1000u) % 10u;
            if (c == 0u) return true;
            if (t >= 3u) return false;
            if (p[t] < static_cast<int>(c)) return false;
            if (t == GAME_CONTEST_DISC && !disc) return false;
            return true;
        }
        if (rel >= 2001u && rel <= 2015u) {
            uint32_t num = rel - 2000u;
            if (num <= 5u) return true;
            int total_prog = p[0] + p[1] + p[2] + tb;
            return total_prog >= (num <= 10u ? 1 : 2);
        }
        if (rel >= 3000u && rel < 3010u) {
            return (rel - 3000u) < 5u || tb >= 1;
        }
        if (rel >= 4000u && rel < 4006u) {
            uint32_t idx = rel - 4000u;
            int permits = p[0] + p[1] + p[2];
            if (idx <= 1u) return true;
            if (idx == 2u) return permits >= 2;
            if (idx == 3u) return permits >= 4;
            if (idx == 4u) return permits >= 6;
            return permits >= 9;
        }
        return true; /* Shop milestones */
    };

    std::mt19937_64 rng(seed);
    bool placed_ok = false;
    for (int attempt = 0; attempt < 256; ++attempt) {
        std::shuffle(items.begin(), items.end(), rng);
        solo_placement_.clear();
        for (size_t i = 0; i < locs.size(); ++i) {
            solo_placement_[locs[i]] = items[i];
        }
        int p[3] = {0, 0, 0};
        bool disc = false;
        int tb = 0;
        std::unordered_set<uint32_t> sim_checked;
        bool progress = true;
        while (progress) {
            progress = false;
            for (uint32_t lid : locs) {
                if (sim_checked.count(lid)) continue;
                if (can_reach_solo(lid, p, disc, tb)) {
                    sim_checked.insert(lid);
                    progress = true;
                    uint32_t it = solo_placement_[lid];
                    if (it == kItemProgDisc) p[0]++;
                    else if (it == kItemProgAgility) p[1]++;
                    else if (it == kItemProgObedience) p[2]++;
                    else if (it == kItemFlyingDisc) disc = true;
                    else if (it == kItemTrickBook) tb++;
                }
            }
        }
        if (sim_checked.size() == locs.size()) {
            placed_ok = true;
            break;
        }
    }
    if (!placed_ok) {
        solo_placement_.clear();
        for (size_t i = 0; i < locs.size(); ++i) {
            solo_placement_[locs[i]] = items[i];
        }
    }

    chat_log_.push_back("[Play Solo] Generated offline seed #" + std::to_string(seed));
    push_toast("Play Solo Active", "Seed #" + std::to_string(seed), ToastKind::Info);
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

std::string ApClient::player_name(int slot) const {
    if (slot == 0) return "Server";
    auto it = player_names_.find(slot);
    if (it != player_names_.end() && !it->second.empty()) {
        return it->second;
    }
    return "Player " + std::to_string(slot);
}

std::string ApClient::resolve_item_name(int64_t item_id, int for_slot) const {
    auto git = slot_games_.find(for_slot);
    if (git != slot_games_.end()) {
        auto dit = game_item_names_.find(git->second);
        if (dit != game_item_names_.end()) {
            auto iit = dit->second.find(item_id);
            if (iit != dit->second.end()) return iit->second;
        }
    }
    if (item_id >= static_cast<int64_t>(kApBaseId) && item_id < static_cast<int64_t>(kApBaseId + 100000u)) {
        return item_display_name(static_cast<uint32_t>(item_id));
    }
    return "Item #" + std::to_string(item_id);
}

std::string ApClient::resolve_location_name(int64_t loc_id, int for_slot) const {
    auto git = slot_games_.find(for_slot);
    if (git != slot_games_.end()) {
        auto dit = game_loc_names_.find(git->second);
        if (dit != game_loc_names_.end()) {
            auto lit = dit->second.find(loc_id);
            if (lit != dit->second.end()) return lit->second;
        }
    }
    if (loc_id >= static_cast<int64_t>(kApBaseId) && loc_id < static_cast<int64_t>(kApBaseId + 100000u)) {
        return nintendogs_location_name(static_cast<uint32_t>(loc_id));
    }
    return "Location #" + std::to_string(loc_id);
}

void ApClient::send_location_check(uint32_t raw_game_loc_id) {
    uint32_t ap_loc_id = (raw_game_loc_id >= kApBaseId) ? raw_game_loc_id : (kApBaseId + raw_game_loc_id);
    if (!checked_locations_.insert(ap_loc_id).second) {
        return; /* Already checked */
    }
    if (state_.load() == ConnectionState::SoloOffline) {
        auto it = solo_placement_.find(ap_loc_id);
        if (it != solo_placement_.end()) {
            receive_item(it->second, "Play Solo");
        }
    } else {
        /* If we already scouted this location, show immediate sent-check toast with recipient username */
        auto sit = scouted_locations_.find(ap_loc_id);
        if (sit != scouted_locations_.end() && sit->second.receiver_slot != own_slot_) {
            std::string iname = resolve_item_name(sit->second.item_id, sit->second.receiver_slot);
            std::string rname = player_name(sit->second.receiver_slot);
            push_toast("Sent: " + iname, "To " + rname, ToastKind::Sent);
            chat_log_.push_back("[Sent] " + iname + " -> " + rname +
                                " (" + nintendogs_location_name(ap_loc_id) + ")");
            sent_toasted_locations_.insert(ap_loc_id);
        }
        if (ws_socket_) {
            send_live_packet(build_location_checks_packet({ap_loc_id}));
        }
    }
    check_and_send_goal();
}

void ApClient::check_and_send_goal() {
    if (!goal_sent_ && is_goal_completed()) {
        goal_sent_ = true;
        push_toast("Goal Completed!", "Congratulations!", ToastKind::Goal);
        chat_log_.push_back("[AP] Goal completed!");
        if (ws_socket_) {
            send_live_packet(build_status_update_packet(30)); /* CLIENT_GOAL */
        }
    }
}

void ApClient::receive_item(uint32_t ap_item_id, const std::string &sender_name, int flags) {
    apply_item_to_game(ap_item_id, sender_name, flags, false);
}

void ApClient::apply_item_to_game(uint32_t ap_item_id, const std::string &sender,
                                  int flags, bool suppress_toast) {
    std::string name = item_display_name(ap_item_id);
    ToastKind kind = classify_item_toast_kind(ap_item_id, flags);
    if (!suppress_toast) {
        std::string title = (sender == "Yourself") ? ("Found: " + name) : ("Received: " + name);
        std::string detail = (sender == "Yourself") ? "From your world" : ("From " + sender);
        push_toast(title, detail, kind);
    }
    chat_log_.push_back("[Item] " + name + " (from " + sender + ")");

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
    return "[{\"cmd\":\"Connect\",\"game\":\"Nintendogs\",\"name\":\"" + json_escape(cfg_.slot_name) +
           "\",\"password\":\"" + json_escape(cfg_.password) +
           "\",\"uuid\":\"nintendogs-decrypted-native\",\"version\":{\"major\":0,\"minor\":5,\"build\":0,\"class\":\"Version\"},\"items_handling\":7,\"tags\":[\"AP\"],\"slot_data\":true}]";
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

std::string ApClient::build_location_scouts_packet(const std::vector<uint32_t> &ap_loc_ids,
                                                   int create_as_hint) const {
    std::string out = "[{\"cmd\":\"LocationScouts\",\"locations\":[";
    for (size_t i = 0; i < ap_loc_ids.size(); ++i) {
        if (i > 0) out += ",";
        out += std::to_string(ap_loc_ids[i]);
    }
    out += "],\"create_as_hint\":" + std::to_string(create_as_hint) + "}]";
    return out;
}

std::string ApClient::build_get_data_package_packet(const std::vector<std::string> &games) const {
    std::string out = "[{\"cmd\":\"GetDataPackage\",\"games\":[";
    for (size_t i = 0; i < games.size(); ++i) {
        if (i > 0) out += ",";
        out += "\"" + json_escape(games[i]) + "\"";
    }
    out += "]}]";
    return out;
}

std::string ApClient::build_say_packet(const std::string &text) const {
    return "[{\"cmd\":\"Say\",\"text\":\"" + json_escape(text) + "\"}]";
}

std::string ApClient::build_status_update_packet(int status) const {
    return "[{\"cmd\":\"StatusUpdate\",\"status\":" + std::to_string(status) + "}]";
}

std::string ApClient::build_sync_packet() const {
    return "[{\"cmd\":\"Sync\"}]";
}

int ApClient::handle_incoming_packet(const std::string &json_packet) {
    JsonVal root;
    JsonParser parser(json_packet);
    if (!parser.parse(root)) return 0;

    std::vector<const JsonVal *> frames;
    if (root.is_array()) {
        for (const auto &el : root.arr) {
            if (el.is_object()) frames.push_back(&el);
        }
    } else if (root.is_object()) {
        frames.push_back(&root);
    }

    int received_items_count = 0;

    for (const JsonVal *pkt : frames) {
        const std::string cmd = pkt->str("cmd");

        if (cmd == "RoomInfo") {
            seed_name_ = pkt->str("seed_name");
            bool needs_pw = pkt->boolean("password", false);
            if (needs_pw && cfg_.password.empty()) {
                push_toast("Password Required", "Enter room password in AP Panel", ToastKind::Error);
                chat_log_.push_back("[AP Error] Room requires a password.");
                state_.store(ConnectionState::Disconnected);
                continue;
            }
            if (ws_socket_ && !connect_sent_) {
                connect_sent_ = true;
                send_live_packet(build_connect_packet());
            }
        } else if (cmd == "ConnectionRefused") {
            std::string reason = "Connection refused";
            if (const JsonVal *errs = pkt->get("errors"); errs && errs->is_array() && !errs->arr.empty()) {
                if (errs->arr[0].is_string()) {
                    reason = refusal_message(errs->arr[0].s);
                }
            }
            push_toast("AP Connection Refused", reason, ToastKind::Error);
            chat_log_.push_back("[AP Refused] " + reason);
            state_.store(ConnectionState::Disconnected);
        } else if (cmd == "Connected") {
            team_ = static_cast<int>(pkt->integer("team", 0));
            own_slot_ = static_cast<int>(pkt->integer("slot", 0));
            state_.store(ConnectionState::Connected);

            /* Parse players table (slot -> alias || name) */
            if (const JsonVal *players = pkt->get("players"); players && players->is_array()) {
                for (const auto &p : players->arr) {
                    if (!p.is_object()) continue;
                    int pteam = static_cast<int>(p.integer("team", 0));
                    int pslot = static_cast<int>(p.integer("slot", 0));
                    if (pteam != team_ || pslot <= 0) continue;
                    std::string alias = p.str("alias");
                    std::string name = p.str("name");
                    player_names_[pslot] = alias.empty() ? name : alias;
                }
            }

            /* Parse slot_info (slot -> game) */
            std::set<std::string> unique_games;
            if (const JsonVal *si = pkt->get("slot_info"); si && si->is_object()) {
                for (const auto &kv : si->obj) {
                    int s = std::atoi(kv.first.c_str());
                    if (s > 0 && kv.second.is_object()) {
                        std::string g = kv.second.str("game");
                        if (!g.empty()) {
                            slot_games_[s] = g;
                            unique_games.insert(g);
                        }
                    }
                }
            }

            /* Parse slot_data (goal, required_trophies, trainer_points_goal) */
            if (const JsonVal *sd = pkt->get("slot_data"); sd && sd->is_object()) {
                std::string g = sd->str("goal");
                if (g == "championship_sweep") goal_ = ApGoal::ChampionshipSweep;
                else if (g == "trainer_points") goal_ = ApGoal::TrainerPoints;
                else if (g == "trophy_hunt") goal_ = ApGoal::TrophyHunt;
                if (sd->get("required_trophies")) {
                    int rt = static_cast<int>(sd->integer("required_trophies", 10));
                    required_trophies_ = std::max(3, std::min(15, rt));
                }
                if (sd->get("trainer_points_goal")) {
                    int64_t tp = sd->integer("trainer_points_goal", 14000);
                    trainer_points_goal_ = static_cast<uint32_t>(std::max<int64_t>(1000, std::min<int64_t>(20000, tp)));
                }
            }

            /* Reconcile checked_locations (resend any locally checked offline locations) */
            std::unordered_set<uint32_t> server_checked;
            std::vector<uint32_t> all_own_locs;
            if (const JsonVal *cl = pkt->get("checked_locations"); cl && cl->is_array()) {
                for (const auto &v : cl->arr) {
                    if (v.is_int() && v.i > 0) {
                        uint32_t id = static_cast<uint32_t>(v.i);
                        server_checked.insert(id);
                        all_own_locs.push_back(id);
                    }
                }
            }
            if (const JsonVal *ml = pkt->get("missing_locations"); ml && ml->is_array()) {
                for (const auto &v : ml->arr) {
                    if (v.is_int() && v.i > 0) {
                        all_own_locs.push_back(static_cast<uint32_t>(v.i));
                    }
                }
            }

            std::vector<uint32_t> unsent_local;
            for (uint32_t loc : checked_locations_) {
                if (!server_checked.count(loc)) unsent_local.push_back(loc);
            }
            for (uint32_t loc : server_checked) {
                checked_locations_.insert(loc);
            }

            std::string my_name = player_name(own_slot_);
            push_toast("Archipelago Connected",
                       my_name + " (" + std::to_string(checked_locations_.size()) + " checked)",
                       ToastKind::Info);
            chat_log_.push_back("[AP] Connected as " + my_name +
                                " (slot " + std::to_string(own_slot_) + ")");

            if (ws_socket_) {
                if (!unsent_local.empty()) {
                    send_live_packet(build_location_checks_packet(unsent_local));
                }
                if (!unique_games.empty()) {
                    std::vector<std::string> glist(unique_games.begin(), unique_games.end());
                    send_live_packet(build_get_data_package_packet(glist));
                }
                if (!all_own_locs.empty()) {
                    send_live_packet(build_location_scouts_packet(all_own_locs, 0));
                }
            }
        } else if (cmd == "DataPackage") {
            const JsonVal *data = pkt->get("data");
            const JsonVal *games = (data && data->is_object()) ? data->get("games") : nullptr;
            if (games && games->is_object()) {
                for (const auto &gkv : games->obj) {
                    const std::string &gname = gkv.first;
                    if (!gkv.second.is_object()) continue;
                    if (const JsonVal *imap = gkv.second.get("item_name_to_id"); imap && imap->is_object()) {
                        auto &dst = game_item_names_[gname];
                        for (const auto &ikv : imap->obj) {
                            if (ikv.second.is_int()) dst[ikv.second.i] = ikv.first;
                        }
                    }
                    if (const JsonVal *lmap = gkv.second.get("location_name_to_id"); lmap && lmap->is_object()) {
                        auto &dst = game_loc_names_[gname];
                        for (const auto &lkv : lmap->obj) {
                            if (lkv.second.is_int()) dst[lkv.second.i] = lkv.first;
                        }
                    }
                }
            }
        } else if (cmd == "LocationInfo") {
            if (const JsonVal *locs = pkt->get("locations"); locs && locs->is_array()) {
                for (const auto &lv : locs->arr) {
                    if (!lv.is_object()) continue;
                    int64_t loc_id = lv.integer("location", 0);
                    if (loc_id <= 0) continue;
                    ScoutedLocation sl;
                    sl.item_id = lv.integer("item", 0);
                    sl.receiver_slot = static_cast<int>(lv.integer("player", 0));
                    sl.flags = static_cast<int>(lv.integer("flags", 0));
                    scouted_locations_[static_cast<uint32_t>(loc_id)] = sl;
                }
            }
        } else if (cmd == "RoomUpdate") {
            if (const JsonVal *cl = pkt->get("checked_locations"); cl && cl->is_array()) {
                for (const auto &v : cl->arr) {
                    if (v.is_int() && v.i > 0) {
                        checked_locations_.insert(static_cast<uint32_t>(v.i));
                    }
                }
            }
            if (const JsonVal *players = pkt->get("players"); players && players->is_array()) {
                for (const auto &p : players->arr) {
                    if (!p.is_object()) continue;
                    int pteam = static_cast<int>(p.integer("team", 0));
                    int pslot = static_cast<int>(p.integer("slot", 0));
                    if (pteam != team_ || pslot <= 0) continue;
                    std::string alias = p.str("alias");
                    std::string name = p.str("name");
                    player_names_[pslot] = alias.empty() ? name : alias;
                }
            }
        } else if (cmd == "ReceivedItems") {
            size_t start_index = static_cast<size_t>(std::max<int64_t>(0, pkt->integer("index", 0)));
            const JsonVal *items = pkt->get("items");
            if (!items || !items->is_array()) continue;

            /* Suppress toast flood on initial bulk reconnect replay (>4 items at index 0) */
            bool bulk_replay = (initial_sync_pending_ && start_index == 0u && items->arr.size() > 4u);
            int synced_this_burst = 0;

            size_t cur_index = start_index;
            for (const auto &iv : items->arr) {
                if (cur_index >= last_received_index_ && iv.is_object()) {
                    int64_t item_id = iv.integer("item", -1);
                    int sender_slot = static_cast<int>(iv.integer("player", 0));
                    int flags = static_cast<int>(iv.integer("flags", 0));
                    if (item_id >= static_cast<int64_t>(kApBaseId) &&
                        item_id < static_cast<int64_t>(kApBaseId + 100000u)) {
                        std::string sender;
                        if (sender_slot == 0) sender = "Server";
                        else if (own_slot_ > 0 && sender_slot == own_slot_) sender = "Yourself";
                        else sender = player_name(sender_slot);

                        apply_item_to_game(static_cast<uint32_t>(item_id), sender, flags, bulk_replay);
                        received_items_count++;
                        synced_this_burst++;
                    }
                    last_received_index_ = cur_index + 1;
                }
                cur_index++;
            }
            if (bulk_replay && synced_this_burst > 0) {
                push_toast("Multiworld Synced",
                           "Restored " + std::to_string(synced_this_burst) + " received items",
                           ToastKind::Info);
            }
            initial_sync_pending_ = false;
            check_and_send_goal();
        } else if (cmd == "PrintJSON") {
            const std::string ptype = pkt->str("type");
            std::string full_text;
            if (const JsonVal *data = pkt->get("data"); data && data->is_array()) {
                for (const auto &part : data->arr) {
                    if (!part.is_object()) continue;
                    std::string part_type = part.str("type");
                    std::string part_text = part.str("text");
                    if (part_type == "player_id") {
                        int ps = std::atoi(part_text.c_str());
                        full_text += player_name(ps);
                    } else if (part_type == "item_id") {
                        int64_t iid = std::strtoll(part_text.c_str(), nullptr, 10);
                        int pslot = static_cast<int>(part.integer("player", 0));
                        full_text += resolve_item_name(iid, pslot);
                    } else if (part_type == "location_id") {
                        int64_t lid = std::strtoll(part_text.c_str(), nullptr, 10);
                        int pslot = static_cast<int>(part.integer("player", 0));
                        full_text += resolve_location_name(lid, pslot);
                    } else {
                        full_text += part_text;
                    }
                }
            }

            if (ptype == "ItemSend" || ptype == "ItemCheat") {
                const JsonVal *item_obj = pkt->get("item");
                int receiving = static_cast<int>(pkt->integer("receiving", 0));
                if (item_obj && item_obj->is_object()) {
                    int sender = static_cast<int>(item_obj->integer("player", 0));
                    int64_t iid = item_obj->integer("item", 0);
                    int64_t lid = item_obj->integer("location", 0);
                    /* Notify when WE sent a check to ANOTHER player (with their real username!) */
                    if (ptype == "ItemSend" && own_slot_ > 0 && sender == own_slot_ &&
                        receiving > 0 && receiving != own_slot_) {
                        uint32_t loc_u32 = (lid > 0) ? static_cast<uint32_t>(lid) : 0u;
                        if (loc_u32 == 0u || !sent_toasted_locations_.count(loc_u32)) {
                            std::string iname = resolve_item_name(iid, receiving);
                            std::string rname = player_name(receiving);
                            push_toast("Sent: " + iname, "To " + rname, ToastKind::Sent);
                            if (loc_u32 != 0u) sent_toasted_locations_.insert(loc_u32);
                        }
                    }
                    if (own_slot_ == 0 || sender == own_slot_ || receiving == own_slot_) {
                        if (!full_text.empty()) chat_log_.push_back("[AP] " + full_text);
                    }
                }
            } else if (ptype == "Hint") {
                bool found = pkt->boolean("found", false);
                if (!full_text.empty()) {
                    hints_.push_back(full_text);
                    chat_log_.push_back("[Hint] " + full_text);
                    if (!found) {
                        push_toast("Archipelago Hint", full_text, ToastKind::Hint);
                    }
                }
            } else if (ptype == "Chat") {
                int sender = static_cast<int>(pkt->integer("slot", 0));
                std::string msg = pkt->str("message");
                if (!full_text.empty()) chat_log_.push_back(full_text);
                if (sender != own_slot_ && !msg.empty() && msg[0] != '!') {
                    push_toast("Chat: " + player_name(sender), msg, ToastKind::Chat);
                }
            } else if (ptype == "ServerChat") {
                std::string msg = pkt->str("message");
                if (!msg.empty()) {
                    chat_log_.push_back("[Server] " + msg);
                    push_toast("Server", msg, ToastKind::Info);
                }
            } else if (ptype == "Goal") {
                if (!full_text.empty()) {
                    chat_log_.push_back("[Goal] " + full_text);
                    push_toast("Player Goal!", full_text, ToastKind::Goal);
                }
            } else if (ptype == "Join" || ptype == "Part" || ptype == "Countdown") {
                if (!full_text.empty()) chat_log_.push_back("[Room] " + full_text);
            }
        }
    }

    return received_items_count;
}

bool ApClient::can_enter_contest(GameContestType type, GameContestClass cls) const {
    if (static_cast<int>(type) < 0 || type >= GAME_CONTEST_COUNT) return false;
    if (static_cast<int>(cls) < 0 || cls >= GAME_CLASS_COUNT) return false;
    if (cls == GAME_CLASS_BEGINNER) return true;
    int required = static_cast<int>(cls);
    if (permits_[type] < required) return false;
    if (type == GAME_CONTEST_DISC && !has_flying_disc_) return false;
    return true;
}

int ApClient::permit_count(GameContestType type) const {
    if (static_cast<int>(type) < 0 || type >= GAME_CONTEST_COUNT) return 0;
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
        return gs_->trainer_points >= trainer_points_goal_;
    case ApGoal::TrophyHunt: {
        int gold = 0;
        for (int t = 0; t < GAME_CONTEST_COUNT; ++t) {
            for (int c = 0; c < GAME_CLASS_COUNT; ++c) {
                if (gs_->trophies[t][c] == 3u) gold++;
            }
        }
        return gold >= required_trophies_;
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
