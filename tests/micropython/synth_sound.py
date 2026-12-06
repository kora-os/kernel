# SPDX-License-Identifier: GPL-3.0-or-later
#
# Sound from Python (project_doc/koracli-plan.md, step 5h) on the unix port:
# the synth module over a stand-in for _kora's sound calls, the notes it
# queues (voice, wave, pitch in millihertz, volume, length in ms, flags),
# the arguments it refuses, and no sound device. The kernel's synthesizer
# is tested on the host (tests/host/synth_test.c), and these calls on
# KoraOS by soundprobe.py (no device under QEMU) and on a Pi.

import synth

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Kora:
    """_kora's sound calls: the device's answer, and the notes played."""

    def __init__(self, info):
        self.info = info
        self.played = []
        self.waiting = [0, 2, 0, 16]

    def sound_info(self):
        return self.info

    def sound_play(self, *note):
        self.played.append(note)

    def sound_voice(self, v):
        return self.waiting[v]


def device(info=(48000, 4, 16, 1)):
    k = Kora(info)
    synth._kora = k
    synth._device = False
    return k


def tried(f, *args, **kw):
    try:
        f(*args, **kw)
        return "ok"
    except Exception as e:
        return "%s: %s" % (type(e).__name__, e)


print("== notes")
k = device()
synth.sound(440)
synth.sound(261.63, 1)
synth.sound(880, 0.05, 8, 2)
synth.sound(3000, 2.5, volume=0, voice=3, wave="noise", flush=True)
synth.sound(55, None, voice=1)
synth.sound(0, 0)
synth.sound(24000, 0.002)
synth.rest(0.5)
synth.rest(None, 2)
synth.sound(262, 1, sync=2)
synth.sound(330, 1, voice=1, sync=2)
for n in k.played:
    print(n)

print("== quiet")
k = device()
synth.quiet(2)
synth.quiet()
for n in k.played:
    print(n)

print("== notes waiting")
print([synth.notes(v) for v in range(4)], synth.notes())
print(sorted(synth.info().items()))
device((48000, 4, 16, 3))  # the jack and HDMI (step 5j)
print(synth.info()["outputs"])

print("== refused")
k = device()
for args, kw in (((-1,), {}), ((24001,), {}), ((440, -0.1), {}), ((440, 4294967.3), {}),
                 ((440,), {"volume": 16}), ((440,), {"volume": -1}), ((440,), {"voice": 4}),
                 ((440,), {"voice": -1}), ((440,), {"wave": "sine"}), ((440,), {"sync": 4}),
                 (("440",), {}),
                 ((440, "1"), {})):
    print(args, kw, tried(synth.sound, *args, **kw))
print(tried(synth.quiet, 4), tried(synth.notes, 9), tried(synth.rest, -1))
check(k.played == [], "nothing played: %r" % k.played)

print("== no sound device")
k = device(None)
synth.sound(440)
synth.quiet()
print(synth.info(), synth.notes(1), k.played)
print(tried(synth.sound, 440, voice=7))

print("synth sound: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
