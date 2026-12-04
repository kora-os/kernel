// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// An output that follows another (drivers/sound.h): HDMI's sound, fed the
// frames mixed for the jack, whose interrupt leads the mix. Each output
// plays from a clock of its own, so the follower takes its frames a little
// faster or slower than they come, and its queue would slowly run dry or
// overflow. So each time frames come, its queue's level, averaged over the
// last writes (it rises and falls by a chunk as the two outputs take turns),
// is held near a target: a frame repeated or dropped here and there when it
// wanders too far, too few to hear.

#include "common.h"

#define FOLLOW_BAND 256    // frames either side of the target the level may wander
#define FOLLOW_SLIP_MAX 4  // frames repeated or dropped in one write, at most
#define FOLLOW_AVERAGE 16  // the level is averaged over about this many writes
#define FOLLOW_DRY 128     // fewer queued: it ran dry, refilled with silence

struct sound_follow {
    uint32_t target;  // the frames to keep queued, on average
    int32_t level;    // the queued frames, averaged, times FOLLOW_AVERAGE
    bool primed;      // the average has a start
};

// What to do with the next frames for the follower.
struct follow_plan {
    uint32_t pad;  // silent frames to write first: it ran dry, back to the target
    int32_t slip;  // frames to repeat (> 0) or drop (< 0) among them
    bool skip;     // far too many queued: these frames are dropped
};

void follow_init(struct sound_follow *f, uint32_t target);

// The plan for `count` frames to a follower with `queued` frames waiting.
struct follow_plan follow_plan(struct sound_follow *f, uint32_t queued, size_t count);

// `count` stereo frames from `in` to `out` with `slip` frames repeated
// (slip > 0) or dropped (slip < 0), spread evenly through them; returns the
// frames in `out`: count + slip, or count when there are too few frames to
// slip. `out` has room for count + FOLLOW_SLIP_MAX frames.
size_t follow_slip(const int16_t *in, size_t count, int32_t slip, int16_t *out);
