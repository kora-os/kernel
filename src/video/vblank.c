// SPDX-License-Identifier: GPL-3.0-or-later
//
// The pixel valves' vertical blank. See video/vblank.h. The registers and
// addresses are those of Linux's vc4 driver (vc4_regs.h, bcm2711.dtsi and
// bcm2835-common.dtsi).

#include "video/vblank.h"

#include "memory_access.h"

#if !defined(KORAOS_VIRT) && !defined(QEMU_TESTING)
#include "peripherals/base.h"
#include "peripherals/irq.h"

#define PV_CONTROL   0x00
#define PV_V_CONTROL 0x04
#define PV_INTEN     0x24
#define PV_INTSTAT   0x28  // write a bit to clear it

#define PV_CONTROL_EN       (1u << 0)
#define PV_V_CONTROL_VIDEN  (1u << 0)
#define PV_INT_VSYNC_START  (1u << 4)
#define PV_INT_VFP_START    (1u << 7)  // the last line shown has gone out

struct pixel_valve {
    const char *name;
    uintptr_t base;
    unsigned irq;
};

// HDMI first: the display when several run.
static const struct pixel_valve valves[] = {
#if RPI_VERSION == 4
    {"pixel valve 2 (HDMI 0)", PBASE + 0x20A000, IRQ_VC(37)},
    {"pixel valve 4 (HDMI 1)", PBASE + 0x216000, IRQ_VC(46)},
    {"pixel valve 1 (DSI 1)", PBASE + 0x207000, IRQ_VC(46)},
    {"pixel valve 0 (DSI 0, DPI)", PBASE + 0x206000, IRQ_VC(45)},
    {"pixel valve 3 (composite)", PBASE + 0xC12000, IRQ_VC(42)},
#else
    {"pixel valve 2 (HDMI, composite)", PBASE + 0x807000, IRQ_VC(42)},
    {"pixel valve 1 (DSI 1)", PBASE + 0x207000, IRQ_VC(46)},
    {"pixel valve 0 (DSI 0, DPI)", PBASE + 0x206000, IRQ_VC(45)},
#endif
};

static const struct pixel_valve *valve;
static uint32_t ours;

bool vblank_start(void) {
    valve = NULL;
    for (unsigned i = 0; i < sizeof(valves) / sizeof(valves[0]) && valve == NULL; i++) {
        if ((read32(valves[i].base + PV_CONTROL) & PV_CONTROL_EN) != 0 &&
            (read32(valves[i].base + PV_V_CONTROL) & PV_V_CONTROL_VIDEN) != 0) {
            valve = &valves[i];
        }
    }
    if (valve == NULL) {
        return false;
    }
    // The firmware may have interrupts of its own here: they stay, and ours
    // is a bit it does not use, so neither clears the other's.
    uint32_t enabled = read32(valve->base + PV_INTEN);
    if ((enabled & PV_INT_VFP_START) == 0) {
        ours = PV_INT_VFP_START;
    } else if ((enabled & PV_INT_VSYNC_START) == 0) {
        ours = PV_INT_VSYNC_START;
    } else {
        valve = NULL;
        return false;
    }
    write32(valve->base + PV_INTSTAT, ours);  // nothing left from before
    write32(valve->base + PV_INTEN, enabled | ours);
    return true;
}

unsigned vblank_irq(void) {
    return valve != NULL ? valve->irq : 0;
}

bool vblank_waits(void) {
    return valve != NULL && (read32(valve->base + PV_INTSTAT) & ours) != 0;
}

bool vblank_ack(void) {
    if (!vblank_waits()) {
        return false;
    }
    write32(valve->base + PV_INTSTAT, ours);
    return true;
}

void vblank_stop(void) {
    if (valve != NULL) {
        write32(valve->base + PV_INTEN, read32(valve->base + PV_INTEN) & ~ours);
    }
}

bool vblank_info(struct vblank_info *out) {
    if (valve == NULL) {
        return false;
    }
    *out = (struct vblank_info){
        .name = valve->name,
        .control = read32(valve->base + PV_CONTROL),
        .v_control = read32(valve->base + PV_V_CONTROL),
        .int_enable = read32(valve->base + PV_INTEN),
        .int_status = read32(valve->base + PV_INTSTAT),
        .ours = ours,
    };
    return true;
}
#else
bool vblank_start(void) {
    return false;
}

