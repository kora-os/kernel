// SPDX-License-Identifier: GPL-3.0-or-later
//
// The CPU's speed. The four cores share one clock, the ARM clock, which the
// Pi's firmware sets: at its maximum for at most a minute after boot
// (initial_turbo), then at its minimum unless it is asked for more.
#pragma once

#include "common.h"

// Learn the clock's range from the firmware. At the end of the boot, with the
// BKL held; a board without the firmware (virt) has no clock to set.
void cpu_speed_init(void);

// The boot thread's part (task_wait_serving): the firmware calls, which take
// too long for an interrupt handler. BKL held.
void cpu_speed_serve(void);

// The debug console's `clock`: print the clock's rates and what decides them.
// Safe from interrupt handlers: the boot thread asks the firmware and prints.
void cpu_speed_report(void);
