// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for a Pi's vertical blank (src/video/vblank.c) over simulated
// pixel valves: the running one found (HDMI first), the firmware's
// interrupts left alone, blanks acknowledged; and the blanks' pace: trusted
// after a few at a display's rate, strays, gaps and a storm. Built for each
// board (RPI_VERSION).
#include "memory_access.h"
#include "peripherals/irq.h"
#include "test.h"
#include "video/vblank.h"

#if RPI_VERSION == 4
#define HDMI 0xFE20A000ul
#define HDMI_IRQ (101 + 32)  // bcm2711.dtsi's SPI 101
#define DSI 0xFE207000ul
#define DSI_IRQ (110 + 32)
#else
#define HDMI 0x3F807000ul
#define HDMI_IRQ (32 + 10)   // bcm2835-common.dtsi's <2 10>
#define DSI 0x3F207000ul
#define DSI_IRQ (32 + 14)
#endif

struct fake {
    uintptr_t base;
    uint32_t regs[16];
};
static struct fake fakes[2] = {{.base = HDMI}, {.base = DSI}};
static int writes;

static uint32_t *reg(uintptr_t addr) {
    for (int i = 0; i < 2; i++) {
        if (addr >= fakes[i].base && addr < fakes[i].base + 64) {
            return &fakes[i].regs[(addr - fakes[i].base) / 4];
        }
    }
    return NULL;
}

uint32_t read32(uintptr_t addr) {
    uint32_t *r = reg(addr);
    return r != NULL ? *r : 0;
}

void write32(uintptr_t addr, uint32_t value) {
    uint32_t *r = reg(addr);
    writes++;
    CHECK(r != NULL, "a write to a valve that does not run: 0x%lx", (unsigned long)addr);
    if (r != NULL) {
        *r = (addr & 0xFF) == 0x28 ? *r & ~value : value;  // PV_INTSTAT: 1s clear
    }
}

static void reset(bool hdmi, bool dsi) {
    for (int i = 0; i < 2; i++) {
        for (int r = 0; r < 16; r++) {
            fakes[i].regs[r] = 0;
        }
    }
    fakes[0].regs[0] = fakes[0].regs[1] = hdmi;
    fakes[1].regs[0] = fakes[1].regs[1] = dsi;
    writes = 0;
}

#define INTEN(i) fakes[i].regs[9]
#define INTSTAT(i) fakes[i].regs[10]

static void test_find(void) {
    struct vblank_info info;
    reset(false, false);
    CHECK(!vblank_start() && writes == 0, "none runs: nothing touched");
    CHECK(!vblank_info(&info) && !vblank_ack(), "nothing to report or acknowledge");
    reset(true, true);
    CHECK(vblank_start() && vblank_irq() == HDMI_IRQ, "HDMI first: %u", vblank_irq());
    CHECK(INTEN(0) == 0x80 && INTEN(1) == 0, "its blank's interrupt alone");
    CHECK(vblank_info(&info) && info.ours == 0x80 && info.control == 1, "reported");
    reset(false, true);
    CHECK(vblank_start() && vblank_irq() == DSI_IRQ, "a panel: %u", vblank_irq());
    reset(true, false);
    fakes[0].regs[1] = 0;
    CHECK(!vblank_start(), "enabled but its video off");
}

static void test_interrupts(void) {
    reset(true, false);
    INTSTAT(0) = 0x3FF;
    CHECK(vblank_start() && INTSTAT(0) == 0x37F, "only ours cleared at the start");
    CHECK(!vblank_ack(), "no blank yet");
    INTSTAT(0) |= 0x80;
    CHECK(vblank_waits() && INTSTAT(0) == 0x3FF, "waiting, not acknowledged by asking");
    CHECK(vblank_ack() && INTSTAT(0) == 0x37F, "a blank acknowledged, the others left");
    CHECK(!vblank_waits() && !vblank_ack(), "once");
    vblank_stop();
    CHECK(INTEN(0) == 0, "stopped");
    // The firmware uses the same interrupt: take the other.
    reset(true, false);
    INTEN(0) = 0x81;
    CHECK(vblank_start() && INTEN(0) == 0x91, "another bit, the firmware's kept");
    INTSTAT(0) = 0x80;
    CHECK(!vblank_ack() && INTSTAT(0) == 0x80, "the firmware's is not a blank of ours");
    vblank_stop();
    CHECK(INTEN(0) == 0x81, "the firmware's stay");
    // It uses both: neither is taken.
    reset(true, false);
    INTEN(0) = 0x90;
    INTSTAT(0) = 0x90;
    CHECK(!vblank_start() && writes == 0, "none free: nothing touched");
    vblank_stop();
    CHECK(INTEN(0) == 0x90 && vblank_irq() == 0, "and nothing stopped");
}

