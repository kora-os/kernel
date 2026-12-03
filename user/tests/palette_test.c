// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host tests of palette surfaces (user/libscreen/palette.c): VGA's palette,
// indexes shown through a palette into a screen's pixels, and flood fills,
// with no border (BBC BASIC's FILL) and with one (GW-BASIC's PAINT), and
// shapes combined into a picture through a mask (BBC BASIC's GCOL actions).

#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "libscreen/palette.h"

static void test_vga(void) {
    uint32_t p[PALETTE_SIZE];
    memset(p, 0xEE, sizeof p);
    palette_vga(p);
    // The EGA colours, brown included.
    static const uint32_t ega[16] = {
        0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
        0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF,
    };
    for (int i = 0; i < 16; i++) {
        CHECK(p[i] == ega[i], "colour %d is %06x, not %06x", i, p[i], ega[i]);
    }
    // The greys, from black to white, brighter each step.
    CHECK(p[16] == 0x000000 && p[17] == 0x141414 && p[31] == 0xFFFFFF, "the greys' ends");
    for (int i = 17; i < 32; i++) {
        CHECK((p[i] & 0xFF) > (p[i - 1] & 0xFF) && p[i] == (p[i] & 0xFF) * 0x010101,
              "grey %d is %06x", i, p[i]);
    }
    // The hues: the first group's primaries and secondaries, its steps, and
    // each group's blue.
    static const struct {
        int index;
        uint32_t rgb;
    } hues[] = {
        {32, 0x0000FF},  {33, 0x4100FF},  {34, 0x7D00FF},  {35, 0xBE00FF},  {36, 0xFF00FF},
        {40, 0xFF0000},  {44, 0xFFFF00},  {48, 0x00FF00},  {52, 0x00FFFF},  {55, 0x0041FF},
        {56, 0x7D7DFF},  {80, 0xB6B6FF},  {104, 0x000071}, {128, 0x383871}, {152, 0x515171},
        {176, 0x000041}, {200, 0x202041}, {224, 0x2C2C41}, {247, 0x2C3041},
    };
    for (size_t i = 0; i < sizeof hues / sizeof hues[0]; i++) {
        CHECK(p[hues[i].index] == hues[i].rgb, "colour %d is %06x, not %06x", hues[i].index,
              p[hues[i].index], hues[i].rgb);
    }
    for (int i = 248; i < PALETTE_SIZE; i++) {
        CHECK(p[i] == 0, "colour %d is %06x, not black", i, p[i]);
    }
    for (int i = 0; i < PALETTE_SIZE; i++) {
        CHECK((p[i] >> 24) == 0, "colour %d has a top byte", i);
    }
}

static void test_render(void) {
    uint32_t p[PALETTE_SIZE];
    palette_vga(p);
    p[200] = 0x123456;
    // 5x3 indexes, 8 bytes a row; pixels 6 a row, the extra one left alone.
    uint8_t indexes[3 * 8];
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 8; x++) {
            indexes[y * 8 + x] = (uint8_t)(x < 5 ? y * 5 + x : 200);
        }
    }
    uint32_t pixels[3 * 6];
    for (int i = 0; i < 18; i++) {
        pixels[i] = 0xDEADBEEF;
    }
    palette_render(indexes, 8, p, pixels, 6 * 4, 0, 0, 5, 3);
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 6; x++) {
            uint32_t want = x < 5 ? p[y * 5 + x] : 0xDEADBEEF;
            CHECK(pixels[y * 6 + x] == want, "pixel %d,%d is %08x, not %08x", x, y,
                  pixels[y * 6 + x], want);
        }
    }
    // A rectangle only: the rest stays as it was.
    indexes[1 * 8 + 2] = 200;
    indexes[0 * 8 + 0] = 200;
    palette_render(indexes, 8, p, pixels, 6 * 4, 1, 1, 3, 2);
    CHECK(pixels[1 * 6 + 2] == 0x123456, "the rectangle was not shown");
    CHECK(pixels[0] == p[0], "outside the rectangle changed");
    palette_render(indexes, 8, p, pixels, 6 * 4, 0, 0, 0, 0);
    CHECK(pixels[0] == p[0], "an empty rectangle changed something");
}

// A picture `rows` describes, one character a pixel: '.' is 0, '#' 4,
// '+' 2, '*' 9.
#define W 12
#define H 8
#define STRIDE 16
static uint8_t picture[H * STRIDE];

static void draw(const char *const rows[H]) {
    memset(picture, 0x77, sizeof picture);  // the padding past each row
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            char c = rows[y][x];
            picture[y * STRIDE + x] = c == '#' ? 4 : c == '+' ? 2 : c == '*' ? 9 : 0;
        }
    }
}

