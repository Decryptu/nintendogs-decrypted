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

void ap_bridge_poll(ApBridgeHandle *h, void (*on_toast)(const char *text, void *ud), void *ud) {
    if (!h) return;
    std::string incoming;
    if (h->client.poll_live_packet(incoming)) {
        h->client.handle_incoming_packet(incoming);
    }
    nintendogs::ap::ToastNotification toast;
    while (h->client.pop_toast(toast)) {
        std::string combined = toast.title + " - " + toast.detail;
        std::printf("[AP] %s\n", combined.c_str());
        std::fflush(stdout);
        if (on_toast) on_toast(combined.c_str(), ud);
    }
}

} // extern "C"
