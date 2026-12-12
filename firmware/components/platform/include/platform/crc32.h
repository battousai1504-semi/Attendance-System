#pragma once

/* CRC-32/ISO-HDLC (zlib polynomial 0xEDB88320), the checksum every stored
 * record on the robot uses. Incremental form for records checksummed in
 * several pieces. */

#include <stddef.h>
#include <stdint.h>

#define CRC32_INIT 0xffffffffU

uint32_t crc32_update(uint32_t state, const void *data, size_t length);

static inline uint32_t crc32_final(uint32_t state)
{
    return state ^ 0xffffffffU;
}

/* One-shot checksum of a buffer. */
uint32_t crc32_compute(const void *data, size_t length);
