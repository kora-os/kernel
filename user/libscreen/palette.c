/* Palette surfaces (palette.h): VGA's palette, indexes shown through a
 * palette, and flood fill. */
#include "palette.h"

#include <stdlib.h>

/* A VGA DAC level (0 to 63) in 8 bits: its top bits repeated below it. */
static uint32_t level(unsigned v) {
    return v << 2 | v >> 4;
}

static uint32_t rgb6(unsigned r, unsigned g, unsigned b) {
    return level(r) << 16 | level(g) << 8 | level(b);
}

void palette_vga(uint32_t palette[PALETTE_SIZE]) {
    /* The EGA colours: brown is dark yellow with half its green. */
    static const unsigned char ega[16][3] = {
        {0, 0, 0},    {0, 0, 42},   {0, 42, 0},   {0, 42, 42},  {42, 0, 0},   {42, 0, 42},
        {42, 21, 0},  {42, 42, 42}, {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
        {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63},
    };
    static const unsigned char greys[16] = {0,  5,  8,  11, 14, 17, 20, 24,
                                            28, 32, 36, 40, 45, 50, 56, 63};
    /* Each group's five levels, from none of a component to all of it: high,
     * medium and low brightness, each at high, medium and low saturation. */
    static const unsigned char levels[9][5] = {
        {0, 16, 31, 47, 63},  {31, 39, 47, 55, 63}, {45, 49, 54, 58, 63},
        {0, 7, 14, 21, 28},   {14, 17, 21, 24, 28}, {20, 22, 24, 26, 28},
        {0, 4, 8, 12, 16},    {8, 10, 12, 14, 16},  {11, 12, 13, 15, 16},
    };
    /* The 24 hues, from blue through magenta, red, yellow, green and cyan
     * back towards blue: each component's step in its group's levels. */
    static const unsigned char hue[3][24] = {
        {0, 1, 2, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 3, 2, 1},
        {4, 4, 4, 4, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 4, 4, 4},
    };
    for (int i = 0; i < 16; i++) {
        palette[i] = rgb6(ega[i][0], ega[i][1], ega[i][2]);
        palette[16 + i] = rgb6(greys[i], greys[i], greys[i]);
    }
    for (int group = 0; group < 9; group++) {
        const unsigned char *l = levels[group];
        for (int h = 0; h < 24; h++) {
            palette[32 + group * 24 + h] = rgb6(l[hue[0][h]], l[hue[1][h]], l[hue[2][h]]);
        }
    }
    for (int i = 248; i < PALETTE_SIZE; i++) {
        palette[i] = 0;
    }
}

void palette_render(const uint8_t *indexes, size_t stride, const uint32_t palette[PALETTE_SIZE],
                    uint32_t *pixels, size_t pitch, unsigned x, unsigned y, unsigned width,
                    unsigned height) {
    for (unsigned row = y; row < y + height; row++) {
        const uint8_t *from = indexes + row * stride + x;
        uint32_t *to = (uint32_t *)((unsigned char *)pixels + row * pitch) + x;
        for (unsigned i = 0; i < width; i++) {
            to[i] = palette[from[i]];
        }
    }
}

/* A flood fill's state: the picture, what may be filled, and the seeds
 * still to fill from (a pixel each, the start of a run). */
struct flood {
    uint8_t *indexes;
    unsigned width, height;
    size_t stride;
    uint8_t colour;
    int border;
    uint8_t target;  /* with no border: the start's colour */
    struct seed {
        int x, y;
    } *seeds;
    size_t count, size;
};

static int fillable(const struct flood *f, int x, int y) {
    uint8_t c = f->indexes[(size_t)y * f->stride + (size_t)x];
    if (f->border == PALETTE_NO_BORDER) {
        return c == f->target;
    }
    return c != (uint8_t)f->border && c != f->colour;
}

static int push(struct flood *f, int x, int y) {
    if (f->count == f->size) {
        size_t size = f->size != 0 ? f->size * 2 : 256;
        struct seed *seeds = realloc(f->seeds, size * sizeof *seeds);
        if (seeds == NULL) {
            return -1;
        }
        f->seeds = seeds;
        f->size = size;
    }
    f->seeds[f->count].x = x;
    f->seeds[f->count].y = y;
    f->count++;
    return 0;
}

/* A seed for each run of fillable pixels on row y, from left to right. */
static int seed_row(struct flood *f, int left, int right, int y) {
    if (y < 0 || y >= (int)f->height) {
        return 0;
    }
    int in_run = 0;
    for (int x = left; x <= right; x++) {
        if (fillable(f, x, y)) {
            if (!in_run && push(f, x, y) != 0) {
                return -1;
            }
            in_run = 1;
        } else {
            in_run = 0;
        }
    }
    return 0;
}

long palette_flood(uint8_t *indexes, unsigned width, unsigned height, size_t stride, int x, int y,
                   uint8_t colour, int border, struct palette_rect *changed) {
    changed->x = changed->y = changed->width = changed->height = 0;
    if (x < 0 || y < 0 || x >= (int)width || y >= (int)height) {
        return 0;
    }
    struct flood f = {indexes, width, height, stride, colour, border, 0, NULL, 0, 0};
    f.target = indexes[(size_t)y * stride + (size_t)x];
    if (border == PALETTE_NO_BORDER && f.target == colour) {
        return 0;
    }
    int left_most = x, right_most = x, top = y, bottom = y;
    long filled = 0;
    int failed = push(&f, x, y);
    while (failed == 0 && f.count != 0) {
        struct seed s = f.seeds[--f.count];
        if (!fillable(&f, s.x, s.y)) {
            continue;  /* filled from another seed meanwhile */
        }
        /* The whole run the seed is in, filled, then the runs it touches
         * above and below. */
        int left = s.x, right = s.x;
        while (left > 0 && fillable(&f, left - 1, s.y)) {
            left--;
        }
        while (right + 1 < (int)width && fillable(&f, right + 1, s.y)) {
            right++;
        }
        uint8_t *row = indexes + (size_t)s.y * stride;
        for (int i = left; i <= right; i++) {
            row[i] = colour;
        }
        filled += right - left + 1;
        left_most = left < left_most ? left : left_most;
        right_most = right > right_most ? right : right_most;
        top = s.y < top ? s.y : top;
        bottom = s.y > bottom ? s.y : bottom;
        if (seed_row(&f, left, right, s.y - 1) != 0 || seed_row(&f, left, right, s.y + 1) != 0) {
            failed = 1;
        }
    }
    free(f.seeds);
    if (filled != 0) {
        changed->x = left_most;
        changed->y = top;
        changed->width = right_most - left_most + 1;
        changed->height = bottom - top + 1;
    }
    return failed ? -1 : filled;
}

void palette_combine(uint8_t *indexes, uint8_t *mask, size_t stride, unsigned x, unsigned y,
                     unsigned width, unsigned height, enum palette_op op, uint8_t value) {
    for (unsigned row = y; row < y + height; row++) {
        uint8_t *to = indexes + row * stride + x;
        uint8_t *m = mask + row * stride + x;
        for (unsigned i = 0; i < width; i++) {
            if (!m[i]) {
                continue;
            }
            m[i] = 0;
            switch (op) {
            case PALETTE_SET:
                to[i] = value;
                break;
            case PALETTE_OR:
                to[i] |= value;
                break;
            case PALETTE_AND:
                to[i] &= value;
                break;
            case PALETTE_EOR:
                to[i] ^= value;
                break;
            }
        }
    }
}
