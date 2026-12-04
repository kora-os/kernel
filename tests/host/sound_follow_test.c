// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for an output following the mix (src/drivers/sound_follow.c):
// frames repeated and dropped where they should be, the plan's cases, and
// the jack leading with HDMI following for ten minutes at clocks apart, its
// queue never running dry or overflowing.
#include "drivers/sound_follow.h"
#include "test.h"

#define LEAD_CHUNK 1024     // the jack's frames at each fill
#define FOLLOW_CHUNK 960    // what HDMI's DMA takes at a time (5 IEC958 blocks)
#define FOLLOW_QUEUE 9600   // HDMI's queue, 200 ms
#define TARGET 2048

static int16_t in[16 * 2], out[(16 + FOLLOW_SLIP_MAX) * 2];

static void frames(size_t count) {
    for (size_t i = 0; i < count; i++) {
        in[2 * i] = (int16_t)i;
        in[2 * i + 1] = (int16_t)(100 + i);
    }
}

// `out` holds these frames (by their number), left and right.
static bool holds(size_t n, const int *want, size_t want_n) {
    if (n != want_n) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (out[2 * i] != want[i] || out[2 * i + 1] != 100 + want[i]) {
            return false;
        }
    }
    return true;
}

static void slip(void) {
    frames(8);
    static const int same[] = {0, 1, 2, 3, 4, 5, 6, 7};
    CHECK(holds(follow_slip(in, 8, 0, out), same, 8), "no slip: a copy");
    static const int dropped[] = {0, 1, 2, 3, 5, 6, 7};
    CHECK(holds(follow_slip(in, 8, -1, out), dropped, 7), "one dropped, in the middle");
    static const int repeated[] = {0, 1, 2, 2, 3, 4, 5, 5, 6, 7};
    CHECK(holds(follow_slip(in, 8, 2, out), repeated, 10), "two repeated, spread");
    static const int dropped3[] = {0, 1, 3, 5, 7};
    CHECK(holds(follow_slip(in, 8, -3, out), dropped3, 5), "three dropped");
    frames(4);
    static const int few[] = {0, 1, 2, 3};
    CHECK(holds(follow_slip(in, 4, 4, out), few, 4), "too few frames to slip: a copy");
    frames(16);
    CHECK(follow_slip(in, 16, -FOLLOW_SLIP_MAX, out) == 16 - FOLLOW_SLIP_MAX, "the most dropped");
    CHECK(follow_slip(in, 16, FOLLOW_SLIP_MAX, out) == 16 + FOLLOW_SLIP_MAX, "the most repeated");
}

static void plan(void) {
    struct sound_follow f;
    follow_init(&f, TARGET);
    struct follow_plan p = follow_plan(&f, 0, LEAD_CHUNK);
    CHECK(p.pad == TARGET && p.slip == 0 && !p.skip, "empty at the start: silence to the target");
    p = follow_plan(&f, 100, LEAD_CHUNK);
    CHECK(p.pad == TARGET - 100, "ran dry: silence to the target again");
    p = follow_plan(&f, TARGET + 200, LEAD_CHUNK);
    CHECK(p.pad == 0 && p.slip == 0 && !p.skip, "inside the band: nothing");

    // Well over the band, for long: frames dropped, at most FOLLOW_SLIP_MAX.
    follow_init(&f, TARGET);
    follow_plan(&f, TARGET + 2000, LEAD_CHUNK);
    p = follow_plan(&f, TARGET + 2000, LEAD_CHUNK);
    CHECK(p.slip == -FOLLOW_SLIP_MAX, "far over: the most dropped (%d)", p.slip);
    follow_init(&f, TARGET);
    follow_plan(&f, TARGET - 1500, LEAD_CHUNK);
    p = follow_plan(&f, TARGET - 1500, LEAD_CHUNK);
    CHECK(p.slip == FOLLOW_SLIP_MAX, "far under: the most repeated (%d)", p.slip);
    follow_init(&f, TARGET);
    follow_plan(&f, TARGET + FOLLOW_BAND + 10, LEAD_CHUNK);
    p = follow_plan(&f, TARGET + FOLLOW_BAND + 10, LEAD_CHUNK);
    CHECK(p.slip == -1, "just over the band: one dropped (%d)", p.slip);

    // One level out of line hardly moves the average.
    follow_init(&f, TARGET);
    follow_plan(&f, TARGET, LEAD_CHUNK);
    p = follow_plan(&f, TARGET + 3000, LEAD_CHUNK);
    CHECK(p.slip == 0, "one high level: averaged away");

    // Far too many: these frames dropped whole, the average started again.
    follow_init(&f, TARGET);
    follow_plan(&f, TARGET, LEAD_CHUNK);
    p = follow_plan(&f, 2 * TARGET + LEAD_CHUNK + 1, LEAD_CHUNK);
    CHECK(p.skip && p.pad == 0, "far over: skipped");
    p = follow_plan(&f, TARGET + 100, LEAD_CHUNK);
    CHECK(!p.skip && p.slip == 0, "then averaged from where it is");
}

