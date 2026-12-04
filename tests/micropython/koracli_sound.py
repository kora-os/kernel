# SPDX-License-Identifier: GPL-3.0-or-later
#
# Sound in both BASICs (project_doc/koracli-plan.md, step 5i) on the unix
# port: Classic BASIC's SOUND and BEEP and BBC BASIC's SOUND, SOUND ON and
# OFF and ADVAL, over a stand-in for the synth module (the notes asked for,
# in order, and the notes on each voice). The synth module itself is tested
# by synth_sound.py, the kernel's synthesizer by tests/host/synth_test.c.

import bbc
import classic
import synth

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Synth:
    """synth's sound(), rest(), quiet() and notes(), recorded. A voice's
    notes go down by one each time notes() is asked, as notes play out."""

    NOTES = synth.NOTES
    PITCH_MAX = synth.PITCH_MAX

    def __init__(self):
        self.calls = []
        self.waiting = [0, 0, 0, 0]
        self.asked = 0

    def sound(self, pitch, length=0.25, volume=15, voice=0, wave="square", flush=False,
              sync=0):
        synth.sound(pitch, length, volume, voice, wave, flush, sync)  # its checks
        self.calls.append("sound %s %s v%d %d %s%s%s" % (
            "%.2f" % pitch, "-" if length is None else "%.3f" % length, volume, voice, wave,
            " flush" if flush else "", " sync %d" % sync if sync else ""))

    def rest(self, length, voice=0):
        self.calls.append("rest %.3f %d" % (length, voice))

    def quiet(self, voice=None):
        self.calls.append("quiet %s" % ("all" if voice is None else voice))

    def notes(self, voice=0):
        self.asked += 1
        n = self.waiting[voice]
        if n > 0:
            self.waiting[voice] -= 1
        return n

    def show(self):
        for c in self.calls:
            print("  " + c)
        self.calls = []


class Host:
    def write(self, s):
        print(s, end="")


host = Host()
s = Synth()
synth._kora = None  # synth's own checks only, nothing played
synth._device = False

print("== Classic BASIC")
b = classic.Interpreter(host.write, None, None, 40)
b.synth = s


def direct(line):
    print("> " + line)
    b.execute(line)
    s.show()


direct("SOUND 440, 18.2")
direct("SOUND 261.63, 9.1: SOUND 32767, 4.55: SOUND 37, 1")
direct("BEEP")
direct("SOUND 30000, 18.2")  # above what the synthesizer plays: at its top
direct("SOUND 440, 0")       # stops the sound
direct("SOUND 36, 1")
direct("SOUND 32768, 1")
direct("SOUND 440, -1")
direct("SOUND 440, 65536")
direct('SOUND "A", 1')
direct("SOUND 440")
direct("SOUNDS = 3: PRINT SOUNDS")  # crunched: SOUND S = 3
direct("BEEPER = 1")
# The next SOUND waits until the one before is the last on voice 0.
s.waiting[0] = 4
s.asked = 0
direct("SOUND 880, 2")
check(s.asked == 4, "waited until one was left: %d asked" % s.asked)
b.execute("NEW")
for line in ("10 FOR I = 1 TO 3", "20 SOUND 200 * I, 3", "30 NEXT", "40 BEEP"):
    b.enter(line)
direct("RUN")

print("== BBC BASIC")
bb = bbc.Interpreter(host.write, None, None, 40)
bb.synth = s


def bbc_direct(line):
    print(">" + line)
    bb.execute(line)
    s.show()


bbc_direct("SOUND 1, -15, 53, 20")        # middle C for a second
bbc_direct("SOUND 2, -7, 89, 10")         # the A above, quieter
bbc_direct("SOUND 3, 0, 100, 5")          # a rest
bbc_direct("SOUND 1, -15, 0, 1: SOUND 1, -15, 255, 254")
bbc_direct("SOUND 1, 3, 101, 20")         # envelope 3: no envelopes, loud
bbc_direct("SOUND 1, -15, 53, 255")       # for ever
bbc_direct("SOUND &11, -15, 89, 2")       # a flush
bbc_direct("SOUND &201, -15, 53, 20: SOUND &202, -15, 69, 20: SOUND &203, -15, 81, 20")
bbc_direct("SOUND &1001, -15, 53, 20")    # a hold: silence for its time
for p in range(8):
    bbc_direct("SOUND 0, -15, %d, 10" % p)  # the noise's eight kinds
bbc_direct("SOUND 1, -15, 89, 1: SOUND 0, -15, 7, 1")  # rate from channel 1's pitch
bbc_direct("SOUND 5, -20, 300, 276")      # bytes: channel 1, loud, 44, 20
bbc_direct("SOUND OFF: SOUND 1, -15, 53, 20")
bbc_direct("SOUND ON: SOUND 1, -15, 53, 20")
s.waiting = [0, 1, 5, 17]
bbc_direct("PRINT ADVAL(-5), ADVAL(-6), ADVAL(-7), ADVAL(-8)")
bbc_direct("PRINT ADVAL(0), ADVAL(-1), ADVAL 1")
bbc_direct("SOUND 1, -15, 53")
bbc_direct('SOUND 1, -15, "A", 20')
bbc_direct("SOUND ON OFF")
bbc_direct("sound 1, -15, 53, 20")  # small letters: a name
bb.execute("NEW")
for line in ("10 FOR P% = 53 TO 89 STEP 12", "20 SOUND 1, -12, P%, 5", "30 NEXT",
             "40 REPEAT UNTIL ADVAL(-6) = 16", "50 PRINT \"played\""):
    bb.enter(line)
s.waiting = [0, 0, 0, 0]
bbc_direct("RUN")

print("koracli sound: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
