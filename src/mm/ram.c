// SPDX-License-Identifier: GPL-3.0-or-later
//
// Working out which RAM is free. See mm/ram.h.

#include "mm/ram.h"

#define MMU_BLOCK ((uint64_t)2 << 20)

unsigned ram_exclude(struct ram_range *ranges, unsigned count, unsigned max, uint64_t base,
                     uint64_t size) {
    uint64_t end = base + size;
    for (unsigned i = 0; i < count; i++) {
        uint64_t r_base = ranges[i].base;
        uint64_t r_end = r_base + ranges[i].size;
        if (size == 0 || end <= r_base || base >= r_end) {
            continue;
        }
        if (base > r_base && end < r_end) {  // inside: split in two
            ranges[i].size = base - r_base;
            if (count < max) {
                for (unsigned j = count; j > i + 1; j--) {
                    ranges[j] = ranges[j - 1];
                }
                ranges[i + 1] = (struct ram_range){end, r_end - end};
                count++;
                i++;
            }
        } else if (base > r_base) {  // covers the top
            ranges[i].size = base - r_base;
        } else if (end < r_end) {  // covers the bottom
            ranges[i] = (struct ram_range){end, r_end - end};
        } else {  // covers it all
            for (unsigned j = i; j + 1 < count; j++) {
                ranges[j] = ranges[j + 1];
            }
            count--;
            i--;
        }
    }
    return count;
}

uint64_t ram_pi_bytes(uint32_t revision) {
    if (revision & (1u << 23)) {
        unsigned code = (revision >> 20) & 7;
        return code <= 5 ? (uint64_t)256 << (20 + code) : 0;  // 256 MB .. 8 GB
    }
    // Old-style codes: the first Pis; only 0x0002 to 0x0006 have 256 MB.
    return revision == 0 ? 0 : revision <= 0x0006 ? (uint64_t)256 << 20 : (uint64_t)512 << 20;
}

unsigned ram_pi_ranges(uint64_t start, uint64_t arm_end, uint64_t ram_bytes, uint64_t device_base,
                       struct ram_range out[2]) {
    const uint64_t gib = (uint64_t)1 << 30;
    unsigned n = 0;
    arm_end &= ~(MMU_BLOCK - 1);
    if (arm_end > device_base) {
        arm_end = device_base;
    }
    if (arm_end > start) {
        out[n++] = (struct ram_range){start, arm_end - start};
    }
    uint64_t high_end = ram_bytes < device_base ? ram_bytes : device_base;
    if (high_end > gib) {
        out[n++] = (struct ram_range){gib, high_end - gib};
    }
    return n;
}
