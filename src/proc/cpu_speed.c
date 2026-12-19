// SPDX-License-Identifier: GPL-3.0-or-later
//
// The CPU's speed, through the firmware. See proc/cpu_speed.h.

#include "proc/cpu_speed.h"

#include "arch/percpu.h"
#include "arch/spinlock.h"
#include "drivers/mailbox.h"
#include "lib/printf.h"
#include "lib/timer.h"
#include "proc/cpu_policy.h"
#include "proc/task.h"

#define MHZ 1000000u
#define FAILURES_MAX 3  // calls refused in a row before the kernel stops trying

static uint32_t min_hz, max_hz;  // 0: no answer from the firmware
static bool force_turbo;         // config.txt's
static volatile bool report_due;

// The tick (core 0's interrupt) and the BKL's holder share these.
static struct spinlock lock = SPINLOCK_INIT("cpu speed");
static bool adaptive;       // the kernel sets the clock
static struct cpu_policy policy;
static bool want_fast;      // the policy's last decision
static unsigned turbo;      // programs that want full speed
static uint32_t set_hz;     // what the clock was last set to; 0: not yet
static bool call_due;       // the boot thread was asked to set it
static uint64_t sampled;    // the last sample's time, in timer ticks
static uint64_t idle_then[MAX_CPUS];

// For the report. BKL held.
static unsigned changes, failures;
static uint32_t longest_call_us;

// Idle time ----------------------------------------------------------------

// Only the core itself writes its idle time; the sequence number is odd while
// it does, so core 0's tick never adds up half an update.
static void idle_update(struct cpu *c, uint64_t total, uint64_t since) {
    uint32_t seq = c->idle_seq;
    __atomic_store_n(&c->idle_seq, seq + 1, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&c->idle_total, total, __ATOMIC_RELAXED);
    __atomic_store_n(&c->idle_since, since, __ATOMIC_RELAXED);
    __atomic_store_n(&c->idle_seq, seq + 2, __ATOMIC_RELEASE);
}

void cpu_idle_begin(struct cpu *c) {
    idle_update(c, c->idle_total, timer_ticks());
}

void cpu_idle_end(struct cpu *c) {
    idle_update(c, c->idle_total + (timer_ticks() - c->idle_since), 0);
}

