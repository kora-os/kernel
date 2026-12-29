/* libscreen: screens of the screen manager (userland's screens.c), as AmigaOS
 * Intuition's OpenScreen().
 *
 * A screen is a pixel buffer, 32 bits per pixel, that the program opening
 * it allocates and draws into; the manager only reads it. It is as large as
 * the display, or of a size of its own (screen_open_size, screen_resize),
 * as an Amiga's screens had modes of their own: the manager scales it to
 * the display, its aspect kept and centred between black bands, by a whole
 * factor when it fits twice or more (pixel art stays sharp). After drawing,
 * the program says which rectangle changed; when its screen is in front, the
 * manager copies that rectangle to the display: to the buffer not shown, which
 * the display shows from the next frame on, so a picture is never seen half
 * copied. A program that shows a picture after another is so held to the
 * display's rate; screen_frames() gives it a signal at every frame, to draw
 * one picture each.
 *
 * An indexed screen (screen_open_indexed) has a byte a pixel instead, a
 * colour's number from 0 to 255, and a palette of 256 colours that says what
 * each number shows, as a VGA's mode 13h or an Amiga's screens did: the
 * manager looks every pixel up as it copies it. A new palette
 * (screen_palette) changes what is on the screen at once, without the
 * program drawing it again: colour cycling and fades cost it nothing.
 * Only one screen is in front: Meta+M (Command or the Windows key, with M)
 * brings the next one there, and the keys go to the program whose screen is
 * in front, as events (<libk/koraos.h>'s struct input_event), or to another
 * screen's program that the screen sends them to (screen_keys).
 *
 * The manager draws the mouse pointer over the front screen, and its
 * program gets the mouse's events too (INPUT_EVENT_MOUSE): x and y are the
 * pointer's position on the screen, in the screen's own pixels however it is
 * scaled, its nearest edge when the pointer is on a band
 * (INPUT_FLAG_ABSOLUTE is not set), with the buttons held and the wheel's turn. Moves the program has not
 * taken yet are merged: it gets where the pointer is, not every step.
 *
 *   screen_t *s = screen_open("mydemo");   NULL: no screen manager runs
 *   ... draw into s->pixels (s->width x s->height, s->pitch bytes a row) ...
 *   screen_damage(s, 0, 0, s->width, s->height);
 *   for (;;) {
 *       sig_wait(screen_signal(s) | other signals);
 *       struct input_event event;
 *       while (screen_event(s, &event)) { ... }
 *       if (screen_gone(s)) { ... the manager ended: stop ... }
 *   }
 *   screen_close(s);
 *
 * Either side may end, crashed or not, and neither ever writes into the
 * other's memory, so neither is left writing into memory freed: there is no
 * memory protection to catch it. The pixels are the program's own. The
 * events come as messages from the manager on the screen's own port, in the
 * manager's memory, which the kernel keeps until they are replied. A
 * program's screens close when it ends; when the manager ends, its screens
 * are gone (screen_gone), and the screen's signal says so.
 */
#ifndef LIBSCREEN_SCREEN_H
#define LIBSCREEN_SCREEN_H

#include "libk/koraos.h"
#include "libscreen/palette.h"

/* The manager's public message port. */
#define SCREENS_PORT "screens"

/* Events one message carries. */
#define SCREEN_BATCH 32

#define SCREEN_TITLE_MAX 32

/* The sizes a screen may have, in pixels. */
#define SCREEN_MIN_SIZE 8
#define SCREEN_MAX_WIDTH 4096
#define SCREEN_MAX_HEIGHT 2160

/* The largest side of a pixel's shape (screen_pixel_shape). */
#define SCREEN_MAX_SHAPE 64

/* Key and mouse events for a screen's program: a message from the manager,
 * in its memory, on the screen's port. The program reads them and replies. */
struct screen_events {
    int count;
    struct input_event events[SCREEN_BATCH];
};

/* A program's request to the manager, a message on its port (in the
 * program's memory) that the manager replies to once it is done. */
#define SCREEN_OPEN 1    /* title, pixels or indexes and palette, width, height, pitch, port in;
                            screen, id, pid out */
