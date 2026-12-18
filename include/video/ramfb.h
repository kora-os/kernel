// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "video/framebuffer.h"

// Configure optional QEMU ramfb scanout via fw_cfg; only 32-bit XRGB is supported.
// Two buffers of up to RAMFB_CAPACITY each; the first is shown.
int ramfb_init(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth);

// Point the scanout at buffer `index`. QEMU has no vertical blank: it takes
// the new address at its next display update.
bool ramfb_show(framebuffer_info_t *fb, uint32_t index);
