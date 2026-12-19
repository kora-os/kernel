// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the CPU's speed (src/proc/cpu_speed.c) over a simulated
// firmware and four simulated cores: the clock set when the load changes and
// only then, turbo over the policy and the policy back after it, the clock
// left alone when it is fixed, when force_turbo=1 and without a firmware, and
// a firmware that refuses.
#include "arch/percpu.h"
#include "drivers/mailbox.h"
#include "lib/panic.h"
#include "lib/timer.h"
#include "proc/cpu_speed.h"
#include "proc/task.h"
#include "test.h"

#define MHZ 1000000u
#define TICK 192000  // 10 ms of a 19.2 MHz timer

struct cpu cpus[MAX_CPUS];

struct cpu *this_cpu(void) {
    cpus[0].caches_on = true;
    return &cpus[0];
}

uint64_t irq_save(void) {
    return 0;
}

void irq_restore(uint64_t flags) {
    (void)flags;
}

void panic(const char *fmt, ...) {
    printf("panic: %s\n", fmt);
    __builtin_trap();
}

// The kernel's printf: the tests do not read what it prints.
void tfp_printf(char *fmt, ...) {
    (void)fmt;
}

static uint64_t now = 1;

uint64_t timer_ticks(void) {
    return now;
}

uint64_t timer_freq_hz(void) {
    return 19200000;
}

uint64_t timer_us(void) {
    return now * 10 / 192;
}

// The firmware.
static uint32_t fw_min, fw_max, fw_rate;
static bool fw_force_turbo, fw_refuses;
static unsigned fw_sets;

uint32_t mailbox_clock_query(uint32_t tag, uint32_t id, struct mailbox_clock_reply *reply) {
    (void)reply;
    if (id != MAILBOX_CLOCK_ARM) {
        return 0;
    }
    return tag == MAILBOX_TAG_GET_MIN_CLOCK_RATE   ? fw_min
           : tag == MAILBOX_TAG_GET_MAX_CLOCK_RATE ? fw_max
                                                   : fw_rate;
}

uint32_t mailbox_set_arm_clock(uint32_t hz) {
    fw_sets++;
    if (fw_refuses) {
        return 0;
    }
    fw_rate = hz;
    return hz;
}

bool mailbox_throttled(uint32_t *flags) {
    *flags = 0;
    return true;
}

bool mailbox_force_turbo(void) {
    return fw_force_turbo;
}

static unsigned wakes;
static bool woken;

void task_wake_kernel(void) {
    wakes++;
    woken = true;
}

void task_for_each_turbo(void (*fn)(int pid, const char *name)) {
    (void)fn;
}

// `ticks` ticks in which `busy` cores work all the time and the others sleep;
// the boot thread serves after each, when woken.
static void run(unsigned ticks, unsigned busy) {
    for (unsigned t = 0; t < ticks; t++) {
        for (unsigned i = busy; i < MAX_CPUS; i++) {
            cpu_idle_begin(&cpus[i]);
        }
        now += TICK;
        // Core 0's tick ends its own wait; the others are still in theirs.
        if (busy == 0) {
            cpu_idle_end(&cpus[0]);
        }
        cpu_speed_tick();
        for (unsigned i = busy == 0 ? 1 : busy; i < MAX_CPUS; i++) {
            cpu_idle_end(&cpus[i]);
        }
        if (woken) {
            woken = false;
            cpu_speed_serve();
        }
    }
}

static void boot(uint32_t min, uint32_t max) {
    for (unsigned i = 1; i < MAX_CPUS; i++) {
        cpus[i].online = true;
    }
    fw_min = min;
    fw_max = max;
    fw_rate = 0;
    fw_sets = wakes = 0;
    woken = false;
    cpu_speed_init();
}

// The module keeps its state, as the kernel boots once: the boards it leaves
// alone come first, the one that refuses last.
static void fixed(void) {
    boot(0, 0);
    run(300, 0);
    run(10, 4);
    CHECK(fw_sets == 0 && wakes == 0, "no firmware: nothing set");
    boot(700 * MHZ, 700 * MHZ);
    run(300, 0);
    run(10, 4);
    cpu_speed_turbo(1);
    cpu_speed_turbo(0);
    run(300, 0);
    CHECK(fw_sets == 0 && wakes == 0, "one speed: nothing set");
    fw_force_turbo = true;
    boot(600 * MHZ, 1500 * MHZ);
    run(300, 0);
    cpu_speed_turbo(1);
    cpu_speed_turbo(0);
    run(300, 0);
    CHECK(fw_sets == 0 && wakes == 0, "force_turbo=1: never lowered, nothing set");
    cpu_speed_report();
    CHECK(wakes == 1, "a report is the boot thread's");
    cpu_speed_serve();
    fw_force_turbo = false;
}

static void adapts(void) {
    boot(600 * MHZ, 1200 * MHZ);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 1, "the maximum from the start");
    run(90, 0);
    CHECK(fw_rate == 1200 * MHZ, "for the calm time");
    run(20, 0);
    CHECK(fw_rate == 600 * MHZ && fw_sets == 2, "then the minimum");
    run(1000, 0);
    CHECK(fw_sets == 2 && wakes == 1, "set once, the boot thread left asleep");
    run(2, 1);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 3, "a busy core: the maximum within two ticks");
    run(1000, 1);
    CHECK(fw_sets == 3, "and no more calls while it works");
    run(110, 0);
    CHECK(fw_rate == 600 * MHZ && fw_sets == 4, "idle again: the minimum");
}

static void turbo_holds(void) {
    cpu_speed_turbo(1);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 5, "turbo: the maximum when the call returns");
    run(1000, 0);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 5, "kept through ten idle seconds");
    cpu_speed_turbo(2);
    cpu_speed_turbo(1);
    run(300, 0);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 5, "while one program still holds it");
    cpu_speed_turbo(0);
    run(90, 0);
    CHECK(fw_rate == 1200 * MHZ, "given back: the policy starts again, fast");
    run(20, 0);
    CHECK(fw_rate == 600 * MHZ && fw_sets == 6, "and lowers the clock when idle");
    cpu_speed_turbo(1);
    cpu_speed_turbo(0);
    run(500, 2);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 7, "given back while busy: still fast");
}

static void refused(void) {
    run(90, 0);
    fw_refuses = true;
    run(1000, 0);
    CHECK(fw_rate == 1200 * MHZ && fw_sets == 10, "three refusals, then left to the firmware: %u",
          fw_sets);
    cpu_speed_turbo(1);
    cpu_speed_turbo(0);
    CHECK(fw_sets == 10, "turbo too");
}

TEST_MAIN(fixed, adapts, turbo_holds, refused)
