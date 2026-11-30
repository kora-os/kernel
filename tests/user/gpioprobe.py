# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for GPIO from Python (project_doc/koracli-plan.md,
# step 4e), run by the smoke test as `micropython sys:tests/gpioprobe.py`,
# and on a Pi as part of its test:
#
#   board      kora.machine's board; without GPIO (QEMU virt), NoGPIO and
#              the end
#   output     pin 17 an output in GPFSEL1, the pins beside it kept (14 and
#              15 the serial line's), driven high and low and read back
#   input      pin 17 an input again; pin 4's pull, read back on a Pi 4
#              (GPIO_PUP_PDN_CNTRL_REG0), clocked in on a Pi 3 (write-only)
#   refused    14, 15 and 28, nothing written
#
# Each case prints "gpioprobe: CASE ..."; at the end "gpioprobe: all passed".
# A failed check prints "gpioprobe: FAILED ..." and the script exits with 1.
# Pin 17 ends an input; pin 4 ends pulled up, its state at reset.
import sys

import gpio
import kora


def check(ok, what):
    if not ok:
        print("gpioprobe: FAILED", what)
        sys.exit(1)


def raises(exc, text, fn, *args):
    try:
        fn(*args)
    except exc as e:
        check(text in str(e), "%r%r: %r has no %r" % (fn, args, str(e), text))
        return str(e)
    check(False, "%r%r raised no %s" % (fn, args, exc.__name__))


m = kora.machine
print("gpioprobe: board %s" % m.board)
if not m.peripherals:
    print("gpioprobe: %s" % raises(kora.NoGPIO, "no GPIO", kora.pin, 17))
    print("gpioprobe: all passed")
    sys.exit(0)

base = m.peripherals + gpio.GPIO
fsel1 = base + gpio.GPFSEL0 + 4

before = kora.peek32(fsel1)
kora.pin(17, kora.OUT)
after = kora.peek32(fsel1)
check((after >> 21) & 7 == 1, "pin 17 is not an output: GPFSEL1 %08x" % after)
check(after & ~(7 << 21) == before & ~(7 << 21),
      "the pins beside 17 changed: GPFSEL1 %08x, was %08x" % (after, before))
kora.pin(17, 1)
check(kora.pin(17) == 1, "pin 17 driven high reads %d" % kora.pin(17))
kora.pin(17, 0)
check(kora.pin(17) == 0, "pin 17 driven low reads %d" % kora.pin(17))
kora.pin(17, 1)
check(kora.pin(17) == 1, "pin 17 driven high again reads %d" % kora.pin(17))
kora.pin(17, 0)
print("gpioprobe: output on pin 17, driven high and low, read back")

kora.pin(17, kora.IN)
check((kora.peek32(fsel1) >> 21) & 7 == 0, "pin 17 is not an input: %08x" % kora.peek32(fsel1))
pulls = base + gpio.GPIO_PUP_PDN_CNTRL_REG0
for pull, code in ((kora.DOWN, 2), (None, 0), (kora.UP, 1)):
    kora.pin(4, kora.IN, pull)
    check((kora.peek32(base + gpio.GPFSEL0) >> 12) & 7 == 0, "pin 4 is not an input")
    if m.peripherals == gpio.PI4_PERIPHERALS:
        got = (kora.peek32(pulls) >> 8) & 3
        check(got == code, "pin 4's pull %r reads %d" % (pull, got))
print("gpioprobe: input on pin 4, pulled down, none and up%s"
      % (", read back" if m.peripherals == gpio.PI4_PERIPHERALS else ""))

fsel = [kora.peek32(base + 4 * i) for i in range(3)]
raises(ValueError, "serial line", kora.pin, 14, kora.OUT)
raises(ValueError, "serial line", kora.pin, 15, 1)
raises(ValueError, "0 to 27", kora.pin, 28)
check([kora.peek32(base + 4 * i) for i in range(3)] == fsel, "a refused pin wrote")
print("gpioprobe: pins 14, 15 and 28 refused")
print("gpioprobe: all passed")
