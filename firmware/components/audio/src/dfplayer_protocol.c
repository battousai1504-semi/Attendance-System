#include <string.h>

#include "audio/dfplayer_protocol.h"

#define START_BYTE 0x7eU
#define END_BYTE   0xefU

static uint16_t checksum(const uint8_t payload[6])
{
    uint16_t sum = 0;
    for (int i = 0; i < 6; i++) sum = (uint16_t)(sum + payload[i]);
    return (uint16_t)(0U - sum);
}

void dfplayer_build_frame(uint8_t command, uint16_t parameter, bool request_feedback,
                          uint8_t out[DFPLAYER_FRAME_SIZE])
{
    out[0] = START_BYTE;
    out[1] = 0xff;
    out[2] = 0x06;
    out[3] = command;
    out[4] = request_feedback ? 1U : 0U;
    out[5] = (uint8_t)(parameter >> 8);
    out[6] = (uint8_t)parameter;
    const uint16_t sum = checksum(&out[1]);
    out[7] = (uint8_t)(sum >> 8);
    out[8] = (uint8_t)sum;
    out[9] = END_BYTE;
}

bool dfplayer_parse_frame(const uint8_t data[DFPLAYER_FRAME_SIZE], dfplayer_frame_t *frame)
{
    if (data[0] != START_BYTE || data[1] != 0xff || data[2] != 0x06 || data[4] > 1 ||
        data[9] != END_BYTE ||
        checksum(&data[1]) != (uint16_t)((data[7] << 8) | data[8])) {
        return false;
    }
    frame->command = data[3];
    frame->parameter = (uint16_t)((data[5] << 8) | data[6]);
    return true;
}

static void discard(dfplayer_stream_t *stream, size_t count)
{
    memmove(stream->buffer, stream->buffer + count, stream->length - count);
    stream->length -= count;
}

bool dfplayer_stream_next(dfplayer_stream_t *stream, const uint8_t *data, size_t size,
                          dfplayer_frame_t *frame)
{
    if (size > sizeof(stream->buffer)) {
        data += size - sizeof(stream->buffer);
        size = sizeof(stream->buffer);
    }
    if (size > 0) {
        if (stream->length + size > sizeof(stream->buffer)) {
            discard(stream, stream->length + size - sizeof(stream->buffer));
        }
        memcpy(stream->buffer + stream->length, data, size);
        stream->length += size;
    }
    while (stream->length >= DFPLAYER_FRAME_SIZE) {
        if (stream->buffer[0] == START_BYTE && dfplayer_parse_frame(stream->buffer, frame)) {
            discard(stream, DFPLAYER_FRAME_SIZE);
            return true;
        }
        discard(stream, 1);
    }
    return false;
}