// How long `c` has been idle since boot, the wait it is in included.
static uint64_t idle_time(const struct cpu *c) {
    for (;;) {
        uint32_t seq = __atomic_load_n(&c->idle_seq, __ATOMIC_ACQUIRE);
        uint64_t total = __atomic_load_n(&c->idle_total, __ATOMIC_RELAXED);
        uint64_t since = __atomic_load_n(&c->idle_since, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if ((seq & 1) == 0 && __atomic_load_n(&c->idle_seq, __ATOMIC_RELAXED) == seq) {
            uint64_t now = timer_ticks();
            return total + (since != 0 && now > since ? now - since : 0);
        }
    }
}

static bool core_online(unsigned i) {
    return i == 0 || __atomic_load_n(&cpus[i].online, __ATOMIC_ACQUIRE);
}

static void sample_start(void) {
    sampled = timer_ticks();
    for (unsigned i = 0; i < MAX_CPUS; i++) {
        idle_then[i] = idle_time(&cpus[i]);
    }
}

// Deciding -----------------------------------------------------------------

// What the clock should be set to. `lock` held.
static uint32_t wanted_hz(void) {
    return turbo != 0 || want_fast ? max_hz : min_hz;
}

void cpu_speed_tick(void) {
    uint64_t flags = spin_lock_irqsave(&lock);
    bool wake = false;
    if (adaptive) {
        uint64_t now = timer_ticks(), hz = timer_freq_hz();
        uint64_t elapsed = now - sampled, busy = 0;
        sampled = now;
        for (unsigned i = 0; i < MAX_CPUS; i++) {
            uint64_t idle = idle_time(&cpus[i]);
            uint64_t rested = idle - idle_then[i];
            idle_then[i] = idle;
            if (core_online(i) && rested < elapsed) {
                busy += elapsed - rested;
            }
        }
        want_fast = cpu_policy_sample(&policy, (uint32_t)(busy * 1000000 / hz),
                                      (uint32_t)(elapsed * 1000000 / hz));
        wake = wanted_hz() != set_hz && !call_due;
        call_due = call_due || wake;
    }
    spin_unlock_irqrestore(&lock, flags);
    if (wake) {
        task_wake_kernel();
    }
}

// Setting ------------------------------------------------------------------

static uint32_t query(uint32_t tag, uint32_t id) {
#ifdef KORAOS_VIRT
    (void)tag;
    (void)id;
    return 0;  // no firmware
#else
    return mailbox_clock_query(tag, id, NULL);
#endif
}

static bool set_clock(uint32_t hz) {
#ifdef KORAOS_VIRT
    (void)hz;
    return false;
#else
    return mailbox_set_arm_clock(hz) != 0;
#endif
}

// Set the clock to what is wanted, if it is not. BKL held, which the mailbox
// needs; not `lock`, so the tick goes on during the call.
static void apply(void) {
    uint64_t flags = spin_lock_irqsave(&lock);
    uint32_t hz = wanted_hz();
    bool due = adaptive && hz != set_hz;
    spin_unlock_irqrestore(&lock, flags);
    bool ok = false;
    if (due) {
        uint64_t start = timer_us();
        ok = set_clock(hz);
        uint32_t took = (uint32_t)(timer_us() - start);
        if (took > longest_call_us) {
            longest_call_us = took;
        }
        changes += ok;
        failures = ok ? 0 : failures + 1;
    }
    flags = spin_lock_irqsave(&lock);
    call_due = false;  // the next tick asks again if this is not what it wants
    if (ok) {
        set_hz = hz;
    }
    bool give_up = adaptive && failures >= FAILURES_MAX;
    if (give_up) {
        adaptive = false;
    }
    spin_unlock_irqrestore(&lock, flags);
    if (give_up) {
        printf("[clock] the firmware does not set the CPU clock: left to it\n");
    }
}

void cpu_speed_turbo(unsigned holders) {
    uint64_t flags = spin_lock_irqsave(&lock);
    bool last = turbo != 0 && holders == 0;
    turbo = holders;
    if (last) {
        // Adaptive again, as from the start: fast until it proves idle.
        cpu_policy_init(&policy, min_hz, max_hz);
        want_fast = true;
    }
    spin_unlock_irqrestore(&lock, flags);
    if (holders != 0) {
        apply();
    }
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
    if (force_turbo || min_hz >= max_hz) {
        printf("[clock] CPU fixed at %u MHz%s\n", (unsigned)(max_hz / MHZ),
               force_turbo ? " (force_turbo=1)" : "");
        return;
    }
    printf("[clock] CPU %u to %u MHz, adaptive\n", (unsigned)(min_hz / MHZ),
           (unsigned)(max_hz / MHZ));
    uint64_t flags = spin_lock_irqsave(&lock);
    cpu_policy_init(&policy, min_hz, max_hz);
    want_fast = true;
    sample_start();
    adaptive = true;
    spin_unlock_irqrestore(&lock, flags);
    apply();  // the kernel's from here on, not the firmware's boot turbo
}

// The report ---------------------------------------------------------------

static void print_rates(const char *name, uint32_t id) {
    printf("clock: %s %u MHz set, %u measured\n", name,
           (unsigned)(query(MAILBOX_TAG_GET_CLOCK_RATE, id) / MHZ),
           (unsigned)(query(MAILBOX_TAG_GET_CLOCK_RATE_MEASURED, id) / MHZ));
}

static void print_holder(int pid, const char *name) {
    printf("clock: turbo for %s (pid %d)\n", name, pid);
}

static void print_report(void) {
    uint64_t flags = spin_lock_irqsave(&lock);
    bool sets = adaptive, fast = want_fast, held = turbo != 0;
    unsigned load = cpu_policy_load(&policy);
    spin_unlock_irqrestore(&lock, flags);
    if (max_hz == 0) {
        printf("clock: no CPU clock to set on this board\n");
    } else {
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
        if (sets) {
            printf("clock: CPU %u to %u MHz, %s, load %u%% of a core\n", (unsigned)(min_hz / MHZ),
                   (unsigned)(max_hz / MHZ),
                   held ? "turbo" : fast ? "adaptive: fast" : "adaptive: slow", load);
            printf("clock: set %u times, the longest call %u us\n", changes,
                   (unsigned)longest_call_us);
        } else if (force_turbo) {
            printf("clock: CPU fixed at %u MHz by config.txt's force_turbo=1\n",
                   (unsigned)(max_hz / MHZ));
        } else if (min_hz >= max_hz) {
            printf("clock: CPU fixed at %u MHz, its only speed\n", (unsigned)(max_hz / MHZ));
        } else {
            printf("clock: CPU %u to %u MHz, left to the firmware\n", (unsigned)(min_hz / MHZ),
                   (unsigned)(max_hz / MHZ));
        }
    }
    if (held) {
        task_for_each_turbo(print_holder);
    } else {
        printf("clock: turbo for no program\n");
    }
}

void cpu_speed_serve(void) {
    apply();
    if (report_due) {
        report_due = false;
        print_report();
    }
}

void cpu_speed_report(void) {
    report_due = true;
    task_wake_kernel();
}
