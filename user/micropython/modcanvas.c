// SPDX-License-Identifier: GPL-3.0-or-later
//
// The `_canvas` module: the palette surface KoraCLI's canvas draws on
// (project_doc/koracli-plan.md, step 5c), 8-bit colour indexes shown through
// a palette of 256 colours, VGA's to start with. MicroPython's framebuf
// draws the indexes; this shows them, sets the palette and flood fills,
// which framebuf has not. The pixel loops are C (user/libscreen/palette.c).
//
//   s = Surface(width, height)      indexes all 0, VGA's palette
//   s.width, s.height
//   s.buffer                        the indexes, a bytearray, row after row:
//                                   framebuf.FrameBuffer(s.buffer, s.width,
//                                   s.height, framebuf.GS8) draws on it
//   s.palette(i)                    colour i, an (r, g, b) tuple
//   s.palette(i, r, g, b)           colour i set
//   s.vga()                         VGA's palette again
//   s.flood(x, y, c[, border])      flood fill (palette.h): the rectangle
//                                   changed, (x, y, width, height), or None
//   s.combine(mask, x, y, w, h, op, value)
//                                   the pixels set in `mask` (a bytearray
//                                   of the surface's size) in a rectangle
//                                   set to value (op 0) or ORed, ANDed or
//                                   EORed with it (1 to 3), the mask
//                                   cleared there: BBC BASIC's GCOL actions
//   s.render(pixels, pitch[, x, y, w, h])
//                                   the indexes in a rectangle (all of them
//                                   by default) through the palette into
//                                   `pixels`, 32 bits each, 0x00RRGGBB,
//                                   `pitch` bytes a row
//   s.resize(width, height)         new indexes, all 0 (a new s.buffer)
//   s.damage(x, y, w, h)            a rectangle drawn: shown by flush(), or
//                                   by itself (autoshow)
//   s.flush()                       what was drawn shown: the rectangle, or
//                                   None when nothing was
//   s.autoshow([on])                whether what is drawn shows by itself,
//                                   at most 50 times a second (on at first)
//
// On KoraOS the surface also shows on a screen of its own size, which the
// screen manager scales to the display (libscreen/screen.h):
//
//   s.open([title])                 a screen, in front, black until shown
//   s.show([x, y, w, h])            a rectangle rendered there and shown
//   s.front()                       the screen brought to front
//   s.keys(id[, front])             its keys sent to screen `id`'s program
//                                   (screen_keys), 0 its own again; with
//                                   front=True a key brings that one to front
//   s.mouse()                       the mouse on the screen: (x, y, buttons),
//                                   or None before it has moved there
//   s.close()                       the screen closed (also when collected)
//
// What is drawn shows by itself when the program draws again 20 ms or more
// after the last time it showed, or while the VM runs or waits (hal.c calls
// canvas_poll), so a program need not call flush() or show().
#include <string.h>
#include <time.h>

#include "py/mperrno.h"
#include "py/runtime.h"

#include "../libscreen/palette.h"

#ifndef MICROPY_KORA_SCREEN
#define MICROPY_KORA_SCREEN (0)
#endif

#if MICROPY_KORA_SCREEN
#include "libscreen/screen.h"
#endif

// What is drawn shows by itself at most this often (autoshow), in µs: 50
// times a second.
#define CANVAS_FRAME_US 20000

// The sizes a surface may have: a screen's (libscreen/screen.h).
#define CANVAS_MIN_SIZE 8
#define CANVAS_MAX_WIDTH 4096
#define CANVAS_MAX_HEIGHT 2160

#if MICROPY_KORA_SCREEN
_Static_assert(CANVAS_MIN_SIZE == SCREEN_MIN_SIZE && CANVAS_MAX_WIDTH == SCREEN_MAX_WIDTH &&
               CANVAS_MAX_HEIGHT == SCREEN_MAX_HEIGHT, "a surface's sizes are a screen's");
#endif