// The jack's fills and HDMI's chunks for ten minutes, HDMI's clock `ppm`
// parts per million faster than the jack's (slower when negative); time
// counts millionths of a frame at 48000 Hz.
static void run(int32_t lead_ppm, int32_t follow_ppm) {
    const uint64_t lead_period = 1024000000000000ull / (uint64_t)(1000000 + lead_ppm);
    const uint64_t follow_period = 960000000000000ull / (uint64_t)(1000000 + follow_ppm);
    const uint64_t end = 600ull * 48000 * 1000000;  // ten minutes
    const uint64_t warm = 48000ull * 1000000;       // the first second
    struct sound_follow f;
    follow_init(&f, TARGET);
    uint64_t next_lead = lead_period, next_follow = follow_period / 3;
    int64_t q = 0, most = 0, least = FOLLOW_QUEUE, slipped = 0;
    int dry = 0, pads = 0, skips = 0;
    while (next_lead < end || next_follow < end) {
        if (next_lead <= next_follow) {
            struct follow_plan p = follow_plan(&f, (uint32_t)q, LEAD_CHUNK);
            if (p.pad != 0) {
                q += p.pad;
                pads++;
            }
            if (p.skip) {
                skips++;
            } else {
                q += LEAD_CHUNK + p.slip;
                slipped += p.slip;
            }
            if (q > most) {
                most = q;
            }
            next_lead += lead_period;
        } else {
            if (q >= FOLLOW_CHUNK) {
                q -= FOLLOW_CHUNK;
            } else {
                if (next_follow > warm) {
                    dry++;
                }
                q = 0;
            }
            if (next_follow > warm && q < least) {
                least = q;
            }
            next_follow += follow_period;
        }
    }
    // HDMI took (follow - lead) ppm more frames: about that many repeated.
    int64_t want = ((int64_t)follow_ppm - lead_ppm) * 600 * 48 / 1000;
    CHECK(dry == 0 && pads == 1 && skips == 0, "%d/%d ppm: dry %d, refilled %d, skipped %d",
          lead_ppm, follow_ppm, dry, pads, skips);
    CHECK(most < FOLLOW_QUEUE, "%d/%d ppm: at most %d queued", lead_ppm, follow_ppm, (int)most);
    CHECK(least > 0, "%d/%d ppm: at least %d queued", lead_ppm, follow_ppm, (int)least);
    int64_t miss = slipped - want;
    CHECK(miss > -2 * TARGET && miss < 2 * TARGET, "%d/%d ppm: %d slipped, %d expected",
          lead_ppm, follow_ppm, (int)slipped, (int)want);
}

static void clocks(void) {
    run(0, 0);
    run(0, 100);
    run(0, -100);
    run(60, -40);   // the jack's divider a little fast, HDMI's a little slow
    run(0, 1000);
    run(0, -1000);
    run(0, 3000);   // 0.3 %: near the most it corrects (4 frames in 1024)
    run(0, -3000);
}

TEST_MAIN(slip, plan, clocks)
