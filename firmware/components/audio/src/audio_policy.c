#include "audio/audio_policy.h"

void audio_policy_init(audio_policy_t *policy)
{
    for (int i = 0; i <= SOUND_COUNT; i++) policy->last_played_ms[i] = -1;
    policy->last_greeting_ms = -1;
}

static int64_t repeat_after_ms(sound_t sound)
{
    switch (sound) {
        case SOUND_DUPLICATE: return 5000;
        case SOUND_NO_CLOCK:
        case SOUND_ERROR: return 10000;
        default: return 500;
    }
}

bool audio_policy_allow(audio_policy_t *policy, sound_t sound, int64_t now_ms)
{
    if (sound < 1 || sound > SOUND_COUNT) return false;
    const int64_t last = policy->last_played_ms[sound];
    if (last >= 0 && now_ms - last < repeat_after_ms(sound)) return false;
    if (sound == SOUND_DUPLICATE && policy->last_greeting_ms >= 0 &&
        now_ms - policy->last_greeting_ms < DUPLICATE_QUIET_MS) {
        return false;
    }
    policy->last_played_ms[sound] = now_ms;
    if (sound == SOUND_SUCCESS) policy->last_greeting_ms = now_ms;
    return true;
}

void audio_policy_note_greeting(audio_policy_t *policy, int64_t now_ms)
{
    policy->last_greeting_ms = now_ms;
}

bool audio_is_playable_track(uint16_t track)
{
    return (track >= 1 && track <= SOUND_COUNT) ||
           (track > GREETING_TRACK_BASE && track <= GREETING_TRACK_BASE + GREETING_STUDENT_MAX);
}
