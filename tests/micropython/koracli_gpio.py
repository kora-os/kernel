# SPDX-License-Identifier: GPL-3.0-or-later
#
# GPIO (project_doc/koracli-plan.md, step 4e) on the unix port: gpio.Pins
# over a stand-in for the GPIO registers of a Pi 3 and a Pi 4 (the
# registers written, in order, and a level register that follows GPSET and
# GPCLR, as QEMU's does), the pins refused, a board without GPIO; then
# both BASICs' PIN over the same stand-in.
# On KoraOS the same calls reach the registers: gpioprobe.py and the smoke
# test, and an LED on a Pi.

import bbc
import classic
import gpio
import kora

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


class Fault(Exception):
    pass


class Registers:
    """peek32 and poke32 over the GPIO block at `base`: what was written,
    and GPLEV0 set by GPSET0 and cleared by GPCLR0."""

    Fault = Fault

    def __init__(self, base):
        self.base = base
        self.regs = {}
        self.writes = []

    def peek32(self, a):
        off = a - self.base
        check(0 <= off < 0x100 and off % 4 == 0, "a read outside GPIO: %x" % a)
        return self.regs.get(off, 0)

    def poke32(self, a, v):
        off = a - self.base
        check(0 <= off < 0x100 and off % 4 == 0, "a write outside GPIO: %x" % a)
        check(0 <= v < 2**32, "a write of %x" % v)
        self.writes.append((off, v))
        if off == gpio.GPSET0:
            self.regs[gpio.GPLEV0] = self.regs.get(gpio.GPLEV0, 0) | v
        elif off == gpio.GPCLR0:
            self.regs[gpio.GPLEV0] = self.regs.get(gpio.GPLEV0, 0) & ~v
        else:
            self.regs[off] = v


def board(name, peripherals):
    return kora.Machine((name, 0, 1 << 30, peripherals, []))


def show(fn, *args):
    """fn(*args): what it gives, or its exception."""
    try:
        return fn(*args)
    except Exception as e:
        return "%s: %s" % (type(e).__name__, e)


def writes(r):
    w = ["%02x=%x" % x for x in r.writes]
    r.writes = []
    return " ".join(w)


print("== Python, a Pi 3")
pi3 = Registers(0x3F200000)
pi3.regs[0x04] = 0x24000  # GPFSEL1: 14 and 15 the UART's (alt0)
pins = gpio.Pins(pi3, board("Raspberry Pi 3 Model B", 0x3F000000))
pin = pins.pin
print(pin(17, gpio.OUT), hex(pi3.regs[0x04]), writes(pi3))  # 14 and 15 kept
print(pin(17, 1), pin(17), writes(pi3))
print(pin(17, 0), pin(17), writes(pi3))
print(pin(17, True), pin(17), pin(17, False), pin(17), writes(pi3))
pi3.regs[0x00] = 0o7777777777  # GPFSEL0: every pin alt3
print(pin(4, gpio.IN, gpio.UP), oct(pi3.regs[0x00]), writes(pi3))  # mode, clock, cleared
print(pin(4, gpio.IN, gpio.DOWN), writes(pi3))
print(pin(4, gpio.IN), writes(pi3))
print(pin(4, gpio.IN, None), writes(pi3))
print(pin(27, gpio.OUT), hex(pi3.regs[0x08]), pin(0, gpio.OUT), oct(pi3.regs[0x00]))
writes(pi3)

print("== refused")
for args in ((14,), (15, gpio.OUT), (28,), (-1, 1), (17, 2), (17, -1), (17, "sideways"),
             (4, gpio.IN, "left"), (4, gpio.OUT, gpio.UP), (17, 1, 1), (4, gpio.IN, gpio.UP, 1),
             (17.0,), ("17",)):
    print(args, show(pin, *args))
check(pi3.writes == [], "a refused call wrote %r" % pi3.writes)

