// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound device's syscalls and its mix, over the registered output. See
// drivers/sound.h. What programs write waits in a queue of its own (100 ms);
// the notes they play wait on the synthesizer's voices (drivers/synth.h).
// The output's interrupt asks for the mix of both (sound_fill), a little
// ahead of what it plays, and the programs waiting for room are woken then.

#include "drivers/sound.h"

#include "arch/spinlock.h"
#include "drivers/synth.h"
#include "proc/task.h"

#define QUEUE_FRAMES (SOUND_RATE * SOUND_QUEUE_MS / 1000)
#define MIX_FRAMES 1024  // the most mixed at a time

static const struct sound_backend *backend;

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

void sound_register(const struct sound_backend *b) {
    synth_init(&synth);
    backend = b;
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

void sound_fill(void) {
    if (backend == NULL) {
        return;  // the output starting, before it registered
    }
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    bool made_room = false;
    uint32_t queued = backend->queued();
    while (queued < backend->ahead_frames) {
        size_t n = backend->ahead_frames - queued;
        if (n > MIX_FRAMES) {
            n = MIX_FRAMES;
        }
        made_room |= sound_mix(n);
        size_t took = backend->write(frames_out, n);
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
    if (backend == NULL) {
        return -1;
    }
    *out = (struct ksound_info){0};
    out->rate = SOUND_RATE;
    out->channels = SOUND_CHANNELS;
    out->queue_frames = QUEUE_FRAMES;
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    out->queued_frames = (uint32_t)queue_count;
    spin_unlock_irqrestore(&sound_lock, flags);
    out->outputs = backend->outputs;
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
    if (backend == NULL) {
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
        } else if (!backend->active()) {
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
    if (backend == NULL || !synth_note_ok(note)) {
        return -1;
    }
    int ret = 0;
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    while (!synth_queue(&synth, note)) {
        if (stopped()) {
            ret = 1;
            break;
        }
        if (!backend->active()) {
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
    if (backend == NULL || voice >= SOUND_VOICES) {
        return -1;
    }
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    int n = (int)synth_notes(&synth, voice);
    spin_unlock_irqrestore(&sound_lock, flags);
    return n;
}
