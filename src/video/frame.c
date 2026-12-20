// SPDX-License-Identifier: GPL-3.0-or-later
//
// Frames: the display's buffers, flips and the programs watching frames.
// See video/frame.h; the clock that calls frame_tick is frame_clock.c.

#include "video/frame.h"

#include "arch/spinlock.h"
#include "lib/timer.h"
#include "proc/task.h"

// The process holding the display (video/console_fb.h, which brings the
// console's library with it).
int screen_owner(void);

struct frame_watch {
    int tid;       // 0: free
    uint32_t mask;
};

// The clock's interrupt and the system calls (on any core) share these.
static struct spinlock lock = SPINLOCK_INIT("frame");
static framebuffer_info_t *display;
static volatile uint64_t frame;
static uint32_t shown;
static bool pending;
static bool flipping;       // a flip call is under way (outside the lock)
static uint64_t flip_frame; // the frame the last flip shows from
static enum frame_source source;
static uint32_t hz;
static struct frame_watch watches[FRAME_WATCHES];
static uint64_t flips;
static uint32_t longest_flip_us;

void frame_init(framebuffer_info_t *fb) {
    uint64_t flags = spin_lock_irqsave(&lock);
    display = fb != NULL && fb->buffer_count > 0 ? fb : NULL;
    frame = 0;
    shown = 0;
    pending = flipping = false;
    flip_frame = 0;
    source = FRAME_SOURCE_NONE;
    hz = 0;
    flips = 0;
    longest_flip_us = 0;
    for (int i = 0; i < FRAME_WATCHES; i++) {
        watches[i] = (struct frame_watch){0};
    }
    spin_unlock_irqrestore(&lock, flags);
}

void frame_set_source(enum frame_source new_source, uint32_t new_hz) {
    uint64_t flags = spin_lock_irqsave(&lock);
    source = new_source;
    hz = new_hz;
    spin_unlock_irqrestore(&lock, flags);
}

void frame_tick(void) {
    uint64_t flags = spin_lock_irqsave(&lock);
    frame++;
    if (pending && frame >= flip_frame) {
        pending = false;
    }
    for (int i = 0; i < FRAME_WATCHES; i++) {
        if (watches[i].tid != 0) {
            // Under the lock, so that no signal comes once a watch is
            // dropped. The scheduler's lock is taken inside this one, never
            // the other way round.
            task_signal(watches[i].tid, watches[i].mask);
        }
    }
    spin_unlock_irqrestore(&lock, flags);
}

int frame_watch(int tid, int bit) {
    if (tid <= 0 || bit < -1 || bit > 31) {
        return -1;
    }
    int result = -1;
    uint64_t flags = spin_lock_irqsave(&lock);
    int free = -1;
    for (int i = 0; i < FRAME_WATCHES; i++) {
        if (watches[i].tid == tid) {
            watches[i] = (struct frame_watch){0};  // replaced (or stopped) below
        }
        if (watches[i].tid == 0 && free < 0) {
            free = i;
        }
    }
    if (bit < 0) {
        result = 0;
    } else if (free >= 0) {
        watches[free] = (struct frame_watch){tid, 1u << bit};
        result = 0;
    }
    spin_unlock_irqrestore(&lock, flags);
    return result;
}

void frame_watch_drop(int tid, int bit) {
    uint64_t flags = spin_lock_irqsave(&lock);
    for (int i = 0; i < FRAME_WATCHES; i++) {
        if (watches[i].tid == tid && (bit < 0 || watches[i].mask == 1u << bit)) {
            watches[i] = (struct frame_watch){0};
        }
    }
    spin_unlock_irqrestore(&lock, flags);
}

int64_t frame_flip(int pid) {
    uint64_t flags = spin_lock_irqsave(&lock);
    bool ok = display != NULL && display->buffer_count == 2 && pid > 0 &&
              screen_owner() == pid && !pending && !flipping;
    uint32_t next = shown ^ 1;
    flipping = ok;
    spin_unlock_irqrestore(&lock, flags);
    if (!ok) {
        return -1;
    }
    // The firmware's call may take a while: not under the lock. The new
    // buffer is shown from the next vertical blank on, so the frames counted
    // by the end of the call, a blank not counted yet and one too near for the
    // firmware do not show it (frame_clock_ticks_to_show).
    uint64_t start = timer_us();
    bool shows = framebuffer_show(display, next);
    uint32_t took = (uint32_t)(timer_us() - start);
    flags = spin_lock_irqsave(&lock);
    flipping = false;
    int64_t result = -1;
    if (shows) {
        shown = next;
        flip_frame = frame + frame_clock_ticks_to_show();
        pending = true;
        flips++;
        if (took > longest_flip_us) {
            longest_flip_us = took;
        }
        result = (int64_t)flip_frame;
    }
    spin_unlock_irqrestore(&lock, flags);
    return result;
}

void frame_show_console(void) {
    uint64_t flags = spin_lock_irqsave(&lock);
    bool other = display != NULL && shown != 0;
    spin_unlock_irqrestore(&lock, flags);
    if (!other) {
        return;
    }
    bool shows = false;
    for (int tries = 0; tries < 3 && !shows; tries++) {
        shows = framebuffer_show(display, 0);
    }
    if (!shows) {
        return;  // `shown` stays what the display shows
    }
    // A flip like any other: the buffer left is still shown until its frame,
    // so the next holder may not draw into it before.
    flags = spin_lock_irqsave(&lock);
    shown = 0;
    flip_frame = frame + frame_clock_ticks_to_show();
    pending = true;
    spin_unlock_irqrestore(&lock, flags);
}

void frame_state(struct display_state *out) {
    uint64_t flags = spin_lock_irqsave(&lock);
    *out = (struct display_state){
        .frame = frame,
        .flip_frame = flip_frame,
        .shown = shown,
        .pending = pending,
        .source = (uint32_t)source,
        .hz = hz,
    };
    if (display != NULL) {
        for (uint32_t i = 0; i < display->buffer_count && i < 2; i++) {
            out->buffers[i] = (uint64_t)(uintptr_t)display->buffers[i];
        }
        out->width = display->width;
        out->height = display->height;
        out->pitch = display->pitch;
        out->bpp = display->depth;
    }
    spin_unlock_irqrestore(&lock, flags);
}

void frame_flip_stats(uint64_t *flip_count, uint32_t *longest_us) {
    uint64_t flags = spin_lock_irqsave(&lock);
    *flip_count = flips;
    *longest_us = longest_flip_us;
    spin_unlock_irqrestore(&lock, flags);
}
