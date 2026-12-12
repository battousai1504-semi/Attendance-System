#include <stdlib.h>
#include <time.h>

#include "harness.h"
#include "platform/clock.h"
#include "platform/crc32.h"
#include "platform/text.h"

void test_platform(void)
{
    /* CRC-32/ISO-HDLC check value. */
    CHECK_INT(crc32_compute("123456789", 9), 0xCBF43926U);
    uint32_t state = crc32_update(CRC32_INIT, "1234", 4);
    state = crc32_update(state, "56789", 5);
    CHECK_INT(crc32_final(state), 0xCBF43926U);

    char out[64];
    CHECK(text_url_decode("L%C3%AA+Gia", 11, out, sizeof(out)));
    CHECK_STR(out, "Lê Gia");
    CHECK(!text_url_decode("bad%2", 5, out, sizeof(out)));
    CHECK(!text_url_decode("nul%00", 6, out, sizeof(out)));
    CHECK(!text_url_decode("toolong", 7, out, 4));

    CHECK(text_form_get("ssid=Home+Wifi&password=a%26b", "password", out, sizeof(out)));
    CHECK_STR(out, "a&b");
    CHECK(text_form_get("ssid=Home+Wifi&password=x", "ssid", out, sizeof(out)));
    CHECK_STR(out, "Home Wifi");
    CHECK(!text_form_get("ssidx=1", "ssid", out, sizeof(out)));

    char json[64] = "x:";
    size_t length = 2;
    CHECK(text_json_append_string(json, sizeof(json), &length, "a\"b\\c\n"));
    CHECK_STR(json, "x:\"a\\\"b\\\\c\\u000a\"");
    char tiny[6] = "";
    size_t tiny_length = 0;
    CHECK(!text_json_append_string(tiny, sizeof(tiny), &tiny_length, "abcdef"));
    CHECK_INT(tiny_length, 0);

    CHECK(text_is_record_field("Nguyễn Thị Ánh"));
    CHECK(!text_is_record_field(""));
    CHECK(!text_is_record_field("a|b"));
    CHECK(!text_is_record_field("a\tb"));
    CHECK(!text_is_record_field("\xc3\x28"));

    CHECK(text_copy_trimmed("  5A1 \t", "  5A1 \t" + 7, out, sizeof(out)));
    CHECK_STR(out, "5A1");

    /* Vietnam time, independent of the host time zone. */
    clock_init_timezone();
    char stamp[CLOCK_TIMESTAMP_SIZE];
    clock_format(1795682021, stamp, sizeof(stamp));
    CHECK_STR(stamp, "2026-11-26 15:33:41");
    time_t parsed = 0;
    CHECK(clock_parse("2026-11-26 15:33:41", &parsed));
    CHECK_INT(parsed, 1795682021);
    CHECK(!clock_parse("2026-11-26 13:33", &parsed));
    CHECK(!clock_parse("2026-11-26 15:33:41x", &parsed));
}
