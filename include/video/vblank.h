// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Pi's vertical blank: the interrupt of the pixel valve that feeds the
// display its pixels, and the judgement whether those interrupts come at a
// display's rate, so that they can pace frames (video/frame.h; the clock is
// frame_clock.c). The firmware sets the valve up with the display's mode;
// only its interrupt is ours. None on virt or under QEMU.
#pragma once

#include "common.h"

// Find the pixel valve that is running and have it interrupt at the start of
// each vertical blank. False if none runs, or if the firmware uses both of
// the interrupts that would do.
bool vblank_start(void);

// The started valve's interrupt (peripherals/irq.h).
unsigned vblank_irq(void);

// In its handler: whether a blank has begun, acknowledging it. False for
// another of the valve's interrupts (the firmware's).
bool vblank_ack(void);

// Whether a blank has begun that is not acknowledged yet.
bool vblank_waits(void);

// Stop the valve's blank interrupts.
void vblank_stop(void);

// The started valve and its registers, for the debug console. False: none.
struct vblank_info {
    const char *name;
    uint32_t control, v_control;       // its setup: bit 0 of each, running
    uint32_t int_enable, int_status;   // its interrupts, a bit each
    uint32_t ours;                     // the bit that is the blank's
};
bool vblank_info(struct vblank_info *out);

// The blanks' pace, all zero to begin with.
#define BLANK_PERIODS 15
struct blank_pace {
    uint64_t blanks;         // seen
    uint64_t last_us;        // the last blank
    uint64_t last_entry_us;  // the last interrupt, a blank or not
    uint32_t periods[BLANK_PERIODS];  // the latest between blanks, in microseconds
    unsigned period_count;   // ever measured
    uint64_t period_us;      // the display's, from those; 0: not known yet
    uint64_t on_time_us;     // when the last blank began, as near as is known
    unsigned good;           // blanks in a row at a display's rate
    unsigned close;          // interrupts in a row far too close
    bool pacing;             // they pace frames
};

enum blank_verdict {
    BLANK_IGNORED,  // not a blank, or not trusted yet
    BLANK_TRUSTED,  // a frame, and from this one on the blanks pace them
    BLANK_FRAME,    // a frame
    BLANK_STORM,    // the interrupt does not clear: stop it
};

// An interrupt at `now_us`; `blank`: vblank_ack's answer.
enum blank_verdict blank_pace_interrupt(struct blank_pace *pace, uint64_t now_us, bool blank);

// The blanks' rate in hertz, rounded; 0 before it is known. From the median
// of the latest periods: an interrupt handled late (a core with interrupts
// masked) gives a long one and a short one, and a blank missed a double one,
// which a mean would take in.
uint32_t blank_pace_hz(const struct blank_pace *pace);

// Whether at `now_us` the next blank is too near (or overdue) for a buffer the
// firmware has just taken to be shown from it: the display then reads the old
// buffer for a frame more. True while the display's period is not known.
//
// How near that is was measured with `frameprobe late`, 120 flips at each
// distance, at 60 Hz. A Pi 3: asked for 1 ms before the blank they made it,
// unless the firmware was slow to answer; half a millisecond before, not. A
// Pi 4: 2 ms before they made it but for one, 1.5 ms before all but one did
// not.
#if defined(RPI_VERSION) && RPI_VERSION == 4
#define FLIP_MARGIN_US 2000
#else
#define FLIP_MARGIN_US 1000
#endif
bool blank_pace_too_late(const struct blank_pace *pace, uint64_t now_us);