print("== Python, a Pi 4")
pi4 = Registers(0xFE200000)
pins4 = gpio.Pins(pi4, board("Raspberry Pi 4 Model B", 0xFE000000))
pi4.regs[0xE4] = 0x55555555  # every pin pulled up
print(pins4.pin(4, gpio.IN, gpio.DOWN), hex(pi4.regs[0xE4]), writes(pi4))
print(pins4.pin(4, gpio.IN), hex(pi4.regs[0xE4]), writes(pi4))
print(pins4.pin(20, gpio.IN, gpio.UP), hex(pi4.regs[0xE8]), writes(pi4))
print(pins4.pin(27, gpio.IN, gpio.DOWN), hex(pi4.regs[0xE8]), writes(pi4))
print(pins4.pin(21, gpio.OUT), pins4.pin(21, 1), pins4.pin(21), writes(pi4))

print("== no GPIO")
virt = gpio.Pins(None, board("QEMU virt", 0))
print(show(virt.pin, 17), show(virt.pin, 99))
print(show(kora.pin, 17))  # the host: no _kora
print(isinstance(gpio.NoGPIO("x"), OSError), kora.OUT, kora.IN, kora.UP, kora.DOWN)

# --- Classic BASIC -----------------------------------------------------------------


class Host:
    def write(self, s):
        print(s, end="")


host = Host()
b = classic.Interpreter(host.write, None, None, 40)
b.pins = pins


def direct(line):
    print("> " + line)
    b.execute(line)


print("== Classic BASIC")
direct("PIN 17 OUT: PIN 17 = 1: PRINT PIN(17)")
direct("PIN 17 = 0: PRINT PIN(17)")
direct("PIN 17 = 5 > 3: PRINT PIN(17)")  # true is -1: any but 0 drives it high
direct("PIN 17 = .5: PRINT PIN(17)")
print(writes(pi3))
direct("PIN 4 IN UP")
direct("pin 4 in down")  # words in any case
direct("PIN4INUP")  # crunched, as a C64 takes it
direct("PIN 4 IN")
print(writes(pi3))
direct("N = 17: PIN N + 1 - 1 OUT: PIN N = N > 0: PRINT PIN(N)")
direct("PIN 17.9 = 0: PRINT PIN(17)")  # toward zero
writes(pi3)
direct("PIN 14 OUT")
direct("PIN 28 = 1")
direct("PRINT PIN(-1)")
direct("PIN 4 IN SIDEWAYS")
direct("PIN 17 SIDEWAYS")
direct("PIN 17")
direct('PIN "A" OUT')
direct('PIN 17 = "A"')
direct("PIN 1E10 OUT")
direct("PINK = 3: PRINT PINK")  # a name may start with PIN
check(pi3.writes == [], "Classic: a refused PIN wrote %r" % pi3.writes)
b.execute("NEW")
for line in ("10 PIN 17 OUT", "20 FOR I = 0 TO 3", "30 PIN 17 = I AND 1",
             "40 PRINT PIN(17);", "50 NEXT", "60 PRINT"):
    b.enter(line)
direct("RUN")
writes(pi3)
b.pins = virt
direct("PIN 17 OUT")
direct("RUN")
b.pins = pins

# --- BBC BASIC ---------------------------------------------------------------------

bb = bbc.Interpreter(host.write, None, None, 40)
bb.pins = pins


def bbc_direct(line):
    print(">" + line)
    bb.execute(line)


print("== BBC BASIC")
bbc_direct("PIN 17 OUT: PIN 17 = TRUE: PRINT PIN(17)")
bbc_direct("PIN 17 = FALSE: PRINT PIN 17")  # PIN n, as SIN n
bbc_direct("PIN 4 IN UP: PIN 4 IN DOWN: PIN 4 IN")
print(writes(pi3))
bbc_direct("PIN 15 OUT")
bbc_direct("PRINT PIN(28)")
bbc_direct("PIN 17 = &80000000: PRINT PIN(17)")
bbc_direct("pin 17 out")  # small letters: a name, not PIN
bbc_direct("PIN 17 out")
bbc_direct("PIN 17 = \"A\"")
bbc_direct("PIN% = 3: PRINT PIN%")
bb.execute("NEW")
for line in ("10 ON ERROR PRINT REPORT$; \" \"; ERR: END", "20 PIN 17 OUT",
             "30 PRINT \"not here\""):
    bb.enter(line)
bb.pins = virt
bbc_direct("RUN")
bb.pins = pins
bbc_direct("RUN")

print("koracli gpio: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
