#ifndef NINTENDOGS_AP_BRIDGE_H
#define NINTENDOGS_AP_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

#include "gameplay.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ApBridgeHandle ApBridgeHandle;

typedef enum ApToastKind {
    AP_TOAST_INFO = 0,
    AP_TOAST_PROGRESSION = 1,
    AP_TOAST_USEFUL = 2,
    AP_TOAST_FILLER = 3,
    AP_TOAST_TRAP = 4,
    AP_TOAST_SENT = 5,
    AP_TOAST_HINT = 6,
    AP_TOAST_GOAL = 7,
    AP_TOAST_CHAT = 8,
    AP_TOAST_ERROR = 9
} ApToastKind;

typedef void (*ApToastCallback)(const char *title, const char *detail, ApToastKind kind, void *ud);

ApBridgeHandle *ap_bridge_create(GameState *gs);
void ap_bridge_destroy(ApBridgeHandle *h);
bool ap_bridge_start_solo(ApBridgeHandle *h, uint64_t seed);
bool ap_bridge_connect_live(ApBridgeHandle *h, const char *host, uint16_t port,
                            const char *slot_name, const char *password, bool use_tls);
void ap_bridge_disconnect(ApBridgeHandle *h);
void ap_bridge_poll(ApBridgeHandle *h, ApToastCallback on_toast, void *ud);
void ap_bridge_request_hint(ApBridgeHandle *h, const char *item_name);
void ap_bridge_send_chat(ApBridgeHandle *h, const char *message);

typedef struct ApHudStatus {
    bool active;
    bool is_solo;
    bool connecting;
    int disc_permits;
    int agility_permits;
    int obedience_permits;
    bool has_flying_disc;
    int trick_books;
    uint32_t checked_locations;
    bool goal_done;
} ApHudStatus;

void ap_bridge_get_hud_status(const ApBridgeHandle *h, ApHudStatus *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_AP_BRIDGE_H */
