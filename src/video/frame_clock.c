// SPDX-License-Identifier: GPL-3.0-or-later
//
// The clock that paces frames (video/frame.h): core 0's virtual timer
// (CNTV) at FRAME_TIMER_HZ, and on a Pi the display's vertical blank once
// the firmware is seen raising it.
//
// The Pi's firmware raises the SMI interrupt at every vertical blank when
// config.txt has fake_vsync_isr=1 (as the firmware's display driver in
// Linux, vc4_firmware_kms, has it from the firmware too); writing 0 to the
// SMI's control and status register clears it. The timer paces frames
// until a few blanks have come at a display's rate, then only watches them:
// should they stop, it paces frames again. Nothing is printed here (the
// interrupt handlers may not): the debug console's `frames` and display_state
// say which source paces frames.

#include "video/frame.h"

#include "arch/irq.h"
#include "lib/timer.h"
#include "memory_access.h"
#include "peripherals/base.h"
#include "peripherals/irq.h"

#define WATCH_HZ 10          // the timer's rate while the blanks pace frames
#define BLANKS_TO_TRUST 3    // blanks in a row at a display's rate
#define MIN_BLANK_US 8000    // 125 Hz
#define MAX_BLANK_US 50000   // 20 Hz
#define STORM_BLANKS 64      // blanks in a row far too close: not cleared, stop

static uint64_t timer_interval;  // counter ticks between timer interrupts
static uint64_t timer_deadline;
static bool by_vsync;            // the blanks pace frames
static volatile uint64_t blanks; // blanks seen, for the timer's watch
static uint64_t blanks_watched;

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
    if (!by_vsync) {
        frame_tick();
        return;
    }
    // Watching: no blank since the last look, so the timer paces again.
    if (blanks == blanks_watched) {
        by_vsync = false;
        frame_set_source(FRAME_SOURCE_TIMER, FRAME_TIMER_HZ);
        arm_timer(FRAME_TIMER_HZ);
    }
    blanks_watched = blanks;
}

#if !defined(KORAOS_VIRT)
#define SMICS (PBASE + 0x600000)  // the SMI's control and status register

static uint64_t last_blank_us;
static unsigned good_blanks, close_blanks;
static uint32_t blank_us;        // the latest interval at a display's rate
static bool storm;               // the interrupt did not clear: disconnected

static void vsync_isr(void *ctx) {
    (void)ctx;
    write32(SMICS, 0);
    uint64_t now = timer_us();
    uint64_t since = now - last_blank_us;
    last_blank_us = now;
    blanks++;
    if (since < MIN_BLANK_US / 8) {
        // Not cleared, or not a blank at all: an interrupt storm. Stop.
        if (++close_blanks >= STORM_BLANKS) {
            irq_disconnect(IRQ_SMI);
            storm = true;
        }
        return;
    }
    close_blanks = 0;
    bool display_rate = since >= MIN_BLANK_US && since <= MAX_BLANK_US;
    if (display_rate) {
        // Smoothed, for the rate reported.
        blank_us = blank_us == 0 ? (uint32_t)since : (uint32_t)((blank_us * 7ul + since) / 8);
    }
    if (by_vsync) {
        frame_tick();
        return;
    }
    good_blanks = display_rate ? good_blanks + 1 : 0;
    if (good_blanks >= BLANKS_TO_TRUST) {
        by_vsync = true;
        blanks_watched = blanks;
        uint32_t hz = (1000000u + blank_us / 2) / blank_us;
        frame_set_source(FRAME_SOURCE_VSYNC, hz);
        arm_timer(WATCH_HZ);
        frame_tick();
    }
}
#endif

void frame_clock_stats(uint64_t *blank_count, bool *stormed) {
    *blank_count = blanks;
#if !defined(KORAOS_VIRT)
    *stormed = storm;
#else
    *stormed = false;
#endif
}

void frame_clock_init(void) {
    frame_set_source(FRAME_SOURCE_TIMER, FRAME_TIMER_HZ);
    irq_connect(IRQ_TIMER_CNTV, timer_isr, NULL);
    arm_timer(FRAME_TIMER_HZ);
#if !defined(KORAOS_VIRT)
    last_blank_us = timer_us();
    write32(SMICS, 0);
    irq_connect(IRQ_SMI, vsync_isr, NULL);
#endif
}
