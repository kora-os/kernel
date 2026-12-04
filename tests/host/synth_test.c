// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the synthesizer (src/drivers/synth.c): notes checked and
// queued on voices, square waves and noise mixed frame by frame, lengths,
// rests, flushes, notes for ever, and voices added together.
#include "drivers/synth.h"
#include "test.h"

#define FRAMES 4800  // 100 ms

static int32_t mix[FRAMES * 2];
static struct synth s;

static struct ksound_note note(uint32_t voice, uint32_t hz, uint32_t volume, uint32_t ms) {
    return (struct ksound_note){
        .voice = voice, .wave = SOUND_SQUARE, .pitch = hz * 1000, .volume = volume, .ms = ms};
}

static void clear(void) {
    for (unsigned i = 0; i < FRAMES * 2; i++) {
        mix[i] = 0;
    }
}

static bool mixed(size_t count) {
    clear();
    return synth_mix(&s, mix, count);
}

// Frames from `from` to `to` (not included) all `value`, left and right.
static bool all(size_t from, size_t to, int32_t value) {
    for (size_t i = from; i < to; i++) {
        if (mix[2 * i] != value || mix[2 * i + 1] != value) {
            printf("frame %zu: %d %d, not %d\n", i, mix[2 * i], mix[2 * i + 1], value);
            return false;
        }
    }
    return true;
}

static void checking(void) {
    struct ksound_note n = note(0, 440, 15, 100);
    CHECK(synth_note_ok(&n), "a good note");
    n.voice = SOUND_VOICES;
    CHECK(!synth_note_ok(&n), "no such voice");
    n = note(3, 440, 16, 100);
    CHECK(!synth_note_ok(&n), "too loud");
    n = note(0, 24000, 15, 100);
    CHECK(synth_note_ok(&n), "pitch at the limit");
    n.pitch++;
    CHECK(!synth_note_ok(&n), "pitch over the limit");
    n = note(0, 440, 15, 100);
    n.wave = 2;
    CHECK(!synth_note_ok(&n), "no such wave");
    n = note(0, 440, 15, 100);
    n.flags = 2;
    CHECK(!synth_note_ok(&n), "no such flag");
    n = note(0, 440, 15, 100);
    n.reserved = 1;
    CHECK(!synth_note_ok(&n), "the reserved word not 0");
    n = note(0, 440, 15, 100);
    n.sync = 3;
    CHECK(synth_note_ok(&n), "in step with three others");
    n.sync = 4;
    CHECK(!synth_note_ok(&n), "in step with four others");
    n = note(0, 0, 0, SOUND_FOREVER);
    CHECK(synth_note_ok(&n), "a rest for ever");
}

static void volumes(void) {
    CHECK(synth_amplitude(15) == 8192, "full volume is a quarter of the scale");
    CHECK(synth_amplitude(0) == 0, "volume 0 is silence");
    for (uint32_t v = 1; v < SOUND_VOLUME_MAX; v++) {
        // 2 dB is a factor of 1.2589: each step within a unit of it.
        int32_t lo = synth_amplitude(v), hi = synth_amplitude(v + 1);
        int64_t want = (int64_t)lo * 12589 / 10000;
        CHECK(hi - want <= 2 && want - hi <= 2, "volume %u to %u: %d to %d", v, v + 1, lo, hi);
    }
}

static void square(void) {
    synth_init(&s);
    // 1000 Hz at 48000 frames a second: 24 frames up, 24 down.
    struct ksound_note n = note(1, 1000, 15, 10);
    CHECK(synth_queue(&s, &n), "queued");
    CHECK(synth_notes(&s, 1) == 1 && synth_notes(&s, 0) == 0, "on voice 1 only");
    CHECK(mixed(FRAMES), "starting it makes room");
    CHECK(all(0, 24, 8192) && all(24, 48, -8192) && all(48, 72, 8192), "a square wave");
    // 10 ms: 480 frames, then silence.
    CHECK(all(456, 480, -8192) && all(480, FRAMES, 0), "480 frames long");
    CHECK(synth_notes(&s, 1) == 0, "played out");
    CHECK(!mixed(100) && all(0, 100, 0), "silence after, no room made");
}

