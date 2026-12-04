// SPDX-License-Identifier: GPL-3.0-or-later
//
// The synthesizer's voices and their note queues. See drivers/synth.h.

#include "drivers/synth.h"

// 8192 (a quarter of the full scale, so four voices never clip) down 2 dB a
// step, as the BBC Micro's sound chip; 0 is silence.
static const int32_t amplitudes[SOUND_VOLUME_MAX + 1] = {
    0, 326, 411, 517, 651, 819, 1031, 1298, 1635, 2058, 2591, 3261, 4106, 5169, 6507, 8192,
};

int32_t synth_amplitude(uint32_t volume) {
    return volume <= SOUND_VOLUME_MAX ? amplitudes[volume] : 0;
}

void synth_init(struct synth *s) {
    *s = (struct synth){0};
    for (unsigned i = 0; i < SOUND_VOICES; i++) {
        s->voices[i].noise = 1;
    }
}

bool synth_note_ok(const struct ksound_note *n) {
    return n->voice < SOUND_VOICES && (n->wave == SOUND_SQUARE || n->wave == SOUND_NOISE) &&
           n->pitch <= SOUND_PITCH_MAX && n->volume <= SOUND_VOLUME_MAX &&
           (n->flags & ~SOUND_FLUSH) == 0 && n->sync < SOUND_VOICES && n->reserved == 0;
}

bool synth_queue(struct synth *s, const struct ksound_note *n) {
    struct synth_voice *v = &s->voices[n->voice];
    if (n->flags & SOUND_FLUSH) {
        v->count = 0;
        v->playing = false;
    }
    if (v->count == SOUND_NOTES) {
        return false;
    }
    v->queue[(v->head + v->count) % SOUND_NOTES] = *n;
    v->count++;
    return true;
}

uint32_t synth_notes(const struct synth *s, uint32_t voice) {
    const struct synth_voice *v = &s->voices[voice];
    return v->count + (v->playing ? 1 : 0);
}

// The note at the front of a voice's queue, or NULL.
static const struct ksound_note *next_note(const struct synth_voice *v) {
    return v->count > 0 ? &v->queue[v->head] : NULL;
}

// The next note on a voice started: false when its queue is empty, or when
// that note waits to start with other voices (unless `synced`).
static bool start_note(struct synth_voice *v, bool synced) {
    const struct ksound_note *n = next_note(v);
    if (n == NULL || (n->sync != 0 && !synced)) {
        return false;
    }
    v->head = (v->head + 1) % SOUND_NOTES;
    v->count--;
    v->playing = true;
    v->forever = n->ms == SOUND_FOREVER;
    v->left = v->forever ? 0 : (uint32_t)((uint64_t)n->ms * SOUND_RATE / 1000);
    v->wave = n->wave;
    v->amplitude = synth_amplitude(n->volume);
    // pitch / 1000 cycles a second, SOUND_RATE frames: the phase (a whole
    // cycle is 2^32) moves pitch * 2^32 / (1000 * SOUND_RATE) a frame,
    // rounded up, so a half period of whole frames is exact. The phase
    // carries on from the last note, so the same pitch has no seam.
    const uint64_t per_frame = 1000ull * SOUND_RATE;
    v->step = (uint32_t)((((uint64_t)n->pitch << 32) + per_frame - 1) / per_frame);
    return true;
}

// `count` frames of a playing note added into the mix.
static void render(struct synth_voice *v, int32_t *mix, size_t count) {
    int32_t a = v->amplitude;
    if (a == 0 || v->step == 0) {
        v->phase += v->step * (uint32_t)count;
        return;
    }
    if (v->wave == SOUND_SQUARE) {
        for (size_t i = 0; i < count; i++) {
            int32_t x = v->phase < 0x80000000u ? a : -a;
            mix[2 * i] += x;
            mix[2 * i + 1] += x;
            v->phase += v->step;
        }
        return;
    }
    // Noise: a 15-bit shift register (the BBC Micro's white noise), shifted
    // each time the phase wraps, its low bit the value.
    for (size_t i = 0; i < count; i++) {
        uint32_t before = v->phase;
        v->phase += v->step;
        if (v->phase < before) {
            uint32_t bit = (v->noise ^ (v->noise >> 1)) & 1;
            v->noise = (v->noise >> 1) | (bit << 14);
        }
        int32_t x = (v->noise & 1) ? a : -a;
        mix[2 * i] += x;
        mix[2 * i + 1] += x;
    }
}

// The voices waiting to start together: each idle voice whose next note has
// a sync of S starts once S others wait with the same sync. Returns whether
// any started.
static bool start_synced(struct synth *s) {
    bool started = false;
    for (uint32_t sync = 1; sync < SOUND_VOICES; sync++) {
        unsigned waiting = 0;
        for (unsigned i = 0; i < SOUND_VOICES; i++) {
            const struct synth_voice *v = &s->voices[i];
            const struct ksound_note *n = next_note(v);
            waiting += !v->playing && n != NULL && n->sync == sync;
        }
        if (waiting < sync + 1) {
            continue;
        }
        for (unsigned i = 0; i < SOUND_VOICES; i++) {
            struct synth_voice *v = &s->voices[i];
            const struct ksound_note *n = next_note(v);
            if (!v->playing && n != NULL && n->sync == sync) {
                started |= start_note(v, true);
            }
        }
    }
    return started;
}

// `count` frames of a voice: its notes in turn, until one waits to start
// with others. Returns whether it started a note.
static bool mix_voice(struct synth_voice *v, int32_t *mix, size_t count) {
    bool started = false;
    size_t done = 0;
    while (done < count) {
        if (!v->playing) {
            if (!start_note(v, false)) {
                break;
            }
            started = true;
        }
        size_t n = count - done;
        if (!v->forever && v->left < n) {
            n = v->left;
        }
        render(v, mix + 2 * done, n);
        done += n;
        if (!v->forever) {
            v->left -= (uint32_t)n;
            if (v->left == 0) {
                v->playing = false;
            }
        }
    }
    return started;
}

bool synth_mix(struct synth *s, int32_t *mix, size_t count) {
    bool room = false;
    for (size_t done = 0; done < count; done += SYNTH_BLOCK) {
        size_t n = count - done < SYNTH_BLOCK ? count - done : SYNTH_BLOCK;
        room |= start_synced(s);
        for (unsigned i = 0; i < SOUND_VOICES; i++) {
            room |= mix_voice(&s->voices[i], mix + 2 * done, n);
        }
    }
    return room;
}
