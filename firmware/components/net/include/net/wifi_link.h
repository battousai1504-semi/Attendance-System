#pragma once

/* Wi-Fi station link to the school network, plus SNTP once online. The link
 * reconnects forever with a short backoff. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/* Requires esp_netif_init() and the default event loop. */
esp_err_t wifi_link_start(const char *ssid, const char *password);

bool wifi_link_online(void);

/* RSSI of the current access point, or -127 when offline. */
int wifi_link_rssi(void);

/* Seconds since the link was last online (or since start); 0 while online. */
int64_t wifi_link_offline_s(void);
