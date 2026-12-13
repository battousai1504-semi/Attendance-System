#include <stdlib.h>

#include "harness.h"
#include "setup/capture.h"
#include "setup/setup_policy.h"

static struct {
    capture_frame_t frame;
    int axis; /* which "person" stands in front */
    sound_t said[16];
    int said_count;
} s_stage;

static capture_frame_t look(void *context, float *embedding)
{
    (void)context;
    memset(embedding, 0, FACE_EMBEDDING_SIZE * sizeof(float));
    embedding[s_stage.axis] = 1.0f;
    return s_stage.frame;
}

static void say(void *context, sound_t sound)
{
    (void)context;
    if (s_stage.said_count < 16) s_stage.said[s_stage.said_count++] = sound;
}

/* Steps every 100 ms until the capture stops or `ms` pass. */
static int64_t run(capture_t *capture, int64_t from, int64_t ms)
{
    int64_t now = from;
    while (now < from + ms && capture_running(capture)) {
        now += 100;
        capture_step(capture, now);
    }
    return now;
}

static void test_capture(void)
{
    static classroom_t room;
    static capture_t capture;
    kv_fake_reset();
    CHECK_INT(classroom_open(&room, test_temp_dir(), "/nonexistent", kv_fake()), ESP_OK);
    roster_error_t parse_error;
    size_t line;
    const char *list = "1|An|5A1\n2|Bình|5A1\n3|Chi|5A1\n";
    CHECK_INT(classroom_set_roster(&room, list, strlen(list), &parse_error, &line),
              ROSTER_UPDATE_OK);
    const capture_ops_t ops = {.look = look, .say = say};
    capture_init(&capture, &room, &ops);

    /* Countdown, then three photos without touching anything. */
    memset(&s_stage, 0, sizeof(s_stage));
    s_stage.frame = (capture_frame_t){.faces = 1, .face_width = 200};
    s_stage.axis = 1;
    CHECK(!capture_start(&capture, 9, false, 0)); /* not in the class */
    CHECK(capture_start(&capture, 1, false, 0));
    CHECK(!capture_start(&capture, 2, false, 0)); /* one at a time */
    capture_step(&capture, 1100);
    CHECK_INT(capture.status.countdown_s, 2);
    CHECK_INT(capture.status.photos, 0);
    int64_t now = run(&capture, 1100, 20000);
    CHECK_INT(capture.status.state, CAPTURE_DONE);
    CHECK(now < 5000);
    CHECK_INT(face_db_photos(&room.faces, 1), 3);
    CHECK_INT(s_stage.said[0], SOUND_LOOK);
    CHECK_INT(s_stage.said[s_stage.said_count - 1], SOUND_ENROLLED);

    /* The same child again under another name is stopped... */
    CHECK(capture_start(&capture, 2, false, now));
    now = run(&capture, now, 20000);
    CHECK_INT(capture.status.state, CAPTURE_LOOKALIKE);
    CHECK_INT(capture.status.lookalike, 1);
    CHECK_INT(face_db_photos(&room.faces, 2), 0);
    /* ...unless the teacher confirms (twins). */
    CHECK(capture_start(&capture, 2, true, now));
    now = run(&capture, now, 20000);
    CHECK_INT(capture.status.state, CAPTURE_DONE);
    /* Retaking one's own photo is not a lookalike. */
    CHECK_INT(classroom_forget(&room, 2), ESP_OK);
    CHECK(capture_start(&capture, 1, false, now));
    now = run(&capture, now, 20000);
    CHECK_INT(capture.status.state, CAPTURE_DONE);
    CHECK_INT(face_db_photos(&room.faces, 1), 3);

    /* Nobody there: gives up with a reason and asks to try again. */
    s_stage.frame = (capture_frame_t){.faces = 0};
    CHECK(capture_start(&capture, 3, false, now));
    now = run(&capture, now, 20000);
    CHECK_INT(capture.status.state, CAPTURE_FAILED);
    CHECK_INT(capture.status.hint, CAPTURE_HINT_NO_FACE);
    CHECK_INT(s_stage.said[s_stage.said_count - 1], SOUND_TRY_AGAIN);
    s_stage.frame = (capture_frame_t){.faces = 1, .face_width = 60};
    CHECK(capture_start(&capture, 3, false, now));
    now = run(&capture, now, 5000);
    CHECK_INT(capture.status.hint, CAPTURE_HINT_TOO_FAR);
    s_stage.frame = (capture_frame_t){.faces = 2, .face_width = 200};
    now = run(&capture, now, 1000);
    CHECK_INT(capture.status.hint, CAPTURE_HINT_MANY_FACES);

    /* One good photo, then another child pushes in: only the first counts. */
    s_stage.axis = 3;
    s_stage.frame = (capture_frame_t){.faces = 1, .face_width = 200};
    capture_step(&capture, now += 100);
    CHECK_INT(capture.status.photos, 1);
    s_stage.axis = 4;
    now = run(&capture, now, 20000);
    CHECK_INT(capture.status.state, CAPTURE_DONE);
    CHECK_INT(face_db_photos(&room.faces, 3), 1);

    CHECK(capture_start(&capture, 3, false, now));
    capture_cancel(&capture);
    CHECK_INT(capture.status.state, CAPTURE_IDLE);
    free(room.faces.embeddings);
}

