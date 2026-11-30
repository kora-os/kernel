# SPDX-License-Identifier: GPL-3.0-or-later
#
# Machine access from KoraCLI's BASIC (project_doc/koracli-plan.md, phase 4)
# on the unix port, over a stand-in for _kora (the runtime's `memory`):
# Classic BASIC's PEEK, POKE, WAIT, USR and SYS with an address (step 4c);
# addresses and values refused as ILLEGAL QUANTITY, faults as FAULT errors
# with the program kept, machine code's arguments and result, ESC in a WAIT.
# BBC BASIC's indirection operators, DIM P% n, CALL, USR and SYS (step 4d):
# sizes, byte order, CR-ended strings, doubles, addresses from 2^31, A% to
# H% in x0 to x7, faults caught by ON ERROR.
# On KoraOS the same words reach real memory: memprobe.py and the smoke test.

import bbc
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
        self.buffers = []  # (base, buffer): bytearrays given an address
        self.next_base = 0x10000

    def address(self, buf):
        """A buffer's address: placed after the last, or at `next_base`."""
        base = self.next_base
        self.buffers.append((base, buf))
        self.next_base = base + 0x10000
        return base

    def where(self, a):
        if RAM <= a < RAM + len(self.ram):
            return "ram"
        if a in (COUNTER, ODD):
            return "device"
        for base, buf in self.buffers:
            if base <= a < base + len(buf):
                return "ram"
        raise ValueError("0x%x is not RAM or a device" % a)

    def bytes_at(self, a):
        """(buffer, index) holding RAM's byte at `a`."""
        if RAM <= a < RAM + len(self.ram):
            return self.ram, a - RAM
        for base, buf in self.buffers:
            if base <= a < base + len(buf):
                return buf, a - base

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
        buf, i = self.bytes_at(a)
        return buf[i]

    def poke(self, a, v):
        if self.where(a) == "device":
            raise Fault("alignment fault writing 0x%x" % a)
        buf, i = self.bytes_at(a)
        buf[i] = v

    def peek_n(self, a, n):
        for i in range(n):
            self.where(a + i)
        if self.where(a) == "device":
            raise Fault("alignment fault reading 0x%x" % a)
        return int.from_bytes(bytes(self.bytes_at(a + i)[0][self.bytes_at(a + i)[1]]
                                    for i in range(n)), "little")

    def poke_n(self, a, v, n):
        for i in range(n):
            self.where(a + i)
        if self.where(a) == "device":
            raise Fault("alignment fault writing 0x%x" % a)
        for i in range(n):
            buf, j = self.bytes_at(a + i)
            buf[j] = (v >> (8 * i)) & 0xFF

    def peek32(self, a):
        return self.peek_n(a, 4)

    def peek64(self, a):
        return self.peek_n(a, 8)

    def poke32(self, a, v):
        self.poke_n(a, v, 4)

    def poke64(self, a, v):
        self.poke_n(a, v, 8)

    def call(self, a, *args):
        if self.where(a) != "ram":
            raise ValueError("0x%x is a device, not code" % a)
        if len(args) > 8:
            raise TypeError("at most 8 arguments")
        if a == ROUTINE:
            self.calls.append(args)
            return sum(args)
        word = self.peek_n(a, 4)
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

# --- BBC BASIC (step 4d) -------------------------------------------------------

print("== BBC BASIC: DIM P% n and the indirection operators")
memory.next_base = 0x10000
bb = bbc.Interpreter(host.write, None, None, 40)
bb.memory = memory


def bbc_direct(line):
    print(">" + line)
    bb.execute(line)


def bbc_program(*lines):
    bb.execute("NEW")
    for line in lines:
        bb.enter(line)


bbc_direct("DIM P% 15: PRINT ~P%")
bbc_direct("?P% = 65: P%?1 = 66: P%!2 = &0D434241")
bbc_direct("PRINT ?P%, P%?1, ~P%!2")
bbc_direct("PRINT ~!P%, ~P%!1")  # little-endian, unaligned in RAM
bbc_direct("PRINT $P%; LEN $P%")  # to the CR
bbc_direct('$P% = "HELLO": PRINT $P%, P%?5')  # CR after it
bbc_direct("?P% = 256 + 7: PRINT ?P%")  # the low byte
bbc_direct("P%!4 = -1: PRINT P%!4, P%?7")
bbc_direct("|(P%+8) = PI: PRINT |(P%+8)")
bbc_direct("X = P%: X?2 = 1: PRINT X?2: X!0 += 2: PRINT X!0")
bbc_direct("PRINT ?P%+1")  # ?P% binds first
bbc_direct("PRINT ?(P%+1)")
bbc_direct("LET ?P% = 9: PRINT ?P%")
bbc_direct("$P% = STRING$(256, \"x\")")
bbc_direct("$P% = CHR$(300)")
bbc_direct("$P% = 1")
bbc_direct("?P% = \"A\"")
bbc_direct("DIM Q$ 3")
bbc_direct("DIM Q% -1")
bbc_direct("DIM A%(2), Q% 3: PRINT ~Q%")
bbc_program("10 DIM C% 3", "20 PRINT ~C%")
bbc_direct("RUN")
bbc_direct("RUN")
check(len(bb.blocks) == 1, "RUN gives DIM's bytes back: %d kept" % len(bb.blocks))

print("== BBC BASIC: addresses")
bbc_direct("PRINT ?0")
bbc_direct("?&2001 = 1")  # a fault, its words the error
bbc_direct("PRINT ?(P%+16)")  # one past the 16 bytes
memory.buffers.append((0x80000000, bytearray(8)))  # from 2^31: negative as integers
bbc_direct("H% = &80000000: ?H% = 5: PRINT ?H%; \" \"; H%; \" \"; ~H%")
bbc_direct("PRINT ?-1")  # 2^32 - 1: not there

print("== BBC BASIC: machine code")
bbc_direct("DIM M% 7: !M% = &52800540: M%!4 = &D65F03C0: PRINT USR M%")  # mov w0, #42; ret
bbc_direct("CALL M%")
memory.calls = []
bbc_direct("A% = 1: B% = -1: C% = &7FFFFFFF: H% = 0: PRINT USR &1080")
bbc_direct("CALL &1080")
check(memory.calls == [(1, 2**32 - 1, 2**31 - 1, 0, 0, 0, 0, 0)] * 2,
      "A%% to H%% zero-extended: %r" % memory.calls)
bbc_direct("A% = -2: B% = 0: C% = 0: PRINT USR(&1080)")  # x0 back as 32 bits
bbc_direct("CALL &1080, 1")
bbc_direct("CALL &2000")
bbc_direct("PRINT USR(&1000 + 64)")
bbc_direct("PRINT REPORT$, ERR")

print("== BBC BASIC: a fault caught")
bbc_program("10 ON ERROR PRINT \"caught: \"; REPORT$; \" at line \"; ERL: END",
            "20 PRINT ?&2001",
            "30 PRINT \"not here\"")
bbc_direct("RUN")
bbc_program("10 X% = ?&2001")
bbc_direct("RUN")

print("== BBC BASIC: SYS")
ns_calls = []
bb.ns["note"] = lambda *args: ns_calls.append(args)
bbc_direct('SYS "note", 1, 2.5, "three"')
check(ns_calls == [(1, 2.5, "three")], "SYS calls Python: %r" % ns_calls)
bbc_direct('SYS &1080')
bbc_direct('SYS "nothing"')

print("koracli memory: %s" % ("all passed" if failures == 0 else "%d FAILED" % failures))
