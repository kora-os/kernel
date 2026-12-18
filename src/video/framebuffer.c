#include "video/framebuffer.h"
#if defined(KORAOS_VIRT) && defined(KORAOS_RAMFB)
#include "video/ramfb.h"
#endif
#ifndef KORAOS_VIRT
#include "drivers/mailbox.h"
#endif
#include "mm/coherent.h"
#include "mm/mmu.h"

#ifndef KORAOS_VIRT
#define TAG_SET_PHYS_WH 0x00048003
#define TAG_SET_VIRT_WH 0x00048004
#define TAG_SET_DEPTH 0x00048005
#define TAG_SET_PIXEL_ORDER 0x00048006
#define TAG_SET_VIRT_OFFSET 0x00048009
#define TAG_ALLOCATE_BUFFER 0x00040001
#define TAG_GET_PITCH 0x00040008
#define TAG_END 0x00000000

#define PIXEL_ORDER_RGB 0
#define PIXEL_ORDER_BGR 1

static uint32_t bus_to_phys(uint32_t addr) {
#ifdef QEMU_TESTING
    return addr;
#else
    return addr & 0x3FFFFFFF;
#endif
}

// QEMU 8.2 (Ubuntu 24.04's) heeds the virtual offset only when the virtual
// framebuffer is larger than the display both ways, so under QEMU it is a
// little wider too.
#ifdef QEMU_TESTING
#define EXTRA_COLUMNS 16
#else
#define EXTRA_COLUMNS 0
#endif

// Ask for `count` buffers, one above the other. False if the firmware has no
// room for them.
static bool allocate(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth,
                     uint32_t count) {
    // The VideoCore reads and writes this buffer behind the ARM's caches, so it
    // lives in the non-cacheable coherent pool.
    volatile uint32_t *framebuffer_mailbox =
        (volatile uint32_t *)coherent_page(COHERENT_SLOT_KORA_MAILBOX);

    int idx = 0;
    framebuffer_mailbox[idx++] = 0; // total size filled later
    framebuffer_mailbox[idx++] = 0; // request

    framebuffer_mailbox[idx++] = TAG_SET_PHYS_WH;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = width;
    framebuffer_mailbox[idx++] = height;

    // The virtual offset says which buffer is shown (framebuffer_show).
    int virt_tag_index = idx;
    framebuffer_mailbox[idx++] = TAG_SET_VIRT_WH;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = width + EXTRA_COLUMNS;
    framebuffer_mailbox[idx++] = height * count;

    framebuffer_mailbox[idx++] = TAG_SET_DEPTH;
    framebuffer_mailbox[idx++] = 4;
    framebuffer_mailbox[idx++] = 4;
    framebuffer_mailbox[idx++] = depth;

    framebuffer_mailbox[idx++] = TAG_SET_PIXEL_ORDER;
    framebuffer_mailbox[idx++] = 4;
    framebuffer_mailbox[idx++] = 4;
    framebuffer_mailbox[idx++] = PIXEL_ORDER_RGB;

    int alloc_tag_index = idx;
    framebuffer_mailbox[idx++] = TAG_ALLOCATE_BUFFER;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = 8;
    framebuffer_mailbox[idx++] = 16;
    framebuffer_mailbox[idx++] = 0;

    int pitch_tag_index = idx;
    framebuffer_mailbox[idx++] = TAG_GET_PITCH;
    framebuffer_mailbox[idx++] = 4;
    framebuffer_mailbox[idx++] = 0;
    framebuffer_mailbox[idx++] = 0;

    framebuffer_mailbox[idx++] = TAG_END;

    framebuffer_mailbox[0] = idx * 4;

    if (!mailbox_call(MAILBOX_CHANNEL_PROPERTY, framebuffer_mailbox)) {
        return false;
    }

    uint32_t fb_addr = framebuffer_mailbox[alloc_tag_index + 3];
    uint32_t fb_size = framebuffer_mailbox[alloc_tag_index + 4];
    uint32_t pitch = framebuffer_mailbox[pitch_tag_index + 3];

    if (fb_addr == 0 || fb_size == 0 || pitch == 0) {
        return false;
    }

    fb->width = width;
    fb->height = height;
    fb->depth = depth;
    fb->pitch = pitch;
    fb->buffer = (uint8_t *)(uintptr_t)bus_to_phys(fb_addr);
    fb->buffers[0] = fb->buffer;
    fb->buffer_count = 1;
    // The firmware may give fewer rows than asked for: one buffer then.
    uint32_t virt_height = framebuffer_mailbox[virt_tag_index + 4];
    if (count == 2 && virt_height >= height * 2 && fb_size >= (uint64_t)pitch * height * 2) {
        fb->buffers[1] = fb->buffer + (uint64_t)pitch * height;
        fb->buffer_count = 2;
    }

    // The display scans the framebuffer out of RAM, so pixel writes must not
    // sit in the D-cache: remap it non-cacheable.
    mmu_map_coherent((uintptr_t)fb->buffer, fb_size);

    return true;
}

