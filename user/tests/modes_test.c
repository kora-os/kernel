// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host tests of the table of modes (user/libscreen/modes.c), and of what
// screen_open_mode asks the screen manager (screen.c's requests, answered
// here by a stand-in): an indexed screen of the mode's size, its pixels'
// shape unless they are to be square, its colours.

#include "test.h"

#include <string.h>

#include "fake_syscall.h"
#include "libscreen/modes.h"

#define MANAGER_PORT 3
#define MANAGER_PID 2

static int manager_runs, refuse_op, asked[SCREEN_SHAPE + 1], next_port, next_bit;
static int the_screen, shape_width, shape_height, open_width, open_height;
static uint32_t shown[PALETTE_SIZE];
static const uint32_t *program_palette;
static struct screen_request *last;

static long kernel(long number, long a0, long a1, long a2, long a3) {
    (void)a2;
    (void)a3;
    switch (number) {
    case SYS_PORT_FIND:
        return manager_runs ? MANAGER_PORT : -1;
    case SYS_PORT_CREATE:
        return ++next_port;
    case SYS_SIG_ALLOC:
        return next_bit++;
    case SYS_PORT_DELETE:
    case SYS_PORT_SIGNAL:
    case SYS_SIG_FREE:
    case SYS_SIG_ON_END:
        return 0;
    case SYS_PORT_PUT:
        CHECK(a0 == MANAGER_PORT, "requests go to the manager");
        last = (struct screen_request *)a1;
        asked[last->op]++;
        last->result = last->op == refuse_op ? -1 : 0;
        if (last->op == SCREEN_OPEN) {
            CHECK(last->indexes != NULL && last->pixels == NULL, "a mode is an indexed screen");
            open_width = last->width;
            open_height = last->height;
            program_palette = last->palette;
            last->screen = &the_screen;
            last->id = 1;
            last->pid = MANAGER_PID;
        } else if (last->op == SCREEN_SHAPE) {
            shape_width = last->width;
            shape_height = last->height;
        } else if (last->op == SCREEN_PALETTE) {
            memcpy(shown, program_palette, sizeof(shown));
        }
        return 0;
    case SYS_PORT_WAIT:
        *(struct port_message *)a1 = (struct port_message){last, PORT_REPLY, 1};
        return 1;
    default:
        return -1;
    }
}

static void reset(void) {
    fake_set_handler(kernel);
    manager_runs = 1;
    refuse_op = 0;
    memset(asked, 0, sizeof(asked));
    memset(shown, 0xEE, sizeof(shown));
    next_port = MANAGER_PORT;
    next_bit = 8;
    shape_width = shape_height = open_width = open_height = 0;
}

static void test_table(void) {
    unsigned count = 0;
    for (const struct screen_mode *m; (m = screen_mode(count)) != NULL; count++) {
        CHECK(m->width >= SCREEN_MIN_SIZE && m->width <= 640 && m->height >= SCREEN_MIN_SIZE &&
                  m->height <= 480 && m->colours >= 2 && m->colours <= PALETTE_SIZE,
              "%s: %ux%u in %u", m->name, m->width, m->height, m->colours);
        CHECK(m->pixel_width >= 1 && m->pixel_width <= SCREEN_MAX_SHAPE && m->pixel_height >= 1 &&
                  m->pixel_height <= SCREEN_MAX_SHAPE,
              "%s's pixels %u:%u", m->name, m->pixel_width, m->pixel_height);
        CHECK(screen_mode_named(m->name) == m, "%s is found by its name, which no other has",
              m->name);
        // A PC's modes fill a 4:3 monitor; no picture is far from it.
        unsigned long wide = 3ul * m->width * m->pixel_width;
        unsigned long tall = 4ul * m->height * m->pixel_height;
        int pc = strncmp(m->name, "cga", 3) == 0 || strncmp(m->name, "ega", 3) == 0 ||
                 strncmp(m->name, "vga", 3) == 0;
        CHECK(pc ? wide == tall : wide * 10 >= tall * 9 && wide * 4 <= tall * 5,
              "%s's shape: %lu to %lu", m->name, wide, tall);

        uint32_t p[PALETTE_SIZE];
        memset(p, 0xEE, sizeof(p));
        screen_mode_palette(m, p);
        int ok = 1, two = 0;
        for (unsigned i = 0; i < PALETTE_SIZE; i++) {
            ok &= p[i] <= 0xFFFFFF && (i < m->colours || p[i] == 0);
            two |= p[i] != p[0];
        }
        CHECK(ok && two, "%s's colours, black past its %u", m->name, m->colours);
    }
    CHECK(count == 15 && screen_mode(count + 1) == NULL, "%u modes", count);
    CHECK(screen_mode_named("VGA") == screen_mode_named("vga") &&
              screen_mode_named("Amiga-Hi")->width == 640,
          "capitals or not");
    CHECK(screen_mode_named("") == NULL && screen_mode_named("vg") == NULL &&
              screen_mode_named("vga-") == NULL && screen_mode_named("vgax") == NULL,
          "no part of a name, and nothing more than it");
}

