#include "harness.h"
#include "portal/captive_dns.h"

static size_t query(uint8_t *out, uint16_t type)
{
    /* id 0x1234, recursion desired, one question: captive.apple.com */
    const uint8_t header[12] = {0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0};
    const char name[] = "\x07" "captive" "\x05" "apple" "\x03" "com"; /* + root label */
    memcpy(out, header, sizeof(header));
    memcpy(out + 12, name, sizeof(name));
    const size_t end = 12 + sizeof(name);
    out[end] = (uint8_t)(type >> 8);
    out[end + 1] = (uint8_t)type;
    out[end + 2] = 0;
    out[end + 3] = 1;
    return end + 4;
}

void test_captive_dns(void)
{
    const uint8_t robot[4] = {192, 168, 4, 1};
    uint8_t ask[64], reply[96];
    const size_t size = query(ask, 1);
    const size_t answered = captive_dns_reply(ask, size, robot, reply, sizeof(reply));
    CHECK_INT(answered, size + 16);
    CHECK(reply[0] == 0x12 && reply[1] == 0x34);
    CHECK_INT(reply[2], 0x85); /* response, authoritative, recursion desired */
    CHECK_INT(reply[7], 1);
    CHECK(memcmp(reply + 12, ask + 12, size - 12) == 0);
    CHECK(memcmp(reply + answered - 4, robot, 4) == 0);

    /* IPv6 lookups get "no such record" at once, so phones do not wait. */
    query(ask, 28);
    CHECK_INT(captive_dns_reply(ask, size, robot, reply, sizeof(reply)), size);
    CHECK_INT(reply[7], 0);

    query(ask, 1);
    for (size_t cut = 0; cut < size; cut++) {
        CHECK_INT(captive_dns_reply(ask, cut, robot, reply, sizeof(reply)), 0);
    }
    CHECK_INT(captive_dns_reply(ask, size, robot, reply, size + 15), 0);
    ask[12] = 0xc0; /* compressed name in a question */
    CHECK_INT(captive_dns_reply(ask, size, robot, reply, sizeof(reply)), 0);
    query(ask, 1);
    ask[2] = 0x81; /* a response, not a query */
    CHECK_INT(captive_dns_reply(ask, size, robot, reply, sizeof(reply)), 0);
}
