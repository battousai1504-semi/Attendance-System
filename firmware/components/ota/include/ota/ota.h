#pragma once

/* Over-the-air updates into the second app slot.
 *
 * The backend announces {version, url, size, sha256}. The image is checked
 * against all four before it becomes bootable. On its first boot the new
 * image must reach ota_confirm_boot(); otherwise the bootloader (or
 * ota_reject_boot) returns to the previous image. */

#include <stdbool.h>

#include "esp_err.h"

/* Call once camera, storage and face engine work. */
void ota_confirm_boot(void);
/* Call when a boot health check fails; restarts into the old image if this
 * boot was an unconfirmed update, otherwise returns. */
void ota_reject_boot(const char *reason);

/* Starts the background checker (first check after 60 s, then every 6 h).
 * Needs a running uploader. */
esp_err_t ota_start(void);

/* True while downloading; the app should pause recognition. */
bool ota_in_progress(void);