typedef struct {
    mp_obj_base_t base;
    unsigned width, height;
    mp_obj_t buffer;  // a bytearray of width * height indexes
    uint32_t palette[PALETTE_SIZE];
    // What was drawn and not shown yet (damage), x1 and y1 past its end.
    bool dirty;
    unsigned dirty_x0, dirty_y0, dirty_x1, dirty_y1;
    bool autoshow;
#if MICROPY_KORA_SCREEN
    screen_t *screen;
    clock_t shown_at;
    bool moused;  // a mouse event has come: mouse_x, mouse_y and buttons are its
    int mouse_x, mouse_y, buttons;
#endif
} canvas_surface_t;

static void check_size(mp_int_t width, mp_int_t height) {
    if (width < CANVAS_MIN_SIZE || height < CANVAS_MIN_SIZE || width > CANVAS_MAX_WIDTH ||
        height > CANVAS_MAX_HEIGHT) {
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("%dx%d: not from %dx%d to %dx%d"),
                          (int)width, (int)height, CANVAS_MIN_SIZE, CANVAS_MIN_SIZE,
                          CANVAS_MAX_WIDTH, CANVAS_MAX_HEIGHT);
    }
}

// A bytearray of n zeros.
static mp_obj_t zeros(size_t n) {
    return mp_call_function_1(MP_OBJ_FROM_PTR(&mp_type_bytearray), mp_obj_new_int_from_uint(n));
}

static uint8_t *indexes_of(canvas_surface_t *s) {
    mp_buffer_info_t info;
    mp_get_buffer_raise(s->buffer, &info, MP_BUFFER_WRITE);
    return info.buf;
}

// Surface(width, height)
static mp_obj_t surface_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw,
                                 const mp_obj_t *args) {
    mp_arg_check_num(n_args, n_kw, 2, 2, false);
    mp_int_t width = mp_obj_get_int(args[0]), height = mp_obj_get_int(args[1]);
    check_size(width, height);
    canvas_surface_t *s = mp_obj_malloc_with_finaliser(canvas_surface_t, type);
    s->width = (unsigned)width;
    s->height = (unsigned)height;
    s->dirty = false;
    s->autoshow = true;
#if MICROPY_KORA_SCREEN
    s->screen = NULL;
    s->shown_at = 0;
    s->moused = false;
#endif
    s->buffer = zeros((size_t)width * (size_t)height);
    palette_vga(s->palette);
    return MP_OBJ_FROM_PTR(s);
}

static void surface_print(const mp_print_t *print, mp_obj_t self, mp_print_kind_t kind) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    (void)kind;
    mp_printf(print, "<Surface %ux%u>", s->width, s->height);
}

static void surface_attr(mp_obj_t self, qstr attr, mp_obj_t *dest) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    if (dest[0] != MP_OBJ_NULL) {
        return;  // read-only
    }
    if (attr == MP_QSTR_width) {
        dest[0] = MP_OBJ_NEW_SMALL_INT(s->width);
    } else if (attr == MP_QSTR_height) {
        dest[0] = MP_OBJ_NEW_SMALL_INT(s->height);
    } else if (attr == MP_QSTR_buffer) {
        dest[0] = s->buffer;
    } else {
        dest[1] = MP_OBJ_SENTINEL;  // the methods
    }
}

static uint8_t byte_of(mp_obj_t o, const char *what) {
    mp_int_t v = mp_obj_get_int(o);
    if (v < 0 || v > 255) {
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("%s %d: not from 0 to 255"), what,
                          (int)v);
    }
    return (uint8_t)v;
}

// palette(i) or palette(i, r, g, b)
static mp_obj_t surface_palette(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    uint8_t i = byte_of(args[1], "colour");
    if (n_args == 2) {
        uint32_t c = s->palette[i];
        mp_obj_t rgb[3] = {
            MP_OBJ_NEW_SMALL_INT(c >> 16 & 0xFF), MP_OBJ_NEW_SMALL_INT(c >> 8 & 0xFF),
            MP_OBJ_NEW_SMALL_INT(c & 0xFF),
        };
        return mp_obj_new_tuple(3, rgb);
    }
    if (n_args != 5) {
        mp_raise_TypeError(MP_ERROR_TEXT("palette(i) or palette(i, r, g, b)"));
    }
    uint32_t r = byte_of(args[2], "red"), g = byte_of(args[3], "green"),
             b = byte_of(args[4], "blue");
    s->palette[i] = r << 16 | g << 8 | b;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_palette_obj, 2, 5, surface_palette);

