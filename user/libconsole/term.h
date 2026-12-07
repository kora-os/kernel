// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "libconsole/con_base.h"

// Terminal model: a grid of character cells driven by an xterm-compatible
// escape-sequence parser (the subset the xterm-256color terminfo entry uses:
// cursor movement and addressing, erase/insert/delete, scroll margins, SGR with
// 16/256/true colour, alternate screen, save/restore cursor, tab stops, the DEC
// line-drawing charset, status reports) plus scrollback. It knows nothing about
// pixels: a renderer (libconsole/term_render.h) draws the rows it marks dirty.
//
// Part of the console library, which builds into the kernel and into user
// programs alike: what it needs from its host (memory, a way to answer status
// reports) comes in through term_host_t.

// Cursor shapes (DECSCUSR can change it at runtime; this is the default and what
// "CSI 0 SP q" resets to).
#define TERM_CURSOR_BLOCK 0
#define TERM_CURSOR_UNDERLINE 1
#define TERM_CURSOR_BAR 2
#ifndef TERM_DEFAULT_CURSOR
#define TERM_DEFAULT_CURSOR TERM_CURSOR_BLOCK
#endif

// Lines of history the kernel's screen terminal keeps above the screen (main
// screen only). Other terminals choose their own in term_init().
#ifndef TERM_SCROLLBACK_LINES
#define TERM_SCROLLBACK_LINES 1000
#endif

#define TERM_MAX_COLS 240  // 1920 / 8
#define TERM_MAX_ROWS 135  // 1080 / 8

// Default colours (0x00RRGGBB).
#define TERM_DEFAULT_FG 0x00ffffff
#define TERM_DEFAULT_BG 0x00000000

// Cell attributes the renderer draws.
#define TERM_ATTR_BOLD 0x01
#define TERM_ATTR_UNDERLINE 0x02
#define TERM_ATTR_REVERSE 0x04
#define TERM_ATTR_STRIKE 0x08
// Not drawn: on a row's last cell, text went on past it into the next row
// (an autowrap), so the two rows are one line (term_row_wrapped). Erasing
// the cell, or writing it again without wrapping, takes it away.
#define TERM_ATTR_WRAPPED 0x80

// The built-in font's symbols beyond ASCII (term_glyph()): the characters a
// cell may hold that it draws from these, through term_symbol().
enum {
    TERM_GLYPH_HLINE = 0x80,
    TERM_GLYPH_VLINE,
    TERM_GLYPH_ULCORNER,
    TERM_GLYPH_URCORNER,
    TERM_GLYPH_LLCORNER,
    TERM_GLYPH_LRCORNER,
    TERM_GLYPH_LTEE,
    TERM_GLYPH_RTEE,
    TERM_GLYPH_TTEE,
    TERM_GLYPH_BTEE,
    TERM_GLYPH_CROSS,
    TERM_GLYPH_CHECKER,
    TERM_GLYPH_BLOCK,
    TERM_GLYPH_DIAMOND,
    TERM_GLYPH_BULLET,
    TERM_GLYPH_DEGREE,
    TERM_GLYPH_PLUSMINUS,
    TERM_GLYPH_END
};

typedef struct {
    uint32_t fg;          // resolved 0x00RRGGBB
    uint32_t bg;
    uint32_t ch : 24;     // a Unicode code point
    uint32_t attr : 8;    // TERM_ATTR_*
} term_cell_t;

// A pen colour: the terminal default, a palette index (0..255), or 24-bit RGB.
typedef struct {
    uint8_t kind;  // TERM_COLOR_*
    uint32_t value;
} term_color_t;

#define TERM_COLOR_DEFAULT 0
#define TERM_COLOR_INDEX 1
#define TERM_COLOR_RGB 2

typedef struct {
    term_color_t fg;
    term_color_t bg;
    uint8_t attr;     // TERM_ATTR_* plus the unrendered ones below
} term_pen_t;

// What a terminal needs from whoever runs it.
typedef struct {
    // Memory for the cell buffers, `bytes` long, or NULL if there is none. It
    // need not be zeroed. It lives as long as the terminal, unless a resize
    // replaces it (then `free` gets it back).
    void *(*alloc)(void *ctx, size_t bytes);
    // The terminal's answers to status requests (cursor position, device
    // attributes, size), which a real terminal sends back as if typed. May be
    // NULL: the answers are dropped.
    void (*reply)(void *ctx, const char *bytes, size_t length);
    void *ctx;  // passed to all three
    // Give back buffers that term_resize() replaced. May be NULL: they are
    // kept, as by a host that never resizes (the kernel's).
    void (*free)(void *ctx, void *buffer);
} term_host_t;

// State saved by DECSC / CSI s and restored by DECRC / CSI u.
typedef struct {
    uint32_t col, row;
    bool wrap_pending;
    bool origin_mode;
    term_pen_t pen;
    uint8_t charset[2];
    uint8_t gl;
} term_saved_cursor_t;

