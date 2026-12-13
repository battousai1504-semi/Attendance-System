#pragma once

/* Spoken feedback through a DFPlayer Mini. Audio is optional hardware: a
 * missing module, speaker or SD card never affects attendance. */

#include <stdbool.h>
#include <stdint.h>

#include "audio/audio_policy.h"
#include "esp_err.h"
#include "storage/settings.h"

esp_err_t audio_start(const audio_settings_t *settings);
/* Changes mute/volume immediately (the caller persists them). */
void audio_apply(const audio_settings_t *settings);
audio_settings_t audio_current(void);

/* Queued, throttled by audio_policy; silently dropped when muted. */
void audio_play(sound_t sound);

/* Plays /mp3/<1000+student_id>.mp3, or the generic success sound when the
 * SD card has no greeting for that student. */
void audio_greet(uint16_t student_id);

/* Any valid track, unthrottled, for the setup portal's test buttons. */
esp_err_t audio_play_track(uint16_t track);

/* True once the module has answered on the UART. */
bool audio_module_responding(void);
