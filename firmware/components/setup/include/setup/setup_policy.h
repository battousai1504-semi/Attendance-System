#pragma once

/* Decides when the setup page is available and whether recognition pauses.
 * Pure: the app feeds it facts once per loop.
 *
 * SESSION  A teacher is setting the robot up. Recognition pauses.
 *          Opens on first use, after an interrupted setup, with the BOOT
 *          button, or when a capture starts. Ends with "Xong", or by itself
 *          after 10 idle minutes once the robot is usable, so a forgotten
 *          setup never leaves the robot off duty.
 * HELPER   Wi-Fi has been gone for 3 minutes (password changed, router
 *          replaced). The page is offered while attendance carries on. */

#include <stdbool.h>
#include <stdint.h>

#define SETUP_OFFLINE_S      180
#define SETUP_IDLE_S         600
#define SETUP_HELPER_QUIET_S 120 /* keep the page this long after last use */

typedef enum {
    SETUP_CLOSED,
    SETUP_SESSION,
    SETUP_HELPER,
} setup_mode_t;

typedef struct {
    int64_t now_s;
    bool configured;     /* Wi-Fi and cloud settings exist */
    int enrolled;        /* students with a face */
    bool complete;       /* the last setup was finished */
    bool requested;      /* BOOT button */
    bool finished;       /* "Xong" on the page */
    bool capturing;
    int64_t offline_s;   /* 0 while online */
    int64_t last_used_s; /* last page request, -1 if none */
} setup_facts_t;

typedef struct {
    setup_mode_t mode;
    int64_t opened_s;
} setup_policy_t;

/* Updates and returns the mode. */
setup_mode_t setup_policy_update(setup_policy_t *policy, const setup_facts_t *facts);
