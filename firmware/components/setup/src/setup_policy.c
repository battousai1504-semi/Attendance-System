#include "setup/setup_policy.h"

static setup_mode_t next_mode(const setup_policy_t *policy, const setup_facts_t *facts)
{
    const bool usable = facts->configured && facts->enrolled > 0;
    const int64_t last_activity =
        facts->last_used_s > policy->opened_s ? facts->last_used_s : policy->opened_s;
    const int64_t idle_s = facts->now_s - last_activity;

    if (facts->requested || facts->capturing) return SETUP_SESSION;
    if (policy->mode == SETUP_SESSION) {
        const bool end = usable && (facts->finished || idle_s >= SETUP_IDLE_S);
        return end ? SETUP_CLOSED : SETUP_SESSION;
    }
    if (!usable || !facts->complete) return SETUP_SESSION;
    if (facts->offline_s >= SETUP_OFFLINE_S) return SETUP_HELPER;
    if (policy->mode == SETUP_HELPER && (facts->offline_s > 0 || idle_s < SETUP_HELPER_QUIET_S)) {
        return SETUP_HELPER;
    }
    return SETUP_CLOSED;
}

setup_mode_t setup_policy_update(setup_policy_t *policy, const setup_facts_t *facts)
{
    const setup_mode_t next = next_mode(policy, facts);
    if (next != policy->mode && next != SETUP_CLOSED) policy->opened_s = facts->now_s;
    policy->mode = next;
    return next;
}