static mp_obj_t surface_vga(mp_obj_t self) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    palette_vga(s->palette);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(surface_vga_obj, surface_vga);

// flood(x, y, colour[, border])
static mp_obj_t surface_flood(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    mp_int_t x = mp_obj_get_int(args[1]), y = mp_obj_get_int(args[2]);
    uint8_t colour = byte_of(args[3], "colour");
    int border = n_args > 4 && args[4] != mp_const_none ? byte_of(args[4], "border")
                                                          : PALETTE_NO_BORDER;
    if (x < INT32_MIN || x > INT32_MAX || y < INT32_MIN || y > INT32_MAX) {
        return mp_const_none;  // far outside
    }
    struct palette_rect r;
    long n = palette_flood(indexes_of(s), s->width, s->height, s->width, (int)x, (int)y, colour,
                           border, &r);
    if (n < 0) {
        mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("no memory to fill"));
    }
    if (n == 0) {
        return mp_const_none;
    }
    mp_obj_t t[4] = {
        MP_OBJ_NEW_SMALL_INT(r.x), MP_OBJ_NEW_SMALL_INT(r.y), MP_OBJ_NEW_SMALL_INT(r.width),
        MP_OBJ_NEW_SMALL_INT(r.height),
    };
    return mp_obj_new_tuple(4, t);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_flood_obj, 4, 5, surface_flood);