// Whether the picture is now `rows`, its padding untouched.
static int is(const char *const rows[H], const char *what) {
    int ok = 1;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < STRIDE; x++) {
            uint8_t want = 0x77;
            if (x < W) {
                char c = rows[y][x];
                want = c == '#' ? 4 : c == '+' ? 2 : c == '*' ? 9 : c == 'o' ? 1 : 0;
            }
            if (picture[y * STRIDE + x] != want) {
                CHECK(0, "%s: %d,%d is %d, not %d", what, x, y, picture[y * STRIDE + x], want);
                ok = 0;
            }
        }
    }
    return ok;
}

static void check_rect(const struct palette_rect *r, int x, int y, int w, int h, const char *what) {
    CHECK(r->x == x && r->y == y && r->width == w && r->height == h,
          "%s: changed %d,%d %dx%d, not %d,%d %dx%d", what, r->x, r->y, r->width, r->height, x, y,
          w, h);
}

static void test_flood(void) {
    static const char *const box[H] = {
        "............",
        "..######....",
        "..#....#....",
        "..#....#....",
        "..#....#....",
        "..######....",
        "............",
        "............",
    };
    struct palette_rect r;

    // Inside the box, with no border: its inside only.
    draw(box);
    long n = palette_flood(picture, W, H, STRIDE, 4, 3, 2, PALETTE_NO_BORDER, &r);
    static const char *const inside[H] = {
        "............",
        "..######....",
        "..#++++#....",
        "..#++++#....",
        "..#++++#....",
        "..######....",
        "............",
        "............",
    };
    CHECK(n == 12, "the box's inside: %ld pixels, not 12", n);
    is(inside, "the box's inside");
    check_rect(&r, 3, 2, 4, 3, "the box's inside");

    // Outside it, from a corner: all the rest.
    n = palette_flood(picture, W, H, STRIDE, 0, 0, 1, PALETTE_NO_BORDER, &r);
    static const char *const outside[H] = {
        "oooooooooooo",
        "oo######oooo",
        "oo#++++#oooo",
        "oo#++++#oooo",
        "oo#++++#oooo",
        "oo######oooo",
        "oooooooooooo",
        "oooooooooooo",
    };
    CHECK(n == W * H - 18 - 12, "outside the box: %ld pixels", n);
    is(outside, "outside the box");
    check_rect(&r, 0, 0, W, H, "outside the box");

    // Its own colour, outside the picture: nothing.
    n = palette_flood(picture, W, H, STRIDE, 0, 0, 1, PALETTE_NO_BORDER, &r);
    CHECK(n == 0 && r.width == 0 && r.height == 0, "a fill with the start's colour changed %ld", n);
    n = palette_flood(picture, W, H, STRIDE, -1, 0, 3, PALETTE_NO_BORDER, &r);
    CHECK(n == 0, "a fill left of the picture changed %ld", n);
    n = palette_flood(picture, W, H, STRIDE, W, 0, 3, PALETTE_NO_BORDER, &r);
    CHECK(n == 0, "a fill right of the picture changed %ld", n);
    n = palette_flood(picture, W, H, STRIDE, 0, H, 3, PALETTE_NO_BORDER, &r);
    CHECK(n == 0, "a fill below the picture changed %ld", n);
    is(outside, "fills that do nothing");

    // Not through a corner; down and back up round a wall.
    static const char *const maze[H] = {
        ".#..#.......",
        "#...#..#####",
        "....#..#....",
        "....#..#.##.",
        "....#..#.#..",
        "....#...##.#",
        ".........#.#",
        "#########...",
    };
    draw(maze);
    n = palette_flood(picture, W, H, STRIDE, 0, 0, 2, PALETTE_NO_BORDER, &r);
    CHECK(n == 1, "a corner let the fill through: %ld pixels", n);
    n = palette_flood(picture, W, H, STRIDE, 2, 0, 2, PALETTE_NO_BORDER, &r);
    static const char *const maze_filled[H] = {
        "+#++#+++++++",  // 0,0 from the fill before
        "#+++#++#####",
        "++++#++#....",
        "++++#++#.##.",
        "++++#++#.#..",
        "++++#+++##.#",
        "+++++++++#.#",
        "#########...",
    };
    CHECK(n == 48, "round the wall: %ld pixels, not 48", n);
    is(maze_filled, "round the wall");
    check_rect(&r, 0, 0, W, 7, "round the wall");

    // With a border: anything but the border and what is painted already.
    static const char *const painted[H] = {
        "............",
        "..######....",
        "..#.*+.#....",
        "..#..+.#....",
        "..#..+.#....",
        "..######....",
        "............",
        "............",
    };
    draw(painted);
    n = palette_flood(picture, W, H, STRIDE, 3, 2, 2, 4, &r);
    static const char *const paint_left[H] = {
        "............",
        "..######....",
        "..#+++.#....",
        "..#+++.#....",
        "..#+++.#....",
        "..######....",
        "............",
        "............",
    };
    CHECK(n == 6, "PAINT to the left of the painted pixels: %ld pixels, not 6", n);
    is(paint_left, "PAINT to the left");
    check_rect(&r, 3, 2, 2, 3, "PAINT to the left");
    n = palette_flood(picture, W, H, STRIDE, 6, 4, 2, 4, &r);
    CHECK(n == 3, "PAINT on the right: %ld pixels, not 3", n);
    n = palette_flood(picture, W, H, STRIDE, 2, 1, 2, 4, &r);
    CHECK(n == 0, "PAINT from the border changed %ld", n);
    n = palette_flood(picture, W, H, STRIDE, 4, 3, 2, 4, &r);
    CHECK(n == 0, "PAINT from the fill's colour changed %ld", n);
    // Outside, with the border: everything up to the box.
    n = palette_flood(picture, W, H, STRIDE, 11, 7, 2, 4, &r);
    CHECK(n == W * H - 30, "PAINT outside the box: %ld pixels", n);
}

