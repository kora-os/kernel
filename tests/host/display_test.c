// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the display's boot size and the EDID the kernel keeps
// (src/video/display.c, display_edid: syscall 72).
#include "video/display.h"
#include "test.h"

static void sizes(void) {
    uint32_t w, h;
    CHECK(display_choose_size(true, 1920, 1080, &w, &h) && w == 1920 && h == 1080,
          "the firmware's 1920x1080");
    CHECK(display_choose_size(true, 1024, 768, &w, &h) && w == 1024 && h == 768,
          "config.txt's 1024x768");
    CHECK(display_choose_size(true, 3840, 2160, &w, &h) && w == 3840 && h == 2160, "4K");
    CHECK(display_choose_size(true, 320, 200, &w, &h) && w == 320 && h == 200, "the smallest");
    CHECK(!display_choose_size(false, 1920, 1080, &w, &h) && w == 1024 && h == 768,
          "no answer: the default");
    CHECK(!display_choose_size(true, 0, 0, &w, &h) && w == 1024 && h == 768, "0x0 (no monitor)");
    CHECK(!display_choose_size(true, 5120, 2880, &w, &h) && w == 1024, "too large");
    CHECK(!display_choose_size(true, 1920, 100, &w, &h) && h == 768, "too low");
    CHECK(display_boot_size(&w, &h) == false && w == 1024 && h == 768, "the host: the default");
}

static void lengths(void) {
    uint8_t block[EDID_BLOCK_SIZE] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    CHECK(display_edid_length(block) == 128, "no extension");
    block[126] = 1;
    CHECK(display_edid_length(block) == 256, "one extension");
    block[126] = 3;
    CHECK(display_edid_length(block) == 512, "three");
    block[126] = 200;
    CHECK(display_edid_length(block) == DISPLAY_EDID_MAX, "capped");
    block[7] = 0x01;
    CHECK(display_edid_length(block) == 0, "not EDID's header");
}

static void kept(void) {
    uint8_t out[8] = {0};
    CHECK(display_edid(out, sizeof out) == 0, "none before boot reads one");
    display_read_edid();  // nothing on the host
    CHECK(display_edid(out, sizeof out) == 0, "none on the host");
    static uint8_t edid[600];
    for (unsigned i = 0; i < sizeof edid; i++) {
        edid[i] = (uint8_t)(i * 7);
    }
    display_set_edid(edid, 256);
    CHECK(display_edid(NULL, 0) == 256, "its length, nothing copied");
    CHECK(display_edid(out, 4) == 256 && out[3] == 21 && out[4] == 0, "four bytes copied");
    display_set_edid(edid, sizeof edid);
    CHECK(display_edid(NULL, 0) == DISPLAY_EDID_MAX, "capped at %u", DISPLAY_EDID_MAX);
    display_set_edid(edid, 0);
    CHECK(display_edid(out, sizeof out) == 0, "gone");
}

TEST_MAIN(sizes, lengths, kept)
