// SPDX-License-Identifier: GPL-3.0-or-later
// EL0 fixture for frames (video/frame.h): the frame signal and its rate,
// stopping it, and the display's two buffers: a flip only by the program
// holding the display, shown from the frame it names, one at a time, and the
// console's buffer shown again when the display goes back. Under a screen
// manager (the shell runs under one) it borrows the display first
// (screens_borrow) and returns it at the end.
//
//   frameprobe        all of it
//   frameprobe rate   the frame rate alone, for a person to read
//   frameprobe bars [SECONDS]
//                     for a person to watch, 10 seconds: white bars moving
//                     over black, a picture a flip. Each buffer is painted
//                     red as soon as the display should have left it, so a
//                     flash of red is a flip that was not done when the
//                     kernel said so, and a bar broken across its height is
//                     tearing.
#include "libk/koraos.h"
#include "libscreen/screen.h"

#define FRAMES 30

static int failures;

static void check(int ok, const char *what) {
    if (!ok) {
        printf("frameprobe: FAIL %s\n", what);
        failures++;
    }
}

static unsigned long counter(void) {
    unsigned long v;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(v));
    return v;
}

static unsigned long counter_hz(void) {
    unsigned long v;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(v));
    return v;
}

static unsigned long frame_now(void) {
    struct display_state st;
    return display_state(&st) == 0 ? st.frame : 0;
}

// Wait for `count` frame signals; the frames counted meanwhile, and the rate
// they came at in hundredths of a hertz.
static unsigned long wait_frames(int bit, unsigned count, unsigned *centihz) {
    sig_wait(SIG_MASK(bit));  // one may have come already: count from here
    unsigned long first = frame_now(), start = counter();
    for (unsigned i = 0; i < count; i++) {
        sig_wait(SIG_MASK(bit));
    }
    unsigned long ticks = counter() - start, frames = frame_now() - first;
    *centihz = ticks != 0 ? (unsigned)(frames * counter_hz() * 100 / ticks) : 0;
    return frames;
}

static const char *source_name(unsigned source) {
    return source == DISPLAY_FRAMES_VSYNC ? "the vertical blank"
           : source == DISPLAY_FRAMES_TIMER ? "the timer"
                                            : "nothing";
}

static void frame_signal(const struct display_state *st) {
    int bit = sig_alloc(-1), unused = sig_alloc(-1);
    sig_free(unused);
    check(display_frames(unused) == -1, "a signal not allocated is refused");
    check(display_frames(bit) == 0 && display_frames(bit) == 0, "watch the frames (twice is once)");
    unsigned centihz;
    unsigned long frames = wait_frames(bit, FRAMES, &centihz);
    printf("frameprobe: %lu frames at %u.%02u Hz, by %s (%u Hz)\n", frames, centihz / 100,
           centihz % 100, source_name(st->source), st->hz);
    // One may come in between the first wait and the count, and a busy host
    // holds the program up for more than a frame.
    check(frames >= FRAMES - 1 && frames <= FRAMES * 2, "a signal every frame");
    check(centihz >= st->hz * 50 && centihz <= st->hz * 200, "frames at about their rate");
    check(display_frames(-1) == 0, "stop watching");
    sig_set(0, SIG_MASK(bit));
    unsigned long before = frame_now();
    msleep(100);
    check(frame_now() > before, "frames go on");
    check((sig_set(0, 0) & SIG_MASK(bit)) == 0, "no signal once stopped");
    sig_free(bit);
}

// Wait until frame `at` has begun; a refused flip's -1 has none.
static void wait_for(int bit, long at) {
    while ((long)frame_now() < at) {
        sig_wait(SIG_MASK(bit));
    }
}

// The last holder's buffer may still be shown until the next frame.
static void wait_flip(int bit) {
    struct display_state st;
    if (display_state(&st) == 0 && st.pending) {
        wait_for(bit, (long)st.flip_frame);
    }
}

static void fill(const struct display_state *st, unsigned index, unsigned colour) {
    unsigned char *base = (unsigned char *)st->buffers[index];
    for (unsigned y = 0; y < st->height; y++) {
        unsigned *row = (unsigned *)(base + (unsigned long)y * st->pitch);
        for (unsigned x = 0; x < st->width; x++) {
            row[x] = colour;
        }
    }
}

