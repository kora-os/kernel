#pragma once

#include "common.h"

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t depth;
    uint8_t *buffer;      // the first buffer: the kernel's console draws here
    // The display's buffers, each height rows of pitch bytes: two where the
    // display can show either (video/frame.h), else one. The first is shown.
    uint8_t *buffers[2];
    uint32_t buffer_count;
} framebuffer_info_t;

int framebuffer_init(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth);

// Show buffer `index` (0 or 1): from the next vertical blank on, where the
// display has one. False if it cannot (one buffer, or no answer).
bool framebuffer_show(framebuffer_info_t *fb, uint32_t index);
void framebuffer_clear(framebuffer_info_t *fb, uint32_t color);
void framebuffer_put_pixel(framebuffer_info_t *fb, uint32_t x, uint32_t y, uint32_t color);

