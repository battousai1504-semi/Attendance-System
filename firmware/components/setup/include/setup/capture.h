#pragma once

/* Hands-free enrollment of one student: the robot asks them to look, counts
 * down, then takes up to three photos by itself. Runs inside the
 * recognition loop, one camera frame per step, so the camera has one user.
 * Pure logic: camera, sound and storage come in through capture_ops_t. */

#include <stdbool.h>
#include <stdint.h>

#include "audio/audio_policy.h"
#include "setup/classroom.h"

#define CAPTURE_COUNTDOWN_MS   3000
#define CAPTURE_TIMEOUT_MS     12000 /* after the countdown */
#define CAPTURE_GAP_MS         400   /* between photos, for small pose changes */
#define CAPTURE_MIN_FACE_PX    90    /* of a 640 px wide frame: about 80 cm away */
#define CAPTURE_SAME_PERSON    0.45f /* later photos must resemble the first */
#define CAPTURE_LOOKS_LIKE     0.60f /* resembles another enrolled student */

typedef enum {
    CAPTURE_IDLE,
    CAPTURE_COUNTDOWN,
    CAPTURE_TAKING,
    CAPTURE_DONE,
    CAPTURE_FAILED,
    CAPTURE_LOOKALIKE, /* looks like `lookalike`; confirm with force */
} capture_state_t;

typedef enum {
    CAPTURE_HINT_NONE,
    CAPTURE_HINT_NO_FACE,
    CAPTURE_HINT_MANY_FACES,
    CAPTURE_HINT_TOO_FAR,
    CAPTURE_HINT_CAMERA,
    CAPTURE_HINT_NOT_SAVED,
} capture_hint_t;

typedef struct {
    int faces;      /* -1 = camera error */
    int face_width; /* of the largest face, pixels */
} capture_frame_t;

typedef struct {
    void *context;
    capture_frame_t (*look)(void *context, float *embedding);
    void (*say)(void *context, sound_t sound);
} capture_ops_t;

typedef struct {
    capture_state_t state;
    capture_hint_t hint;
    uint16_t student_id;
    uint16_t lookalike;
    int photos;
    int countdown_s;
} capture_status_t;

typedef struct {
    classroom_t *room;
    capture_ops_t ops;
    capture_status_t status;
    bool force;
    int64_t phase_started_ms;
    int64_t last_photo_ms;
    float embeddings[FACE_PHOTOS_MAX * FACE_EMBEDDING_SIZE];
    float frame[FACE_EMBEDDING_SIZE];
} capture_t;

void capture_init(capture_t *capture, classroom_t *room, const capture_ops_t *ops);
/* force accepts a student who looks like another one (twins). */
bool capture_start(capture_t *capture, uint16_t student_id, bool force, int64_t now_ms);
void capture_cancel(capture_t *capture);
bool capture_running(const capture_t *capture);
/* Advances by at most one camera frame. */
void capture_step(capture_t *capture, int64_t now_ms);