static void sequence(void) {
    synth_init(&s);
    struct ksound_note a = note(0, 1000, 15, 1), b = note(0, 1000, 0, 1), c = note(0, 1000, 12, 1);
    CHECK(synth_queue(&s, &a) && synth_queue(&s, &b) && synth_queue(&s, &c), "three notes");
    CHECK(synth_notes(&s, 0) == 3, "three waiting");
    mixed(20);
    CHECK(all(0, 20, 8192), "the first started");
    CHECK(synth_notes(&s, 0) == 3, "playing counts");
    mixed(28);  // to the end of the first (48 frames) ...
    CHECK(all(0, 4, 8192) && all(4, 28, -8192), "its second half");
    CHECK(synth_notes(&s, 0) == 2, "the first done");
    mixed(48);  // ... then a rest of 48 frames
    CHECK(all(0, 48, 0), "the rest is silent");
    mixed(48);  // the phase carried on: a whole number of cycles later
    CHECK(all(0, 24, 4106) && all(24, 48, -4106), "the third, at volume 12");
    CHECK(synth_notes(&s, 0) == 0, "all played");
}

static void full(void) {
    synth_init(&s);
    struct ksound_note n = note(2, 440, 10, 50);
    for (unsigned i = 0; i < SOUND_NOTES; i++) {
        CHECK(synth_queue(&s, &n), "note %u queued", i);
    }
    CHECK(!synth_queue(&s, &n), "the queue is full");
    CHECK(synth_notes(&s, 2) == SOUND_NOTES, "%u notes", SOUND_NOTES);
    CHECK(mixed(1), "a note started: room");
    CHECK(synth_queue(&s, &n), "one more fits");
    CHECK(!synth_queue(&s, &n), "full again");
    CHECK(synth_notes(&s, 2) == SOUND_NOTES + 1, "playing and %u waiting", SOUND_NOTES);
    // Notes queued long ago keep their order across the ring's end.
    for (unsigned i = 0; i < 3 * SOUND_NOTES + 2; i++) {
        mixed(2400);  // 50 ms: one note
        if (i < 2 * SOUND_NOTES) {
            synth_queue(&s, &n);
        }
    }
    CHECK(synth_notes(&s, 2) == 0, "all played");
}

static void flush(void) {
    synth_init(&s);
    struct ksound_note n = note(0, 1000, 15, SOUND_FOREVER);
    CHECK(synth_queue(&s, &n), "a note for ever");
    struct ksound_note later = note(0, 500, 15, 10);
    CHECK(synth_queue(&s, &later), "a note after it");
    for (int i = 0; i < 10; i++) {
        mixed(FRAMES);
    }
    CHECK(all(0, 24, 8192) && all(24, 48, -8192), "still playing after a second");
    CHECK(synth_notes(&s, 0) == 2, "the next one waits");
    struct ksound_note quiet = note(0, 0, 0, 0);
    quiet.flags = SOUND_FLUSH;
    CHECK(synth_queue(&s, &quiet), "a flush");
    CHECK(mixed(FRAMES) && all(0, FRAMES, 0), "silenced, the next one gone");
    CHECK(synth_notes(&s, 0) == 0, "nothing left");
    // A flush always fits, and plays at once.
    for (unsigned i = 0; i < SOUND_NOTES; i++) {
        synth_queue(&s, &later);
    }
    struct ksound_note now = note(0, 1000, 15, 1);
    now.flags = SOUND_FLUSH;
    CHECK(synth_queue(&s, &now), "a flush on a full queue");
    CHECK(synth_notes(&s, 0) == 1, "only it");
    mixed(60);
    CHECK(all(0, 24, 8192) && all(48, 60, 0), "it plays at once");
}

static void voices(void) {
    synth_init(&s);
    struct ksound_note a = note(0, 1000, 15, 10), b = note(3, 2000, 15, 10);
    synth_queue(&s, &a);
    synth_queue(&s, &b);
    mixed(48);
    // 2000 Hz: 12 frames up, 12 down; added to 1000 Hz.
    CHECK(all(0, 12, 16384) && all(12, 24, 0) && all(24, 36, 0) && all(36, 48, -16384),
          "two voices added");
    mixed(FRAMES);  // both played out: whole cycles, the phases back at 0
    for (unsigned v = 0; v < SOUND_VOICES; v++) {
        struct ksound_note n = note(v, 1000, 15, 10);
        synth_queue(&s, &n);
    }
    mixed(48);
    // Four in step at full volume: 32768, which sound.c clips to 32767.
    CHECK(all(0, 24, 32768) && all(24, 48, -32768), "four voices: %d", mix[0]);
}