#define SCREEN_DAMAGE 2  /* screen, x, y, width, height in */
#define SCREEN_FRONT 3   /* screen in */
#define SCREEN_CLOSE 4   /* screen in */
#define SCREEN_LEND 5    /* nothing in: the sender borrows the display and keys */
#define SCREEN_RETURN 6  /* nothing in: the sender returns them */
#define SCREEN_RESIZE 7  /* screen, pixels or indexes, width, height, pitch in: its new pixels */
#define SCREEN_KEYS 8    /* screen, id, flags in: where its keys go (screen_keys) */
#define SCREEN_WATCH_FOCUS 9  /* screen in */
#define SCREEN_PALETTE 10     /* screen in: its palette has changed */
#define SCREEN_SHAPE 11       /* screen, width, height in: its pixels' shape */

/* A screen event only. Release all held keys when this arrives. */
#define SCREEN_EVENT_FOCUS_LOST 4

/* SCREEN_KEYS's flags. */
#define SCREEN_KEYS_FRONT 1  /* a key pressed brings the other screen to front */

struct screen_request {
    int op;
    int result;          /* 0, or -1: set by the manager before its reply */
    void *screen;        /* the manager's name for the screen */
    int id;
    int pid;             /* SCREEN_OPEN: the manager's, to watch for its end */
    int x, y, width, height;
    int flags;           /* SCREEN_KEYS */
    unsigned pitch;      /* bytes a row */
    unsigned *pixels;    /* the program's: a 32-bit screen's */
    unsigned char *indexes;    /* or an indexed screen's */
    const unsigned *palette;   /* and its PALETTE_SIZE colours (SCREEN_OPEN) */
    int port;            /* where the screen's events go */
    const char *title;
};

/* The program's side of a screen. */
typedef struct screen_handle {
    unsigned width, height;
    unsigned pitch;                /* bytes a row */
    unsigned *pixels;              /* this program's memory: 0x00RRGGBB a pixel */
    unsigned char *indexes;        /* or, on an indexed screen (pixels NULL), a byte a pixel */
    unsigned *palette;             /* and the colours they show: read only, screen_palette */
    int id;
    void *screen;                  /* the manager's name for it */
    int manager;                   /* its port, and its pid */
    int manager_pid;
    int reply_port;
    int event_port;
    int bit;                       /* the signal events and the manager's end set */
    struct screen_events *batch;   /* events taken and not all read: the manager's */
    int next;                      /* the next one of them */
    int gone;                      /* the manager has ended */
    int damage_out;                /* screen_damage_start: not done yet */
    int damage_signals;            /* its end sets the screen's signal */
    unsigned frames;               /* screen_frames: its signal's mask, or 0 */
    struct screen_request request;
} screen_t;

/* Open a screen titled `title`, as large as the display, put it in front,
 * and make the calling thread the one its events signal. NULL when no
 * screen manager runs, or it refused, or there is no memory. */
screen_t *screen_open(const char *title);

/* screen_open() with a size of its own, `width` by `height` pixels (both 0:
 * the display's), from SCREEN_MIN_SIZE to SCREEN_MAX_WIDTH by
 * SCREEN_MAX_HEIGHT. */
screen_t *screen_open_size(const char *title, unsigned width, unsigned height);

/* An indexed screen: `indexes` instead of `pixels`, a byte a pixel (`pitch`
 * bytes a row), all 0, with VGA's palette (palette_vga). The same sizes as
 * screen_open_size(). */
screen_t *screen_open_indexed(const char *title, unsigned width, unsigned height);

/* Colours `first` to `first + count - 1` of an indexed screen's palette are
 * now `colours` (0x00RRGGBB, as many), and the screen shows them: returns
 * once they are copied, as screen_damage() does. The program changes its
 * palette this way only, never by writing into s->palette, which the manager
 * reads. 0, or -1: not an indexed screen, colours past the palette's 256, or
 * the manager ended. */
int screen_palette(screen_t *s, unsigned first, unsigned count, const unsigned *colours);

/* The shape of the screen's pixels, `width` to `height` (1 to
 * SCREEN_MAX_SHAPE each): 1, 1 is square, as every screen's are at first; 5, 6
 * is a VGA's 320x200, whose pixels were taller than wide on a 4:3 monitor.
 * The manager scales the screen to the display by it: with whole blocks of
 * the display's pixels when some have that shape (to a sixteenth) and fill
 * most of it, else as large as fits, so that pixels differ a little in size.
 * It shows at once, and stays when the screen is resized. The home computers'
 * and PCs' screens are in libscreen/modes.h. 0, or -1: out of range, or the
 * manager ended. */
