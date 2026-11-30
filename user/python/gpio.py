# SPDX-License-Identifier: GPL-3.0-or-later
#
# GPIO from Python (KoraCLI step 4e): the Pi's header pins over the GPIO
# registers, read and written with peek32 and poke32. kora.pin is this
# module's `Pins.pin` for the board KoraOS runs on; both BASICs' PIN go
# through it.
#
#   pin(n)              the pin's level, 0 or 1
#   pin(n, level)       drives it high (1) or low (0) once it is an output;
#                       set before OUT, the level is there from the start
#   pin(n, OUT)         makes it an output
#   pin(n, IN[, pull])  makes it an input, its pull resistor UP, DOWN or
#                       none (None, the default)
#
# Pins are the header's 0 to 27; 14 and 15 are the serial line's (the
# kernel's debug console), refused. POKE still reaches every register.
# A board without GPIO (QEMU virt) raises NoGPIO.
#
# The Pi 3 (BCM2837) and the Pi 4 (BCM2711) set pulls differently: the Pi
# 3 clocks a mode into the pins through GPPUD and GPPUDCLK0, the Pi 4 has
# two bits per pin in GPIO_PUP_PDN_CNTRL_REG0 and 1. src/gpio.c does the
# same in the kernel.

IN = "in"
OUT = "out"
UP = "up"
DOWN = "down"

PINS = 28  # the header's, 0 to 27
SYSTEM = {14: "the serial line's", 15: "the serial line's"}

GPIO = 0x200000  # from the peripheral base
GPFSEL0 = 0x00  # 3 bits a pin, 10 pins a register: 0 input, 1 output
GPSET0 = 0x1C
GPCLR0 = 0x28
GPLEV0 = 0x34
GPPUD = 0x94  # Pi 3: the mode to clock in, 0 none, 1 down, 2 up
GPPUDCLK0 = 0x98  # Pi 3: the pins it goes to
GPIO_PUP_PDN_CNTRL_REG0 = 0xE4  # Pi 4: 2 bits a pin, 0 none, 1 up, 2 down

PI4_PERIPHERALS = 0xFE000000  # the BCM2711's, in low peripheral mode


class NoGPIO(OSError):
    """The board has no GPIO (QEMU virt)."""


class Pins:
    """The GPIO of a board: `memory` has peek32 and poke32 (_kora), and
    `machine` is a kora.Machine (None, or no peripheral base: no GPIO)."""

    def __init__(self, memory, machine):
        self.memory = memory
        self.board = machine.board if machine is not None else "this system"
        peripherals = machine.peripherals if machine is not None else 0
        self.base = peripherals + GPIO if peripherals and memory is not None else 0
        self.pi4 = peripherals == PI4_PERIPHERALS

    def pin(self, n, *args):
        """pin(n), pin(n, level), pin(n, OUT), pin(n, IN[, pull]): see the
        module's comment."""
        if not self.base:
            raise NoGPIO("no GPIO on %s" % self.board)
        if type(n) is not int:
            raise TypeError("a pin is an int, not %s" % type(n).__name__)
        if not 0 <= n < PINS:
            raise ValueError("pin %d: the header's pins are 0 to %d" % (n, PINS - 1))
        if n in SYSTEM:
            raise ValueError("pin %d is %s" % (n, SYSTEM[n]))
        if not args:
            return (self.memory.peek32(self.base + GPLEV0) >> n) & 1
        what = args[0]
        if what == IN:
            if len(args) > 2:
                raise TypeError("pin(n, IN[, pull])")
            pull = args[1] if len(args) == 2 else None
            if pull not in (None, UP, DOWN):
                raise ValueError("a pull is UP, DOWN or None")
            self._pull(n, pull)
            self._function(n, 0)
        elif what == OUT:
            if len(args) > 1:
                raise TypeError("pin(n, OUT)")
            self._function(n, 1)
        elif type(what) is str:
            raise ValueError("a pin is IN or OUT")
        else:
            if len(args) > 1:
                raise TypeError("pin(n, level)")
            if what not in (0, 1):
                raise ValueError("a level is 0 or 1")
            self.memory.poke32(self.base + (GPSET0 if what else GPCLR0), 1 << n)
        return None

    def _function(self, n, f):
        """GPFSEL's 3 bits for pin `n`: the other pins' kept."""
        a = self.base + GPFSEL0 + 4 * (n // 10)
        shift = 3 * (n % 10)
        m = self.memory
        m.poke32(a, (m.peek32(a) & ~(7 << shift) & 0xFFFFFFFF) | (f << shift))

    def _pull(self, n, pull):
        m = self.memory
        if self.pi4:
            a = self.base + GPIO_PUP_PDN_CNTRL_REG0 + 4 * (n // 16)
            shift = 2 * (n % 16)
            code = {None: 0, UP: 1, DOWN: 2}[pull]
            m.poke32(a, (m.peek32(a) & ~(3 << shift) & 0xFFFFFFFF) | (code << shift))
            return
        # The mode, then the clock to the pin, then both cleared. The BCM2835
        # asks for 150 cycles between the steps: each call from Python is
        # longer.
        m.poke32(self.base + GPPUD, {None: 0, DOWN: 1, UP: 2}[pull])
        m.poke32(self.base + GPPUDCLK0, 1 << n)
        m.poke32(self.base + GPPUD, 0)
        m.poke32(self.base + GPPUDCLK0, 0)
