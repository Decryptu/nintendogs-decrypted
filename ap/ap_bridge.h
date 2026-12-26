#ifndef NINTENDOGS_AP_BRIDGE_H
#define NINTENDOGS_AP_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

#include "gameplay.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ApBridgeHandle ApBridgeHandle;

ApBridgeHandle *ap_bridge_create(GameState *gs);
void ap_bridge_destroy(ApBridgeHandle *h);
bool ap_bridge_start_solo(ApBridgeHandle *h, uint64_t seed);
bool ap_bridge_connect_live(ApBridgeHandle *h, const char *host, uint16_t port,
                            const char *slot_name, const char *password, bool use_tls);
void ap_bridge_poll(ApBridgeHandle *h, void (*on_toast)(const char *text, void *ud), void *ud);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_AP_BRIDGE_H */
