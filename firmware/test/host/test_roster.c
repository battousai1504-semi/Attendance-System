#include "harness.h"
#include "storage/roster.h"

static roster_t s_roster;

static roster_error_t parse(const char *text, size_t *line)
{
    return roster_parse(text, strlen(text), &s_roster, line);
}

void test_roster(void)
{
    size_t line = 0;
    const char *text =
        "\xef\xbb\xbf# STT|Họ và tên|Lớp\r\n"
        "\r\n"
        " 3 | Vũ Đình Mẫu | 5A1 \r\n"
        "1|Lý Văn Tèo|5A1\n"
        "2|Nguyễn Thị Ánh|5A1";
    CHECK_INT(parse(text, &line), ROSTER_OK);
    CHECK_INT(s_roster.count, 3);
    CHECK_INT(s_roster.entries[0].id, 1);
    CHECK_STR(s_roster.entries[2].name, "Vũ Đình Mẫu");
    CHECK(roster_find(&s_roster, 2) != NULL);
    CHECK(roster_find(&s_roster, 4) == NULL);

    char out[256];
    const size_t needed = roster_serialize(&s_roster, out, sizeof(out));
    CHECK(needed < sizeof(out));
    CHECK_STR(out, "1|Lý Văn Tèo|5A1\n2|Nguyễn Thị Ánh|5A1\n3|Vũ Đình Mẫu|5A1\n");
    char tiny[8];
    CHECK_INT(roster_serialize(&s_roster, tiny, sizeof(tiny)), needed);

    CHECK_INT(parse("5|A|5A1\n50|B|5A1\n", &line), ROSTER_OK); /* gaps allowed */
    CHECK_INT(parse("1|A|5A1\n1|B|5A1\n", &line), ROSTER_ERR_DUPLICATE);
    CHECK_INT(line, 2);
    CHECK_INT(s_roster.count, 0);
    CHECK_INT(parse("0|A|5A1\n", &line), ROSTER_ERR_ID);
    CHECK_INT(parse("51|A|5A1\n", &line), ROSTER_ERR_ID);
    CHECK_INT(parse("-1|A|5A1\n", &line), ROSTER_ERR_ID);
    CHECK_INT(parse("1x|A|5A1\n", &line), ROSTER_ERR_ID);
    CHECK_INT(parse("1|A\n", &line), ROSTER_ERR_FORMAT);
    CHECK_INT(parse("1|A|5A1|x\n", &line), ROSTER_ERR_FORMAT);
    CHECK_INT(parse("1| |5A1\n", &line), ROSTER_ERR_NAME);
    CHECK_INT(parse("1|\xc3\x28|5A1\n", &line), ROSTER_ERR_NAME);
    CHECK_INT(parse("1|A|\n", &line), ROSTER_ERR_CLASS);
    CHECK_INT(parse("1|A|LOP-QUA-DAI-1234\n", &line), ROSTER_ERR_CLASS);
    CHECK_INT(parse("# comment only\n", &line), ROSTER_ERR_EMPTY);
    CHECK_STR(roster_error_code(ROSTER_ERR_DUPLICATE), "roster_duplicate_id");

    /* Store: missing, replace, reload, rejected replace keeps the old list. */
    const char *dir = test_temp_dir();
    roster_t roster;
    CHECK_INT(roster_load(dir, &roster), ESP_ERR_NOT_FOUND);
    roster_error_t parse_error;
    CHECK_INT(roster_replace(dir, text, strlen(text), &roster, &parse_error, &line), ESP_OK);
    CHECK_INT(roster.count, 3);
    CHECK_INT(roster_load(dir, &roster), ESP_OK);
    CHECK_INT(roster.count, 3);
    const char *bad = "1|A|5A1\n1|B|5A1\n";
    CHECK_INT(roster_replace(dir, bad, strlen(bad), &roster, &parse_error, &line),
              ESP_ERR_INVALID_ARG);
    CHECK_INT(parse_error, ROSTER_ERR_DUPLICATE);
    CHECK_INT(roster_load(dir, &roster), ESP_OK);
    CHECK_INT(roster.count, 3);

    /* Interrupted replace: only the synced temporary copy exists. */
    char path[256], temp[256];
    snprintf(path, sizeof(path), "%s/class_roster.txt", dir);
    snprintf(temp, sizeof(temp), "%s/class_roster.tmp", dir);
    CHECK_INT(rename(path, temp), 0);
    CHECK_INT(roster_load(dir, &roster), ESP_OK);
    CHECK_INT(roster.count, 3);
    FILE *file = fopen(path, "r");
    CHECK(file != NULL);
    if (file != NULL) fclose(file);
}
