// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound device's syscalls and its mix, over the registered outputs. See
// drivers/sound.h. What programs write waits in a queue of its own (100 ms);
// the notes they play wait on the synthesizer's voices (drivers/synth.h).
// The leading output's interrupt asks for the mix of both (sound_fill), a
// little ahead of what it plays, the outputs that follow get the same
// frames (drivers/sound_follow.h), and the programs waiting for room are
// woken then.

#include "drivers/sound.h"

#include "arch/spinlock.h"
#include "drivers/sound_follow.h"
#include "drivers/synth.h"
#include "proc/task.h"

#define QUEUE_FRAMES (SOUND_RATE * SOUND_QUEUE_MS / 1000)
#define MIX_FRAMES 1024  // the most mixed at a time

// The outputs, the first leading; each one's follower state (unused for
// the one leading).
static const struct sound_backend *outputs[SOUND_OUTPUTS_MAX];
static struct sound_follow follow[SOUND_OUTPUTS_MAX];
static size_t output_count;

// Held around the queue, the synthesizer and the mix, and while waking the
// waiting programs, so one that found no room is asleep before the
// interrupt that makes room wakes it.
static struct spinlock sound_lock = SPINLOCK_INIT("sound");
static struct wait_queue room;

// The frames written, not yet mixed.
static int16_t queue[QUEUE_FRAMES * SOUND_CHANNELS];
static size_t queue_head, queue_count;

static struct synth synth;

// The mix in the making, and as the output takes it.
static int32_t mix[MIX_FRAMES * SOUND_CHANNELS];
static int16_t frames_out[MIX_FRAMES * SOUND_CHANNELS];
// The mix as a follower takes it (frames repeated or dropped), and silence.
static int16_t frames_follow[(MIX_FRAMES + FOLLOW_SLIP_MAX) * SOUND_CHANNELS];
static const int16_t silence[256 * SOUND_CHANNELS];

void sound_register(const struct sound_backend *b) {
    // The leader's interrupt may be filling already: the lock keeps it out
    // while the list grows.
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    if (output_count == 0) {
        synth_init(&synth);
    }
    if (output_count < SOUND_OUTPUTS_MAX) {
        follow_init(&follow[output_count], b->ahead_frames);
        outputs[output_count++] = b;
    }
    spin_unlock_irqrestore(&sound_lock, flags);
}

// The output that leads: the first registered that is still active (an
// output whose DMA failed hands the lead on). With the lock held.
static const struct sound_backend *leader(void) {
    for (size_t i = 0; i < output_count; i++) {
        if (outputs[i]->active()) {
            return outputs[i];
        }
    }
    return NULL;
}

static bool any_active(void) {
    return leader() != NULL;
}

// The `count` frames in frames_out to output `i`, which follows: its queue
// refilled with silence if it ran dry, frames repeated or dropped to keep
// it near its level. With the lock held.
static void feed(size_t i, size_t count) {
    const struct sound_backend *b = outputs[i];
    struct follow_plan plan = follow_plan(&follow[i], b->queued(), count);
    for (uint32_t pad = plan.pad; pad > 0;) {
        size_t n = pad < 256 ? pad : 256;
        if (b->write(silence, n) < n) {
            break;
        }
        pad -= (uint32_t)n;
    }
    if (!plan.skip) {
        size_t n = follow_slip(frames_out, count, plan.slip, frames_follow);
        b->write(frames_follow, n);
    }
}

static int16_t clip(int32_t x) {
    return (int16_t)(x > 32767 ? 32767 : x < -32768 ? -32768 : x);
}

// The next `count` frames of the mix into frames_out; whether that made room
// for a waiting program. With the lock held.
static bool sound_mix(size_t count) {
    for (size_t i = 0; i < count * SOUND_CHANNELS; i++) {
        mix[i] = 0;
    }
    bool made_room = synth_mix(&synth, mix, count);
    size_t n = queue_count < count ? queue_count : count;
    for (size_t i = 0; i < n; i++) {
        const int16_t *f = &queue[((queue_head + i) % QUEUE_FRAMES) * SOUND_CHANNELS];
        mix[2 * i] += f[0];
        mix[2 * i + 1] += f[1];
    }
    if (n > 0) {
        queue_head = (queue_head + n) % QUEUE_FRAMES;
        queue_count -= n;
        made_room = true;
    }
    for (size_t i = 0; i < count * SOUND_CHANNELS; i++) {
        frames_out[i] = clip(mix[i]);
    }
    return made_room;
}

