// SPDX-License-Identifier: GPL-3.0-or-later
//
// The adaptive speed's decisions. See proc/cpu_policy.h.

#include "proc/cpu_policy.h"

void cpu_policy_init(struct cpu_policy *p, uint32_t min_hz, uint32_t max_hz) {
    *p = (struct cpu_policy){.min_hz = min_hz, .max_hz = max_hz, .fast = true};
}

static void window(const struct cpu_policy *p, uint64_t *busy, uint64_t *elapsed) {
    *busy = *elapsed = 0;
    for (unsigned i = 0; i < CPU_POLICY_WINDOW; i++) {
        *busy += p->busy_us[i];
        *elapsed += p->elapsed_us[i];
    }
}

unsigned cpu_policy_load(const struct cpu_policy *p) {
    uint64_t busy, elapsed;
    window(p, &busy, &elapsed);
    return elapsed != 0 ? (unsigned)(busy * 100 / elapsed) : 0;
}

bool cpu_policy_sample(struct cpu_policy *p, uint32_t busy_us, uint32_t elapsed_us) {
    p->busy_us[p->next] = busy_us;
    p->elapsed_us[p->next] = elapsed_us;
    p->next = (p->next + 1) % CPU_POLICY_WINDOW;

    uint64_t busy, elapsed;
    window(p, &busy, &elapsed);
    if (!p->fast) {
        if (busy * 100 > elapsed * CPU_POLICY_UP_PERCENT) {
            p->fast = true;
            p->calm_us = 0;
        }
        return p->fast;
    }
    // The same work at the slow speed takes max_hz / min_hz times as long (at
    // most: waiting for memory does not stretch).
    if (busy * p->max_hz * 100 < elapsed * p->min_hz * CPU_POLICY_DOWN_PERCENT) {
        p->calm_us += elapsed_us;
    } else {
        p->calm_us = 0;
    }
    if (p->calm_us >= CPU_POLICY_CALM_US) {
        p->fast = false;
    }
    return p->fast;
}
