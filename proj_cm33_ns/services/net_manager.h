/*******************************************************************************
 * net_manager.h — Wi-Fi bring-up and policy (CM33_NS)
 *
 * Policy
 *   1. Bring up SDIO + WHD + WCM in concurrent AP+STA mode.
 *   2. If credentials exist (app_config.h or set at runtime) join as STA.
 *   3. If the station is not connected, run a WPA2 SoftAP for setup so a
 *      phone can always reach the dashboard at http://192.168.10.1/
 *   4. The SoftAP goes down while the board joins a router (one radio, one
 *      channel) and returns only if the join fails or the link is lost.
 *
 * All Wi-Fi calls happen in the net task; other tasks only post requests.
 ******************************************************************************/
#ifndef NET_MANAGER_H
#define NET_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

bool net_manager_start(void);

/* Requests (non-blocking, queued to the net task). Return false if the queue
 * is full or the arguments are invalid. */
bool net_request_join(const char *ssid, const char *password);
bool net_request_scan(void);
bool net_request_ap(bool on);

/* True once SDIO + WHD + lwIP are up (sockets may be created). */
bool net_stack_ready(void);

/* Called by the web server for its request counter in the status block. */
void net_note_http_request(void);

#endif /* NET_MANAGER_H */
