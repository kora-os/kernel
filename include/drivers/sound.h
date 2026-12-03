// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The sound device: samples a program writes (sound_write, syscall 74) are
// queued and played by an output, the Pi's audio jack (Circle's PWM sound,
// src/circle/sound.cpp). Without one (QEMU, virt) both syscalls answer -1.
// The format is the same for every output: 16-bit signed stereo frames
// (left, then right) at SOUND_RATE.

#include "common.h"

#define SOUND_RATE 48000     // frames a second
#define SOUND_CHANNELS 2
#define SOUND_QUEUE_MS 100   // the queue a write fills, as playing time

// The outputs that play the queue (sound_info's `outputs`).
#define SOUND_OUTPUT_JACK 1u  // the 3.5 mm jack (Pi 3 and Pi 4)

// What sound_info (syscall 73) reports; mirrored in user/libk/koraos.h.
struct ksound_info {
    uint32_t rate;           // frames a second
    uint32_t channels;       // 2: left, right
    uint32_t queue_frames;   // the queue's size
    uint32_t queued_frames;  // frames waiting to be played
    uint32_t outputs;        // SOUND_OUTPUT_*
    uint32_t reserved[3];
};

// An output, registered once at boot. Its calls may come from any core.
struct sound_backend {
    uint32_t outputs;
    uint32_t queue_frames;
    // Queue up to `count` frames; returns how many it took (0: the queue is
    // full). Called with the sound lock held and interrupts off.
    size_t (*write)(const int16_t *frames, size_t count);
    // Frames waiting to be played.
    uint32_t (*queued)(void);
    // Still playing (false after a DMA error: a writer stops waiting).
    bool (*active)(void);
};

void sound_register(const struct sound_backend *backend);

// From the output's interrupt, when the queue has room again (at least half
// empty): wakes the writers.
void sound_room(void);

// 0 and the device's state, or -1 without a sound device.
int sound_info(struct ksound_info *out);

// Queue `count` frames, waiting while the queue is full. Returns the frames
// queued: all of them, or fewer when a break (Ctrl+C) or the task's end
// stopped the wait; -1 without a sound device.
long sound_write(const int16_t *frames, size_t count);
