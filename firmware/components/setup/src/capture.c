#include <string.h>

#include "setup/capture.h"

void capture_init(capture_t *capture, classroom_t *room, const capture_ops_t *ops)
{
    memset(capture, 0, sizeof(*capture));
    capture->room = room;
    capture->ops = *ops;
}

bool capture_running(const capture_t *capture)
{
    return capture->status.state == CAPTURE_COUNTDOWN || capture->status.state == CAPTURE_TAKING;
}

bool capture_start(capture_t *capture, uint16_t student_id, bool force, int64_t now_ms)
{
    student_t student;
    if (capture_running(capture) || !classroom_student(capture->room, student_id, &student)) {
        return false;
    }
    memset(&capture->status, 0, sizeof(capture->status));
    capture->status.state = CAPTURE_COUNTDOWN;
    capture->status.student_id = student_id;
    capture->status.countdown_s = CAPTURE_COUNTDOWN_MS / 1000;
    capture->force = force;
    capture->phase_started_ms = now_ms;
    capture->ops.say(capture->ops.context, SOUND_LOOK);
    return true;
}

void capture_cancel(capture_t *capture)
{
    memset(&capture->status, 0, sizeof(capture->status));
}

static void fail(capture_t *capture, capture_hint_t hint)
{
    capture->status.state = CAPTURE_FAILED;
    capture->status.hint = hint;
    capture->ops.say(capture->ops.context, SOUND_TRY_AGAIN);
}

static void save(capture_t *capture)
{
    if (classroom_enroll(capture->room, capture->status.student_id, capture->embeddings,
                         capture->status.photos) != ESP_OK) {
        fail(capture, CAPTURE_HINT_NOT_SAVED);
        return;
    }
    capture->status.state = CAPTURE_DONE;
    capture->status.hint = CAPTURE_HINT_NONE;
    capture->ops.say(capture->ops.context, SOUND_ENROLLED);
}

static float similarity(const float *a, const float *b)
{
    float sum = 0.0f;
    for (int i = 0; i < FACE_EMBEDDING_SIZE; i++) sum += a[i] * b[i];
    return sum;
}

static capture_hint_t judge_frame(const capture_frame_t *frame)
{
    if (frame->faces < 0) return CAPTURE_HINT_CAMERA;
    if (frame->faces == 0) return CAPTURE_HINT_NO_FACE;
    if (frame->faces > 1) return CAPTURE_HINT_MANY_FACES;
    if (frame->face_width < CAPTURE_MIN_FACE_PX) return CAPTURE_HINT_TOO_FAR;
    return CAPTURE_HINT_NONE;
}

static void take_photo(capture_t *capture, int64_t now_ms)
{
    capture_status_t *status = &capture->status;
    const capture_frame_t frame = capture->ops.look(capture->ops.context, capture->frame);
    status->hint = judge_frame(&frame);
    if (status->hint != CAPTURE_HINT_NONE) return;

    if (status->photos == 0) {
        const face_match_t other = classroom_match(capture->room, capture->frame,
                                                   CAPTURE_LOOKS_LIKE, status->student_id);
        if (other.student_id != 0 && !capture->force) {
            status->state = CAPTURE_LOOKALIKE;
            status->lookalike = other.student_id;
            return;
        }
    } else if (now_ms - capture->last_photo_ms < CAPTURE_GAP_MS ||
               similarity(capture->frame, capture->embeddings) < CAPTURE_SAME_PERSON) {
        return; /* too soon, or somebody else stepped in */
    }
    memcpy(capture->embeddings + status->photos * FACE_EMBEDDING_SIZE, capture->frame,
           sizeof(capture->frame));
    status->photos++;
    capture->last_photo_ms = now_ms;
}

void capture_step(capture_t *capture, int64_t now_ms)
{
    capture_status_t *status = &capture->status;
    const int64_t elapsed = now_ms - capture->phase_started_ms;
    if (status->state == CAPTURE_COUNTDOWN) {
        const int64_t left = CAPTURE_COUNTDOWN_MS - elapsed;
        status->countdown_s = left <= 0 ? 0 : (int)((left + 999) / 1000);
        if (left > 0) return;
        status->state = CAPTURE_TAKING;
        capture->phase_started_ms = now_ms;
        return;
    }
    if (status->state != CAPTURE_TAKING) return;
    if (elapsed < CAPTURE_TIMEOUT_MS) take_photo(capture, now_ms);
    if (status->state != CAPTURE_TAKING) return;
    if (status->photos == FACE_PHOTOS_MAX ||
        (elapsed >= CAPTURE_TIMEOUT_MS && status->photos > 0)) {
        save(capture);
    } else if (elapsed >= CAPTURE_TIMEOUT_MS) {
        fail(capture, status->hint);
    }
}
