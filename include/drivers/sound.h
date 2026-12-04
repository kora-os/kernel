// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The sound device: what plays is one mix (sound_mix), of the samples
// programs write (sound_write, syscall 74) and of the synthesizer's voices
// (drivers/synth.h), which play the notes programs queue (sound_play,
// syscall 75). It plays on every output there is: the Pi's audio jack
// (Circle's PWM sound, src/circle/sound.cpp) and HDMI when the display
// takes sound (Circle's HDMI sound). The first output registered leads: its
// interrupt asks for the mix, and the others follow, fed the same frames
// (drivers/sound_follow.h). Without an output (QEMU, virt) the syscalls
// answer -1. The format is the same for every output: 16-bit signed stereo
// frames (left, then right) at SOUND_RATE.

#include "common.h"

#define SOUND_RATE 48000     // frames a second
#define SOUND_CHANNELS 2
#define SOUND_QUEUE_MS 100   // the queue a write fills, as playing time

// The synthesizer: voices that each play a queue of notes, one after the
// other, mixed together with what programs write.
#define SOUND_VOICES 4
#define SOUND_NOTES 16       // a voice's queue, besides the note playing
#define SOUND_VOLUME_MAX 15  // 2 dB a step; 15 is a quarter of the full scale
#define SOUND_PITCH_MAX 24000000u  // millihertz: half the rate
#define SOUND_FOREVER 0xFFFFFFFFu  // a note's length: until the voice is flushed

// A note's wave.
#define SOUND_SQUARE 0u
#define SOUND_NOISE 1u  // white noise, a new value `pitch` times a second

// A note's flags.
#define SOUND_FLUSH 1u  // the voice's queue emptied and its note stopped first

// The outputs that play the queue (sound_info's `outputs`).
#define SOUND_OUTPUT_JACK 1u  // the 3.5 mm jack (Pi 3 and Pi 4)
#define SOUND_OUTPUT_HDMI 2u  // the display, over HDMI (HDMI0 on a Pi 4)
#define SOUND_OUTPUTS_MAX 2   // outputs registered at most

// What sound_info (syscall 73) reports; mirrored in user/libk/koraos.h.
struct ksound_info {
    uint32_t rate;           // frames a second
    uint32_t channels;       // 2: left, right
    uint32_t queue_frames;   // the queue's size
    uint32_t queued_frames;  // frames waiting to be played
    uint32_t outputs;        // SOUND_OUTPUT_*
    uint32_t voices;         // SOUND_VOICES
    uint32_t notes;          // SOUND_NOTES
    uint32_t reserved;
};

// A note, as sound_play (syscall 75) takes it; mirrored in user/libk/koraos.h.
struct ksound_note {
    uint32_t voice;        // 0 to SOUND_VOICES - 1
    uint32_t wave;         // SOUND_SQUARE or SOUND_NOISE
    uint32_t pitch;        // millihertz, 0 to SOUND_PITCH_MAX
    uint32_t volume;       // 0 (a rest: silence for its length) to 15
    uint32_t ms;           // its length, or SOUND_FOREVER
    uint32_t flags;        // SOUND_FLUSH
    // 0, or the number of other voices (1 to 3) it starts with: it waits,
    // silent, at the front of its voice until that many others wait with
    // a note of the same `sync`, then they all start together (BBC BASIC's
    // SOUND &S00).
    uint32_t sync;
    uint32_t reserved;     // 0
};

// An output, registered once at boot. Its calls may come from any core.
struct sound_backend {
    uint32_t outputs;
    // The frames it keeps queued ahead of what it plays: sound_fill tops its
    // queue up to that many when it leads; following, its queue is held
    // near that many on average.
    uint32_t ahead_frames;
    // Queue up to `count` frames; returns how many it took. Called with the
    // sound lock held and interrupts off.
    size_t (*write)(const int16_t *frames, size_t count);
    // Frames it has queued, not yet played.
    uint32_t (*queued)(void);
    // Still playing (false after a DMA error: waiting stops).
    bool (*active)(void);
};

// The first one registered leads; the others follow. At most
// SOUND_OUTPUTS_MAX.
void sound_register(const struct sound_backend *backend);

// From an output's interrupt, when its queue runs low. For the output that
// leads (the first registered that is still active), the mix of the next
// frames, up to its ahead_frames, written to it and to the outputs that
// follow; for the others nothing. Wakes the programs waiting for room in
// the written samples' queue or in a voice's.
void sound_fill(const struct sound_backend *from);

// 0 and the device's state, or -1 without a sound device.
int sound_info(struct ksound_info *out);

// Queue `count` frames, waiting while the queue is full. Returns the frames
// queued: all of them, or fewer when a break (Ctrl+C) or the task's end
// stopped the wait; -1 without a sound device.
long sound_write(const int16_t *frames, size_t count);

// Queue a note on its voice, waiting while the voice's queue is full (a
// SOUND_FLUSH note never waits). Returns 0 once it is queued, 1 when a break
// stopped the wait (the note not queued), -1 for a bad note or without a
// sound device.
int sound_play(const struct ksound_note *note);

// The notes on a voice, the one playing among them; -1 for no such voice or
// without a sound device.
int sound_voice(uint32_t voice);