static void noise(void) {
    synth_init(&s);
    struct ksound_note n = note(0, 4800, 15, 100);
    n.wave = SOUND_NOISE;
    synth_queue(&s, &n);
    mixed(FRAMES);
    // 4800 Hz: a new value every 10 frames, each +8192 or -8192.
    unsigned changes = 0, ups = 0;
    bool steady = true;
    for (size_t i = 0; i < FRAMES; i++) {
        if (mix[2 * i] != 8192 && mix[2 * i] != -8192) {
            steady = false;
        }
        if (mix[2 * i] != mix[2 * i + 1]) {
            steady = false;
        }
        ups += mix[2 * i] > 0;
        if (i > 0 && mix[2 * i] != mix[2 * i - 2]) {
            changes++;
            if (i % 10 != 0 && (i + 1) % 10 != 0) {
                steady = false;  // the register shifts on the phase's wrap
            }
        }
    }
    CHECK(steady, "values of the volume, held between shifts");
    CHECK(changes > 100 && changes < 480, "random changes: %u", changes);
    CHECK(ups > FRAMES / 3 && ups < 2 * FRAMES / 3, "about as much up as down: %u", ups);
    // The same noise again from a new synthesizer.
    int32_t first[64];
    for (int i = 0; i < 64; i++) {
        first[i] = mix[2 * i];
    }
    synth_init(&s);
    synth_queue(&s, &n);
    mixed(64);
    bool same = true;
    for (int i = 0; i < 64; i++) {
        same &= first[i] == mix[2 * i];
    }
    CHECK(same, "the same sequence each time");
}

static void zero_length(void) {
    synth_init(&s);
    struct ksound_note a = note(1, 1000, 15, 0), b = note(1, 1000, 12, 1);
    synth_queue(&s, &a);
    synth_queue(&s, &b);
    CHECK(mixed(48), "started");
    CHECK(all(0, 24, 4106), "a note of no length is skipped");
    CHECK(synth_notes(&s, 1) == 0, "both done");
}

static struct ksound_note synced(uint32_t voice, uint32_t hz, uint32_t ms, uint32_t sync) {
    struct ksound_note n = note(voice, hz, 15, ms);
    n.sync = sync;
    return n;
}

static void sync(void) {
    synth_init(&s);
    // A chord on voices 1 and 2 (sync 1): the first waits for the second.
    struct ksound_note a = synced(1, 1000, 10, 1);
    CHECK(synth_queue(&s, &a), "the chord's first note");
    CHECK(!mixed(480) && all(0, 480, 0), "it waits, silent");
    CHECK(synth_notes(&s, 1) == 1, "still waiting");
    struct ksound_note b = synced(2, 1000, 10, 1);
    synth_queue(&s, &b);
    CHECK(mixed(48) && all(0, 24, 16384) && all(24, 48, -16384), "both start together");
    CHECK(synth_notes(&s, 1) == 1 && synth_notes(&s, 2) == 1, "both playing");

    // Voice 0 plays 2 ms first; voice 3's note waits for it, then they
    // start in step on the next block (1 ms).
    synth_init(&s);
    struct ksound_note first = note(0, 1000, 12, 2), c = synced(0, 1000, 10, 1),
                       d = synced(3, 1000, 10, 1);
    synth_queue(&s, &first);
    synth_queue(&s, &c);
    synth_queue(&s, &d);
    mixed(144);
    CHECK(all(0, 24, 4106) && all(24, 48, -4106) && all(48, 72, 4106) && all(72, 96, -4106),
          "voice 0's first note, alone");
    CHECK(all(96, 120, 16384) && all(120, 144, -16384), "then both in step");

    // Sync 2 needs three voices: two are not enough.
    synth_init(&s);
    struct ksound_note e = synced(0, 1000, 10, 2), f = synced(1, 1000, 10, 2),
                       g = synced(2, 1000, 10, 2);
    synth_queue(&s, &e);
    synth_queue(&s, &f);
    CHECK(!mixed(96) && all(0, 96, 0), "two of three wait");
    synth_queue(&s, &g);
    mixed(24);
    CHECK(all(0, 24, 3 * 8192), "the three start");

    // A flush takes a waiting note away.
    synth_init(&s);
    synth_queue(&s, &a);
    struct ksound_note quiet = note(1, 0, 0, 0);
    quiet.flags = SOUND_FLUSH;
    synth_queue(&s, &quiet);
    mixed(48);
    CHECK(synth_notes(&s, 1) == 0, "the waiting note flushed");
}

TEST_MAIN(checking, volumes, square, sequence, full, flush, voices, noise, zero_length, sync)
