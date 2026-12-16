// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "common.h"

// The ramdisk blob a kernel built with --ramdisk SIZE embeds
// (create-ramdisk-image.py writes it): a FAT32 volume's size and its non-zero
// 4 KiB runs, so a 1 GiB volume costs the kernel image only its used parts.
//
//   header   "KORARD1\0", u64 volume bytes, u32 run count, u32 reserved
//   runs     u64 offset, u64 length, then `length` bytes; offsets and lengths
//            are multiples of 4096, in increasing order, all little-endian

#define RAMDISK_RUN_ALIGN 4096u

// Check a blob of `len` bytes and return the volume's size in *size: 0, or -1
// for a malformed blob (bad magic, runs out of order, unaligned, past the
// volume or the blob).
int ramdisk_image_check(const void *blob, size_t len, uint64_t *size);

// Lay out the volume of a checked blob (8-byte aligned) at `dst` (its size
// bytes, 4 KiB aligned): the runs' bytes, zeros everywhere else.
void ramdisk_image_unpack(const void *blob, void *dst);
