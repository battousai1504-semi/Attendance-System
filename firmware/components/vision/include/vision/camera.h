#pragma once

/* OV2640 in JPEG VGA with two PSRAM frame buffers. */

#include "esp_err.h"

esp_err_t camera_start(void);
/* Full power-cycle of the driver after repeated frame failures. */
esp_err_t camera_restart(void);
