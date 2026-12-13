#pragma once

/* Decides which sounds may play now, so repeated events never spam the
 * classroom and "already checked in" never cuts off a greeting. Pure. */

#include <stdbool.h>
#include <stdint.h>

/* Values are the SD track numbers /mp3/0001.mp3 … 0010.mp3. Cards made for v3
 * stop at 6; a missing track is simply silent. */
typedef enum {
    SOUND_READY = 1,
    SOUND_SUCCESS = 2,
    SOUND_DUPLICATE = 3,
    SOUND_NO_CLOCK = 4,
    SOUND_ENROLLED = 5,
    SOUND_ERROR = 6,
    SOUND_LOOK = 7,      /* look at the robot: three, two, one */
    SOUND_OFFLINE = 8,   /* no network, attendance still works */
    SOUND_SETUP = 9,     /* waiting for setup, scan the QR code */
    SOUND_TRY_AGAIN = 10, /* come closer and look straight */
} sound_t;

#define SOUND_COUNT            10
#define GREETING_TRACK_BASE    1000 /* /mp3/1001.mp3 greets STT 1 */
#define GREETING_STUDENT_MAX   50
#define DUPLICATE_QUIET_MS     6000 /* silence "already" after a greeting */

typedef struct {
    int64_t last_played_ms[SOUND_COUNT + 1]; /* -1 = never */
    int64_t last_greeting_ms;
} audio_policy_t;

void audio_policy_init(audio_policy_t *policy);
/* True (and remembered) when the sound may start at now_ms. */
bool audio_policy_allow(audio_policy_t *policy, sound_t sound, int64_t now_ms);
void audio_policy_note_greeting(audio_policy_t *policy, int64_t now_ms);

bool audio_is_playable_track(uint16_t track);