static void test_policy(void)
{
    setup_policy_t policy = {0};
    setup_facts_t facts = {.last_used_s = -1};
#define MODE_AT(t) (facts.now_s = (t), setup_policy_update(&policy, &facts))
    /* First use: stays open for as long as it takes. */
    CHECK_INT(MODE_AT(3), SETUP_SESSION);
    facts.finished = true;
    CHECK_INT(MODE_AT(5000), SETUP_SESSION); /* nothing to run with yet */
    facts.configured = true;
    facts.enrolled = 20;
    facts.last_used_s = 5000;
    CHECK_INT(MODE_AT(5001), SETUP_CLOSED);
    facts.finished = false;
    facts.complete = true;
    CHECK_INT(MODE_AT(5002), SETUP_CLOSED);

    /* Wi-Fi gone: the page is offered while attendance goes on. */
    facts.offline_s = 179;
    CHECK_INT(MODE_AT(5300), SETUP_CLOSED);
    facts.offline_s = 180;
    CHECK_INT(MODE_AT(5301), SETUP_HELPER);
    facts.last_used_s = 5400;
    facts.offline_s = 0; /* the teacher fixed the Wi-Fi */
    CHECK_INT(MODE_AT(5410), SETUP_HELPER);
    CHECK_INT(MODE_AT(5520), SETUP_CLOSED);

    /* BOOT button; a forgotten page closes itself after ten idle minutes. */
    facts.requested = true;
    CHECK_INT(MODE_AT(6000), SETUP_SESSION);
    facts.requested = false;
    facts.last_used_s = 6100;
    CHECK_INT(MODE_AT(6699), SETUP_SESSION);
    CHECK_INT(MODE_AT(6700), SETUP_CLOSED);

    /* Interrupted setup resumes after a power cut. */
    policy = (setup_policy_t){0};
    facts = (setup_facts_t){.configured = true, .enrolled = 5, .last_used_s = -1};
    CHECK_INT(MODE_AT(3), SETUP_SESSION);

    /* A capture from the helper page pauses recognition. */
    policy = (setup_policy_t){.mode = SETUP_HELPER};
    facts = (setup_facts_t){.configured = true, .enrolled = 5, .complete = true,
                            .offline_s = 500, .capturing = true, .last_used_s = 10};
    CHECK_INT(MODE_AT(11), SETUP_SESSION);
    facts.capturing = false;
    facts.finished = true;
    CHECK_INT(MODE_AT(12), SETUP_CLOSED);
#undef MODE_AT
}

void test_setup(void)
{
    test_capture();
    test_policy();
}
