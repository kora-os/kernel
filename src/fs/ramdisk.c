// SPDX-License-Identifier: GPL-3.0-or-later
//
// The embedded ramdisk (kernels built with ./build.sh --ramdisk SIZE): a FAT32
// volume of SIZE holding the shared userfs contents, laid out at boot in pages
// of the pool, which it keeps, and read-write until the machine stops. The kernel
// image carries only the volume's non-zero parts (fs/ramdisk_image.h).

#include "fs/ramdisk.h"

#ifdef KORAOS_RAMDISK

#include "fs/ramdisk_image.h"
#include "lib/printf.h"
#include "mm.h"
#include "mm/frame_alloc.h"

extern const unsigned char _koraos_ramdisk_start[];
extern const unsigned char _koraos_ramdisk_end[];

static blkdev_t ramdisk;

static int ramdisk_read(blkdev_t *dev, uint32_t lba, uint32_t count, void *buf) {
    const uint8_t *src = (const uint8_t *)dev->ctx + (uint64_t)lba * BLK_SECTOR_SIZE;
    uint8_t *dst = buf;
    for (size_t i = 0; i < (size_t)count * BLK_SECTOR_SIZE; i++) {
        dst[i] = src[i];
    }
    return 0;
}

static int ramdisk_write(blkdev_t *dev, uint32_t lba, uint32_t count, const void *buf) {
    uint8_t *dst = (uint8_t *)dev->ctx + (uint64_t)lba * BLK_SECTOR_SIZE;
    const uint8_t *src = buf;
    for (size_t i = 0; i < (size_t)count * BLK_SECTOR_SIZE; i++) {
        dst[i] = src[i];
    }
    return 0;
}

static int ramdisk_flush(blkdev_t *dev) {
    (void)dev;
    return 0;  // RAM: nothing to flush
}

blkdev_t *ramdisk_init(void) {
    const unsigned char *blob = _koraos_ramdisk_start;
    size_t len = (size_t)(_koraos_ramdisk_end - _koraos_ramdisk_start);
    uint64_t size;
    if (ramdisk_image_check(blob, len, &size) != 0) {
        printf("[ramdisk] the embedded image is damaged\n");
        return NULL;
    }
    // Above the low memory where it fits, which leaves that to the drivers.
    size_t pages = (size_t)(size / PAGE_SIZE);  // whole 4 KiB blocks (ramdisk_image_check)
    void *base = frame_alloc_run(pages, FRAME_HIGH | FRAME_RAW);
    if (base == NULL) {
        printf("[ramdisk] %lu MB does not fit in free RAM (largest free run: %lu MB)\n",
               (unsigned long)(size >> 20),
               (unsigned long)(((uint64_t)frame_alloc_largest_run() * PAGE_SIZE) >> 20));
        return NULL;
    }
    ramdisk_image_unpack(blob, base);
    ramdisk = (blkdev_t){.read = ramdisk_read, .write = ramdisk_write, .flush = ramdisk_flush,
                         .sector_count = (uint32_t)(size / BLK_SECTOR_SIZE),
                         .ctx = base, .read_only = false};
    printf("[ramdisk] %lu MB at 0x%lx, read-write\n", (unsigned long)(size >> 20),
           (unsigned long)(uintptr_t)base);
    return &ramdisk;
}

#endif  // KORAOS_RAMDISK
