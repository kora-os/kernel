// SPDX-License-Identifier: GPL-3.0-or-later
//
// The clock that paces frames (video/frame.h): core 0's virtual timer
// (CNTV) at FRAME_TIMER_HZ, and on a Pi the display's vertical blank
// (video/vblank.h). The timer paces frames until a few blanks have come at a
// display's rate, then only watches them: should they stop, it paces frames
// again. Nothing is printed here (the interrupt handlers may not): the debug
// console's `frames` and display_state say which source paces frames.

#include "video/frame.h"

#include "arch/irq.h"
#include "lib/timer.h"
#include "peripherals/irq.h"
#include "video/vblank.h"

#define WATCH_HZ 10     // the timer's rate while the blanks pace frames
#define RATE_BLANKS 16  // blanks between two looks at their rate

static uint64_t timer_interval;  // counter ticks between timer interrupts
static uint64_t timer_deadline;

// Both interrupts are core 0's, so neither handler interrupts the other.
static struct blank_pace pace;
static uint64_t blanks_watched;
// Blank interrupts begun and done with: they differ while one that may be
// acknowledged already has not been counted as a frame.
static volatile uint32_t blanks_begun, blanks_done;
static bool storm;  // the blank's interrupt did not clear: disconnected

static inline uint64_t read_cntvct(void) {
    uint64_t v;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(v));
    return v;
}

static void arm_timer(unsigned hz) {
    timer_interval = timer_freq_hz() / hz;
    timer_deadline = read_cntvct() + timer_interval;
    __asm__ volatile("msr cntv_cval_el0, %0" ::"r"(timer_deadline));
    __asm__ volatile("msr cntv_ctl_el0, %0" ::"r"(1ul));  // enabled, not masked
    __asm__ volatile("isb");
}

static void pace_by_timer(void) {
    pace.pacing = false;
    frame_set_source(FRAME_SOURCE_TIMER, FRAME_TIMER_HZ);
    arm_timer(FRAME_TIMER_HZ);
}

static void timer_isr(void *ctx) {
    (void)ctx;
    // An absolute deadline, so the period does not drift with latency; one
    // that has fallen behind (a long stop) starts again from now.
    timer_deadline += timer_interval;
    uint64_t now = read_cntvct();
    if (timer_deadline <= now) {
        timer_deadline = now + timer_interval;
    }
    __asm__ volatile("msr cntv_cval_el0, %0" ::"r"(timer_deadline));
    if (!pace.pacing) {
        frame_tick();
    } else if (pace.blanks == blanks_watched) {
        pace_by_timer();  // no blank since the last look
    }
    blanks_watched = pace.blanks;
}

static void vblank_isr(void *ctx) {
    (void)ctx;
    blanks_begun++;
    __asm__ volatile("dmb sy" ::: "memory");
    bool blank = vblank_ack();
    switch (blank_pace_interrupt(&pace, timer_us(), blank)) {
    case BLANK_TRUSTED:
        blanks_watched = pace.blanks - 1;
        frame_set_source(FRAME_SOURCE_VSYNC, blank_pace_hz(&pace));
        arm_timer(WATCH_HZ);
        frame_tick();
        break;
    case BLANK_FRAME:
        // The first blanks come while the kernel boots, with interrupts
        // masked for long: their rate is only a first guess.
        if (pace.blanks % RATE_BLANKS == 0) {
            frame_set_source(FRAME_SOURCE_VSYNC, blank_pace_hz(&pace));
        }
        frame_tick();
        break;
    case BLANK_STORM:
        vblank_stop();
        irq_disconnect(vblank_irq());
        storm = true;
        pace_by_timer();
        break;
    case BLANK_IGNORED:
        break;
    }
    __asm__ volatile("dmb sy" ::: "memory");
    blanks_done++;
}

unsigned frame_clock_ticks_to_show(void) {
#if defined(KORAOS_VIRT) || defined(QEMU_TESTING)
    return 1;  // the emulator's display shows it at once
#else
    if (!pace.pacing) {
        // The timer knows nothing of the display's blanks: three ticks hold
        // two whole periods, so a blank of any display from 30 Hz up.
        return 3;
    }
    // The firmware has just answered. Too near the next blank, the display
    // reads the old buffer for one frame more. Looked at before the handler's
    // counts: should a blank move the pace meanwhile, they tell.
    bool too_late = blank_pace_too_late(&pace, timer_us());
    __asm__ volatile("dmb sy" ::: "memory");
    // A blank from before the request may still wait for core 0 (which has
    // interrupts masked in a system call) or be in its handler: its tick is
    // not the one that shows the buffer. The valve first, then the handler:
    // an acknowledged blank has been counted as begun.
    bool waits = vblank_waits();
    __asm__ volatile("dmb sy" ::: "memory");
    return too_late || waits || blanks_begun != blanks_done ? 2 : 1;
#endif
}

void frame_clock_stats(uint64_t *blanks, bool *stormed) {
    *blanks = pace.blanks;
    *stormed = storm;
}

void frame_clock_init(void) {
    frame_set_source(FRAME_SOURCE_TIMER, FRAME_TIMER_HZ);
    irq_connect(IRQ_TIMER_CNTV, timer_isr, NULL);
    arm_timer(FRAME_TIMER_HZ);
    if (vblank_start()) {
        irq_connect(vblank_irq(), vblank_isr, NULL);
    }
}
