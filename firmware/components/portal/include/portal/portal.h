#pragma once

/* The setup page: the robot's own Wi-Fi network, captive DNS, a small JSON
 * API and the embedded page.
 *
 * The HTTP server runs on its own task. Anything that needs the camera or
 * ends the session is left in a mailbox for the recognition loop, which
 * collects it with the portal_take_* functions. */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "setup/capture.h"
#include "setup/classroom.h"
#include "storage/kv.h"

typedef struct {
    const char *ap_ssid;
    const char *ap_password;
    const char *firmware_version;
    classroom_t *room;
    const kv_t *kv;
    bool uploader_running; /* new cloud settings then need a restart */
} portal_config_t;

/* Strings, room and kv must outlive the portal. */
void portal_init(const portal_config_t *config);
esp_err_t portal_open(void);
void portal_close(void);
bool portal_is_open(void);

typedef struct {
    bool start;  /* capture student_id now */
    bool cancel;
    uint16_t student_id;
    bool force;
} portal_capture_request_t;

portal_capture_request_t portal_take_capture_request(void);
void portal_publish_capture(const capture_status_t *status);

/* The teacher pressed "Xong" since the last call. */
bool portal_take_finish(void);
/* Saved settings that only take effect after a restart. */
bool portal_restart_needed(void);
/* Seconds since boot of the last page request, -1 if none. */
int64_t portal_last_used_s(void);