unsigned vblank_irq(void) {
    return 0;
}

bool vblank_ack(void) {
    return false;
}

bool vblank_waits(void) {
    return false;
}

void vblank_stop(void) {
}

bool vblank_info(struct vblank_info *out) {
    (void)out;
    return false;
}
#endif

#define BLANKS_TO_TRUST 3   // in a row at a display's rate
#define MIN_PERIOD_US 4000  // 250 Hz
#define MAX_PERIOD_US 50000 // 20 Hz
#define CLOSE_US 1000       // no display blanks this often
#define STEADY_PERIODS 5    // to know the period well
#define STORM 64            // interrupts in a row that close

// The median of the latest periods, 0 without any; `*steady`: the middle half
// of them agree, so that it is the display's to a few microseconds.
static uint32_t median_period(const struct blank_pace *pace, bool *steady) {
    unsigned count = pace->period_count < BLANK_PERIODS ? pace->period_count : BLANK_PERIODS;
    *steady = false;
    if (count == 0) {
        return 0;
    }
    uint32_t sorted[BLANK_PERIODS];
    for (unsigned i = 0; i < count; i++) {
        unsigned at = i;
        for (; at > 0 && sorted[at - 1] > pace->periods[i]; at--) {
            sorted[at] = sorted[at - 1];
        }
        sorted[at] = pace->periods[i];
    }
    uint32_t median = sorted[count / 2];
    *steady = count >= STEADY_PERIODS &&
              sorted[count * 3 / 4] - sorted[count / 4] <= median / 1024;
    return median;
}

// When the blank handled at `now` began: an interrupt is handled late at
// times (a core with interrupts masked), never early, so a blank is due a
// period after the one before, not after its handling. A little later each
// time, as the period is only known to a few microseconds.
static uint64_t began(const struct blank_pace *pace, uint64_t now) {
    uint64_t period = pace->period_us, since = now - pace->on_time_us;
    if (period == 0 || pace->on_time_us == 0 || since > MAX_PERIOD_US * 4) {
        return now;
    }
    uint64_t periods = (since + period / 2) / period;  // more than one: missed
    uint64_t due = pace->on_time_us + (periods > 0 ? periods : 1) * period + period / 4096;
    return due < now ? due : now;
}

enum blank_verdict blank_pace_interrupt(struct blank_pace *pace, uint64_t now_us, bool blank) {
    bool close = now_us - pace->last_entry_us < CLOSE_US;
    pace->last_entry_us = now_us;
    pace->close = close ? pace->close + 1 : 0;
    if (pace->close >= STORM) {
        pace->pacing = false;
        return BLANK_STORM;
    }
    if (!blank) {
        return BLANK_IGNORED;
    }
    uint64_t period = now_us - pace->last_us;
    pace->last_us = now_us;
    pace->blanks++;
    bool display_rate = period >= MIN_PERIOD_US && period <= MAX_PERIOD_US;
    if (display_rate) {
        pace->periods[pace->period_count++ % BLANK_PERIODS] = (uint32_t)period;
    }
    pace->good = display_rate ? pace->good + 1 : 0;
    if (period >= CLOSE_US) {
        bool steady;
        uint32_t median = median_period(pace, &steady);
        if (steady) {
            pace->period_us = median;
        }
        pace->on_time_us = began(pace, now_us);
    }
    if (pace->pacing) {
        return period >= CLOSE_US ? BLANK_FRAME : BLANK_IGNORED;
    }
    if (pace->good < BLANKS_TO_TRUST) {
        return BLANK_IGNORED;
    }
    pace->pacing = true;
    return BLANK_TRUSTED;
}

uint32_t blank_pace_hz(const struct blank_pace *pace) {
    bool steady;
    uint32_t median = median_period(pace, &steady);
    return median == 0 ? 0 : (1000000u + median / 2) / median;
}

bool blank_pace_too_late(const struct blank_pace *pace, uint64_t now_us) {
    return pace->period_us == 0 ||
           now_us + FLIP_MARGIN_US > pace->on_time_us + pace->period_us;
}
