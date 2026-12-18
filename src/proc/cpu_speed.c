// SPDX-License-Identifier: GPL-3.0-or-later
//
// The CPU's speed, through the firmware. See proc/cpu_speed.h.

#include "proc/cpu_speed.h"

#include "drivers/mailbox.h"
#include "lib/printf.h"
#include "proc/task.h"

#define MHZ 1000000u

static uint32_t min_hz, max_hz;  // 0: no answer from the firmware
static bool force_turbo;         // config.txt's
static volatile bool report_due;

static uint32_t query(uint32_t tag, uint32_t id) {
#ifdef KORAOS_VIRT
    (void)tag;
    (void)id;
    return 0;  // no firmware
#else
    return mailbox_clock_query(tag, id, NULL);
#endif
}

void cpu_speed_init(void) {
    min_hz = query(MAILBOX_TAG_GET_MIN_CLOCK_RATE, MAILBOX_CLOCK_ARM);
    max_hz = query(MAILBOX_TAG_GET_MAX_CLOCK_RATE, MAILBOX_CLOCK_ARM);
    if (min_hz == 0 || max_hz == 0) {
        min_hz = max_hz = 0;
        printf("[clock] no CPU clock to set\n");
        return;
    }
#ifndef KORAOS_VIRT
    force_turbo = mailbox_force_turbo();
#endif
    printf("[clock] CPU %u to %u MHz%s\n", (unsigned)(min_hz / MHZ), (unsigned)(max_hz / MHZ),
           force_turbo ? ", force_turbo=1" : "");
}

static void print_rates(const char *name, uint32_t id) {
    printf("clock: %s %u MHz set, %u measured\n", name,
           (unsigned)(query(MAILBOX_TAG_GET_CLOCK_RATE, id) / MHZ),
           (unsigned)(query(MAILBOX_TAG_GET_CLOCK_RATE_MEASURED, id) / MHZ));
}

static void print_report(void) {
    if (max_hz == 0) {
        printf("clock: no CPU clock to set on this board\n");
        return;
    }
    print_rates("CPU", MAILBOX_CLOCK_ARM);
    print_rates("core", MAILBOX_CLOCK_CORE);
    print_rates("memory", MAILBOX_CLOCK_SDRAM);
#ifndef KORAOS_VIRT
    uint32_t throttled;
    if (mailbox_throttled(&throttled)) {
        printf("clock: throttling flags 0x%x%s\n", (unsigned)throttled,
               (throttled & 0xF) != 0 ? " (the firmware holds the CPU back now)" : "");
    }
#endif
    printf("clock: CPU %u to %u MHz, decided by the firmware%s\n", (unsigned)(min_hz / MHZ),
           (unsigned)(max_hz / MHZ), force_turbo ? " (force_turbo=1)" : "");
}

void cpu_speed_serve(void) {
    if (report_due) {
        report_due = false;
        print_report();
    }
}

void cpu_speed_report(void) {
    report_due = true;
    task_wake_kernel();
}
