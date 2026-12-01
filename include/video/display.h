// SPDX-License-Identifier: GPL-3.0-or-later
//
// The display: the size the framebuffer is asked for at boot, and the
// monitor's EDID, kept for display_edid (syscall 72). A program decodes it
// (user/libscreen/edid.c, the `display` tool).
#pragma once

#include "common.h"

// Without an answer from the firmware (QEMU, virt, no monitor).
#define DISPLAY_DEFAULT_WIDTH 1024
#define DISPLAY_DEFAULT_HEIGHT 768

// The sizes taken from the firmware; anything else falls back to the default.
#define DISPLAY_MIN_WIDTH 320
#define DISPLAY_MIN_HEIGHT 200
#define DISPLAY_MAX_WIDTH 4096
#define DISPLAY_MAX_HEIGHT 2160

#define EDID_BLOCK_SIZE 128
#define DISPLAY_EDID_MAX (4 * EDID_BLOCK_SIZE)  // the base block and three extensions

// The size to ask for, from the firmware's answer (`answered` false: none):
// true when it is the firmware's, false for the default.
bool display_choose_size(bool answered, uint32_t fw_width, uint32_t fw_height, uint32_t *width,
                         uint32_t *height);

// How many bytes of EDID the base block `base` announces (itself and its
// extensions, at most DISPLAY_EDID_MAX); 0 if it does not start with EDID's
// header.
size_t display_edid_length(const uint8_t base[EDID_BLOCK_SIZE]);

// Keep `length` bytes as the monitor's EDID (at most DISPLAY_EDID_MAX).
void display_set_edid(const uint8_t *edid, size_t length);

// display_edid: up to `size` bytes of the EDID copied into `out`; its whole
// length, 0 without one.
size_t display_edid(uint8_t *out, size_t size);

// Boot: the size to ask the framebuffer for. On a Pi the firmware's (see
// mailbox_display_size); under QEMU and on virt the default. Returns
// display_choose_size's answer.
bool display_boot_size(uint32_t *width, uint32_t *height);

// Boot: read the monitor's EDID from the firmware and keep it. Nothing on
// virt; QEMU's raspi boards have none to give.
void display_read_edid(void);