static void test_pace(void) {
    struct blank_pace p = {0};
    uint64_t now = 5000000;
    CHECK(blank_pace_hz(&p) == 0, "no rate yet");
    CHECK(blank_pace_interrupt(&p, now, true) == BLANK_IGNORED, "the first has no period");
    CHECK(blank_pace_interrupt(&p, now += 16667, true) == BLANK_IGNORED, "one period");
    CHECK(blank_pace_interrupt(&p, now += 16667, true) == BLANK_IGNORED, "two");
    CHECK(blank_pace_interrupt(&p, now += 16667, true) == BLANK_TRUSTED, "three: trusted");
    CHECK(blank_pace_hz(&p) == 60, "60 Hz: %u", blank_pace_hz(&p));
    CHECK(blank_pace_interrupt(&p, now += 16667, true) == BLANK_FRAME, "a frame each");
    CHECK(blank_pace_interrupt(&p, now += 5000, false) == BLANK_IGNORED, "a stray is no frame");
    CHECK(blank_pace_interrupt(&p, now += 11667, true) == BLANK_FRAME, "nor does it lose one");
    CHECK(blank_pace_interrupt(&p, now += 10, true) == BLANK_IGNORED, "the same blank twice");
    CHECK(p.blanks == 7, "blanks counted: %lu", (unsigned long)p.blanks);
    // The timer took over meanwhile: trusted again only at a steady rate.
    p.pacing = false;
    CHECK(blank_pace_interrupt(&p, now += 900000, true) == BLANK_IGNORED, "after a gap");
    CHECK(blank_pace_interrupt(&p, now += 20000, true) == BLANK_IGNORED, "steady");
    CHECK(blank_pace_interrupt(&p, now += 20000, true) == BLANK_IGNORED, "again");
    CHECK(blank_pace_interrupt(&p, now += 20000, true) == BLANK_TRUSTED, "trusted again");
    // Other displays' rates.
    static const unsigned rates[] = {24, 50, 75, 144, 240};
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        struct blank_pace q = {0};
        uint64_t t = 1000000;
        enum blank_verdict last = BLANK_IGNORED;
        for (int n = 0; n < 4; n++) {
            last = blank_pace_interrupt(&q, t += 1000000 / rates[i], true);
        }
        CHECK(last == BLANK_TRUSTED && blank_pace_hz(&q) == rates[i], "%u Hz: %u", rates[i],
              blank_pace_hz(&q));
    }
    // Interrupts handled late at boot, as on a real Pi 3 (56 Hz reported for
    // a 60 Hz display): the rate comes right once they are on time, and late
    // or missed ones do not move it.
    struct blank_pace late = {0};
    uint64_t due = 1000000;
    static const unsigned delays[] = {0, 1200, 2400, 3600};
    for (unsigned n = 0; n < 4; n++) {
        blank_pace_interrupt(&late, (due += 16667) + delays[n], true);
    }
    CHECK(late.pacing && blank_pace_hz(&late) == 56, "a first guess: %u", blank_pace_hz(&late));
    for (int n = 0; n < BLANK_PERIODS; n++) {
        blank_pace_interrupt(&late, due += 16667, true);
    }
    CHECK(blank_pace_hz(&late) == 60, "then right: %u", blank_pace_hz(&late));
    for (int n = 0; n < 200; n++) {
        due += n % 10 == 0 ? 2 * 16667 : 16667;                     // missed
        blank_pace_interrupt(&late, due + (n % 5 == 0) * 9000, true);  // late
        CHECK(blank_pace_hz(&late) == 60, "kept at %d: %u", n, blank_pace_hz(&late));
    }
    // Never at a display's rate.
    struct blank_pace slow = {0};
    for (int n = 1; n < 20; n++) {
        CHECK(blank_pace_interrupt(&slow, 1000000ul * n, true) == BLANK_IGNORED, "1 Hz");
    }
}

