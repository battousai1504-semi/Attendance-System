#pragma once

/* Decides which sounds may play now, so repeated events never spam the
 * classroom and "already checked in" never cuts off a greeting. Pure. */

#include <stdbool.h>
#include <stdint.h>

/* Values are the SD track numbers /mp3/0001.mp3 … 0006.mp3. */
typedef enum {
    SOUND_READY = 1,
    SOUND_SUCCESS = 2,
    SOUND_DUPLICATE = 3,
    SOUND_NO_CLOCK = 4,
    SOUND_ENROLLED = 5,
    SOUND_ERROR = 6,
} sound_t;

#define SOUND_COUNT            6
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
