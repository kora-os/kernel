// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the adaptive CPU speed's decisions (src/proc/cpu_policy.c),
// on a simulated CPU: work is given in milliseconds at full speed and takes
// longer at the slow one, as on the boards.
#include "proc/cpu_policy.h"
#include "test.h"

#define MHZ 1000000u
#define TICK_US 10000

static const struct {
    const char *name;
    uint32_t min_hz, max_hz;
} boards[] = {
    {"Pi 3", 600 * MHZ, 1200 * MHZ},
    {"Pi 3 B+", 600 * MHZ, 1400 * MHZ},
    {"Pi 4", 600 * MHZ, 1500 * MHZ},
    {"Pi 4 boosted", 600 * MHZ, 1800 * MHZ},
};
#define BOARDS (sizeof(boards) / sizeof(boards[0]))

// A simulated program: every `period_us` it has `work_us` of work (at full
// speed) to do, in steps of 100 us. Counts the periods that did not finish in
// time and the changes of speed.
struct sim {
    struct cpu_policy p;
    uint32_t left_us;  // the period's work, 0 once done, at full speed
    uint64_t done_milli;  // how much of it is done, in thousandths of a us
    unsigned late, changes;
    uint64_t now_us;
};

static void sim_start(struct sim *s, unsigned board) {
    *s = (struct sim){0};
    cpu_policy_init(&s->p, boards[board].min_hz, boards[board].max_hz);
}

static void sim_run(struct sim *s, uint32_t work_us, uint32_t period_us, uint32_t for_us) {
    uint32_t busy = 0;
    for (uint64_t end = s->now_us + for_us; s->now_us < end;) {
        if (s->now_us % period_us < 100) {
            s->late += s->left_us != 0;
            s->left_us = work_us;
            s->done_milli = 0;
        }
        if (s->left_us != 0) {
            busy += 100;
            s->done_milli += s->p.fast ? 100000 : 100000ull * s->p.min_hz / s->p.max_hz;
            if (s->done_milli / 1000 >= s->left_us) {
                s->left_us = 0;
            }
        }
        s->now_us += 100;
        if (s->now_us % TICK_US == 0) {
            bool was = s->p.fast;
            s->changes += cpu_policy_sample(&s->p, busy, TICK_US) != was;
            busy = 0;
        }
    }
}

static void idle_goes_slow(void) {
    for (unsigned b = 0; b < BOARDS; b++) {
        struct sim s;
        sim_start(&s, b);
        CHECK(s.p.fast, "%s starts fast", boards[b].name);
        sim_run(&s, 0, 16700, 900000);
        CHECK(s.p.fast, "%s is fast for the calm time", boards[b].name);
        sim_run(&s, 0, 16700, 200000);
        CHECK(!s.p.fast, "%s is slow after it", boards[b].name);
        sim_run(&s, 0, 16700, 5000000);
        CHECK(!s.p.fast && s.changes == 1, "%s stays slow", boards[b].name);
        CHECK(cpu_policy_load(&s.p) == 0, "no load");
    }
}

static void work_goes_fast(void) {
    for (unsigned b = 0; b < BOARDS; b++) {
        struct sim s;
        sim_start(&s, b);
        sim_run(&s, 0, 16700, 2000000);
        CHECK(!s.p.fast, "slow when idle");
        sim_run(&s, 1000000, 1000000, 20000);
        CHECK(s.p.fast, "%s is fast within two ticks of steady work", boards[b].name);
        sim_run(&s, 1000000, 1000000, 10000000);
        CHECK(s.p.fast && s.changes == 2, "and stays so");
        CHECK(cpu_policy_load(&s.p) == 100, "one busy core is 100%%");
    }
}

// A program that draws once a frame, whatever its work: once the speed has
// settled no frame is late, and the speed does not go to and fro.
static void frames_are_not_missed(void) {
    for (unsigned b = 0; b < BOARDS; b++) {
        for (uint32_t work = 200; work <= 16000; work += 200) {
            struct sim s;
            sim_start(&s, b);
            sim_run(&s, work, 16700, 3000000);
            unsigned late = s.late, changes = s.changes;
            sim_run(&s, work, 16700, 20000000);
            CHECK(s.late == late, "%s, %u us a frame: %u frames late", boards[b].name, work,
                  s.late - late);
            CHECK(s.changes == changes, "%s, %u us a frame: %u changes", boards[b].name, work,
                  s.changes - changes);
        }
    }
}

// The same after an idle time, the CPU slow when the frames start: at most the
// first few are late.
static void frames_from_slow(void) {
    for (unsigned b = 0; b < BOARDS; b++) {
        for (uint32_t work = 200; work <= 16000; work += 200) {
            struct sim s;
            sim_start(&s, b);
            sim_run(&s, 0, 16700, 2000000);
            s.late = 0;
            sim_run(&s, work, 16700, 20000000);
            CHECK(s.late <= 4, "%s, %u us a frame from slow: %u frames late", boards[b].name, work,
                  s.late);
            CHECK(s.changes <= 2, "%s, %u us a frame from slow: %u changes", boards[b].name, work,
                  s.changes);
        }
    }
}

static void bursts_keep_it_fast(void) {
    struct sim s;
    sim_start(&s, 0);
    sim_run(&s, 100000, 800000, 20000000);
    CHECK(s.p.fast && s.changes == 0, "a burst every 800 ms: %u changes", s.changes);
}

// Several cores' work counts together: three that take turns in a frame, each
// a quarter busy.
static void cores_add_up(void) {
    struct cpu_policy p;
    cpu_policy_init(&p, 600 * MHZ, 1200 * MHZ);
    p.fast = false;
    cpu_policy_sample(&p, 3 * 2500, TICK_US);
    cpu_policy_sample(&p, 3 * 2500, TICK_US);
    CHECK(cpu_policy_sample(&p, 3 * 2500, TICK_US), "75%% over three cores is busy");
    for (int i = 0; i < 3; i++) {
        cpu_policy_sample(&p, 4 * TICK_US, TICK_US);
    }
    CHECK(cpu_policy_load(&p) == 400, "four busy cores are 400%%");
}

// A tick that comes late (interrupts masked for long) covers more time.
static void late_ticks(void) {
    struct cpu_policy p;
    cpu_policy_init(&p, 600 * MHZ, 1800 * MHZ);
    for (int i = 0; i < 9; i++) {
        CHECK(cpu_policy_sample(&p, 0, 100000), "fast for 900 ms");
    }
    CHECK(!cpu_policy_sample(&p, 0, 100000), "a second, in ten ticks");
    CHECK(!cpu_policy_sample(&p, 50000, 100000), "half busy over a long tick");
    CHECK(cpu_policy_sample(&p, 400000, 100000), "four cores over a long tick");
}

TEST_MAIN(idle_goes_slow, work_goes_fast, frames_are_not_missed, frames_from_slow,
          bursts_keep_it_fast, cores_add_up, late_ticks)
