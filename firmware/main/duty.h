#pragma once

/* The robot's working day: recognises students, and offers the setup page
 * whenever setup_policy says so. Never returns. */

#include <stdbool.h>

#include "attendance/attendance.h"
#include "setup/classroom.h"
#include "storage/kv.h"

typedef struct {
    attendance_t *attendance;
    classroom_t *room;
    const kv_t *kv;
    bool configured; /* Wi-Fi and cloud settings exist */
} duty_config_t;

void duty_run(const duty_config_t *config);
