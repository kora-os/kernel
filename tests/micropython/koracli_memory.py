# SPDX-License-Identifier: GPL-3.0-or-later
#
# Machine access from KoraCLI's BASIC (project_doc/koracli-plan.md, phase 4)
# on the unix port, over a stand-in for _kora (the runtime's `memory`):
# Classic BASIC's PEEK, POKE, WAIT, USR and SYS with an address; addresses
# and values refused as ILLEGAL QUANTITY, faults as FAULT errors with the
# program kept, machine code's arguments and result, ESC in a WAIT.
# On KoraOS the same words reach real memory: memprobe.py and the smoke test.

import classic

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL", what)


RAM = 0x1000  # 256 bytes of RAM
COUNTER = 0x2000  # a device register counting its reads
ODD = 0x2001  # a device register an unaligned access to faults
ROUTINE = 0x1080  # a "routine": a Python function, for its arguments


class Fault(Exception):
    pass


class Memory:
    """_kora's peek, poke, call and Fault over a small map. Machine code in
    RAM is understood when its first word is `mov w0, #n`: it gives n."""

    Fault = Fault

    def __init__(self):
        self.ram = bytearray(256)
        self.reads = 0
        self.calls = []
        self.interrupt_at = None  # peeks of RAM before ESC, in a WAIT

    def where(self, a):
        if RAM <= a < RAM + len(self.ram):
            return "ram"
        if a in (COUNTER, ODD):
            return "device"
        raise ValueError("0x%x is not RAM or a device" % a)

    def peek(self, a):
        if self.where(a) == "device":
            if a == ODD:
                raise Fault("alignment fault reading 0x%x" % a)
            self.reads += 1
            return self.reads & 0xFF
        if self.interrupt_at is not None:
            self.interrupt_at -= 1
            if self.interrupt_at < 0:
                self.interrupt_at = None
                raise KeyboardInterrupt
        return self.ram[a - RAM]

    def poke(self, a, v):
        if self.where(a) == "device":
            raise Fault("alignment fault writing 0x%x" % a)
        self.ram[a - RAM] = v

    def call(self, a, *args):
        if self.where(a) != "ram":
            raise ValueError("0x%x is a device, not code" % a)
        if len(args) > 8:
            raise TypeError("at most 8 arguments")
        if a == ROUTINE:
            self.calls.append(args)
            return sum(args)
        i = a - RAM
        word = int.from_bytes(self.ram[i:i + 4], "little")
        if word & 0xFFE0001F == 0x52800000:  # mov w0, #n
            return (word >> 5) & 0xFFFF
        raise Fault("undefined instruction, pc 0x%x" % a)


class Host:
    def __init__(self):
        self.text = []

    def write(self, s):
        self.text.append(s)
        print(s, end="")


host = Host()
memory = Memory()
b = classic.Interpreter(host.write, None, None, 40)
b.memory = memory


def direct(line):
    print("> " + line)
    b.execute(line)


def program(*lines):
    b.execute("NEW")
    for line in lines:
        b.enter(line)


print("== PEEK and POKE")
direct("POKE 4096, 200: PRINT PEEK(4096)")
direct("POKE &H1001, 255.9: PRINT PEEK(&H1001)")  # toward zero, as on a C64
direct("A = 4098: POKEA,7:PRINTPEEK(A)")  # keywords without spaces
direct("POKER = 3: PRINT POKER")  # a name may start with a keyword
direct("POKE 4096, 256")
direct("POKE 4096, -1")
direct("PRINT PEEK(4096)")  # the refused pokes wrote nothing
direct("PRINT PEEK(0)")  # outside the map
direct("PRINT PEEK(-1)")
direct('POKE 4096, "A"')

print("== a fault, the program kept")
program('10 PRINT "A";: X = PEEK(&H2001)', '20 PRINT "NOT HERE"')
direct("RUN")
direct("POKE &H2001, 1")
direct("LIST")
direct("CONT")  # an error: the program cannot go on

print("== machine code poked in from DATA")
program("10 A = 4096 + 16",
        "20 FOR I = 0 TO 7: READ B: POKE A + I, B: NEXT",
        "30 PRINT USR(A)",
        "40 SYS A",
        '50 PRINT "DONE"',
        "60 DATA 64,5,128,82,192,3,95,214")  # mov w0, #42; ret
direct("RUN")
direct("SYS 4096 + 32")  # nothing there: an undefined instruction

print("== arguments, in x0 to x7")
memory.calls = []
direct("PRINT USR(&H1080, 1, -2, 3.7)")
direct("SYS &H1080, 1, 2, 3, 4, 5, 6, 7, 8")
direct("SYS &H1080, 2^63, -2^63, 2^64 - 2^12")
check(memory.calls == [(1, -2, 3), (1, 2, 3, 4, 5, 6, 7, 8),
                       (2**63, -2**63, 2**64 - 2**12)], "arguments %r" % memory.calls)
direct("SYS &H1080, 1, 2, 3, 4, 5, 6, 7, 8, 9")
direct("PRINT USR(&H1080, 1, 2, 3, 4, 5, 6, 7, 8, 9)")
direct('SYS &H1080, "X"')
direct("SYS &H1080, 2^64")
direct("SYS &H2000")  # a device is not code
direct('SYS "nothing"')  # SYS "name" is still Python's

print("== WAIT")
memory.reads = 0
direct("WAIT &H2000, 4: PRINT PEEK(&H2000)")  # until bit 2: the 4th read
direct("WAIT &H2000, 1, 1: PRINT PEEK(&H2000)")  # until bit 0 is clear
direct("WAIT &H2000, 256")
memory.interrupt_at = 3
program("10 WAIT 4096 + 64, 1", '20 PRINT "AFTER"')
direct("RUN")
direct("POKE 4096 + 64, 1: CONT")

print("== no memory access")
b.memory = None
direct("PRINT PEEK(4096)")
b.memory = memory

print("koracli memory: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