int screen_pixel_shape(screen_t *s, unsigned width, unsigned height);

/* Give the screen a new size (both 0: the display's): new pixels, black,
 * which the program draws again; the old ones are freed. 0, or -1 with the
 * screen as it was: a size out of range, no memory, or the manager ended. */
int screen_resize(screen_t *s, unsigned width, unsigned height);
/* (An indexed screen's new indexes are all 0, its palette kept.) */

/* The signal mask that the screen's events, and the manager's end, set. */
unsigned screen_signal(const screen_t *s);

/* Take the oldest event for the screen, a key's or the mouse's: 1, or 0
 * when there is none. */
int screen_event(screen_t *s, struct input_event *event);

/* Whether the manager has ended: the screen is gone, nothing more shows and
 * no key comes. Close it then (or carry on without it). */
int screen_gone(screen_t *s);

/* The rectangle drawn since the last call (clipped to the screen): the
 * manager copies it if the screen is in front, and the display shows it from
 * the next frame on. Returns once it is copied, so the program may draw the
 * next picture: at once, or at the next frame when the display does not yet
 * show the last one. */
void screen_damage(screen_t *s, int x, int y, int width, int height);

/* screen_damage() without the wait, for a program with more to do than draw
 * (a console takes its programs' text meanwhile): the screen's signal is set
 * once the rectangle is copied, and until screen_damage_done() says so the
 * program does not draw into the screen's pixels. One at a time: 0, or -1
 * when the last is not done or the manager ended.
 * screen_damage_done(): 1, or 0 while it is not. screen_damage_wait() waits
 * for it, as every other call on the screen does by itself. */
int screen_damage_start(screen_t *s, int x, int y, int width, int height);
int screen_damage_done(screen_t *s);
void screen_damage_wait(screen_t *s);

/* A signal of its own at every frame of the display, for the calling thread
 * (on), or none any more: 0, or -1 when there is no signal left. An
 * animation draws a picture at each:
 *
 *   screen_frames(s, 1);
 *   for (;;) {
 *       unsigned got = sig_wait(screen_signal(s) | screen_frame_signal(s));
 *       if (got & screen_frame_signal(s)) { ... draw, screen_damage() ... }
 *       ... events, screen_gone() ...
 *   }
 *
 * Frames a program is too slow for are missed, not queued: display_state()
 * counts them. */
int screen_frames(screen_t *s, int on);
unsigned screen_frame_signal(const screen_t *s);

/* Bring the screen to front. */
void screen_to_front(screen_t *s);

/* Send the keys typed while the screen is in front to the program of
 * screen `id` instead, as if typed on that screen (0: to this one's own
 * program again); the mouse's events stay this screen's. With
 * SCREEN_KEYS_FRONT in `flags`, a key pressed (not a modifier alone) brings
 * screen `id` to front first. KoraCLI's canvas sends its keys to KoraCLI's
 * console this way (ESC, Ctrl+C and the program's reads keep working), and
 * at the prompt a key brings KoraCLI back. When this screen closes in front,
 * screen `id` comes to front; when screen `id` closes, the keys are this
 * screen's again. 0, or -1: no screen `id` is open, it is this one, or the
 * manager ended. */
int screen_keys(screen_t *s, int id, int flags);

/* Ask for SCREEN_EVENT_FOCUS_LOST when this screen stops receiving keys.
 * Returns -1 if the manager cannot enable it. */
int screen_watch_focus(screen_t *s);

/* Close the screen (if the manager still runs) and free it: its pixels (or
 * indexes and palette) and the handle. */
void screen_close(screen_t *s);

/* Borrow the display and the keyboard from the screen manager, as a program
 * that drives them itself does (fb_claim, input_claim): the manager gives
 * them back to the kernel's console, and the program claims them from there.
 * Screens stay open out of sight, and no screen opens meanwhile. They go back
 * to the manager when the program calls screens_return(), after giving up
 * its own claims, or ends. 0, or -1: no screen manager runs, or it has lent
 * them already. */
int screens_borrow(void);
int screens_return(void);

#endif