int framebuffer_init(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth) {
    // Two buffers, or one at the same size when the GPU's memory has no room
    // for both (a 4K display).
    return fb != NULL &&
           (allocate(fb, width, height, depth, 2) || allocate(fb, width, height, depth, 1));
}

bool framebuffer_show(framebuffer_info_t *fb, uint32_t index) {
    if (fb == NULL || index >= fb->buffer_count) {
        return false;
    }
    volatile uint32_t *m = (volatile uint32_t *)coherent_page(COHERENT_SLOT_KORA_MAILBOX);
    int idx = 0;
    m[idx++] = 0;
    m[idx++] = 0;
    m[idx++] = TAG_SET_VIRT_OFFSET;
    m[idx++] = 8;
    m[idx++] = 8;
    m[idx++] = 0;
    m[idx++] = index * fb->height;
    m[idx++] = TAG_END;
    m[0] = idx * 4;
    // Shown only if the firmware answered the tag itself, with the offset it
    // was asked for.
    return mailbox_call(MAILBOX_CHANNEL_PROPERTY, m) && m[1] == 0x80000000u &&
           (m[4] & 0x80000000u) != 0 && m[5] == 0 && m[6] == index * fb->height;
}

#elif defined(KORAOS_RAMFB)
int framebuffer_init(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth) {
    return ramfb_init(fb, width, height, depth);
}

bool framebuffer_show(framebuffer_info_t *fb, uint32_t index) {
    return ramfb_show(fb, index);
}
#else
int framebuffer_init(framebuffer_info_t *fb, uint32_t width, uint32_t height, uint32_t depth) {
    (void)fb; (void)width; (void)height; (void)depth;
    return 0;
}

bool framebuffer_show(framebuffer_info_t *fb, uint32_t index) {
    (void)fb; (void)index;
    return false;
}
#endif

void framebuffer_put_pixel(framebuffer_info_t *fb, uint32_t x, uint32_t y, uint32_t color) {
    if (!fb || !fb->buffer) {
        return;
    }
    if (x >= fb->width || y >= fb->height) {
        return;
    }

    uint32_t bytes_per_pixel = fb->depth / 8;
    uint32_t offset = y * fb->pitch + x * bytes_per_pixel;
    *(uint32_t *)(fb->buffer + offset) = color;
}

void framebuffer_clear(framebuffer_info_t *fb, uint32_t color) {
    if (!fb || !fb->buffer) {
        return;
    }

    uint32_t bytes_per_pixel = fb->depth / 8;
    for (uint32_t y = 0; y < fb->height; y++) {
        uint8_t *row = fb->buffer + y * fb->pitch;
        for (uint32_t x = 0; x < fb->width; x++) {
            *(uint32_t *)(row + x * bytes_per_pixel) = color;
        }
    }
}
