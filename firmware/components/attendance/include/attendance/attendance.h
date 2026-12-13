#pragma once

/* Turns a recognised student into exactly one attendance event.
 *
 * - One event per student per ATTENDANCE_COOLDOWN_S, restored after a
 *   reboot from the local history.
 * - Persist before greeting: the event goes to the upload outbox first (the
 *   durable copy), then to the local history.
 * - Before NTP sets the clock (power cut, router still starting), events are
 *   accepted and held in RAM with their time since boot, then dated and
 *   persisted once the clock is valid. They are lost only if power fails
 *   again before that.
 *
 * Runs on one task (the recognition loop). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "storage/history.h"
#include "storage/outbox.h"
#include "storage/student.h"

#define ATTENDANCE_COOLDOWN_S 60
#define ATTENDANCE_HELD_MAX   64

typedef enum {
    ATTENDANCE_RECORDED,  /* persisted; greet the student */
    ATTENDANCE_HELD,      /* accepted, waiting for the clock; greet */
    ATTENDANCE_DUPLICATE, /* within the cooldown */
    ATTENDANCE_HELD_FULL, /* no clock and the hold buffer is full */
    ATTENDANCE_FAILED,    /* could not be persisted; do not greet */
} attendance_result_t;

/* Durable hand-over to the uploader; NULL when no cloud is configured. */
typedef esp_err_t (*attendance_stage_fn)(void *context, const outbox_event_t *event);

typedef struct {
    history_t *history;
    const char *device_id; /* copied */
    attendance_stage_fn stage;
    void *stage_context;
} attendance_config_t;

typedef struct {
    history_t *history;
    char device_id[OUTBOX_DEVICE_ID_SIZE];
    attendance_stage_fn stage;
    void *stage_context;
    /* Per student: last event by wall clock and by seconds since boot. */
    time_t last_wall[STUDENT_ID_MAX + 1];
    int64_t last_monotonic[STUDENT_ID_MAX + 1];
    bool seen_this_boot[STUDENT_ID_MAX + 1];
    struct {
        student_t student;
        int confidence_milli;
        int64_t monotonic_s;
    } held[ATTENDANCE_HELD_MAX];
    int held_count;
} attendance_t;

/* Restores cooldowns from the history file. */
esp_err_t attendance_init(attendance_t *attendance, const attendance_config_t *config);

attendance_result_t attendance_record(attendance_t *attendance, const student_t *student,
                                      int confidence_milli);

/* Dates and persists held events once the clock is valid; call often.
 * Returns how many were persisted; failures stay held for the next call. */
int attendance_flush_held(attendance_t *attendance);
