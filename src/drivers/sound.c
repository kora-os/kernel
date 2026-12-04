// SPDX-License-Identifier: GPL-3.0-or-later
//
// The sound device's syscalls over the registered output. See drivers/sound.h.

#include "drivers/sound.h"

#include "arch/spinlock.h"
#include "proc/task.h"

static const struct sound_backend *backend;

// Held while writing to the queue and while waking its writers, so a writer
// that found it full is asleep before the interrupt that empties it wakes it.
static struct spinlock sound_lock = SPINLOCK_INIT("sound");
static struct wait_queue room;

void sound_register(const struct sound_backend *b) {
    backend = b;
}

void sound_room(void) {
    uint64_t flags = spin_lock_irqsave(&sound_lock);
    wait_queue_wake_all(&room);
    spin_unlock_irqrestore(&sound_lock, flags);
}

int sound_info(struct ksound_info *out) {
    if (backend == NULL) {
        return -1;
    }
    *out = (struct ksound_info){0};
    out->rate = SOUND_RATE;
    out->channels = SOUND_CHANNELS;
    out->queue_frames = backend->queue_frames;
    out->queued_frames = backend->queued();
    out->outputs = backend->outputs;
    return 0;
}

// A break waiting for the thread: Ctrl+C. A program that allocated the bit
// (MicroPython) gets the frames queued so far and handles the break itself;
// any other one is ended (task_killed).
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
        size_t n = backend->write(frames + done * SOUND_CHANNELS, count - done);
        if (n > 0) {
            done += n;
        } else if (!backend->active()) {
            break;
        } else {
            // The output's interrupt wakes us once the queue is half empty.
            wait_queue_sleep(&room, &sound_lock);
        }
    }
    spin_unlock_irqrestore(&sound_lock, flags);
    return (long)done;
}
