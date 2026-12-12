#include "platform/crc32.h"

uint32_t crc32_update(uint32_t state, const void *data, size_t length)
{
    const uint8_t *bytes = (const uint8_t *)data;
    for (size_t index = 0; index < length; index++) {
        state ^= bytes[index];
        for (int bit = 0; bit < 8; bit++) {
            state = (state >> 1) ^ (0xedb88320U & (0U - (state & 1U)));
        }
    }
    return state;
}

uint32_t crc32_compute(const void *data, size_t length)
{
    return crc32_final(crc32_update(CRC32_INIT, data, length));
}
