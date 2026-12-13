#pragma once

/* Background job behind the page's "Kết nối": try the network, check the
 * Internet and the cloud account, then save. */

#include <stdbool.h>

#include "storage/config.h"
#include "storage/kv.h"

/* What the page shows; see connect_job_code(). */
typedef enum {
    CONNECT_IDLE,
    CONNECT_JOINING,
    CONNECT_CHECKING,
    CONNECT_SAVED,
    CONNECT_SAVED_NO_INTERNET, /* right password, but no Internet behind it */
    CONNECT_WRONG_PASSWORD,
    CONNECT_NOT_FOUND,
    CONNECT_JOIN_FAILED,
    CONNECT_NO_INTERNET,
    CONNECT_CLOUD_REJECTED,
    CONNECT_NOT_SAVED,
} connect_state_t;

/* Returns false when a job is already running. cloud_changed requires the
 * cloud to accept the settings; a plain Wi-Fi change is saved as soon as the
 * password proves right. */
bool connect_job_start(const kv_t *kv, const config_values_t *config, bool cloud_changed,
                       const char *firmware_version);
connect_state_t connect_job_state(void);
const char *connect_job_code(connect_state_t state);
/* True once a job saved new cloud settings. */
bool connect_job_cloud_saved(void);
