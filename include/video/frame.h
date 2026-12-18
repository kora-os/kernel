// SPDX-License-Identifier: GPL-3.0-or-later
//
// Frames: the display's two buffers and the clock that paces them (roadmap
// step 13.2). The display shows one buffer while the program holding it
// (screen_claim) draws into the other, then asks for a flip
// (display_flip, syscall 79): the other buffer is shown from the next frame
// on. Any program may have a signal of its own set at every frame
// (display_frames, syscall 77), to draw once a frame.
//
// A frame is the display's vertical blank where the board reports one (a
// Pi's, when the firmware raises its vsync interrupt), else a tick of a
// timer at the display's refresh rate (virt, QEMU, a Pi without it). The
// kernel's console draws into the first buffer and shows it again when the
// display comes back to it.
#pragma once

#include "common.h"
#include "video/framebuffer.h"

#ifdef __cplusplus
extern "C" {
#endif

// The rate the timer paces frames at when there is no vertical blank.
#define FRAME_TIMER_HZ 60

// Programs that may each have a signal set at every frame.
#define FRAME_WATCHES 32

enum frame_source {
    FRAME_SOURCE_NONE = 0,   // no frames: no display, or no clock yet
    FRAME_SOURCE_TIMER = 1,  // a timer at FRAME_TIMER_HZ
    FRAME_SOURCE_VSYNC = 2,  // the display's vertical blank
};

// What display_state reports (the kernel's mirror of user/libk's struct
// display_state: the layout must match).
struct display_state {
    uint64_t frame;      // frames since boot
    uint64_t buffers[2]; // the buffers' addresses; buffers[1] is 0 with one
    uint64_t flip_frame; // the frame the last flip shows from (0 before one)
    uint32_t shown;      // the buffer shown, 0 or 1
    uint32_t pending;    // a flip waits for its frame
    uint32_t source;     // enum frame_source
    uint32_t hz;         // frames a second: the timer's, or the measured vsync
    uint32_t width, height, pitch, bpp;
};

// The display's buffers: `fb` (its buffers and their count). Shows the
// first. Before any other call; NULL: no display.
void frame_init(framebuffer_info_t *fb);

// A frame has begun (the clock's interrupt; safe from interrupt handlers):
// a flip waiting for it is done, and every watcher's signal is set.
void frame_tick(void);

// The clock: which source ticks and its rate in frames a second (frame_clock.c).
void frame_set_source(enum frame_source source, uint32_t hz);

// display_frames: thread `tid` gets signal `bit` at every frame; -1 stops
// it. Returns 0, or -1 for a full table. BKL held.
int frame_watch(int tid, int bit);

// The thread freed signal `bit`, or ended (-1): it stops watching. Safe
// without the BKL.
void frame_watch_drop(int tid, int bit);

// display_flip by process `pid`: show the buffer not shown from the next
// frame on. Returns the frame it shows from, or -1: `pid` does not hold the
// display, it has one buffer, or a flip still waits. BKL held.
int64_t frame_flip(int pid);

// The display goes back to the kernel's console: its buffer is shown from the
// next frame on, a flip that display_state reports as any other. BKL held.
void frame_show_console(void);

// How many frame_tick calls from now a buffer the display was just asked to
// show is surely shown (frame_clock.c): one, or more when a blank from before
// is still to be counted or the ticks are not the display's own blanks.
unsigned frame_clock_ticks_to_show(void);

// The state, for display_state and the debug console.
void frame_state(struct display_state *out);

// Diagnostics: flips asked for, and the longest a flip call took, in
// microseconds (the firmware's answer on a Pi).
void frame_flip_stats(uint64_t *flips, uint32_t *longest_us);

// Start the clock (frame_clock.c): the vertical blank where the board has
// one, with the timer until it arrives. After irq_init and frame_init.
void frame_clock_init(void);

// Diagnostics: the vertical blanks seen, and whether their interrupt was
// stopped for not clearing (frame_clock.c).
void frame_clock_stats(uint64_t *blanks, bool *stormed);

#ifdef __cplusplus
}
#endif
