// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the embedded ramdisk's blob format (src/fs/ramdisk_image.c); create-ramdisk-image.py writes the blobs.
#include "fs/ramdisk_image.h"
#include "test.h"

void *aligned_alloc(size_t alignment, size_t size);
void free(void *ptr);
void *memcpy(void *dest, const void *src, size_t n);
void *memset(void *dest, int c, size_t n);

#define BLOCK RAMDISK_RUN_ALIGN

static uint64_t blob_words[(24 + 3 * (16 + 2 * BLOCK)) / 8 + 8];
static uint8_t *const blob = (uint8_t *)blob_words;
static size_t blob_len;

static void put64(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static void begin(uint64_t volume, uint32_t count) {
    memcpy(blob, "KORARD1", 8);
    put64(blob + 8, volume);
    put64(blob + 16, count);  // u32 count, u32 reserved (0)
    blob_len = 24;
}

// A run of `blocks` blocks at `offset`, block b filled with fill + b.
static void run(uint64_t offset, unsigned blocks, uint8_t fill) {
    put64(blob + blob_len, offset);
    put64(blob + blob_len + 8, (uint64_t)blocks * BLOCK);
    blob_len += 16;
    for (unsigned b = 0; b < blocks; b++) {
        memset(blob + blob_len, fill + b, BLOCK);
        blob_len += BLOCK;
    }
}

static void check_and_unpack(void) {
    // Two runs with a gap, a trailing gap, a 16-block volume.
    begin(16 * BLOCK, 2);
    run(0, 2, 0x10);
    run(5 * BLOCK, 1, 0x40);
    uint64_t size = 0;
    CHECK(ramdisk_image_check(blob, blob_len, &size) == 0 && size == 16 * BLOCK, "valid blob");
    uint8_t *volume = aligned_alloc(BLOCK, 16 * BLOCK);
    memset(volume, 0xee, 16 * BLOCK);  // RAM is not zero at boot
    ramdisk_image_unpack(blob, volume);
    bool ok = true;
    for (unsigned b = 0; b < 16; b++) {
        uint8_t want = b == 0 ? 0x10 : b == 1 ? 0x11 : b == 5 ? 0x40 : 0;
        for (unsigned i = 0; i < BLOCK; i++) {
            ok &= volume[b * BLOCK + i] == want;
        }
    }
    CHECK(ok, "runs copied, gaps and the tail zeroed");
    free(volume);

    begin(4 * BLOCK, 0);
    CHECK(ramdisk_image_check(blob, blob_len, &size) == 0 && size == 4 * BLOCK, "an empty volume");
}

static void malformed(void) {
    uint64_t size;
    begin(16 * BLOCK, 1);
    run(0, 1, 1);
    blob[0] = 'X';
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "bad magic");
    CHECK(ramdisk_image_check(blob, 10, &size) != 0, "short header");

    begin(16 * BLOCK + 512, 0);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "volume not whole blocks");
    begin(0, 0);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "empty volume size");

    begin(16 * BLOCK, 2);
    run(4 * BLOCK, 1, 1);
    run(2 * BLOCK, 1, 2);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "runs out of order");

    begin(16 * BLOCK, 2);
    run(0, 2, 1);
    run(BLOCK, 1, 2);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "overlapping runs");

    begin(16 * BLOCK, 1);
    run(100, 1, 1);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "unaligned offset");

    begin(16 * BLOCK, 1);
    run(15 * BLOCK, 2, 1);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "run past the volume");

    begin(16 * BLOCK, 1);
    run(0, 1, 1);
    put64(blob + 24 + 8, ~(uint64_t)4095);  // a huge length must not wrap
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "huge run length");

    begin(16 * BLOCK, 1);
    run(0, 2, 1);
    CHECK(ramdisk_image_check(blob, blob_len - BLOCK, &size) != 0, "run past the blob");
    begin(16 * BLOCK, 1);
    run(0, 1, 1);
    CHECK(ramdisk_image_check(blob, blob_len + 8, &size) != 0, "trailing bytes");
    begin(16 * BLOCK, 2);
    run(0, 1, 1);
    CHECK(ramdisk_image_check(blob, blob_len, &size) != 0, "fewer runs than counted");
}

TEST_MAIN(check_and_unpack, malformed)
