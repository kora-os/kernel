// SPDX-License-Identifier: GPL-3.0-or-later
//
// An output following the one that leads the mix: its queue held near a
// level by repeating or dropping a frame now and then. See
// drivers/sound_follow.h; tested by tests/host/sound_follow_test.c.

#include "drivers/sound_follow.h"

void follow_init(struct sound_follow *f, uint32_t target) {
    f->target = target;
    f->level = 0;
    f->primed = false;
}

struct follow_plan follow_plan(struct sound_follow *f, uint32_t queued, size_t count) {
    struct follow_plan plan = {0, 0, false};
    if (queued < FOLLOW_DRY) {
        // Starting, or it ran dry: silence up to the target, and a new start.
        plan.pad = f->target - queued;
        f->level = (int32_t)f->target * FOLLOW_AVERAGE;
        f->primed = true;
        return plan;
    }
    if (queued > 2 * f->target + (uint32_t)count) {
        // Far ahead (the leader stalled a while): drop these frames whole,
        // and average again from the level it comes down to.
        plan.skip = true;
        f->primed = false;
        return plan;
    }
    if (!f->primed) {
        f->level = (int32_t)queued * FOLLOW_AVERAGE;
        f->primed = true;
    } else {
        f->level += (int32_t)queued - f->level / FOLLOW_AVERAGE;
    }
    int32_t off = f->level / FOLLOW_AVERAGE - (int32_t)f->target;
    int32_t far = (off < 0 ? -off : off) - FOLLOW_BAND;
    if (far <= 0) {
        return plan;
    }
    int32_t n = far / 64 + 1;  // further out, more at once
    if (n > FOLLOW_SLIP_MAX) {
        n = FOLLOW_SLIP_MAX;
    }
    if ((size_t)n >= count) {
        return plan;  // too few frames to slip among
    }
    plan.slip = off > 0 ? -n : n;
    // The average moves with what is slipped, so it does not lag behind
    // and slip on past the band.
    f->level += plan.slip * FOLLOW_AVERAGE;
    return plan;
}

size_t follow_slip(const int16_t *in, size_t count, int32_t slip, int16_t *out) {
    uint32_t n = (uint32_t)(slip < 0 ? -slip : slip);
    if (n == 0 || n > FOLLOW_SLIP_MAX || n >= count) {
        n = 0;
    }
    size_t o = 0;
    uint32_t done = 0;
    for (size_t i = 0; i < count; i++) {
        // The slips fall at (k + 1) * count / (n + 1), for k from 0 to n - 1.
        bool here = done < n && i == (done + 1) * count / (n + 1);
        if (here) {
            done++;
            if (slip < 0) {
                continue;  // dropped
            }
            out[2 * o] = in[2 * i];  // repeated: once here, once below
            out[2 * o + 1] = in[2 * i + 1];
            o++;
        }
        out[2 * o] = in[2 * i];
        out[2 * o + 1] = in[2 * i + 1];
        o++;
    }
    return o;
}
