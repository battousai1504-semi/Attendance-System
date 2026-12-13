#pragma once

/* Strict parser for the backend's ota_manifest response. Pure. */

#include <stdbool.h>
#include <stdint.h>

#define OTA_VERSION_MAX 32
#define OTA_URL_MAX     512
#define OTA_IMAGE_MAX   0x600000U /* OTA slot size */

typedef struct {
    bool available; /* false when up to date */
    char version[OTA_VERSION_MAX];
    char url[OTA_URL_MAX];
    uint32_t size;
    uint8_t sha256[32];
} ota_manifest_t;

/* Returns false on any malformed field. A manifest for current_version is
 * reported as not available. */
bool ota_manifest_parse(const char *json, const char *current_version, ota_manifest_t *out);
