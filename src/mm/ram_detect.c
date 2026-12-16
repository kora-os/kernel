// SPDX-License-Identifier: GPL-3.0-or-later
//
// What RAM this board has: the firmware's answers on a Pi, the device tree's
// on virt. See mm/ram.h.

#include "mm/ram.h"

#include "lib/printf.h"
#ifdef KORAOS_VIRT
#include "platform/virt.h"
#else
#include "drivers/mailbox.h"
#include "peripherals/base.h"
#endif

// Defined by the linker script: first byte after the kernel image.
extern char _end[];

#define GIB ((uint64_t)1 << 30)

#ifdef KORAOS_VIRT

unsigned ram_detect(uintptr_t dtb, struct ram_range out[RAM_RANGES_MAX], uint64_t *dma_end) {
    (void)dtb;  // the platform code checked it and knows its size
    const struct virt_platform *machine = virt_platform_get();
    uint64_t start = (uintptr_t)_end;
    uint64_t ram_end = machine->ram_base + machine->ram_size;
    if (ram_end > RAM_MAP_END) {
        ram_end = RAM_MAP_END;
    }
    // Nothing on virt needs low memory: the first gigabyte counts as that so
    // the kernel and the programs share RAM as they do on a Pi 4.
    *dma_end = machine->ram_base + GIB;
    if (start < machine->ram_base || start >= ram_end) {
        return 0;
    }
    unsigned n = 1;
    out[0] = (struct ram_range){start, ram_end - start};
    n = ram_exclude(out, n, RAM_RANGES_MAX, machine->dtb_base, machine->dtb_size);
    for (unsigned r = 0; r < machine->reserved_count; r++) {
        n = ram_exclude(out, n, RAM_RANGES_MAX, machine->reserved[r].base, machine->reserved[r].size);
    }
    return n;
}

#else

// Without the firmware's answer: every Pi has this much past the kernel.
#define FALLBACK_BYTES ((uint64_t)128 << 20)

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

unsigned ram_detect(uintptr_t dtb, struct ram_range out[RAM_RANGES_MAX], uint64_t *dma_end) {
    uint64_t start = (uintptr_t)_end;
    // The peripherals end the MMU's RAM mapping (src/mm/mmu.c).
    uint64_t device_base = PBASE < 0xFC000000ul ? PBASE : 0xFC000000ul;
    // The older DMA engines and the firmware take 30-bit addresses (Circle's
    // HEAP_DMA30), and a Pi 4's USB controller cannot reach the fourth
    // gigabyte.
    *dma_end = GIB;

    uint32_t arm_base = 0, arm_size = 0;
    unsigned n;
    if (mailbox_arm_memory(&arm_base, &arm_size) && (uint64_t)arm_base + arm_size > start) {
        n = ram_pi_ranges(start, (uint64_t)arm_base + arm_size, ram_pi_bytes(mailbox_board_revision()),
                          device_base, out);
    } else {
        printf("[memory] the firmware did not report the ARM's memory: using %u MB\n",
               (unsigned)(FALLBACK_BYTES >> 20));
        out[0] = (struct ram_range){start, FALLBACK_BYTES};
        n = 1;
    }

    if (dtb != 0 && dtb % 8 == 0 && dtb < device_base) {
        const uint8_t *fdt = (const uint8_t *)dtb;
        uint32_t size = be32(fdt + 4);
        if (be32(fdt) == 0xd00dfeed && size <= 1024 * 1024) {
            n = ram_exclude(out, n, RAM_RANGES_MAX, dtb, size);
        }
    }
    return n;
}

#endif
