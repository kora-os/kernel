// SPDX-License-Identifier: GPL-3.0-or-later
//
// The display's size at boot and the monitor's EDID. See video/display.h.

#include "video/display.h"

#if !defined(KORAOS_VIRT) && !defined(KORAOS_HOST_TEST)
#include "drivers/mailbox.h"
#endif

static uint8_t edid[DISPLAY_EDID_MAX];
static size_t edid_length;

bool display_choose_size(bool answered, uint32_t fw_width, uint32_t fw_height, uint32_t *width,
                         uint32_t *height) {
    if (answered && fw_width >= DISPLAY_MIN_WIDTH && fw_width <= DISPLAY_MAX_WIDTH &&
        fw_height >= DISPLAY_MIN_HEIGHT && fw_height <= DISPLAY_MAX_HEIGHT) {
        *width = fw_width;
        *height = fw_height;
        return true;
    }
    *width = DISPLAY_DEFAULT_WIDTH;
    *height = DISPLAY_DEFAULT_HEIGHT;
    return false;
}

size_t display_edid_length(const uint8_t base[EDID_BLOCK_SIZE]) {
    static const uint8_t header[8] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    for (unsigned i = 0; i < sizeof(header); i++) {
        if (base[i] != header[i]) {
            return 0;
        }
    }
    size_t blocks = 1 + (size_t)base[126];  // byte 126: how many extensions follow
    if (blocks * EDID_BLOCK_SIZE > DISPLAY_EDID_MAX) {
        blocks = DISPLAY_EDID_MAX / EDID_BLOCK_SIZE;
    }
    return blocks * EDID_BLOCK_SIZE;
}

void display_set_edid(const uint8_t *data, size_t length) {
    if (length > DISPLAY_EDID_MAX) {
        length = DISPLAY_EDID_MAX;
    }
    for (size_t i = 0; i < length; i++) {
        edid[i] = data[i];
    }
    edid_length = length;
}

size_t display_edid(uint8_t *out, size_t size) {
    for (size_t i = 0; i < size && i < edid_length; i++) {
        out[i] = edid[i];
    }
    return edid_length;
}

#if defined(KORAOS_VIRT) || defined(KORAOS_HOST_TEST)

bool display_boot_size(uint32_t *width, uint32_t *height) {
    return display_choose_size(false, 0, 0, width, height);
}

void display_read_edid(void) {}

#else

bool display_boot_size(uint32_t *width, uint32_t *height) {
#ifdef QEMU_TESTING
    // QEMU's answer is its own default (640x480), not a monitor's: the smoke
    // test and its screendumps keep the default size.
    return display_choose_size(false, 0, 0, width, height);
#else
    uint32_t fw_width = 0, fw_height = 0;
    bool answered = mailbox_display_size(&fw_width, &fw_height);
    return display_choose_size(answered, fw_width, fw_height, width, height);
#endif
}

void display_read_edid(void) {
    static uint8_t blocks[DISPLAY_EDID_MAX];
    if (!mailbox_edid_block(0, blocks)) {
        return;
    }
    size_t length = display_edid_length(blocks);
    size_t got = length == 0 ? 0 : EDID_BLOCK_SIZE;
    while (got < length && mailbox_edid_block(got / EDID_BLOCK_SIZE, blocks + got)) {
        got += EDID_BLOCK_SIZE;
    }
    display_set_edid(blocks, got);  // the blocks read, if an extension failed
}

#endif