static void test_palettes(void) {
    uint32_t p[PALETTE_SIZE], vga[PALETTE_SIZE];
    palette_vga(vga);
    screen_mode_palette(screen_mode_named("vga"), p);
    CHECK(memcmp(p, vga, sizeof(p)) == 0, "VGA's 256");
    screen_mode_palette(screen_mode_named("ega"), p);
    CHECK(memcmp(p, vga, 16 * sizeof(*p)) == 0 && p[6] == 0xAA5500 && p[17] == 0,
          "EGA's 16, brown among them");
    screen_mode_palette(screen_mode_named("cga"), p);
    CHECK(p[1] == 0x55FFFF && p[2] == 0xFF55FF && p[3] == 0xFFFFFF, "CGA's cyan and magenta");
    screen_mode_palette(screen_mode_named("bbc2"), p);
    CHECK(p[1] == 0xFF0000 && p[3] == 0xFFFF00 && p[9] == p[1] && p[15] == p[7],
          "the BBC's, its flashing ones steady");
    screen_mode_palette(screen_mode_named("spectrum"), p);
    CHECK(p[2] == 0xD70000 && p[10] == 0xFF0000 && p[8] == 0, "the Spectrum's, and bright");
    screen_mode_palette(screen_mode_named("amiga"), p);
    int digits = 1;
    for (int i = 0; i < 32; i++) {
        digits &= ((p[i] >> 4) & 0x0F0F0F) == (p[i] & 0x0F0F0F);
    }
    CHECK(digits && p[31] == 0xFFFFFF, "the Amiga's are of its 4096");
}

static void test_open(void) {
    reset();
    size_t pages = fake_pages_live();
    screen_t *s = screen_open_mode("game", screen_mode_named("vga"), 0);
    CHECK(s != NULL && s->indexes != NULL && s->pitch == 320 && open_width == 320 &&
              open_height == 200 && shape_width == 5 && shape_height == 6 && shown[4] == 0xAA0000,
          "VGA's mode 13h: its size, its pixels' shape and its colours");
    CHECK(screen_pixel_shape(s, 1, 1) == 0 && shape_width == 1 && shape_height == 1,
          "square afterwards");
    int before = asked[SCREEN_SHAPE];
    CHECK(screen_pixel_shape(s, 0, 1) == -1 && screen_pixel_shape(s, 1, 0) == -1 &&
              screen_pixel_shape(s, SCREEN_MAX_SHAPE + 1, 1) == -1 &&
              screen_pixel_shape(s, 1, SCREEN_MAX_SHAPE + 1) == -1 &&
              asked[SCREEN_SHAPE] == before,
          "shapes out of range are refused, nothing sent");
    screen_close(s);

    reset();
    s = screen_open_mode("game", screen_mode_named("c64-multi"), SCREEN_SQUARE);
    CHECK(s != NULL && open_width == 160 && asked[SCREEN_SHAPE] == 0 && shown[2] == 0x813338 &&
              shown[16] == 0,
          "square from the start: no shape asked for");
    screen_close(s);

    reset();
    CHECK(screen_open_mode("game", NULL, 0) == NULL && asked[SCREEN_OPEN] == 0, "no such mode");
    manager_runs = 0;
    CHECK(screen_open_mode("game", screen_mode(0), 0) == NULL, "no manager");
    for (int op = SCREEN_PALETTE; op <= SCREEN_SHAPE; op++) {
        reset();
        refuse_op = op;
        CHECK(screen_open_mode("game", screen_mode(0), 0) == NULL && asked[SCREEN_CLOSE] == 1,
              "a manager that refuses request %d: the screen is closed again", op);
    }
    fake_flush_freed_runs();
    CHECK(fake_pages_live() <= pages + 16, "the screens' pixels are freed (%zu pages, %zu before)",
          fake_pages_live(), pages);
}

TEST_MAIN(test_table, test_palettes, test_open)
