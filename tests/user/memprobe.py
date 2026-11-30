# SPDX-License-Identifier: GPL-3.0-or-later
#
# EL0 regression fixture for memory access and machine code from Python
# (project_doc/koracli-plan.md, step 4b), run by the smoke test as
# `micropython sys:tests/memprobe.py`:
#
#   machine    kora.machine: the board and the map, a buffer's address in RAM
#   memory     peek and poke in each size, on a bytearray, little-endian;
#              values that do not fit refused
#   refused    addresses outside RAM and the devices, writes to code and
#              running a device refused before they are tried
#   faults     an alignment fault on a device, reading and writing, raised
#              as kora.Fault, the script going on (an older QEMU lets the
#              read through, and says so)
#   code       machine code run: from a buffer, with arguments (up to eight,
#              buffers as addresses), poked in and rewritten, and faulting
#              (an unmapped load, UDF, BRK, a jump to nothing)
#
# Each case prints "memprobe: CASE ..."; at the end "memprobe: all passed".
# A failed check prints "memprobe: FAILED ..." and the script exits with 1.
import sys

import kora

RET = 0xD65F03C0
UNMAPPED = 0x200000000  # past the 4 GB the MMU maps


def check(ok, what):
    if not ok:
        print("memprobe: FAILED", what)
        sys.exit(1)


def raises(exc, text, fn, *args):
    """fn(*args) raises `exc`, its message holding `text`: the message."""
    try:
        fn(*args)
    except exc as e:
        check(text in str(e), "%r%r: %r has no %r" % (fn, args, str(e), text))
        return str(e)
    check(False, "%r%r raised no %s" % (fn, args, exc.__name__))


def code(*words):
    """A buffer holding these instructions."""
    return bytearray(b"".join(w.to_bytes(4, "little") for w in words))


def first(kind):
    for r in kora.machine.regions:
        if r[2] == kind:
            return r
    check(False, "no %s region in %r" % (kind, kora.machine))


def machine():
    m = kora.machine
    check(m.board and m.ram > 0 and m.regions, "kora.machine %r" % (m,))
    buf = bytearray(16)
    check(m.region(kora.address(buf))[2] == "ram", "a bytearray is in RAM")
    check(m.region(UNMAPPED) is None, "nothing past 4 GB")
    check(repr(m).startswith(m.board), "the map printed: %r" % repr(m))
    print("memprobe: machine", m.board)


def memory():
    buf = bytearray(16)
    a = kora.address(buf)
    kora.poke(a, 0x5A)
    kora.poke(a + 1, -1)
    kora.poke16(a + 2, 0x1234)
    kora.poke32(a + 4, 0xDEADBEEF)
    kora.poke64(a + 8, 2**64 - 2)
    check(buf[:4] == b"\x5a\xff\x34\x12", "bytes poked %r" % buf)
    check(buf[4:8] == b"\xef\xbe\xad\xde", "poke32 little-endian %r" % buf)
    check(buf[8:] == b"\xfe" + b"\xff" * 7, "poke64 %r" % buf)
    check(kora.peek(a) == 0x5A and kora.peek(a + 1) == 0xFF, "peek")
    check(kora.peek16(a + 2) == 0x1234, "peek16")
    check(kora.peek32(a + 4) == 0xDEADBEEF, "peek32")
    check(kora.peek64(a + 8) == 2**64 - 2, "peek64 %x" % kora.peek64(a + 8))
    kora.poke64(a + 8, -2)
    check(kora.peek64(a + 8) == 2**64 - 2, "poke64 of a negative number")
    raises(ValueError, "8 bits", kora.poke, a, 256)
    raises(ValueError, "8 bits", kora.poke, a, -129)
    raises(ValueError, "16 bits", kora.poke16, a, 0x10000)
    raises(ValueError, "32 bits", kora.poke32, a, 2**32)
    raises(OverflowError, "", kora.poke64, a, 2**64)
    check(buf[0] == 0x5A, "a refused poke wrote nothing")
    print("memprobe: memory peeked and poked in 8, 16, 32 and 64 bits")


def refused():
    raises(ValueError, "not RAM or a device", kora.peek, UNMAPPED)
    raises(ValueError, "not RAM or a device", kora.poke32, UNMAPPED, 0)
    raises(ValueError, "negative", kora.peek, -1)
    base = first("code")[0]
    word = kora.peek32(base + 64)  # code reads
    raises(ValueError, "is code", kora.poke32, base + 64, word)
    raises(ValueError, "is a device", kora.call, first("device")[0])
    raises(ValueError, "not RAM or a device", kora.call, UNMAPPED)
    print("memprobe: refused outside RAM and the devices, code read-only")


def faults():
    # An unaligned access to device memory faults before it reaches the bus,
    # on a Pi and on a recent QEMU. An older QEMU (8.2, as CI has) lets it
    # through: then the write is not tried, since nothing would stop it.
    d = first("device")[0] + 1
    try:
        kora.peek32(d)
    except kora.Fault as e:
        check(str(e) == "alignment fault reading 0x%x" % d, "the fault's message %r" % str(e))
        raises(kora.Fault, "alignment fault writing 0x%x" % d, kora.poke32, d, 0)
        print("memprobe: faults raised as kora.Fault")
        return
    print("memprobe: faults not raised for unaligned device reads here (an older QEMU)")


def machine_code():
    check(kora.call(code(0x52800540, RET)) == 42, "mov w0, #42")
    check(kora.call(code(0x8B010000, RET), 40, 2) == 42, "add x0, x0, x1")
    adds = [0x8B000000 | (n << 16) for n in range(1, 8)]
    check(kora.call(code(*adds, RET), 1, 2, 3, 4, 5, 6, 7, 8) == 36, "eight arguments")
    check(kora.call(code(0x92800000, RET)) == -1, "x0 back signed")
    out = bytearray(8)
    kora.call(code(0xF9000001, RET), out, 0x1122334455667788)  # str x1, [x0]
    check(out == b"\x88\x77\x66\x55\x44\x33\x22\x11", "a buffer as an argument %r" % out)
    raises(TypeError, "8 arguments", kora.call, code(RET), *range(9))

    # Poked in, run by address, then rewritten and run again.
    buf = bytearray(8)
    a = kora.address(buf)
    kora.poke32(a, 0x52800540)
    kora.poke32(a + 4, RET)
    check(kora.call(a) == 42, "code poked in")
    kora.poke32(a, 0x528000E0)  # mov w0, #7
    check(kora.call(a) == 7, "code rewritten")

    load = code(0xF9400000, RET)  # ldr x0, [x0]
    raises(kora.Fault, "data abort reading 0x%x, pc 0x%x" % (UNMAPPED, kora.address(load)),
           kora.call, load, UNMAPPED)
    udf = code(0)
    raises(kora.Fault, "undefined instruction, pc 0x%x" % kora.address(udf), kora.call, udf)
    raises(kora.Fault, "breakpoint", kora.call, code(0xD4200020))  # brk #1
    raises(kora.Fault, "instruction abort at 0x%x" % UNMAPPED, kora.call, code(0xD61F0000),
           UNMAPPED)  # br x0
    check(kora.call(code(0x52800540, RET)) == 42, "machine code after its faults")
    print("memprobe: machine code run, with arguments, rewritten and faulting")


machine()
memory()
refused()
faults()
machine_code()
print("memprobe: all passed")
