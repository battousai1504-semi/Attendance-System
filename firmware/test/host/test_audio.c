#include "audio/audio_policy.h"
#include "audio/dfplayer_protocol.h"
#include "harness.h"

void test_audio(void)
{
    /* Play /mp3/1001.mp3 with feedback. */
    uint8_t frame[DFPLAYER_FRAME_SIZE];
    dfplayer_build_frame(DFPLAYER_PLAY_MP3, 1001, true, frame);
    const uint8_t expected[] = {0x7e, 0xff, 0x06, 0x12, 0x01, 0x03, 0xe9, 0xfd, 0xfc, 0xef};
    CHECK(memcmp(frame, expected, sizeof(frame)) == 0);
    dfplayer_frame_t parsed;
    CHECK(dfplayer_parse_frame(frame, &parsed));
    CHECK_INT(parsed.command, DFPLAYER_PLAY_MP3);
    CHECK_INT(parsed.parameter, 1001);
    frame[6] ^= 1;
    CHECK(!dfplayer_parse_frame(frame, &parsed));

    /* Noise, a split frame and two frames in one read. */
    uint8_t error[DFPLAYER_FRAME_SIZE];
    dfplayer_build_frame(DFPLAYER_ERROR, 6, false, error);
    dfplayer_stream_t stream = {0};
    uint8_t burst[3 + DFPLAYER_FRAME_SIZE] = {0x00, 0x7e, 0xff};
    memcpy(burst + 3, error, sizeof(error));
    CHECK(!dfplayer_stream_next(&stream, burst, 8, &parsed));
    CHECK(dfplayer_stream_next(&stream, burst + 8, sizeof(burst) - 8, &parsed));
    CHECK_INT(parsed.command, DFPLAYER_ERROR);
    CHECK_INT(parsed.parameter, 6);
    uint8_t two[2 * DFPLAYER_FRAME_SIZE];
    memcpy(two, error, sizeof(error));
    memcpy(two + sizeof(error), error, sizeof(error));
    CHECK(dfplayer_stream_next(&stream, two, sizeof(two), &parsed));
    CHECK(dfplayer_stream_next(&stream, NULL, 0, &parsed));
    CHECK(!dfplayer_stream_next(&stream, NULL, 0, &parsed));

    /* Throttling. */
    audio_policy_t policy;
    audio_policy_init(&policy);
    CHECK(audio_policy_allow(&policy, SOUND_DUPLICATE, 0));
    CHECK(!audio_policy_allow(&policy, SOUND_DUPLICATE, 4999));
    CHECK(audio_policy_allow(&policy, SOUND_DUPLICATE, 5000));
    audio_policy_note_greeting(&policy, 20000);
    CHECK(!audio_policy_allow(&policy, SOUND_DUPLICATE, 25999)); /* never cuts a greeting */
    CHECK(audio_policy_allow(&policy, SOUND_DUPLICATE, 26000));
    CHECK(audio_policy_allow(&policy, SOUND_ERROR, 30000));
    CHECK(!audio_policy_allow(&policy, SOUND_ERROR, 39999));
    CHECK(!audio_policy_allow(&policy, (sound_t)0, 50000));
    CHECK(!audio_policy_allow(&policy, (sound_t)11, 50000));

    CHECK(audio_is_playable_track(1));
    CHECK(audio_is_playable_track(10));
    CHECK(audio_is_playable_track(1001));
    CHECK(audio_is_playable_track(1050));
    CHECK(!audio_is_playable_track(0));
    CHECK(!audio_is_playable_track(11));
    CHECK(!audio_is_playable_track(1000));
    CHECK(!audio_is_playable_track(1051));
}
