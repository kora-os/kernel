// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The synthesizer: SOUND_VOICES voices, each playing the notes queued on it
// one after the other (square waves or noise, at a volume, for a length),
// added into a mix of stereo frames at SOUND_RATE. Pure logic, no locks:
// drivers/sound.c holds its lock around every call (host-tested in
// tests/host/synth_test.c).

#include "common.h"
#include "drivers/sound.h"

struct synth_voice {
    struct ksound_note queue[SOUND_NOTES];
    uint32_t head;      // the next note to play
    uint32_t count;     // notes waiting, not counting the one playing
    bool playing;       // a note is playing
    bool forever;       // ...until the voice is flushed
    uint32_t left;      // frames of it still to play
    uint32_t wave;
    int32_t amplitude;  // 0 for a rest
    uint32_t step;      // the phase's step a frame
    uint32_t phase;     // a fraction of a cycle, in 32 bits
    uint32_t noise;     // the noise's shift register
};

struct synth {
    struct synth_voice voices[SOUND_VOICES];
};

void synth_init(struct synth *s);

// Whether a note is one sound_play takes: its voice, wave, pitch, volume,
// flags and sync in range, the reserved word 0.
bool synth_note_ok(const struct ksound_note *note);

// Queue a (good) note on its voice: false when its queue is full. A
// SOUND_FLUSH note first empties the queue and stops the note playing, so
// it always goes in, and plays from the next frame mixed.
bool synth_queue(struct synth *s, const struct ksound_note *note);

// The notes on a voice: those waiting and the one playing.
uint32_t synth_notes(const struct synth *s, uint32_t voice);

// Add the next `count` frames of every voice into `mix` (left and right in
// turn, the same value in both). Returns whether a voice started a note
// from its queue, making room in it. Voices waiting to start together are
// looked at every SYNTH_BLOCK frames.
#define SYNTH_BLOCK 48  // 1 ms
bool synth_mix(struct synth *s, int32_t *mix, size_t count);

// The amplitude of a volume (0 to SOUND_VOLUME_MAX), 2 dB a step.
int32_t synth_amplitude(uint32_t volume);
