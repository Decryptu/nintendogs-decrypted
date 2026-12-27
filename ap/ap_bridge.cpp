#include "ap_bridge.h"
#include "ap_client.hpp"

#include <cstdio>

struct ApBridgeHandle {
    nintendogs::ap::ApClient client;
    explicit ApBridgeHandle(GameState *gs) : client(gs) {}
};

extern "C" {

ApBridgeHandle *ap_bridge_create(GameState *gs) {
    return new ApBridgeHandle(gs);
}

void ap_bridge_destroy(ApBridgeHandle *h) {
    if (!h) return;
    h->client.disconnect();
    delete h;
}

bool ap_bridge_start_solo(ApBridgeHandle *h, uint64_t seed) {
    if (!h) return false;
    if (!h->client.start_play_solo(seed)) return false;
    h->client.install_game_hooks();
    return true;
}

bool ap_bridge_connect_live(ApBridgeHandle *h, const char *host, uint16_t port,
                            const char *slot_name, const char *password, bool use_tls) {
    if (!h || !host || !slot_name) return false;
    nintendogs::ap::ConnectionConfig cfg;
    cfg.host = host;
    cfg.port = port;
    cfg.slot_name = slot_name;
    if (password) cfg.password = password;
    if (!h->client.connect_live(cfg, use_tls)) return false;
    h->client.install_game_hooks();
    return true;
}

void ap_bridge_disconnect(ApBridgeHandle *h) {
    if (!h) return;
    h->client.disconnect();
}

void ap_bridge_poll(ApBridgeHandle *h, ApToastCallback on_toast, void *ud) {
    if (!h) return;
    std::string incoming;
    while (h->client.poll_live_packet(incoming)) {
        h->client.handle_incoming_packet(incoming);
    }
    nintendogs::ap::ToastNotification toast;
    while (h->client.pop_toast(toast)) {
        std::printf("[AP] %s - %s\n", toast.title.c_str(), toast.detail.c_str());
        std::fflush(stdout);
        if (on_toast) {
            on_toast(toast.title.c_str(), toast.detail.c_str(),
                     static_cast<ApToastKind>(toast.kind), ud);
        }
    }
}

void ap_bridge_request_hint(ApBridgeHandle *h, const char *item_name) {
    if (!h || !item_name) return;
    h->client.request_hint(item_name);
}

void ap_bridge_send_chat(ApBridgeHandle *h, const char *message) {
    if (!h || !message || !message[0]) return;
    h->client.send_chat(message);
}

void ap_bridge_get_hud_status(const ApBridgeHandle *h, ApHudStatus *out) {
    if (!out) return;
    out->active = false;
    out->is_solo = false;
    out->connecting = false;
    out->disc_permits = 0;
    out->agility_permits = 0;
    out->obedience_permits = 0;
    out->has_flying_disc = false;
    out->trick_books = 0;
    out->checked_locations = 0;
    out->goal_done = false;
    if (!h) return;
    auto st = h->client.state();
    out->active = (st == nintendogs::ap::ConnectionState::Connected ||
                   st == nintendogs::ap::ConnectionState::SoloOffline);
    out->connecting = (st == nintendogs::ap::ConnectionState::Connecting);
    out->is_solo = (st == nintendogs::ap::ConnectionState::SoloOffline);
    out->disc_permits = h->client.permit_count(GAME_CONTEST_DISC);
    out->agility_permits = h->client.permit_count(GAME_CONTEST_AGILITY);
    out->obedience_permits = h->client.permit_count(GAME_CONTEST_OBEDIENCE);
    out->has_flying_disc = h->client.has_flying_disc();
    out->trick_books = h->client.trick_book_count();
    out->checked_locations = static_cast<uint32_t>(h->client.checked_location_count());
    out->goal_done = h->client.is_goal_completed();
}

} // extern "C"
