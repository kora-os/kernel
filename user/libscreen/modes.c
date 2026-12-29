/* The table of modes (modes.h). */
#include "libscreen/modes.h"

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

/* CGA's 320x200 with its second palette, bright, and 640x200's two. */
static const uint32_t cga[] = {0x000000, 0x55FFFF, 0xFF55FF, 0xFFFFFF};
static const uint32_t black_white[] = {0x000000, 0xFFFFFF};

/* An Amiga had no colours of its own: a program chose its 32 (16 at 640
 * across) of 4096, each component a digit repeated. These start as Workbench
 * 1.x's four, then a wheel of hues, and 16 greys. */
static const uint32_t amiga[] = {
    0x0055AA, 0xFFFFFF, 0x000022, 0xFF8800, 0xFF0000, 0xFFFF00, 0x88FF00, 0x00FF00,
    0x00FF88, 0x00FFFF, 0x0088FF, 0x0000FF, 0x8800FF, 0xFF00FF, 0xFF0088, 0x884400,
    0x000000, 0x111111, 0x222222, 0x333333, 0x444444, 0x555555, 0x666666, 0x777777,
    0x888888, 0x999999, 0xAAAAAA, 0xBBBBBB, 0xCCCCCC, 0xDDDDDD, 0xEEEEEE, 0xFFFFFF,
};

/* A C64's, as measured by Philip "Pepto" Timmermann (pepto.de/projects/
 * colorvic): the VIC-II made them in the television's own signal. */
static const uint32_t c64[] = {
    0x000000, 0xFFFFFF, 0x813338, 0x75CEC8, 0x8E3C97, 0x56AC4D, 0x2E2C9B, 0xEDF171,
    0x8E5029, 0x553800, 0xC46C71, 0x4A4A4A, 0x7B7B7B, 0xA9FF9F, 0x706DEB, 0xB2B2B2,
};

/* A ZX Spectrum's eight, then the same with BRIGHT. */
static const uint32_t spectrum[] = {
    0x000000, 0x0000D7, 0xD70000, 0xD700D7, 0x00D700, 0x00D7D7, 0xD7D700, 0xD7D7D7,
    0x000000, 0x0000FF, 0xFF0000, 0xFF00FF, 0x00FF00, 0x00FFFF, 0xFFFF00, 0xFFFFFF,
};

/* A BBC Micro's: mode 1's four, and mode 2's sixteen, of which 8 to 15
 * flashed and are steady here, as in KoraCLI's BBC BASIC. */
static const uint32_t bbc_four[] = {0x000000, 0xFF0000, 0xFFFF00, 0xFFFFFF};
static const uint32_t bbc_all[] = {
    0x000000, 0xFF0000, 0x00FF00, 0xFFFF00, 0x0000FF, 0xFF00FF, 0x00FFFF, 0xFFFFFF,
    0x000000, 0xFF0000, 0x00FF00, 0xFFFF00, 0x0000FF, 0xFF00FF, 0x00FFFF, 0xFFFFFF,
};

static const struct screen_mode modes[] = {
    {"cga", "CGA, 4 colours", 320, 200, 4, 5, 6, cga},
    {"cga-hi", "CGA, high resolution", 640, 200, 2, 5, 12, black_white},
    {"ega", "EGA, mode 0Dh", 320, 200, 16, 5, 6, NULL},
    {"ega-hi", "EGA, mode 10h", 640, 350, 16, 35, 48, NULL},
    {"vga", "VGA, mode 13h", 320, 200, 256, 5, 6, NULL},
    {"vga-x", "VGA, mode X", 320, 240, 256, 1, 1, NULL},
    {"vga-hi", "VGA, mode 12h", 640, 480, 16, 1, 1, NULL},
    {"amiga", "Amiga, low resolution", 320, 256, 32, 1, 1, amiga},
    {"amiga-hi", "Amiga, high resolution", 640, 256, 16, 1, 2, amiga},
    {"c64", "C64, high resolution", 320, 200, 16, 1, 1, c64},
    {"c64-multi", "C64, multicolour", 160, 200, 16, 2, 1, c64},
    {"spectrum", "ZX Spectrum", 256, 192, 16, 1, 1, spectrum},
    {"bbc0", "BBC Micro, mode 0", 640, 256, 2, 1, 2, black_white},
    {"bbc1", "BBC Micro, mode 1", 320, 256, 4, 1, 1, bbc_four},
    {"bbc2", "BBC Micro, mode 2", 160, 256, 16, 2, 1, bbc_all},
};

const struct screen_mode *screen_mode(unsigned i) {
    return i < COUNT(modes) ? &modes[i] : NULL;
}

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : c;
}

const struct screen_mode *screen_mode_named(const char *name) {
    for (unsigned i = 0; i < COUNT(modes); i++) {
        const char *a = modes[i].name, *b = name;
        while (*a != '\0' && *a == lower(*b)) {
            a++;
            b++;
        }
        if (*a == '\0' && *b == '\0') {
            return &modes[i];
        }
    }
    return NULL;
}

void screen_mode_palette(const struct screen_mode *mode, uint32_t palette[PALETTE_SIZE]) {
    palette_vga(palette);
    for (unsigned i = 0; i < PALETTE_SIZE; i++) {
        if (i >= mode->colours) {
            palette[i] = 0;
        } else if (mode->palette != NULL) {
            palette[i] = mode->palette[i];
        }
    }
}

screen_t *screen_open_mode(const char *title, const struct screen_mode *mode, int flags) {
    if (mode == NULL) {
        return NULL;
    }
    screen_t *s = screen_open_indexed(title, mode->width, mode->height);
    if (s == NULL) {
        return NULL;
    }
    /* On the heap: a program's stack may be a page. */
    uint32_t *palette = malloc(PALETTE_SIZE * sizeof(*palette));
    int failed = palette == NULL;
    if (!failed) {
        screen_mode_palette(mode, palette);
        failed = ((flags & SCREEN_SQUARE) == 0 &&
                  screen_pixel_shape(s, mode->pixel_width, mode->pixel_height) != 0) ||
                 screen_palette(s, 0, PALETTE_SIZE, palette) != 0;
        free(palette);
    }
    if (failed) {
        screen_close(s);
        return NULL;
    }
    return s;
}
