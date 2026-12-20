// SPDX-License-Identifier: GPL-3.0-or-later
//
// When the CPU runs fast and when slow (pure logic, host-tested): the
// adaptive policy of proc/cpu_speed.h. Two speeds, the firmware's maximum and
// minimum. It is given how long the cores were busy, every tick:
//
//   * Slow to fast: busy for more than CPU_POLICY_UP_PERCENT of the last
//     CPU_POLICY_WINDOW ticks.
//   * Fast to slow: for CPU_POLICY_CALM_US, every such window's work would,
//     at the slow speed, have filled less than CPU_POLICY_DOWN_PERCENT of it.
//     Below the limit for going up, so the same work never has the speed go
//     to and fro; and a burst now and then (a game's level, a compile's next
//     file) keeps the CPU fast.
//
// "Busy" is the sum over the cores, 100% being one core's whole time: a
// program, the screen manager and a server often work in turn on different
// cores for one frame, each far from busy, and what counts is that the
// frame's work fits in its time.
#pragma once

#include "common.h"

#define CPU_POLICY_WINDOW 3  // ticks: 30 ms, about two frames
#define CPU_POLICY_UP_PERCENT 60
#define CPU_POLICY_DOWN_PERCENT 40
#define CPU_POLICY_CALM_US 1000000

struct cpu_policy {
    uint32_t min_hz, max_hz;
    bool fast;
    uint32_t calm_us;  // how long the work has fitted the slow speed
    uint32_t busy_us[CPU_POLICY_WINDOW], elapsed_us[CPU_POLICY_WINDOW];
    unsigned next;     // the oldest sample, to be replaced
};

// Start, or start again, fast: the next CPU_POLICY_CALM_US decide.
void cpu_policy_init(struct cpu_policy *p, uint32_t min_hz, uint32_t max_hz);

// The cores were busy for `busy_us` together in the last `elapsed_us`.
// Returns whether the CPU should now run fast.
bool cpu_policy_sample(struct cpu_policy *p, uint32_t busy_us, uint32_t elapsed_us);

// The window's load, in percent of one core (up to 100 per core).
unsigned cpu_policy_load(const struct cpu_policy *p);
