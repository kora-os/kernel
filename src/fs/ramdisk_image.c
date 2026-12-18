// SPDX-License-Identifier: GPL-3.0-or-later
#include "fs/ramdisk_image.h"

static const uint8_t magic[8] = {'K', 'O', 'R', 'A', 'R', 'D', '1', '\0'};

#define HEADER_BYTES 24u
#define RUN_BYTES 16u

static uint64_t rd64(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) {
        v = (v << 8) | p[i];
    }
    return v;
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

int ramdisk_image_check(const void *blob, size_t len, uint64_t *size) {
    const uint8_t *p = blob;
    if (len < HEADER_BYTES) {
        return -1;
    }
    for (unsigned i = 0; i < sizeof(magic); i++) {
        if (p[i] != magic[i]) {
            return -1;
        }
    }
    uint64_t volume = rd64(p + 8);
    uint32_t count = rd32(p + 16);
    if (volume == 0 || volume % RAMDISK_RUN_ALIGN != 0) {
        return -1;
    }
    size_t at = HEADER_BYTES;
    uint64_t end = 0;  // the previous run's end: runs go up and never overlap
    for (uint32_t i = 0; i < count; i++) {
        if (len - at < RUN_BYTES) {
            return -1;
        }
        uint64_t offset = rd64(p + at);
        uint64_t length = rd64(p + at + 8);
        at += RUN_BYTES;
        if (offset % RAMDISK_RUN_ALIGN != 0 || length == 0 || length % RAMDISK_RUN_ALIGN != 0 ||
            offset < end || length > volume || offset > volume - length || length > len - at) {
            return -1;
        }
        end = offset + length;
        at += (size_t)length;
    }
    if (at != len) {
        return -1;
    }
    *size = volume;
    return 0;
}

// Runs and gaps are whole 4 KiB blocks and the destination is block aligned,
// so word loops do (zeroing a 1 GiB volume byte by byte takes too long).
static void zero_words(uint64_t *dst, uint64_t bytes) {
    for (uint64_t i = 0; i < bytes / 8; i++) {
        dst[i] = 0;
    }
}

// The blob is 8-byte aligned, and so is every run in it (24-byte header,
// 16-byte run headers, whole-block lengths).
static void copy_words(uint64_t *dst, const uint8_t *src, uint64_t bytes) {
    const uint64_t *words = (const uint64_t *)(const void *)src;
    for (uint64_t i = 0; i < bytes / 8; i++) {
        dst[i] = words[i];
    }
}

void ramdisk_image_unpack(const void *blob, void *dst) {
    const uint8_t *p = blob;
    uint8_t *out = dst;
    uint64_t volume = rd64(p + 8);
    uint32_t count = rd32(p + 16);
    size_t at = HEADER_BYTES;
    uint64_t done = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t offset = rd64(p + at);
        uint64_t length = rd64(p + at + 8);
        at += RUN_BYTES;
        zero_words((uint64_t *)(out + done), offset - done);
        copy_words((uint64_t *)(out + offset), p + at, length);
        at += (size_t)length;
        done = offset + length;
    }
    zero_words((uint64_t *)(out + done), volume - done);
}