// Whether a flip answered `before` us ahead of the blank due at `due` is late.
static bool late_by(const struct blank_pace *p, uint64_t due, unsigned before) {
    return blank_pace_too_late(p, due - before);
}

static void test_too_late(void) {
    struct blank_pace p = {0};
    uint64_t due = 1000000;
    CHECK(blank_pace_too_late(&p, due), "nothing known: late, to be safe");
    for (int n = 0; n < 20; n++) {
        blank_pace_interrupt(&p, due += 16667, true);
    }
    uint64_t next = due + 16667;
    CHECK(!late_by(&p, next, 16600) && !late_by(&p, next, 8000), "early in the frame");
    CHECK(FLIP_MARGIN_US == (RPI_VERSION == 4 ? 2000 : 1000), "the board's margin");
    CHECK(!late_by(&p, next, FLIP_MARGIN_US + 100), "in time");
    CHECK(late_by(&p, next, FLIP_MARGIN_US - 100) && late_by(&p, next, 350) && late_by(&p, next, 0), "too near");
    CHECK(blank_pace_too_late(&p, next + 500), "overdue: its interrupt is late");
    // Interrupts handled late, as many as four in five, and some missed: the
    // blank is still expected when it is due, so no flip too near passes.
    uint32_t random = 1;
    for (int n = 0; n < 5000; n++) {
        random = random * 1103515245 + 12345;
        due += (random >> 16) % 50 == 0 ? 2 * 16667 : 16667;
        unsigned delay = (random >> 20) % 5 != 0 ? (random >> 8) % 3000 : 0;
        blank_pace_interrupt(&p, due + delay, true);
        next = due + 16667;
        CHECK(late_by(&p, next, FLIP_MARGIN_US - 300), "near, at %d (handled %u late)", n, delay);
        CHECK(!late_by(&p, next, FLIP_MARGIN_US + 300), "in time, at %d (handled %u late)", n, delay);
    }
    // A long stop, then blanks at another phase: right again at once.
    due += 1234567;
    blank_pace_interrupt(&p, due, true);
    CHECK(late_by(&p, due + 16667, FLIP_MARGIN_US - 300) &&
          !late_by(&p, due + 16667, FLIP_MARGIN_US + 300), "after a stop");
    // Other rates, a period that is no whole number of microseconds.
    static const unsigned rates[] = {24, 50, 60, 75, 144, 240};
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        struct blank_pace q = {0};
        for (uint64_t n = 1; n <= 2000; n++) {
            blank_pace_interrupt(&q, 1000000 + n * 1000000 / rates[i], true);
            uint64_t then = 1000000 + (n + 1) * 1000000 / rates[i];
            CHECK(n < 8 || (late_by(&q, then, FLIP_MARGIN_US - 100) &&
                            !late_by(&q, then, FLIP_MARGIN_US + 100)), "%u Hz at %lu",
                  rates[i], (unsigned long)n);
        }
    }
}

static void test_storm(void) {
    for (int blank = 0; blank < 2; blank++) {
        struct blank_pace p = {0};
        uint64_t now = 1000000;
        for (int n = 0; n < 4; n++) {
            blank_pace_interrupt(&p, now += 16667, true);
        }
        CHECK(p.pacing, "pacing");
        int n = 0;
        while (n < 1000 && blank_pace_interrupt(&p, now += 2, blank) != BLANK_STORM) {
            n++;
        }
        CHECK(n == 63 && !p.pacing, "stopped after %d", n);
    }
    // A few strays a blank are no storm.
    struct blank_pace p = {0};
    uint64_t now = 1000000;
    for (int n = 0; n < 200; n++) {
        now += 16000;
        for (int i = 0; i < 5; i++) {
            CHECK(blank_pace_interrupt(&p, now += 2, i == 0) != BLANK_STORM, "strays");
        }
    }
}

TEST_MAIN(test_find, test_interrupts, test_pace, test_too_late, test_storm)
