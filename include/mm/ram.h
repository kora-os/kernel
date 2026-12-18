// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common.h"

// The RAM the page allocator hands out: every range the board has past the
// kernel image, found at boot (src/mm/ram_detect.c) with the helpers below
// (src/mm/ram.c), which touch no hardware.

// A range of free RAM, [base, base + size).
struct ram_range {
    uint64_t base;
    uint64_t size;
};

// Ranges ram_detect() may return: the RAM's, split at each reserved range.
#define RAM_RANGES_MAX 24

// The MMU maps the low 4 GB (src/mm/mmu.c), so RAM above is not used.
#define RAM_MAP_END ((uint64_t)1 << 32)

// Free RAM, lowest first, and in *dma_end the address below which every
// device can reach it by DMA. `dtb` is x0 at entry: on a Pi the firmware's
// device tree, kept out of the ranges because Circle reads it at USB
// bring-up (virt's platform code has its own). Returns the number of ranges.
unsigned ram_detect(uintptr_t dtb, struct ram_range out[RAM_RANGES_MAX], uint64_t *dma_end);

// Remove [base, base + size) from `count` free ranges, splitting a range it
// falls inside; returns the new count, which stays at most `max` (a split that
// does not fit keeps the lower part only).
unsigned ram_exclude(struct ram_range *ranges, unsigned count, unsigned max, uint64_t base,
                     uint64_t size);

// RAM in a Raspberry Pi with board revision `revision` (new-style revision
// codes give the size in bits 20-22; old-style boards have 256 or 512 MB), or
// 0 if unknown.
uint64_t ram_pi_bytes(uint32_t revision);

// Free RAM on a Raspberry Pi: from `start` (the kernel's end) to the end of the
// ARM's share of the first gigabyte, rounded down to a 2 MB block because the
// framebuffer in the GPU's memory after it is mapped non-cacheable by whole
// blocks, and on a board with more than 1 GB the RAM above the first gigabyte,
// up to the peripherals at `device_base`. Returns the number of ranges (at
// most 2).
unsigned ram_pi_ranges(uint64_t start, uint64_t arm_end, uint64_t ram_bytes, uint64_t device_base,
                       struct ram_range out[2]);
