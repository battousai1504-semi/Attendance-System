#include <string.h>

#include "portal/captive_dns.h"

#define HEADER_SIZE 12
#define TTL_S       10

size_t captive_dns_reply(const uint8_t *query, size_t length, const uint8_t ip[4], uint8_t *out,
                         size_t out_size)
{
    /* A standard query with exactly one question. */
    if (length < HEADER_SIZE || (query[2] & 0xf8) != 0 || query[4] != 0 || query[5] != 1) return 0;
    size_t end = HEADER_SIZE;
    while (end < length && query[end] != 0) {
        if (query[end] > 63) return 0; /* no compression in questions */
        end += (size_t)query[end] + 1;
    }
    end += 5; /* root label, type, class */
    if (end > length) return 0;
    const uint16_t type = (uint16_t)(query[end - 4] << 8 | query[end - 3]);
    const int answers = type == 1 ? 1 : 0; /* AAAA and others: "no such record" */
    const size_t size = end + (answers ? 16 : 0);
    if (size > out_size) return 0;

    memcpy(out, query, end);
    out[2] = (uint8_t)(0x84 | (query[2] & 0x01)); /* response, authoritative */
    out[3] = 0x80;
    out[6] = 0;
    out[7] = (uint8_t)answers;
    memset(out + 8, 0, 4);
    if (answers) {
        const uint8_t answer[16] = {0xc0, HEADER_SIZE, 0, 1, 0, 1, 0, 0, 0, TTL_S, 0, 4,
                                    ip[0], ip[1], ip[2], ip[3]};
        memcpy(out + end, answer, sizeof(answer));
    }
    return size;
}