void sound_fill(const struct sound_backend *from) {
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    const struct sound_backend *lead = leader();
    if (lead != from) {
        // A follower's interrupt (it is fed by the leader's), or an output
        // starting before it registered.
        spin_unlock_irqrestore(&sound_lock, flags);
        return;
    }
    bool made_room = false;
    uint32_t queued = lead->queued();
    while (queued < lead->ahead_frames) {
        size_t n = lead->ahead_frames - queued;
        if (n > MIX_FRAMES) {
            n = MIX_FRAMES;
        }
        made_room |= sound_mix(n);
        size_t took = lead->write(frames_out, n);
        for (size_t i = 0; i < output_count; i++) {
            if (outputs[i] != lead && outputs[i]->active()) {
                feed(i, n);
            }
        }
        if (took < n) {
            break;  // the output is full after all; the rest of this mix is lost
        }
        queued += (uint32_t)n;
    }
    if (made_room) {
        wait_queue_wake_all(&room);
    }
    spin_unlock_irqrestore(&sound_lock, flags);
}

int sound_info(struct ksound_info *out) {
    if (output_count == 0) {
        return -1;
    }
    *out = (struct ksound_info){0};
    out->rate = SOUND_RATE;
    out->channels = SOUND_CHANNELS;
    out->queue_frames = QUEUE_FRAMES;
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    out->queued_frames = (uint32_t)queue_count;
    spin_unlock_irqrestore(&sound_lock, flags);
    for (size_t i = 0; i < output_count; i++) {
        out->outputs |= outputs[i]->outputs;
    }
    out->voices = SOUND_VOICES;
    out->notes = SOUND_NOTES;
    return 0;
}

// A break waiting for the thread: Ctrl+C. A program that allocated the bit
// (MicroPython) is told and handles the break itself; any other one is ended
// (task_killed).
static bool stopped(void) {
    return task_killed() || (task_sig_set(0, 0) & (1u << SIG_BREAK_BIT)) != 0;
}

long sound_write(const int16_t *frames, size_t count) {
    if (output_count == 0) {
        return -1;
    }
    size_t done = 0;
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    while (done < count && !stopped()) {
        size_t n = QUEUE_FRAMES - queue_count;
        if (n > count - done) {
            n = count - done;
        }
        if (n > 0) {
            for (size_t i = 0; i < n; i++) {
                size_t at = (queue_head + queue_count + i) % QUEUE_FRAMES;
                queue[at * SOUND_CHANNELS] = frames[(done + i) * SOUND_CHANNELS];
                queue[at * SOUND_CHANNELS + 1] = frames[(done + i) * SOUND_CHANNELS + 1];
            }
            queue_count += n;
            done += n;
        } else if (!any_active()) {
            break;
        } else {
            // The mix wakes us once it has taken frames from the queue.
            wait_queue_sleep(&room, &sound_lock);
        }
    }
    spin_unlock_irqrestore(&sound_lock, flags);
    return (long)done;
}

int sound_play(const struct ksound_note *note) {
    if (output_count == 0 || !synth_note_ok(note)) {
        return -1;
    }
    int ret = 0;
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    while (!synth_queue(&synth, note)) {
        if (stopped()) {
            ret = 1;
            break;
        }
        if (!any_active()) {
            ret = -1;
            break;
        }
        // The mix wakes us once a voice has started a note from its queue.
        wait_queue_sleep(&room, &sound_lock);
    }
    spin_unlock_irqrestore(&sound_lock, flags);
    return ret;
}

int sound_voice(uint32_t voice) {
    if (output_count == 0 || voice >= SOUND_VOICES) {
        return -1;
    }
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    int n = (int)synth_notes(&synth, voice);
    spin_unlock_irqrestore(&sound_lock, flags);
    return n;
}
