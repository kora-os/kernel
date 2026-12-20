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
//                     tearing. On a Pi it also counts the pictures painted
//                     while the display still read the buffer they went into.
//   frameprobe late   on a Pi, for a person to read: flips asked for from 4 ms
//                     to a quarter of one before the blank, and how often the
//                     display still showed the old buffer in the frame the
//                     flip named, read from the display's own registers. Each
//                     such frame also shows a red band.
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

// The buffer the display is reading, from its hardware video scaler (HVS):
// each running channel's active display list names its planes' memory. The
// registers are those of Linux's vc4 driver (vc4_regs.h). -1: not found.
static int buffer_read(const struct display_state *st, unsigned long periph_base) {
    unsigned long hvs = periph_base + 0x400000;
    volatile const unsigned *lists =
        (volatile const unsigned *)(hvs + (periph_base == 0xFE000000 ? 0x4000 : 0x2000));
    unsigned long size = (unsigned long)st->pitch * st->height;
    for (unsigned channel = 0; channel < 3; channel++) {
        if ((*(volatile const unsigned *)(hvs + 0x40 + channel * 0x10) & (1u << 31)) == 0) {
            continue;  // DISPCTRL: not enabled
        }
        unsigned at = *(volatile const unsigned *)(hvs + 0x30 + channel * 4) & 0xFFF;  // DISPLACT
        for (unsigned planes = 0; planes < 16; planes++) {
            unsigned control = lists[at & 0xFFF], words = control >> 24 & 0x3F;
            if ((control & (1u << 31)) != 0 || words == 0) {
                break;  // the list's end
            }
            for (unsigned i = 1; i < words; i++) {
                unsigned long address = lists[(at + i) & 0xFFF] & 0x3FFFFFFF;
                for (int b = 0; b < 2; b++) {
                    if (address >= st->buffers[b] && address < st->buffers[b] + size) {
                        return b;
                    }
                }
            }
            at += words;
        }
    }
    return -1;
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
    unsigned long painting = 0, longest = 0;
    // Only a Pi's blank tells when the display's registers have moved on.
    struct machine_info machine;
    int reads = st.source == DISPLAY_FRAMES_VSYNC && machine_info(&machine) == 0 &&
                machine.periph_base != 0;
    unsigned shown = 0, unread = 0;
    unsigned long first = st.frame, start = counter();
    while (counter() - start < seconds * counter_hz()) {
        display_state(&st);
        unsigned back = st.shown ^ 1, shift = pictures * 8 % period;
        unsigned long began = counter();
        fill(&st, back, 0x00FF0000);
        if (reads) {  // well into the frame, not yet flipped again
            int read = buffer_read(&st, machine.periph_base);
            shown += read == (int)back;
            unread += read < 0;
        }
        for (unsigned y = 0; y < st.height; y++) {
            memcpy((void *)(st.buffers[back] + (unsigned long)y * st.pitch),
                   bars_row + (period - shift) % period, st.width * sizeof(unsigned));
        }
        unsigned long took = counter() - began;
        painting += took;
        longest = took > longest ? took : longest;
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
    longest = longest * 1000000 / counter_hz();
    printf("frameprobe: bars: %u pictures in %lu frames, each painted twice over in %lu.%lu ms "
           "(the longest %lu.%lu)\n",
           pictures, frames, us / 1000, us / 100 % 10, longest / 1000, longest / 100 % 10);
    if (reads) {
        printf("frameprobe: bars: %u painted while still shown, %u not read\n", shown, unread);
    }
    return failures != 0;
}

static void band(const struct display_state *st, unsigned index, unsigned colour) {
    for (unsigned y = st->height / 4; y < st->height / 2; y++) {
        unsigned *row = (unsigned *)(st->buffers[index] + (unsigned long)y * st->pitch);
        for (unsigned x = 0; x < st->width; x++) {
            row[x] = colour;
        }
    }
}

static void wait_until(unsigned long at) {
    while ((long)(counter() - at) < 0) {
    }
}

#define LATE_FLIPS 120

static int late(void) {
    static const unsigned before_us[] = {4000, 3000, 2500, 2250, 2000, 1750, 1500, 1000, 500, 250};
    enum { STEPS = sizeof(before_us) / sizeof(before_us[0]) };
    static struct {
        unsigned old, unknown, later;
        unsigned long call;
        long answered;  // the furthest before the blank of those that failed
    } result[STEPS];
    struct display_state st;
    struct machine_info machine;
    if (machine_info(&machine) != 0 || display_state(&st) != 0 || machine.periph_base == 0 ||
        st.source != DISPLAY_FRAMES_VSYNC) {
        printf("frameprobe: late needs a Pi's vertical blank\n");
        return 1;
    }
    if (fb_claim(1) != 0 || display_state(&st) != 0 || st.buffers[1] == 0) {
        fb_claim(0);
        printf("frameprobe: FAIL two buffers to flip\n");
        return 1;
    }
    int bit = sig_alloc(-1);
    display_frames(bit);
    wait_flip(bit);
    fill(&st, 0, 0x00102040);
    fill(&st, 1, 0x00102040);
    unsigned long us = counter_hz() / 100000;  // ten of them
    // The period, from blanks far apart.
    sig_wait(SIG_MASK(bit));
    sig_wait(SIG_MASK(bit));
    unsigned long first = frame_now(), start = counter();
    for (int i = 0; i < 32; i++) {
        sig_wait(SIG_MASK(bit));
    }
    unsigned long period = (counter() - start) / (frame_now() - first);
    for (unsigned s = 0; s < STEPS; s++) {
        sig_wait(SIG_MASK(bit));
        unsigned long blank = counter();
        for (unsigned i = 0; i < LATE_FLIPS; i++) {
            wait_until(blank + period - before_us[s] * us / 10);
            display_state(&st);
            unsigned next = st.shown ^ 1;
            unsigned long asked = counter();
            long at = display_flip();
            unsigned long answer = counter(), took = answer - asked;
            long before = (long)(blank + period - answer);
            if (at < 0) {
                failures++;
                break;
            }
            result[s].call = took > result[s].call ? took : result[s].call;
            result[s].later += at > (long)st.frame + 1;
            wait_for(bit, at);
            blank = counter();
            // The old buffer is ours, says the kernel: a red band in it, and
            // gone again before the next flip.
            band(&st, next ^ 1, 0x00FF0000);
            wait_until(blank + period / 3);
            int read = buffer_read(&st, machine.periph_base);
            if (read == (int)(next ^ 1)) {
                if (result[s].old++ == 0 || before > result[s].answered) {
                    result[s].answered = before;
                }
            }
            result[s].unknown += read < 0;
            wait_until(blank + period * 11 / 20);
            band(&st, next ^ 1, 0x00102040);
        }
    }
    display_frames(-1);
    sig_free(bit);
    fb_claim(0);
    printf("frameprobe: late: %u flips each, a blank every %lu us\n", LATE_FLIPS,
           period * 10 / us);
    for (unsigned s = 0; s < STEPS; s++) {
        printf("frameprobe: late: asked %u us before the blank: the old buffer shown %u times, "
               "a frame later named %u times, %u not read, the longest call %lu us\n",
               before_us[s], result[s].old, result[s].later, result[s].unknown,
               result[s].call * 10 / us);
        if (result[s].old != 0) {
            printf("frameprobe: late:   of those, the earliest answer came %ld us before it\n",
                   result[s].answered * 10 / (long)us);
        }
    }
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
    int watch_late = argc > 1 && !strcmp(argv[1], "late");
    if (!watch_bars && !watch_late) {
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
    if (watch_late) {
        int result = late();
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
