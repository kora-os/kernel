// SPDX-License-Identifier: GPL-3.0-or-later
//
// KoraOS standard handles and the console handler protocol; not a standard
// header. The libc uses it for its standard streams, libk's koraos.h exposes
// it to programs (console handlers among them), and the kernel mirrors
// struct std_handle (proc/task.h).
#ifndef _LIBC_CONSOLE_H
#define _LIBC_CONSOLE_H

// A program's standard input, output or error: the kernel console, one of
// its files, or a message port that a console handler serves.
#define STD_CONSOLE 0
#define STD_FILE 1  // value: an open fd of the program
#define STD_PORT 2  // value: a port id

struct std_handle {
    int kind;
    int value;
};

// What the libc sends to a console handler's port for a stream whose handle
// is STD_PORT: one packet per read or write, replied when it is done. The
// handler fills in `result`: bytes written or read (a read waits for at least
// one byte, as the console does), 0 at the end of input, or -1. It may use
// `buf` until it replies, and not after.
#define CON_WRITE 1
#define CON_READ 2
// The console's input mode, in `length`: CON_COOKED (lines, edited and
// echoed by the console, the default), CON_RAW (keys as typed, no echo) or
// CON_EVENTS (each key press as a struct con_key_event, below). `buf` is
// unused; `result` is 0, or -1 for a handler without the mode.
#define CON_MODE 3
#define CON_COOKED 0
#define CON_RAW 1
#define CON_EVENTS 2
// The console's font: a PSF2 font in `buf` (`length` bytes, which the
// handler copies before it replies), or `buf` NULL for its built-in font.
// The console resizes to the cells the font gives. `result` is 0, or -1: not
// a font it can use, too little memory, or a handler without fonts.
#define CON_FONT 4
// A bar outside the text grid, which loses a row for it: `buf` is a struct
// con_bar (the handler copies its text before it replies). `result` is 0, or
// -1 for a handler without bars.
#define CON_BAR 5
// ESC as a break: with `length` 1, the ESC key no longer reaches the
// console's programs; the handler sends the break signal (SIG_BREAK in
// libk) to the program that asked instead, until it asks for 0 or ends.
// `buf` is unused; `result` is 0, or -1 for a handler without the setting.
#define CON_ESC_BREAK 6
// The size of the console's screen: `buf` is a struct con_size, `length`
// its size. With a width and a height, the handler gives its screen that
// size and lays its text grid out again in it (the text stays, cut or
// padded), as for a font; with both 0 it changes nothing. Either way it
// writes back the screen's size now, its text grid's columns and rows
// (the bars' rows not counted) and the screen's id with the screen manager
// (libscreen), which other screens may send their keys to (KoraCLI's canvas
// does: screen_keys). `result` is 0, or -1: a size it
// cannot have, too little memory, or a handler without a screen.
#define CON_SIZE 7
// A row of the console's text grid read back, as its screen shows it now
// (the live grid, not the scrollback): `buf` is a struct con_row, `length`
// its size. The handler writes the row's text as UTF-8 into `text`, at most
// `size` bytes and only whole characters, no NUL, the blanks at its end
// left out unless the row wrapped; and answers the text's length, whether
// the row wrapped (text went on past its end into the next row, so the
// two are one line) and where the cursor is. Row -1 is the cursor's.
// `result` is 0, or -1: no such row, or a handler without a grid.
#define CON_ROW 8
// A panel over the text grid's last columns, as tall as the grid: `buf` is
// a struct con_panel, `length` its size. The handler copies the text and
// shows it from the panel's top left ('\n' a new line, escapes as on the
// grid), cut at the panel's edges; the grid's cells under the panel stay,
// and show again when it goes. NULL text, or 0 columns, takes it away. A
// copy of the text goes to the serial line when conlog is on, as the grid's.
// `result` is 0, or -1: too wide for the grid (which keeps 8 columns at
// least), too little memory, or a handler without a panel.
#define CON_PANEL 9

#define CON_BAR_TOP 0
#define CON_BAR_BOTTOM 1

struct con_bar {
    int which;           // CON_BAR_TOP or CON_BAR_BOTTOM
    const char *text;    // UTF-8, `length` bytes; NULL takes the bar away
    unsigned long length;
};

struct con_panel {
    int cols;            // its width, in the grid's columns
    const char *text;    // UTF-8, `length` bytes; NULL takes the panel away
    unsigned long length;
};

struct con_size {
    int width, height;   // the screen's, in pixels: asked for, and answered
    int cols, rows;      // the text grid's, answered
    int screen;          // the screen's id, answered
};

struct con_row {
    int row;                 // asked: 0 for the grid's top row, -1 for the cursor's
    int wrapped;             // answered: 1 if the row goes on in the next, else 0
    int cursor_col, cursor_row;  // answered: the cursor's position, 0 at the top left
    char *text;              // asked: where its text goes
    unsigned long size;      // asked: room there, in bytes
    unsigned long length;    // answered: the text's length, in bytes
};

// In CON_EVENTS mode a read gets whole events, oldest first, as many as fit
// (a read with room for none is refused with -1): each key pressed, with its
// position (a USB HID usage, KEY_* in libk), the modifiers held (INPUT_MOD_*)
// and the character it types under the layout (0 for none). Shift+PageUp and
// Shift+PageDown still scroll the console, and Ctrl+C is still its break.
struct con_key_event {
    unsigned int codepoint;
    unsigned short keycode;
    unsigned short modifiers;
};

struct con_packet {
    int op;               // CON_WRITE, CON_READ, CON_MODE... (above)
    long result;
    void *buf;
    unsigned long length;
};

// Set the input mode (CON_COOKED or CON_RAW) of the console handler that
// stdin is: 0, or -1 when stdin is the kernel console (always raw), a file,
// or a handler that has no modes.
int __con_mode(int mode);

// Set the font (CON_FONT) of the console handler that stdout is: 0, or -1
// when stdout is the kernel console, a file, or a handler that refuses it.
int __con_font(const void *font, unsigned long size);

// Set or take away a bar (CON_BAR) of the console handler that stdout is: 0,
// or -1 as for __con_font.
int __con_bar(int which, const char *text, unsigned long length);
int __con_panel(int cols, const char *text, unsigned long length);

// Resize (CON_SIZE) the screen of the console handler that stdout is to
// size->width by size->height pixels (both 0: leave it), and put its size,
// columns and rows in *size: 0, or -1 as for __con_font (*size as it was).
int __con_size(struct con_size *size);

// Read a row (CON_ROW) of the grid of the console handler that stdout is,
// after what was written to stdout before: row->row and the room at
// row->text asked, the rest answered. 0, or -1 as for __con_font, or for
// no such row.
int __con_row(struct con_row *row);

// Turn ESC as a break (CON_ESC_BREAK) on or off for the console handler that
// stdin is: 0, or -1 as for __con_mode.
int __con_esc_break(int on);

// Read up to `max` key events from the console handler that stdin is, in
// CON_EVENTS mode, waiting for one: how many, 0 at the end of input, or -1
// (stdin is not a handler, or not in that mode). Not through stdin's buffer:
// a program reading events does not read stdin otherwise.
long __con_events(struct con_key_event *events, unsigned long max);

#endif // _LIBC_CONSOLE_H
