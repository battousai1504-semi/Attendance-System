#include "harness.h"
#include "storage/history.h"

typedef struct {
    int visits;
    uint16_t last_student;
    char last_event[HISTORY_EVENT_ID_SIZE];
} visit_log_t;

static void record_visit(const history_entry_t *entry, void *context)
{
    visit_log_t *log = context;
    log->visits++;
    log->last_student = entry->student_id;
    snprintf(log->last_event, sizeof(log->last_event), "%s", entry->event_id);
}

static history_entry_t make(const char *event_id, uint16_t student_id)
{
    history_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    snprintf(entry.event_id, sizeof(entry.event_id), "%s", event_id);
    snprintf(entry.timestamp, sizeof(entry.timestamp), "2026-12-12 07:15:00");
    entry.student_id = student_id;
    snprintf(entry.method, sizeof(entry.method), "FACE");
    return entry;
}

void test_history(void)
{
    history_entry_t entry;
    CHECK(history_parse_line("1795682021-1-3aa81edb,2026-11-26 15:33:41,1,FACE\n", &entry));
    CHECK_STR(entry.event_id, "1795682021-1-3aa81edb");
    CHECK_STR(entry.timestamp, "2026-11-26 15:33:41");
    CHECK_INT(entry.student_id, 1);
    CHECK_STR(entry.method, "FACE");
    CHECK(history_parse_line("2026-09-15 08:30:00,2,FACE\r\n", &entry)); /* v3 legacy */
    CHECK_STR(entry.event_id, "");
    CHECK_INT(entry.student_id, 2);
    CHECK(!history_parse_line("garbage\n", &entry));
    CHECK(!history_parse_line("e,2026-11-26 15:33:41,0,FACE\n", &entry));

    char line[160];
    entry = make("e1", 4);
    CHECK(history_format_line(&entry, line, sizeof(line)));
    CHECK_STR(line, "e1,2026-12-12 07:15:00,4,FACE\n");
    entry.event_id[0] = '\0';
    CHECK(!history_format_line(&entry, line, sizeof(line)));

    /* Store with a small rotation threshold. */
    const char *dir = test_temp_dir();
    history_t history;
    CHECK_INT(history_open(&history, dir, 50), ESP_OK);
    CHECK_INT(history_count(&history), 0);
    entry = make("e1", 1);
    CHECK_INT(history_append(&history, &entry), ESP_OK);
    entry = make("e2", 2);
    CHECK_INT(history_append(&history, &entry), ESP_OK); /* 60 bytes: over the 50-byte limit */
    entry = make("e3", 3);
    CHECK_INT(history_append(&history, &entry), ESP_OK); /* rotated first */
    CHECK_INT(history_count(&history), 1);

    visit_log_t log = {0};
    history_for_each(&history, record_visit, &log);
    CHECK_INT(log.visits, 3);
    CHECK_INT(log.last_student, 3); /* previous file is visited first */
    CHECK_STR(log.last_event, "e3");

    CHECK_INT(history_clear(&history), ESP_OK);
    log = (visit_log_t){0};
    history_for_each(&history, record_visit, &log);
    CHECK_INT(log.visits, 0);
}
