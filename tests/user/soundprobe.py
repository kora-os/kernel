# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for sound from Python (project_doc/koracli-plan.md,
# steps 5h and 5i), run by the smoke test as
# `micropython sys:tests/soundprobe.py`, and on a Pi as part of its test
# (headphones on the jack):
#
#   device     the sound device: the audio jack on a Pi; under QEMU none,
#              sound() then silent and _kora's calls refused, and the end
#   refused    notes out of range, by synth and by the kernel
#   scale      C major up on voice 1, an eighth of a second a note, with a
#              noise beat on voice 0, waited for
#   chord      three voices waiting for each other (sync), then together
#   queue      a voice's 16 notes waiting, the one playing besides
#   quiet      every voice silenced and emptied
#
# Each case prints "soundprobe: CASE ..."; at the end "soundprobe: all
# passed". A failed check prints "soundprobe: FAILED ..." and the script
# exits with 1.
import sys
import time

import _kora
import synth


def check(ok, what):
    if not ok:
        print("soundprobe: FAILED", what)
        sys.exit(1)


def raises(exc, fn, *args, **kw):
    try:
        fn(*args, **kw)
    except exc:
        return True
    return False


def wait_empty(voices, seconds):
    end = time.ticks_add(time.ticks_ms(), int(seconds * 1000))
    while any(synth.notes(v) for v in voices):
        if time.ticks_diff(end, time.ticks_ms()) < 0:
            return False
        time.sleep_ms(10)
    return True


info = synth.info()
if info is None:
    check(_kora.sound_info() is None, "no device, but _kora has one")
    check(raises(OSError, _kora.sound_play, 0, 0, 440000, 15, 100, 0), "a note played on nothing")
    check(raises(OSError, _kora.sound_voice, 0), "a voice asked of nothing")
    synth.sound(440)
    synth.quiet()
    check(synth.notes(1) == 0, "notes on no device")
    print("soundprobe: device none, sound() silent")
else:
    check(info["voices"] == 4 and info["notes"] == 16, "voices and notes: %r" % info)
    check(info["rate"] == 48000, "rate %r" % info["rate"])
    print("soundprobe: device %s, %d Hz, %d voices" % (", ".join(info["outputs"]),
                                                       info["rate"], info["voices"]))

check(raises(ValueError, synth.sound, 30000), "pitch 30000")
check(raises(ValueError, synth.sound, 440, volume=16), "volume 16")
check(raises(ValueError, synth.sound, 440, voice=4), "voice 4")
check(raises(ValueError, synth.sound, 440, wave="sine"), "a sine")
if info is not None:
    for note in ((4, 0, 440000, 15, 100, 0), (0, 2, 440000, 15, 100, 0),
                 (0, 0, 24000001, 15, 100, 0), (0, 0, 440000, 16, 100, 0),
                 (0, 0, 440000, 15, 100, 2), (0, 0, 440000, 15, 100, 0, 4)):
        check(raises(OSError, _kora.sound_play, *note), "the kernel took %r" % (note,))
    check(raises(OSError, _kora.sound_voice, 4), "voice 4's notes")
print("soundprobe: refused out of range")

if info is not None:
    for hz in (261.63, 293.66, 329.63, 349.23, 392.0, 440.0, 493.88, 523.25):
        synth.sound(hz, 0.125, 10, voice=1)
        synth.sound(2000, 0.02, 6, voice=0, wave="noise")
        synth.rest(0.105, voice=0)
    check(synth.notes(1) >= 7, "the scale waiting: %d" % synth.notes(1))
    check(wait_empty((0, 1), 3), "the scale did not play out")
    print("soundprobe: scale played on voice 1, a beat on voice 0")

    synth.sound(262, 0.5, 8, voice=1, sync=2)  # a chord: the first two wait
    synth.sound(330, 0.5, 8, voice=2, sync=2)
    check(synth.notes(1) == 1 and synth.notes(2) == 1, "the chord's notes waiting")
    synth.sound(392, 0.5, 8, voice=3, sync=2)
    check(wait_empty((1, 2, 3), 2), "the chord did not play out")
    print("soundprobe: chord on voices 1 to 3, in step")

    synth.sound(110, None, 4, voice=2)  # for ever: the rest wait behind it
    for _ in range(16):
        synth.sound(220, 0.1, 4, voice=2)
    check(synth.notes(2) == 17, "16 waiting and one playing: %d" % synth.notes(2))
    print("soundprobe: queue of 16 notes and the one playing")

    synth.quiet()
    check(wait_empty(range(4), 1), "not quieted: %r" % [synth.notes(v) for v in range(4)])
    print("soundprobe: quiet, every voice empty")

print("soundprobe: all passed")
