// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for working out which RAM is free (src/mm/ram.c).
#include "mm/ram.h"
#include "test.h"

static void exclude(void) {
    struct ram_range r[3] = {{0x1000, 0x9000}, {0x20000, 0x10000}};
    unsigned n = ram_exclude(r, 2, 3, 0x3000, 0x1000);  // inside the first: split
    CHECK(n == 3 && r[0].base == 0x1000 && r[0].size == 0x2000 && r[1].base == 0x4000 &&
              r[1].size == 0x6000 && r[2].base == 0x20000,
          "split in two (%u ranges)", n);
    n = ram_exclude(r, n, 3, 0x9000, 0x18000);  // the top of one, the bottom of the next
    CHECK(n == 3 && r[1].base == 0x4000 && r[1].size == 0x5000 && r[2].base == 0x21000 &&
              r[2].size == 0xf000,
          "top and bottom trimmed");
    n = ram_exclude(r, n, 3, 0, 0x4000);  // the whole first range
    CHECK(n == 2 && r[0].base == 0x4000 && r[1].base == 0x21000, "a covered range goes");
    n = ram_exclude(r, n, 3, 0x100000, 0x1000);
    CHECK(n == 2 && r[0].size == 0x5000 && r[1].size == 0xf000, "outside every range");
    n = ram_exclude(r, n, 3, 0x22000, 0);
    CHECK(n == 2 && r[1].size == 0xf000, "an empty exclusion");
    struct ram_range one[1] = {{0x10000, 0x10000}};
    n = ram_exclude(one, 1, 1, 0x14000, 0x1000);
    CHECK(n == 1 && one[0].base == 0x10000 && one[0].size == 0x4000, "no room to split: the lower part");
}

static void pi(void) {
    const uint64_t MB = 1024 * 1024;
    CHECK(ram_pi_bytes(0xa02082) == 1024 * MB, "Pi 3 Model B: 1 GB");
    CHECK(ram_pi_bytes(0xb03115) == 2048 * MB, "Pi 4 2 GB");
    CHECK(ram_pi_bytes(0xc03112) == 4096 * MB, "Pi 4 4 GB");
    CHECK(ram_pi_bytes(0xd03114) == 8192 * MB, "Pi 4 8 GB");
    CHECK(ram_pi_bytes(0x900092) == 512 * MB, "Pi Zero: 512 MB");
    CHECK(ram_pi_bytes(0x0002) == 256 * MB && ram_pi_bytes(0x000e) == 512 * MB,
          "old-style codes");
    CHECK(ram_pi_bytes(0) == 0 && ram_pi_bytes(0xe03115) == 0, "unknown");

    struct ram_range r[2];
    unsigned n = ram_pi_ranges(0x02345000, 0x3b400000, 4096 * MB, 0xfc000000, r);
    CHECK(n == 2 && r[0].base == 0x02345000 && r[0].size == 0x3b400000 - 0x02345000 &&
              r[1].base == 0x40000000 && r[1].size == 0xbc000000,
          "Pi 4 4 GB: low, then up to the peripherals");
    n = ram_pi_ranges(0x02345000, 0x3b400000, 2048 * MB, 0xfc000000, r);
    CHECK(n == 2 && r[1].size == 0x40000000, "Pi 4 2 GB: one high gigabyte");
    n = ram_pi_ranges(0x02345000, 0x3b400000, 1024 * MB, 0x3f000000, r);
    CHECK(n == 1 && r[0].base == 0x02345000, "Pi 3: no high range");
    n = ram_pi_ranges(0x02345000, 0, 0, 0x3f000000, r);
    CHECK(n == 0, "the firmware gave nothing");
    n = ram_pi_ranges(0x02345000, 0x3b5fffff, 1024 * MB, 0x3f000000, r);
    CHECK(n == 1 && r[0].base + r[0].size == 0x3b400000,
          "the low range ends at a whole MMU block below the GPU's memory");
    n = ram_pi_ranges(0x02345000, 0x40000000, 1024 * MB, 0x3f000000, r);
    CHECK(n == 1 && r[0].base + r[0].size == 0x3f000000, "never over the peripherals");
}

TEST_MAIN(exclude, pi)
