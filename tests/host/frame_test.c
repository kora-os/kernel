// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for frames (src/video/frame.c): watchers signalled at every
// frame, replaced, stopped and dropped; flips only by the display's holder,
// one at a time, done at the frame they name (later when a frame passed
// during the firmware's call, or the clock says a blank is still to be
// counted); the console's buffer shown again; one buffer.
#include "arch/percpu.h"
#include "lib/panic.h"
#include "video/frame.h"
#include "test.h"

// The real spinlock code, on one simulated core.
static struct cpu test_cpu;

struct cpu *this_cpu(void) {
    test_cpu.caches_on = true;
    return &test_cpu;
}

uint64_t irq_save(void) {
    return 0;
}

void irq_restore(uint64_t flags) {
    (void)flags;
}

void panic(const char *fmt, ...) {
    printf("panic: %s\n", fmt);
    __builtin_trap();
}

// --- The kernel around it -----------------------------------------------------

#define TIDS 64
static uint32_t received[TIDS];
static int owner;
static int show_calls;
static uint32_t shown_by_hardware;
static bool show_fails;
static bool tick_during_show;  // a frame begins while the firmware answers
static unsigned ticks_to_show;

unsigned frame_clock_ticks_to_show(void) {
    return ticks_to_show;
}

int task_signal(int tid, uint32_t mask) {
    if (tid <= 0 || tid >= TIDS) {
        return -1;
    }
    received[tid] |= mask;
    return 0;
}

int screen_owner(void) {
    return owner;
}

uint64_t timer_us(void) {
    static uint64_t now;
    return now += 5;
}

bool framebuffer_show(framebuffer_info_t *fb, uint32_t index) {
    (void)fb;
    show_calls++;
    if (tick_during_show) {
        frame_tick();
    }
    if (show_fails) {
        return false;
    }
    shown_by_hardware = index;
    return true;
}

static uint8_t pixels[2][64];
static framebuffer_info_t two = {.width = 4, .height = 4, .pitch = 16, .depth = 32,
                                 .buffer = pixels[0], .buffers = {pixels[0], pixels[1]},
                                 .buffer_count = 2};
static framebuffer_info_t one = {.width = 4, .height = 4, .pitch = 16, .depth = 32,
                                 .buffer = pixels[0], .buffers = {pixels[0]}, .buffer_count = 1};

static void reset(framebuffer_info_t *fb) {
    frame_init(fb);
    for (int i = 0; i < TIDS; i++) {
        received[i] = 0;
    }
    owner = 0;
    show_calls = 0;
    shown_by_hardware = 0;
    show_fails = tick_during_show = false;
    ticks_to_show = 1;
}

static struct display_state state(void) {
    struct display_state st;
    frame_state(&st);
    return st;
}

// --- Tests ----------------------------------------------------------------------

static void test_watchers(void) {
    reset(&two);
    CHECK(frame_watch(3, 5) == 0, "watch");
    CHECK(frame_watch(4, 0) == 0, "another thread");
    frame_tick();
    CHECK(received[3] == 1u << 5 && received[4] == 1u, "both signalled");
    CHECK(state().frame == 1, "a frame counted");
    CHECK(frame_watch(3, 7) == 0, "watching again changes the bit");
    received[3] = 0;
    frame_tick();
    CHECK(received[3] == 1u << 7, "the new bit only");
    CHECK(frame_watch(3, -1) == 0, "stop");
    received[3] = 0;
    frame_tick();
    CHECK(received[3] == 0, "stopped");
    frame_watch_drop(4, 1);
    received[4] = 0;
    frame_tick();
    CHECK(received[4] == 1u, "freeing another bit keeps it");
    frame_watch_drop(4, 0);
    received[4] = 0;
    frame_tick();
    CHECK(received[4] == 0, "freeing its bit drops it");
    frame_watch(5, 2);
    frame_watch_drop(5, -1);
    received[5] = 0;
    frame_tick();
    CHECK(received[5] == 0, "the thread's end drops it");
    CHECK(frame_watch(0, 1) == -1 && frame_watch(6, 32) == -1 && frame_watch(6, -2) == -1,
          "bad threads and bits");
    for (int tid = 1; tid <= FRAME_WATCHES; tid++) {
        CHECK(frame_watch(tid, 1) == 0, "fill the table: %d", tid);
    }
    CHECK(frame_watch(FRAME_WATCHES + 1, 1) == -1, "full");
    CHECK(frame_watch(1, 2) == 0, "a watcher may still change its bit");
}

