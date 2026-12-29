/* The home computers' and PCs' screens: each a size, a number of colours,
 * its palette and the shape of its pixels, on an indexed screen
 * (libscreen/screen.h).
 *
 *   screen_t *s = screen_open_mode("mygame", screen_mode_named("vga"), 0);
 *   s->indexes[y * s->pitch + x] = 4;     colour 4 of 256
 *
 * A mode has the machine's sizes and colours, not its limits: any pixel may
 * have any of the colours (a ZX Spectrum's had two in each 8x8 cell), and
 * screen_palette() changes them to any other.
 *
 * The PCs' modes filled a 4:3 monitor, whatever their size: a pixel of
 * 320x200 is 5 wide to 6 tall. The other machines' were drawn for a PAL
 * television inside a border, with pixels nearly square, or nearly half or
 * twice as wide as tall: they have exactly those shapes here.
 */
#ifndef LIBSCREEN_MODES_H
#define LIBSCREEN_MODES_H

#include "libscreen/palette.h"
#include "libscreen/screen.h"

struct screen_mode {
    const char *name;                    /* "vga": screen_mode_named() */
    const char *title;                   /* "VGA, mode 13h" */
    unsigned width, height;              /* pixels */
    unsigned colours;                    /* 2 to 256: indexes 0 to colours - 1 */
    unsigned pixel_width, pixel_height;  /* a pixel's shape */
    const uint32_t *palette;             /* its colours, or NULL: VGA's first ones */
};

/* Mode `i` of the table, from 0; NULL past its end. */
const struct screen_mode *screen_mode(unsigned i);

/* The mode of that name (capitals or not), or NULL. */
const struct screen_mode *screen_mode_named(const char *name);

/* A mode's colours; the palette's others are black. */
void screen_mode_palette(const struct screen_mode *mode, uint32_t palette[PALETTE_SIZE]);

/* screen_open_mode's flags. */
#define SCREEN_SQUARE 1  /* square pixels, sharp but not the mode's shape */

/* Open an indexed screen of the mode's size, with its palette and its pixels'
 * shape (screen_pixel_shape changes that later). NULL as screen_open(), or
 * when `mode` is NULL. */
screen_t *screen_open_mode(const char *title, const struct screen_mode *mode, int flags);

#endif