// combine(mask, x, y, w, h, op, value): the pixels set in mask (a buffer of
// the surface's size) in the rectangle given ORed (op 1), ANDed (2) or
// EORed (3) with value, or set to it (0); the mask cleared there.
static mp_obj_t surface_combine(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    mp_buffer_info_t mask;
    mp_get_buffer_raise(args[1], &mask, MP_BUFFER_WRITE);
    if (mask.len < (size_t)s->width * s->height) {
        mp_raise_ValueError(MP_ERROR_TEXT("the mask is smaller than the surface"));
    }
    mp_int_t x = mp_obj_get_int(args[2]), y = mp_obj_get_int(args[3]);
    mp_int_t x1 = x + mp_obj_get_int(args[4]), y1 = y + mp_obj_get_int(args[5]);
    mp_int_t op = mp_obj_get_int(args[6]);
    if (op < PALETTE_SET || op > PALETTE_EOR) {
        mp_raise_ValueError(MP_ERROR_TEXT("op: not from 0 to 3"));
    }
    uint8_t value = byte_of(args[7], "value");
    x = x < 0 ? 0 : x;
    y = y < 0 ? 0 : y;
    x1 = x1 > (mp_int_t)s->width ? (mp_int_t)s->width : x1;
    y1 = y1 > (mp_int_t)s->height ? (mp_int_t)s->height : y1;
    if (x < x1 && y < y1) {
        palette_combine(indexes_of(s), mask.buf, s->width, (unsigned)x, (unsigned)y,
                        (unsigned)(x1 - x), (unsigned)(y1 - y), (enum palette_op)op, value);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_combine_obj, 8, 8, surface_combine);

// A rectangle from optional x, y, width, height arguments (all of the
// surface by default), clipped to it: 0 when nothing is left.
static int rect_of(canvas_surface_t *s, size_t n, const mp_obj_t *args, unsigned *rect) {
    mp_int_t x = 0, y = 0, w = s->width, h = s->height;
    if (n != 0 && n != 4) {
        mp_raise_TypeError(MP_ERROR_TEXT("a rectangle is x, y, width, height"));
    }
    if (n == 4) {
        x = mp_obj_get_int(args[0]);
        y = mp_obj_get_int(args[1]);
        w = mp_obj_get_int(args[2]);
        h = mp_obj_get_int(args[3]);
    }
    // Clipped without adding two large numbers: w + x with x negative, and
    // the room left, cannot overflow.
    if (w <= 0 || h <= 0 || x >= (mp_int_t)s->width || y >= (mp_int_t)s->height) {
        return 0;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (w <= 0 || h <= 0) {
        return 0;
    }
    if (w > (mp_int_t)s->width - x) {
        w = s->width - x;
    }
    if (h > (mp_int_t)s->height - y) {
        h = s->height - y;
    }
    rect[0] = (unsigned)x;
    rect[1] = (unsigned)y;
    rect[2] = (unsigned)w;
    rect[3] = (unsigned)h;
    return 1;
}

// render(pixels, pitch[, x, y, w, h])
static mp_obj_t surface_render(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    mp_buffer_info_t to;
    mp_get_buffer_raise(args[1], &to, MP_BUFFER_WRITE);
    mp_int_t pitch = mp_obj_get_int(args[2]);
    if (pitch < (mp_int_t)s->width * 4 || pitch % 4 != 0 || (uintptr_t)to.buf % 4 != 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("pixels are 32 bits, aligned, a whole row a pitch"));
    }
    if (to.len < (size_t)pitch * (s->height - 1) + s->width * 4) {
        mp_raise_ValueError(MP_ERROR_TEXT("the pixels are smaller than the surface"));
    }
    unsigned r[4];
    if (rect_of(s, n_args - 3, args + 3, r)) {
        palette_render(indexes_of(s), s->width, s->palette, to.buf, (size_t)pitch, r[0], r[1],
                       r[2], r[3]);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_render_obj, 3, 7, surface_render);

// Show what was drawn and not shown yet, where there is a screen: whether
// there was anything, its rectangle in r. Raises nothing (canvas_poll calls
// it from the VM).
static bool flush_surface(canvas_surface_t *s, unsigned *r) {
    if (!s->dirty) {
        return false;
    }
    s->dirty = false;
    r[0] = s->dirty_x0;
    r[1] = s->dirty_y0;
    r[2] = s->dirty_x1 - s->dirty_x0;
    r[3] = s->dirty_y1 - s->dirty_y0;
#if MICROPY_KORA_SCREEN
    if (s->screen != NULL && !screen_gone(s->screen)) {
        mp_buffer_info_t info;
        mp_get_buffer(s->buffer, &info, MP_BUFFER_READ);  // a bytearray: never fails
        palette_render(info.buf, s->width, s->palette, s->screen->pixels, s->screen->pitch,
                       r[0], r[1], r[2], r[3]);
        screen_damage(s->screen, (int)r[0], (int)r[1], (int)r[2], (int)r[3]);
        s->shown_at = clock();
    }
#endif
    return true;
}

#if MICROPY_KORA_SCREEN
// Whether it is time to show what was drawn (autoshow).
static bool due(canvas_surface_t *s) {
    return s->dirty && s->autoshow && s->screen != NULL &&
           clock() - s->shown_at >= CANVAS_FRAME_US;
}
#endif

static mp_obj_t rect_tuple(const unsigned *r) {
    mp_obj_t t[4] = {
        MP_OBJ_NEW_SMALL_INT(r[0]), MP_OBJ_NEW_SMALL_INT(r[1]), MP_OBJ_NEW_SMALL_INT(r[2]),
        MP_OBJ_NEW_SMALL_INT(r[3]),
    };
    return mp_obj_new_tuple(4, t);
}

// damage(x, y, w, h)
static mp_obj_t surface_damage(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    unsigned r[4];
    if (!rect_of(s, n_args - 1, args + 1, r)) {
        return mp_const_none;
    }
    if (!s->dirty) {
        s->dirty = true;
        s->dirty_x0 = r[0];
        s->dirty_y0 = r[1];
        s->dirty_x1 = r[0] + r[2];
        s->dirty_y1 = r[1] + r[3];
    } else {
        s->dirty_x0 = MIN(s->dirty_x0, r[0]);
        s->dirty_y0 = MIN(s->dirty_y0, r[1]);
        s->dirty_x1 = MAX(s->dirty_x1, r[0] + r[2]);
        s->dirty_y1 = MAX(s->dirty_y1, r[1] + r[3]);
    }
#if MICROPY_KORA_SCREEN
    if (due(s)) {
        flush_surface(s, r);
    }
#endif
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_damage_obj, 5, 5, surface_damage);

static mp_obj_t surface_flush(mp_obj_t self) {
    unsigned r[4];
    return flush_surface(MP_OBJ_TO_PTR(self), r) ? rect_tuple(r) : mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(surface_flush_obj, surface_flush);

// autoshow([on])
static mp_obj_t surface_autoshow(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    if (n_args == 1) {
        return mp_obj_new_bool(s->autoshow);
    }
    s->autoshow = mp_obj_is_true(args[1]);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_autoshow_obj, 1, 2, surface_autoshow);

#if MICROPY_KORA_SCREEN
// The surfaces with a screen, for canvas_poll. Not references: a surface
// collected is closed first (its finaliser), which takes it out.
#define CANVAS_OPEN_MAX 8
static canvas_surface_t *open_surfaces[CANVAS_OPEN_MAX];

static void opened(canvas_surface_t *s, bool open) {
    for (int i = 0; i < CANVAS_OPEN_MAX; i++) {
        if (open ? open_surfaces[i] == NULL : open_surfaces[i] == s) {
            open_surfaces[i] = open ? s : NULL;
            return;
        }
    }
}

// What was drawn on the surfaces with a screen, shown when due: the HAL
// calls this while the VM runs (every 10 ms), sleeps and waits for input.
void canvas_poll(void) {
    unsigned r[4];
    for (int i = 0; i < CANVAS_OPEN_MAX; i++) {
        canvas_surface_t *s = open_surfaces[i];
        if (s != NULL && due(s)) {
            flush_surface(s, r);
        }
    }
}

static screen_t *screen_of(canvas_surface_t *s) {
    if (s->screen == NULL) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("the surface has no screen: open() it"));
    }
    return s->screen;
}
#endif

// resize(width, height): the indexes, and the screen if it has one.
static mp_obj_t surface_resize(mp_obj_t self, mp_obj_t width_in, mp_obj_t height_in) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    mp_int_t width = mp_obj_get_int(width_in), height = mp_obj_get_int(height_in);
    check_size(width, height);
    mp_obj_t buffer = zeros((size_t)width * (size_t)height);
#if MICROPY_KORA_SCREEN
    if (s->screen != NULL && screen_resize(s->screen, (unsigned)width, (unsigned)height) != 0) {
        mp_raise_OSError(MP_ENOMEM);
    }
#endif
    s->buffer = buffer;
    s->width = (unsigned)width;
    s->height = (unsigned)height;
    // The new screen's pixels are black, and colour 0 may not be.
    s->dirty = true;
    s->dirty_x0 = s->dirty_y0 = 0;
    s->dirty_x1 = s->width;
    s->dirty_y1 = s->height;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_3(surface_resize_obj, surface_resize);

#if MICROPY_KORA_SCREEN
// open([title])
static mp_obj_t surface_open(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    const char *title = n_args > 1 ? mp_obj_str_get_str(args[1]) : "canvas";
    if (s->screen != NULL) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("the surface has a screen already"));
    }
    s->screen = screen_open_size(title, s->width, s->height);
    if (s->screen == NULL) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("no screen: no screen manager, or no memory"));
    }
    opened(s, true);
    s->moused = false;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_open_obj, 1, 2, surface_open);