static void test_flips(void) {
    reset(&two);
    frame_tick();
    CHECK(frame_flip(7) == -1 && show_calls == 0, "not the holder: no flip");
    owner = 7;
    int64_t at = frame_flip(7);
    struct display_state st = state();
    CHECK(at == 2 && st.flip_frame == 2, "shown from the next frame: %ld", (long)at);
    CHECK(st.shown == 1 && st.pending == 1 && shown_by_hardware == 1, "the other buffer");
    CHECK(frame_flip(7) == -1 && show_calls == 1, "one at a time");
    frame_tick();
    st = state();
    CHECK(st.pending == 0 && st.frame == 2, "done at its frame");
    at = frame_flip(7);
    CHECK(at == 3 && state().shown == 0 && shown_by_hardware == 0, "and back");
    frame_tick();
    // A frame begins during the firmware's call: the blank may have come
    // before the new offset, so the flip is sure only from the one after.
    tick_during_show = true;
    at = frame_flip(7);
    CHECK(at == 5 && state().frame == 4, "a frame during the call: one more: %ld", (long)at);
    tick_during_show = false;
    CHECK(state().pending == 1, "not done at the frame during the call");
    frame_tick();
    CHECK(state().pending == 0 && state().frame == 5, "done at the one after");
    // A blank from before the call is still to be counted: its frame is not
    // the flip's.
    ticks_to_show = 2;
    at = frame_flip(7);
    CHECK(at == 7, "the frame after the late one: %ld", (long)at);
    frame_tick();
    CHECK(state().pending == 1 && frame_flip(7) == -1, "not done at the late one");
    ticks_to_show = 1;
    frame_tick();
    CHECK(state().pending == 0, "done at its own");
    at = frame_flip(7);  // the second buffer again
    frame_tick();
    show_fails = true;
    CHECK(frame_flip(7) == -1 && state().shown == 1 && state().pending == 0,
          "the firmware refuses: nothing changes");
    show_fails = false;
    // The display goes back to the console with the second buffer shown.
    owner = 0;
    frame_show_console();
    st = state();
    CHECK(st.shown == 0 && shown_by_hardware == 0, "the console's buffer");
    CHECK(st.pending == 1 && st.flip_frame == st.frame + 1, "from the next frame on");
    int calls = show_calls;
    frame_show_console();
    CHECK(show_calls == calls, "already shown: no call");
    owner = 8;
    CHECK(frame_flip(8) == -1, "the next holder waits for it");
    frame_tick();
    CHECK(state().pending == 0 && frame_flip(8) > 0, "then flips");
    owner = 0;
    frame_show_console();
    CHECK(state().shown == 0 && shown_by_hardware == 0, "over a flip that waits");
    frame_tick();
    owner = 9;
    CHECK(frame_flip(9) > 0, "the next holder flips");
    frame_tick();
    owner = 0;
    show_fails = true;
    calls = show_calls;
    frame_show_console();
    CHECK(state().shown == 1 && show_calls == calls + 3, "refused: tried again, told as it is");
}

static void test_one_buffer(void) {
    reset(&one);
    owner = 2;
    CHECK(frame_flip(2) == -1 && show_calls == 0, "no flip with one buffer");
    struct display_state st = state();
    CHECK(st.buffers[0] == (uint64_t)(uintptr_t)pixels[0] && st.buffers[1] == 0, "one buffer");
    CHECK(st.width == 4 && st.pitch == 16 && st.bpp == 32, "its geometry");
    reset(NULL);
    owner = 2;
    CHECK(frame_flip(2) == -1, "no display");
    st = state();
    CHECK(st.buffers[0] == 0 && st.width == 0, "nothing reported");
    frame_watch(2, 1);
    frame_tick();
    CHECK(received[2] == 2u, "frames still tick for watchers");
}

static void test_source(void) {
    reset(&two);
    CHECK(state().source == FRAME_SOURCE_NONE && state().hz == 0, "no clock yet");
    frame_set_source(FRAME_SOURCE_VSYNC, 50);
    CHECK(state().source == FRAME_SOURCE_VSYNC && state().hz == 50, "the clock's source and rate");
}

TEST_MAIN(test_watchers, test_flips, test_one_buffer, test_source)
