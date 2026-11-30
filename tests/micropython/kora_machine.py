# SPDX-License-Identifier: GPL-3.0-or-later
#
# kora.Machine (user/python/kora.py, KoraCLI step 4b): the board and the map
# _kora.machine() gives, the region holding an address, and the map printed.
# On the host there is no _kora: kora.machine is None, and a Machine is made
# of what a Pi 3 and virt report.
import kora

print(kora.machine)

pi3 = kora.Machine(("Raspberry Pi 3 Model B", 0xA02082, 1 << 30, 0x3F000000,
                    [(0, 0x400000, "code"), (0x400000, 0x3EC00000, "ram"),
                     (0x3F000000, 0x1040000, "device")]))
print(pi3)
print(pi3.board, hex(pi3.revision), pi3.ram >> 20, hex(pi3.peripherals))
for addr in (0, 0x3FFFFF, 0x400000, 0x3EFFFFFF, 0x3F200000, 0x4003FFFF, 0x40040000):
    print(hex(addr), pi3.region(addr))

virt = kora.Machine(("QEMU virt", 0, 1 << 30, 0, [(0, 0x40000000, "device"),
                                                 (0x40000000, 0x200000, "ram"),
                                                 (0x40200000, 0x200000, "code"),
                                                 (0x40400000, 0x3FC00000, "ram")]))
print(repr(virt))
print(virt.region(0x40200010)[2], virt.region(0x7FFFFFFF)[2], virt.region(0x80000000))