// One screen's worth of lines plus (for the main screen) history, as a ring:
// screen row 0 is ring line `top`, history lines sit just before it.
typedef struct {
    term_cell_t *cells;     // total_lines * cols
    uint32_t total_lines;   // rows + history capacity
    uint32_t top;           // ring index of screen row 0
    uint32_t history;       // history lines currently held
    term_saved_cursor_t saved;
} term_buffer_t;

typedef struct {
    term_host_t host;
    uint32_t cols, rows;
    term_buffer_t main_buf, alt_buf;
    term_buffer_t *buf;     // the screen being shown: &main_buf or &alt_buf

    // Cursor. wrap_pending: a glyph was written in the last column and the
    // next one wraps first (xterm's deferred autowrap).
    uint32_t col, row;
    bool wrap_pending;
    bool cursor_visible;
    uint8_t cursor_style;   // TERM_CURSOR_*

    term_pen_t pen;
    uint8_t charset[2];     // G0/G1: 'B' ASCII or '0' DEC special graphics
    uint8_t gl;             // which of G0/G1 is active (SI/SO)
    uint32_t last_glyph;    // the last character printed, for REP

    // Modes.
    bool autowrap;          // DECAWM
    bool origin_mode;       // DECOM
    bool insert_mode;       // IRM
    bool newline_mode;      // LNM
    uint32_t margin_top, margin_bottom;  // DECSTBM, inclusive
    bool tab_stops[TERM_MAX_COLS];

    // Scrollback view: how many lines back from the live screen is shown.
    uint32_t view_offset;

    // Rows the renderer must redraw.
    bool dirty[TERM_MAX_ROWS];

    // Parser.
    uint8_t state;
    uint32_t params[16];
    uint32_t nparams;
    char private_marker;    // '?', '>', '=' or '<' after CSI, or 0
    char intermediate;      // e.g. ' ' in DECSCUSR, '!' in DECSTR
    bool colon;             // ':' separators seen (SGR 38:2::r:g:b form)
    uint8_t charset_slot;   // which G-set an ESC ( / ESC ) designates
    uint32_t utf8_cp;
    uint32_t utf8_min;      // the least code point its length may encode
    uint8_t utf8_left;
} term_t;

// Size the grid, at most TERM_MAX_COLS by TERM_MAX_ROWS, with up to `history`
// lines of scrollback, and allocate its buffers through `host->alloc`. With
// too little memory for the scrollback the terminal gets none. Returns 0 if
// even the screens do not fit.
int term_init(term_t *t, uint32_t cols, uint32_t rows, uint32_t history,
              const term_host_t *host);

// Size the grid again (as term_init clamps it), keeping what it shows: each
// line keeps its left part, a narrower grid cutting it and a wider one
// padding it with blanks. A grid with fewer rows keeps the cursor's line and
// the lines with text above it, at the bottom; the lines it pushes off the
// top go to the scrollback. The scrollback keeps its capacity (or, short of
// memory, has none). The alternate screen is cut and padded the same way. The
// margins, the view and the pending wrap are reset. Returns 0, with the
// terminal as it was, when the new buffers do not fit.
int term_resize(term_t *t, uint32_t cols, uint32_t rows);

// Feed one byte of output.
void term_putc(term_t *t, char c);

// Move the scrollback view by `delta` lines (positive = further back). Clamped.
void term_scroll_view(term_t *t, int delta);

// The cell shown at screen position (row, col), taking the scrollback view into
// account.
const term_cell_t *term_view_cell(const term_t *t, uint32_t row, uint32_t col);

// Whether screen row `row` of the live screen goes on in the next: text
// written past its last column wrapped there. false for a row off the grid.
bool term_row_wrapped(const term_t *t, uint32_t row);

// The text of screen row `row` of the live screen (not the scrollback view),
// in UTF-8, at most `size` bytes and only whole characters, with no NUL: its
// length. The blanks at the end are left out, unless the row wrapped
// (term_row_wrapped), when they are part of the line. 0 for a row off the
// grid.
size_t term_row_text(const term_t *t, uint32_t row, char *out, size_t size);

// Whether the cursor should be drawn (visible and the view is live).
bool term_cursor_shown(const term_t *t);

// 8x8 bitmap (MSB = leftmost pixel) for a TERM_GLYPH_* code.
const uint8_t *term_glyph(uint8_t code);

// The Unicode code point a TERM_GLYPH_* code stands for (U+2500 for
// TERM_GLYPH_HLINE...), for fonts that name their glyphs by code point.
uint32_t term_glyph_codepoint(uint8_t code);

// The built-in symbol that stands for a code point: a TERM_GLYPH_* code (the
// heavy, double and rounded box-drawing lines all stand for the single
// ones), ' ' for a no-break space, or 0 when none does.
uint8_t term_symbol(uint32_t cp);