// show([x, y, w, h])
static mp_obj_t surface_show(size_t n_args, const mp_obj_t *args) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(args[0]);
    screen_t *screen = screen_of(s);
    if (screen_gone(screen)) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("the screen manager has ended"));
    }
    unsigned r[4];
    if (rect_of(s, n_args - 1, args + 1, r)) {
        palette_render(indexes_of(s), s->width, s->palette, screen->pixels, screen->pitch, r[0],
                       r[1], r[2], r[3]);
        screen_damage(screen, (int)r[0], (int)r[1], (int)r[2], (int)r[3]);
        s->shown_at = clock();
    }
    if (n_args == 1) {
        s->dirty = false;  // all of it shown
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_show_obj, 1, 5, surface_show);

static mp_obj_t surface_front(mp_obj_t self) {
    screen_to_front(screen_of(MP_OBJ_TO_PTR(self)));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(surface_front_obj, surface_front);

// keys(id[, front])
static mp_obj_t surface_keys(size_t n_args, const mp_obj_t *args) {
    screen_t *screen = screen_of(MP_OBJ_TO_PTR(args[0]));
    int flags = n_args > 2 && mp_obj_is_true(args[2]) ? SCREEN_KEYS_FRONT : 0;
    if (screen_keys(screen, mp_obj_get_int(args[1]), flags) != 0) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("no such screen, or the manager has ended"));
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(surface_keys_obj, 2, 3, surface_keys);

// mouse(): the events that came, the last one's position and buttons. Keys
// that came too (none, once they go elsewhere) are dropped.
static mp_obj_t surface_mouse(mp_obj_t self) {
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    screen_t *screen = screen_of(s);
    struct input_event event;
    while (screen_event(screen, &event)) {
        if (event.type == INPUT_EVENT_MOUSE) {
            s->moused = true;
            s->mouse_x = event.x;
            s->mouse_y = event.y;
            s->buttons = event.buttons;
        }
    }
    if (!s->moused) {
        return mp_const_none;
    }
    mp_obj_t t[3] = {MP_OBJ_NEW_SMALL_INT(s->mouse_x), MP_OBJ_NEW_SMALL_INT(s->mouse_y),
                     MP_OBJ_NEW_SMALL_INT(s->buttons)};
    return mp_obj_new_tuple(3, t);
}
static MP_DEFINE_CONST_FUN_OBJ_1(surface_mouse_obj, surface_mouse);
#endif

// close(), and when collected.
static mp_obj_t surface_close(mp_obj_t self) {
#if MICROPY_KORA_SCREEN
    canvas_surface_t *s = MP_OBJ_TO_PTR(self);
    if (s->screen != NULL) {
        opened(s, false);
        screen_close(s->screen);
        s->screen = NULL;
    }
#else
    (void)self;
#endif
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(surface_close_obj, surface_close);

static const mp_rom_map_elem_t surface_locals_table[] = {
    { MP_ROM_QSTR(MP_QSTR_palette), MP_ROM_PTR(&surface_palette_obj) },
    { MP_ROM_QSTR(MP_QSTR_vga), MP_ROM_PTR(&surface_vga_obj) },
    { MP_ROM_QSTR(MP_QSTR_flood), MP_ROM_PTR(&surface_flood_obj) },
    { MP_ROM_QSTR(MP_QSTR_combine), MP_ROM_PTR(&surface_combine_obj) },
    { MP_ROM_QSTR(MP_QSTR_render), MP_ROM_PTR(&surface_render_obj) },
    { MP_ROM_QSTR(MP_QSTR_resize), MP_ROM_PTR(&surface_resize_obj) },
    { MP_ROM_QSTR(MP_QSTR_damage), MP_ROM_PTR(&surface_damage_obj) },
    { MP_ROM_QSTR(MP_QSTR_flush), MP_ROM_PTR(&surface_flush_obj) },
    { MP_ROM_QSTR(MP_QSTR_autoshow), MP_ROM_PTR(&surface_autoshow_obj) },
#if MICROPY_KORA_SCREEN
    { MP_ROM_QSTR(MP_QSTR_open), MP_ROM_PTR(&surface_open_obj) },
    { MP_ROM_QSTR(MP_QSTR_show), MP_ROM_PTR(&surface_show_obj) },
    { MP_ROM_QSTR(MP_QSTR_front), MP_ROM_PTR(&surface_front_obj) },
    { MP_ROM_QSTR(MP_QSTR_keys), MP_ROM_PTR(&surface_keys_obj) },
    { MP_ROM_QSTR(MP_QSTR_mouse), MP_ROM_PTR(&surface_mouse_obj) },
#endif
    { MP_ROM_QSTR(MP_QSTR_close), MP_ROM_PTR(&surface_close_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&surface_close_obj) },
};
static MP_DEFINE_CONST_DICT(surface_locals, surface_locals_table);

static MP_DEFINE_CONST_OBJ_TYPE(
    canvas_type_surface,
    MP_QSTR_Surface,
    MP_TYPE_FLAG_NONE,
    make_new, surface_make_new,
    print, surface_print,
    attr, surface_attr,
    locals_dict, &surface_locals
    );

static const mp_rom_map_elem_t canvas_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__canvas) },
    { MP_ROM_QSTR(MP_QSTR_Surface), MP_ROM_PTR(&canvas_type_surface) },
};
static MP_DEFINE_CONST_DICT(canvas_globals, canvas_globals_table);

const mp_obj_module_t canvas_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&canvas_globals,
};
MP_REGISTER_MODULE(MP_QSTR__canvas, canvas_module);
