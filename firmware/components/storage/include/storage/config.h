#pragma once

/* Runtime network/cloud configuration in a two-slot (A/B) NVS store.
 *
 * Saving writes the inactive slot, verifies it, then switches the active
 * pointer, so a power loss leaves the previous configuration in force. The
 * record layout is byte-identical to v3 (NVS "device_cfg", keys "slot_a",
 * "slot_b", "active") so a deployed robot keeps its settings. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/kv.h"

#define CONFIG_MAGIC          0x43445032U
#define CONFIG_SCHEMA_VERSION 1U
#define CONFIG_SLOT_NONE      0xffU

#define CONFIG_WIFI_SSID_MAX     32
#define CONFIG_WIFI_PASSWORD_MAX 63
#define CONFIG_CLOUD_URL_MAX     383
#define CONFIG_DEVICE_ID_MAX     31
#define CONFIG_SECRET_MAX        127
#define CONFIG_SECRET_MIN        32

typedef struct {
    char wifi_ssid[CONFIG_WIFI_SSID_MAX + 1];
    char wifi_password[CONFIG_WIFI_PASSWORD_MAX + 1];
    char cloud_url[CONFIG_CLOUD_URL_MAX + 1];
    char device_id[CONFIG_DEVICE_ID_MAX + 1];
    char device_secret[CONFIG_SECRET_MAX + 1];
} config_values_t;

typedef struct {
    uint32_t magic;
    uint16_t schema_version;
    uint16_t payload_size;
    uint32_t generation;
    config_values_t values;
    uint32_t checksum; /* CRC-32 of every byte before this field */
} config_record_t;

typedef struct {
    bool configured;
    bool rollback_available;
    uint8_t active_slot; /* 0 = A, 1 = B, CONFIG_SLOT_NONE */
    uint32_t generation;
} config_status_t;

/* ---- pure codec ---- */
bool config_values_valid(const config_values_t *values);
bool config_record_prepare(const config_values_t *values, uint32_t generation,
                           config_record_t *record);
bool config_record_valid(const config_record_t *record);
uint8_t config_choose_slot(uint8_t requested_slot,
                           bool a_valid, uint32_t a_generation,
                           bool b_valid, uint32_t b_generation);

/* ---- store ---- */
/* ESP_ERR_NOT_FOUND when no valid slot exists. status may be NULL. */
esp_err_t config_load(const kv_t *kv, config_values_t *values, config_status_t *status);
esp_err_t config_save(const kv_t *kv, const config_values_t *values, config_status_t *status);
/* Re-activates the other slot; ESP_ERR_NOT_FOUND when it is not valid. */
esp_err_t config_rollback(const kv_t *kv, config_status_t *status);
/* Removes network/cloud settings only; identities are untouched. */
esp_err_t config_erase(const kv_t *kv);