static void flips(void) {
    struct display_state st;
    check(display_flip() == -1, "only the program holding the display flips");
    check(fb_claim(1) == 0, "claim the display");
    check(display_state(&st) == 0 && st.shown == 0, "the console's buffer is shown");
    if (st.buffers[1] == 0) {
        check(display_flip() == -1, "no flip with one buffer");
        printf("frameprobe: one buffer\n");
        check(fb_claim(0) == 0, "give the display back");
        return;
    }
    int bit = sig_alloc(-1);
    check(display_frames(bit) == 0, "watch the frames");
    wait_flip(bit);
    fill(&st, 1, 0x00203080);
    unsigned long now = frame_now();
    long at = display_flip();
    check(at > (long)now, "a flip shows from a frame to come");
    struct display_state after;
    display_state(&after);
    check(after.shown == 1 && after.flip_frame == (unsigned long)at, "the other buffer is shown");
    wait_for(bit, at);
    display_state(&after);
    check(after.pending == 0, "the flip is done at its frame");
    // Long enough for a picture of the display.
    printf("frameprobe: the second buffer shown\n");
    msleep(1500);
    long back = display_flip();
    check(back > 0, "flip back");
    long again = display_flip();
    check(again == -1 || frame_now() >= (unsigned long)back, "one flip at a time");
    wait_for(bit, again > 0 ? again : back);
    if (again <= 0) {
        check(display_flip() > 0, "flip again");
    }
    // The display goes back with the second buffer shown: the console shows
    // its own again.
    check(fb_claim(0) == 0, "give the display back");
    display_state(&after);
    check(after.shown == 0, "the console's buffer is shown again");
    wait_flip(bit);
    display_state(&after);
    check(after.pending == 0, "from the next frame on");
    display_frames(-1);
    sig_free(bit);
    printf("frameprobe: flips at frames %ld\n", at);
}

static int bars(unsigned seconds) {
    struct display_state st;
    if (fb_claim(1) != 0 || display_state(&st) != 0 || st.buffers[1] == 0) {
        fb_claim(0);
        printf("frameprobe: FAIL two buffers to flip\n");
        return 1;
    }
    int bit = sig_alloc(-1);
    display_frames(bit);
    wait_flip(bit);
    // Two rows' worth of bars, prepared: a picture is its rows copied from a
    // moving start, so that the time is the display memory's, not ours.
    unsigned period = st.width / 16 * 4, pictures = 0;
    unsigned *bars_row = period != 0 ? malloc((st.width + period) * sizeof(unsigned)) : NULL;
    if (bars_row == NULL) {
        printf("frameprobe: FAIL memory for a row\n");
        fb_claim(0);
        return 1;
    }
    for (unsigned x = 0; x < st.width + period; x++) {
        bars_row[x] = x % period < period / 4 ? 0x00FFFFFF : 0;
    }
    unsigned long painting = 0;
    unsigned long first = st.frame, start = counter();
    while (counter() - start < seconds * counter_hz()) {
        display_state(&st);
        unsigned back = st.shown ^ 1, shift = pictures * 8 % period;
        unsigned long began = counter();
        fill(&st, back, 0x00FF0000);
        for (unsigned y = 0; y < st.height; y++) {
            memcpy((void *)(st.buffers[back] + (unsigned long)y * st.pitch),
                   bars_row + (period - shift) % period, st.width * sizeof(unsigned));
        }
        painting += counter() - began;
        long at = display_flip();
        if (at < 0) {
            printf("frameprobe: FAIL flip\n");
            failures++;
            break;
        }
        pictures++;
        wait_for(bit, at);
    }
    unsigned long frames = frame_now() - first;
    display_frames(-1);
    sig_free(bit);
    fb_claim(0);
    free(bars_row);
    unsigned long us = pictures != 0 ? painting * 1000000 / counter_hz() / pictures : 0;
    printf("frameprobe: bars: %u pictures in %lu frames, each painted twice over in %lu.%lu ms\n",
           pictures, frames, us / 1000, us / 100 % 10);
    return failures != 0;
}

int main(int argc, char **argv) {
    struct display_state st;
    if (display_state(&st) != 0 || st.buffers[0] == 0) {
        check(display_state(&st) == 0, "the display's state");
        printf("frameprobe: no display\n");
        return failures != 0;
    }
    printf("frameprobe: %ux%u, %u buffer%s, frames by %s\n", st.width, st.height,
           st.buffers[1] != 0 ? 2 : 1, st.buffers[1] != 0 ? "s" : "", source_name(st.source));
    int watch_bars = argc > 1 && !strcmp(argv[1], "bars");
    if (!watch_bars) {
        frame_signal(&st);
    }
    if (argc > 1 && !strcmp(argv[1], "rate")) {
        return failures != 0;
    }
    int borrowed = port_find(SCREENS_PORT) >= 0;
    if (borrowed && screens_borrow() != 0) {
        printf("frameprobe: FAIL borrow the display\n");
        return 1;
    }
    if (watch_bars) {
        int seconds = argc > 2 ? atoi(argv[2]) : 10;
        int result = bars(seconds > 0 ? (unsigned)seconds : 10);
        return (borrowed && screens_return() != 0) || result;
    }
    flips();
    if (borrowed) {
        check(screens_return() == 0, "return the display");
    }
    if (failures == 0) {
        printf("frameprobe: all passed\n");
    }
    return failures != 0;
}