// A display-sized picture: a comb whose teeth each take a seed.
static void test_large(void) {
    const unsigned w = 1920, h = 1080;
    uint8_t *big = calloc((size_t)w * h, 1);
    CHECK(big != NULL, "no memory for the picture");
    if (big == NULL) {
        return;
    }
    for (unsigned x = 1; x < w; x += 2) {
        for (unsigned y = 0; y + 1 < h; y++) {
            big[y * w + x] = 4;
        }
    }
    struct palette_rect r;
    long n = palette_flood(big, w, h, w, 0, 0, 7, PALETTE_NO_BORDER, &r);
    long want = (long)(w / 2) * h + w / 2;  // the gaps, and the bottom row's teeth
    CHECK(n == want, "the comb: %ld pixels, not %ld", n, want);
    check_rect(&r, 0, 0, (int)w, (int)h, "the comb");
    CHECK(big[0] == 7 && big[(h - 1) * w + 1] == 7 && big[1] == 4, "the comb's colours");
    memset(big, 0, (size_t)w * h);
    n = palette_flood(big, w, h, w, (int)w / 2, (int)h / 2, 1, PALETTE_NO_BORDER, &r);
    CHECK(n == (long)w * h, "the whole display: %ld pixels", n);
    free(big);
}

// Combining a mask's pixels into the picture, as BBC BASIC's GCOL actions
// plot: each operation, only where the mask is set, inside the rectangle,
// and the mask cleared there.
static void test_combine(void) {
    enum { CW = 6, CH = 3 };
    uint8_t pic[CW * CH], mask[CW * CH];
    static const struct {
        enum palette_op op;
        uint8_t value, want;
    } ops[] = {
        {PALETTE_SET, 0x05, 0x05}, {PALETTE_OR, 0x05, 0x0F},
        {PALETTE_AND, 0x05, 0x04}, {PALETTE_EOR, 0x05, 0x0B},
    };
    for (size_t k = 0; k < sizeof ops / sizeof ops[0]; k++) {
        memset(pic, 0x0E, sizeof pic);
        memset(mask, 0, sizeof mask);
        mask[1 * CW + 2] = 1;
        mask[1 * CW + 3] = 9;   // any colour but 0
        mask[0 * CW + 0] = 1;   // outside the rectangle: kept, and not plotted
        palette_combine(pic, mask, CW, 1, 1, 4, 2, ops[k].op, ops[k].value);
        CHECK(pic[1 * CW + 2] == ops[k].want && pic[1 * CW + 3] == ops[k].want,
              "op %d: %02x, not %02x", (int)ops[k].op, pic[1 * CW + 2], ops[k].want);
        CHECK(pic[1 * CW + 1] == 0x0E && pic[0] == 0x0E, "op %d: outside the mask", (int)ops[k].op);
        CHECK(mask[1 * CW + 2] == 0 && mask[1 * CW + 3] == 0 && mask[0] == 1,
              "op %d: the mask", (int)ops[k].op);
    }
    // EOR twice is nothing.
    memset(pic, 3, sizeof pic);
    memset(mask, 1, sizeof mask);
    palette_combine(pic, mask, CW, 0, 0, CW, CH, PALETTE_EOR, 6);
    memset(mask, 1, sizeof mask);
    palette_combine(pic, mask, CW, 0, 0, CW, CH, PALETTE_EOR, 6);
    CHECK(pic[0] == 3 && pic[CW * CH - 1] == 3, "EOR twice");
}

TEST_MAIN(test_vga, test_render, test_flood, test_large, test_combine)
