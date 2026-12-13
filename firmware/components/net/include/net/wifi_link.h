#pragma once

/* All Wi-Fi: the station link to the school network (reconnects forever,
 * starts SNTP once online) and the robot's own access point for the setup
 * page. The two run side by side, so changing networks needs no restart. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Brings up netif, the default event loop and the radio. Call once. */
esp_err_t wifi_link_init(void);

/* Joins a network in the background and keeps reconnecting to it. */
esp_err_t wifi_link_join(const char *ssid, const char *password);

typedef enum {
    WIFI_JOIN_OK,
    WIFI_JOIN_WRONG_PASSWORD,
    WIFI_JOIN_NOT_FOUND,
    WIFI_JOIN_FAILED,
} wifi_join_result_t;

/* Tries another network and waits for the outcome. On success the robot
 * stays on it; on failure it goes back to the previous one. */
wifi_join_result_t wifi_link_try(const char *ssid, const char *password, int timeout_s);

bool wifi_link_online(void);
int wifi_link_rssi(void);          /* -127 when offline */
int64_t wifi_link_offline_s(void); /* 0 while online */
void wifi_link_ssid(char out[33]); /* network joined or being joined */

esp_err_t wifi_link_open_ap(const char *ssid, const char *password);
void wifi_link_close_ap(void);

typedef struct {
    char ssid[33];
    int rssi;
    bool open; /* no password */
} wifi_network_t;

/* Blocking 2.4 GHz scan, strongest first, without duplicates or hidden
 * networks. Returns the number found. */
int wifi_link_scan(wifi_network_t *out, int capacity);
