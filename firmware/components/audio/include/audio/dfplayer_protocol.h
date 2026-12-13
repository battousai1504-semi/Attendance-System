#pragma once

/* DFPlayer Mini serial frames:
 * 7E FF 06 CMD FEEDBACK PARAM_H PARAM_L CHECKSUM_H CHECKSUM_L EF */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DFPLAYER_FRAME_SIZE 10U

typedef enum {
    DFPLAYER_SET_VOLUME = 0x06,
    DFPLAYER_SELECT_DEVICE = 0x09,
    DFPLAYER_RESET = 0x0c,
    DFPLAYER_PAUSE = 0x0e,
    DFPLAYER_PLAY_MP3 = 0x12, /* /mp3/NNNN.mp3 */
    DFPLAYER_ERROR = 0x40,    /* response only */
} dfplayer_command_t;

#define DFPLAYER_DEVICE_SD 2

typedef struct {
    uint8_t command;
    uint16_t parameter;
} dfplayer_frame_t;

void dfplayer_build_frame(uint8_t command, uint16_t parameter, bool request_feedback,
                          uint8_t out[DFPLAYER_FRAME_SIZE]);

/* Validates markers, length and checksum of one frame. */
bool dfplayer_parse_frame(const uint8_t data[DFPLAYER_FRAME_SIZE], dfplayer_frame_t *frame);

/* Incremental reader for a noisy UART stream. */
typedef struct {
    uint8_t buffer[64];
    size_t length;
} dfplayer_stream_t;

/* Appends bytes (dropping the oldest on overflow) and returns the next valid
 * frame, if any; call again with size 0 to drain further frames. */
bool dfplayer_stream_next(dfplayer_stream_t *stream, const uint8_t *data, size_t size,
                          dfplayer_frame_t *frame);
