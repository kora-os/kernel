/* Palette surfaces: pictures of 8-bit colour indexes, one byte a pixel,
 * shown through a palette of 256 colours, as a VGA's mode 13h, an Amiga's
 * or a BBC Micro's screens were. KoraCLI's canvas is one (MicroPython's
 * framebuf draws its indexes, the `_canvas` module shows them); this is the
 * part with no system calls, built into the unix port too.
 *
 *   uint32_t palette[PALETTE_SIZE];
 *   palette_vga(palette);                     VGA's 256 colours
 *   ... draw indexes into `indexes` (width x height, `stride` bytes a row) ...
 *   palette_render(indexes, stride, palette, s->pixels, s->pitch, x, y, w, h);
 *
 * Colours are 0x00RRGGBB, as a screen's pixels (libscreen/screen.h).
 */
#ifndef LIBSCREEN_PALETTE_H
#define LIBSCREEN_PALETTE_H

#include <stddef.h>
#include <stdint.h>

#define PALETTE_SIZE 256

/* VGA's default palette in mode 13h: the 16 EGA colours (0 to 15), 16
 * greys (16 to 31), 24 hues in three brightnesses by three saturations (32
 * to 247) and black (248 to 255). The VGA's 6-bit levels are widened to
 * 8 bits by repeating their top bits (63 is 0xFF, 42 is 0xAA). */
void palette_vga(uint32_t palette[PALETTE_SIZE]);

/* The rectangle x, y, width, height of `indexes` (`stride` bytes a row)
 * through `palette` into `pixels` (`pitch` bytes a row, the same size of
 * picture): the caller has clipped it. */
void palette_render(const uint8_t *indexes, size_t stride, const uint32_t palette[PALETTE_SIZE],
                    uint32_t *pixels, size_t pitch, unsigned x, unsigned y, unsigned width,
                    unsigned height);

struct palette_rect {
    int x, y, width, height;
};

/* No border for palette_flood: it fills the start's colour. */
#define PALETTE_NO_BORDER (-1)

/* Flood fill from x, y with `colour`, through the pixels that touch it
 * across an edge (not a corner):
 *   - with no border (PALETTE_NO_BORDER), those of the start's colour, as
 *     BBC BASIC's FILL does on the background;
 *   - with a border colour, those of neither the border's colour nor the
 *     fill's, as GW-BASIC's PAINT does (what is painted already stops it).
 * The pixels changed: their number, with the rectangle around them in
 * `changed` (0 and an empty rectangle when the start is outside, or cannot
 * be filled); -1 when memory ran out, with what was filled until then. */
long palette_flood(uint8_t *indexes, unsigned width, unsigned height, size_t stride, int x, int y,
                   uint8_t colour, int border, struct palette_rect *changed);

/* palette_combine's operations, BBC BASIC's GCOL actions: the colour set,
 * or ORed, ANDed or EORed into what is there. */
enum palette_op { PALETTE_SET, PALETTE_OR, PALETTE_AND, PALETTE_EOR };

/* Each pixel of the rectangle x, y, width, height of `indexes` whose byte
 * in `mask` (the same size of picture, `stride` bytes a row) is not 0,
 * combined with `value` by `op`; the mask's bytes are cleared. A shape is
 * drawn into the mask first (in any colour but 0), so a pixel it covers
 * twice changes once. The caller has clipped the rectangle. */
void palette_combine(uint8_t *indexes, uint8_t *mask, size_t stride, unsigned x, unsigned y,
                     unsigned width, unsigned height, enum palette_op op, uint8_t value);

#endif
