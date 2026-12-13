#include <stdio.h>
#include <string.h>

#include "esp_log.h"

#include "attendance/attendance.h"
#include "platform/clock.h"
#include "platform/device.h"

static const char *TAG = "attendance";

static bool valid_student(uint16_t id)
{
    return id >= 1 && id <= IDENTITY_MAX;
}

static void restore_cooldown(const history_entry_t *entry, void *context)
{
    attendance_t *attendance = context;
    time_t when = 0;
    if (!valid_student(entry->student_id) || !clock_parse(entry->timestamp, &when)) return;
    if (when > attendance->last_wall[entry->student_id]) {
        attendance->last_wall[entry->student_id] = when;
    }
}

esp_err_t attendance_init(attendance_t *attendance, const attendance_config_t *config)
{
    if (attendance == NULL || config == NULL || config->history == NULL ||
        config->device_id == NULL || config->device_id[0] == '\0' ||
        strlen(config->device_id) >= OUTBOX_DEVICE_ID_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(attendance, 0, sizeof(*attendance));
    attendance->history = config->history;
    attendance->stage = config->stage;
    attendance->stage_context = config->stage_context;
    strcpy(attendance->device_id, config->device_id);
    history_for_each(attendance->history, restore_cooldown, attendance);
    return ESP_OK;
}

static bool in_cooldown(const attendance_t *attendance, uint16_t student_id,
                        bool clock_valid, time_t now, int64_t monotonic)
{
    if (attendance->seen_this_boot[student_id]) {
        return monotonic - attendance->last_monotonic[student_id] < ATTENDANCE_COOLDOWN_S;
    }
    const time_t last = attendance->last_wall[student_id];
    if (!clock_valid || last == 0 || now < last) return false;
    return now - last < ATTENDANCE_COOLDOWN_S;
}

static void start_cooldown(attendance_t *attendance, uint16_t student_id, int64_t monotonic)
{
    attendance->seen_this_boot[student_id] = true;
    attendance->last_monotonic[student_id] = monotonic;
}

/* Outbox first, then history. Either durable copy is enough to accept. */
static esp_err_t persist(attendance_t *attendance, const identity_t *identity,
                         int confidence_milli, time_t when)
{
    outbox_event_t event;
    memset(&event, 0, sizeof(event));
    snprintf(event.event_id, sizeof(event.event_id), "%lld-%u-%08lx", (long long)when,
             (unsigned)identity->student_id, (unsigned long)device_random32());
    strcpy(event.device_id, attendance->device_id);
    event.student_id = identity->student_id;
    snprintf(event.name, sizeof(event.name), "%s", identity->name);
    snprintf(event.class_name, sizeof(event.class_name), "%s", identity->class_name);
    clock_format(when, event.timestamp, sizeof(event.timestamp));
    event.confidence_milli = confidence_milli < 0 ? 0 :
                             confidence_milli > 1000 ? 1000 : confidence_milli;

    bool durable = false;
    if (attendance->stage != NULL) {
        const esp_err_t staged = attendance->stage(attendance->stage_context, &event);
        if (staged != ESP_OK) {
            ESP_LOGE(TAG, "Cannot queue event for upload: %s", esp_err_to_name(staged));
            return staged;
        }
        durable = true;
    }
    history_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    strcpy(entry.event_id, event.event_id);
    strcpy(entry.timestamp, event.timestamp);
    entry.student_id = event.student_id;
    strcpy(entry.method, "FACE");
    const esp_err_t logged = history_append(attendance->history, &entry);
    if (logged != ESP_OK) {
        if (!durable) return logged;
        ESP_LOGW(TAG, "Local history unavailable; event is safe in the upload queue");
    }
    attendance->last_wall[identity->student_id] = when;
    ESP_LOGI(TAG, "SAVED %s STT %u %s", event.timestamp, (unsigned)event.student_id,
             event.event_id);
    return ESP_OK;
}

attendance_result_t attendance_record(attendance_t *attendance, const identity_t *identity,
                                      int confidence_milli)
{
    if (attendance == NULL || identity == NULL || !valid_student(identity->student_id)) {
        return ATTENDANCE_FAILED;
    }
    const uint16_t id = identity->student_id;
    const int64_t monotonic = clock_monotonic_s();
    const bool clock_valid = clock_wall_valid();
    const time_t now = clock_wall_now();
    if (in_cooldown(attendance, id, clock_valid, now, monotonic)) return ATTENDANCE_DUPLICATE;

    if (!clock_valid) {
        if (attendance->held_count >= ATTENDANCE_HELD_MAX) return ATTENDANCE_HELD_FULL;
        attendance->held[attendance->held_count].identity = *identity;
        attendance->held[attendance->held_count].confidence_milli = confidence_milli;
        attendance->held[attendance->held_count].monotonic_s = monotonic;
        attendance->held_count++;
        start_cooldown(attendance, id, monotonic);
        ESP_LOGW(TAG, "HELD STT %u until the clock is set (%d waiting)", (unsigned)id,
                 attendance->held_count);
        return ATTENDANCE_HELD;
    }
    if (persist(attendance, identity, confidence_milli, now) != ESP_OK) return ATTENDANCE_FAILED;
    start_cooldown(attendance, id, monotonic);
    return ATTENDANCE_RECORDED;
}

int attendance_flush_held(attendance_t *attendance)
{
    if (attendance == NULL || attendance->held_count == 0 || !clock_wall_valid()) return 0;
    const int64_t monotonic = clock_monotonic_s();
    const time_t now = clock_wall_now();
    int saved = 0;
    int kept = 0;
    for (int i = 0; i < attendance->held_count; i++) {
        const int64_t elapsed = monotonic - attendance->held[i].monotonic_s;
        const time_t when = now - (time_t)(elapsed < 0 ? 0 : elapsed);
        if (persist(attendance, &attendance->held[i].identity,
                    attendance->held[i].confidence_milli, when) == ESP_OK) {
            saved++;
        } else {
            attendance->held[kept++] = attendance->held[i];
        }
    }
    attendance->held_count = kept;
    return saved;
}
