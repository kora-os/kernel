// SPDX-License-Identifier: GPL-3.0-or-later
//
// The CPU's speed. The four cores share one clock, the ARM clock, which the
// Pi's firmware sets: left alone, at its maximum for at most a minute after
// boot (initial_turbo), then at its minimum. The kernel decides instead:
//
//   * Adaptive, the default: the maximum while the cores have work, the
//     minimum after a while without (proc/cpu_policy.h).
//   * Turbo: a program asked for full speed (turbo, syscall 80). The adaptive
//     policy is suspended and the clock stays at its maximum, busy or not,
//     until every program that asked gave it back or ended.
//   * Fixed: config.txt's force_turbo=1, or a board with one speed (QEMU's).
//     The kernel never sets the clock.
//
// The tick (core 0's) adds up how busy the cores were and only decides. The
// firmware call that sets the clock is the boot thread's (cpu_speed_serve), or
// the turbo syscall's own.
#pragma once

#include "common.h"

struct cpu;

// Learn the clock's range from the firmware and start the adaptive policy. At
// the end of the boot, with the BKL held; a board without the firmware (virt)
// has no clock to set.
void cpu_speed_init(void);

// Core 0's tick: how busy the cores were, and whether the clock should change.
// In the timer interrupt, with no lock held.
void cpu_speed_tick(void);

// The boot thread's part (task_wait_serving): the firmware calls, which take
// too long for an interrupt handler. BKL held.
void cpu_speed_serve(void);

// `holders` programs now want full speed. The first has it when this returns;
// after the last the adaptive policy starts again. BKL held.
void cpu_speed_turbo(unsigned holders);

// The debug console's `clock`: print the clock's rates and what decides them.
// Safe from interrupt handlers: the boot thread asks the firmware and prints.
void cpu_speed_report(void);

// Around a core's wait for an interrupt, on that core with IRQs masked: what
// lies between is the time it is idle.
void cpu_idle_begin(struct cpu *c);
void cpu_idle_end(struct cpu *c);
