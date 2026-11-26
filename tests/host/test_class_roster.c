#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "class_roster_codec.h"

static class_roster_t roster;

static class_roster_error_t parse(const char *text, size_t *line)
{
    return class_roster_parse(text, strlen(text), &roster, line);
}

int main(void)
{
    size_t line = 0;

    /* BOM, CRLF, comments, blank lines, whitespace and unsorted input. */
    const char *text =
        "\xef\xbb\xbf# STT|Họ và tên|Lớp\r\n"
        "\r\n"
        " 3 | Vũ Đình Mẫu | 5A1 \r\n"
        "1|Lý Văn Tèo|5A1\n"
        "2|Nguyễn Thị Ánh|5A1";
    assert(parse(text, &line) == CLASS_ROSTER_OK);
    assert(roster.count == 3);
    assert(roster.entries[0].id == 1);
    assert(strcmp(roster.entries[0].name, "Lý Văn Tèo") == 0);
    assert(roster.entries[2].id == 3);
    assert(strcmp(roster.entries[2].name, "Vũ Đình Mẫu") == 0);
    assert(strcmp(roster.entries[2].class_name, "5A1") == 0);
    assert(class_roster_find(&roster, 2) != NULL);
    assert(class_roster_find(&roster, 4) == NULL);

    char out[256];
    const size_t needed = class_roster_serialize(&roster, out, sizeof(out));
    assert(needed < sizeof(out));
    assert(strcmp(out, "1|Lý Văn Tèo|5A1\n2|Nguyễn Thị Ánh|5A1\n3|Vũ Đình Mẫu|5A1\n") == 0);
    class_roster_t reparsed;
    assert(class_roster_parse(out, needed, &reparsed, NULL) == CLASS_ROSTER_OK);
    assert(memcmp(&reparsed, &roster, sizeof(roster)) == 0);
    char tiny[8];
    assert(class_roster_serialize(&roster, tiny, sizeof(tiny)) == needed);

    /* STT gaps are allowed (a student who left the class keeps their STT). */
    assert(parse("5|A|5A1\n50|B|5A1\n", &line) == CLASS_ROSTER_OK);
    assert(roster.count == 2);

    assert(parse("1|A|5A1\n1|B|5A1\n", &line) == CLASS_ROSTER_ERR_DUPLICATE);
    assert(line == 2);
    assert(roster.count == 0);
    assert(parse("0|A|5A1\n", &line) == CLASS_ROSTER_ERR_ID && line == 1);
    assert(parse("51|A|5A1\n", &line) == CLASS_ROSTER_ERR_ID);
    assert(parse("-1|A|5A1\n", &line) == CLASS_ROSTER_ERR_ID);
    assert(parse("1x|A|5A1\n", &line) == CLASS_ROSTER_ERR_ID);
    assert(parse("|A|5A1\n", &line) == CLASS_ROSTER_ERR_ID);
    assert(parse("1|A\n", &line) == CLASS_ROSTER_ERR_FORMAT);
    assert(parse("1|A|5A1|x\n", &line) == CLASS_ROSTER_ERR_FORMAT);
    assert(parse("1| |5A1\n", &line) == CLASS_ROSTER_ERR_NAME);
    assert(parse("1|A\tB|5A1\n", &line) == CLASS_ROSTER_ERR_NAME);
    assert(parse("1|\xc3\x28|5A1\n", &line) == CLASS_ROSTER_ERR_NAME);
    assert(parse("1|A|\n", &line) == CLASS_ROSTER_ERR_CLASS);
    assert(parse("1|A|LOP-QUA-DAI-1234\n", &line) == CLASS_ROSTER_ERR_CLASS);
    assert(parse("1|AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA|5A1\n",
                 &line) == CLASS_ROSTER_ERR_NAME);
    assert(parse("# only a comment\n\n", &line) == CLASS_ROSTER_ERR_EMPTY);
    assert(class_roster_parse("1|A|5\0A1", 8, &roster, &line) ==
           CLASS_ROSTER_ERR_FORMAT);

    /* All fifty STT values fit. */
    char full[4096] = {0};
    size_t used = 0;
    for (int id = 50; id >= 1; id--) {
        used += (size_t)snprintf(full + used, sizeof(full) - used,
                                 "%d|Học sinh số %d|5A1\n", id, id);
    }
    assert(parse(full, &line) == CLASS_ROSTER_OK);
    assert(roster.count == 50 && roster.entries[49].id == 50);

    assert(strcmp(class_roster_error_code(CLASS_ROSTER_ERR_DUPLICATE),
                  "roster_duplicate_id") == 0);
    puts("Class roster codec host tests: PASS");
    return 0;
}
