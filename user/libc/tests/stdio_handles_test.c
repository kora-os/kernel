// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host tests of the standard streams on the program's standard handles
// (src/stdio/handle.c): the console, a file, or a console handler's port, as
// the fake kernel's handler hands them out. The handler also plays the console
// handler: a packet put on its port is served at once and its reply waits on
// the reply port. Each case makes the libc ask again (__stdio_std_ready).

#include "test.h"

#include <_libc/console.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "fake_syscall.h"
#include "stdio_impl.h"
#include "syscall.h"

int isatty(int fd);

#define HANDLER_PORT 5
#define PORT_REPLY 2
#define PORT_RETURNED 3

static struct std_handle handles[3];
static int have_handles;  // 0: the kernel knows no standard handles
static unsigned asked;

// The console handler.
static char shown[512];
static size_t shown_len;
static const char *typed;  // what a CON_READ hands out, a byte at a time per request
static unsigned packets, writes, reads, modes, reply_ports;
static long last_mode = -1, mode_result;
// CON_FONT packets: how many, the last one's buffer and length, and the
// text shown before it came.
static unsigned fonts;
static const void *font_buf;
static unsigned long font_length;
static char shown_before_font[64];
static int handler_gone, return_unhandled;
// CON_BAR and CON_ESC_BREAK packets, and the key events a read hands out
// (CON_EVENTS) when there are any.
static unsigned bars, esc_breaks;
static struct con_bar last_bar;
static struct con_panel last_panel;
static int panels;
static unsigned long last_esc;
// CON_SIZE packets: the size asked for, and the screen's size the handler
// answers with.
static unsigned sizes;
static struct con_size asked_size, screen_size = {640, 480, 0, 0, 0};
// CON_ROW packets: how many, and the row asked for.
static unsigned rows_read;
static struct con_row asked_row;
static struct con_key_event ready_events[3];
static unsigned events_ready;
static unsigned long events_read_length;
static struct {
    void *msg;
    int reply;
} pending;

struct port_received {
    void *msg;
    int kind;
    int sender;
};

static long kernel(long number, long a0, long a1, long a2, long a3) {
    (void)a3;
    switch (number) {
    case SYS_STD_HANDLES:
        asked++;
        if (!have_handles) {
            return -1;
        }
        memcpy((void *)a0, handles, sizeof handles);
        return 0;
    case SYS_PORT_CREATE:
        CHECK(a0 == 0, "reply ports are anonymous");
        return 100 + (long)reply_ports++;
    case SYS_PORT_DELETE:
        return 0;
    case SYS_PORT_PUT: {
        if (handler_gone || a0 != HANDLER_PORT) {
            return -1;
        }
        CHECK(pending.msg == NULL, "one packet at a time per reply port");
        struct con_packet *p = (struct con_packet *)a1;
        packets++;
        if (!return_unhandled) {
            if (p->op == CON_WRITE) {
                writes++;
                memcpy(shown + shown_len, p->buf, p->length);
                shown_len += p->length;
                shown[shown_len] = '\0';
                p->result = (long)p->length;
            } else if (p->op == CON_READ && events_ready > 0) {
                reads++;
                events_read_length = p->length;
                unsigned n = 0;
                while (n < events_ready && (n + 1) * sizeof(struct con_key_event) <= p->length) {
                    ((struct con_key_event *)p->buf)[n] = ready_events[n];
                    n++;
                }
                events_ready = 0;
                p->result = (long)(n * sizeof(struct con_key_event));
            } else if (p->op == CON_READ) {
                reads++;
                size_t n = 0;
                while (n < p->length && typed[n]) {
                    n++;
                }
                memcpy(p->buf, typed, n);
                typed += n;
                p->result = (long)n;
            } else if (p->op == CON_MODE) {
                modes++;
                CHECK(p->buf == NULL, "a mode packet carries no buffer");
                last_mode = (long)p->length;
                p->result = mode_result;
            } else if (p->op == CON_BAR) {
                bars++;
                CHECK(p->length == sizeof(struct con_bar), "a bar packet carries a struct con_bar");
                last_bar = *(const struct con_bar *)p->buf;
                memcpy(shown_before_font, shown, shown_len + 1);
                p->result = mode_result;
            } else if (p->op == CON_PANEL) {
                panels++;
                CHECK(p->length == sizeof(struct con_panel),
                      "a panel packet carries a struct con_panel");
                last_panel = *(const struct con_panel *)p->buf;
                p->result = mode_result;
            } else if (p->op == CON_ESC_BREAK) {
                esc_breaks++;
                CHECK(p->buf == NULL, "an ESC packet carries no buffer");
                last_esc = p->length;
                p->result = mode_result;
            } else if (p->op == CON_SIZE) {
                sizes++;
                CHECK(p->length == sizeof(struct con_size), "a size packet carries a struct con_size");
                struct con_size *size = p->buf;
                asked_size = *size;
                memcpy(shown_before_font, shown, shown_len + 1);
                if (mode_result == 0 && (size->width != 0 || size->height != 0)) {
                    screen_size = *size;
                }
                *size = screen_size;
                size->cols = screen_size.width / 8;
                size->rows = screen_size.height / 8;
                size->screen = 3;
                p->result = mode_result;
            } else if (p->op == CON_ROW) {
                rows_read++;
                CHECK(p->length == sizeof(struct con_row), "a row packet carries a struct con_row");
                struct con_row *row = p->buf;
                asked_row = *row;
                memcpy(shown_before_font, shown, shown_len + 1);
                if (mode_result == 0) {
                    row->length = row->size < 4 ? row->size : 4;
                    memcpy(row->text, "line", row->length);
                    row->wrapped = 1;
                    row->cursor_col = 7;
                    row->cursor_row = 2;
                }
                p->result = mode_result;
            } else if (p->op == CON_FONT) {
                fonts++;
                font_buf = p->buf;
                font_length = p->length;
                memcpy(shown_before_font, shown, shown_len + 1);
                p->result = mode_result;
            }
        }
        pending.msg = p;
        pending.reply = (int)a2;
        return 0;
    }
    case SYS_PORT_WAIT: {
        struct port_received *out = (struct port_received *)a1;
        CHECK(pending.msg != NULL && pending.reply == a0, "the packet comes back to its reply port");
        out->msg = pending.msg;
        out->kind = return_unhandled ? PORT_RETURNED : PORT_REPLY;
        out->sender = 9;
        pending.msg = NULL;
        return 1;
    }
    default:
        return -1;
    }
}

// The start-up state, before the libc has asked.
static void reset(void) {
    for (int i = 0; i < 3; i++) {
        FILE *f = __stdio_standard(i);
        fflush(f);
        clearerr(f);
        f->fd = i;
        f->port = 0;
        f->reply = 0;
        f->rpos = f->rlen = 0;
        f->ungot = EOF;
        f->mode = i == 2 ? _IONBF : _IOLBF;
    }
    __stdio_std_ready = 0;
    fake_reset_console();
    fake_reset_files();
    fake_set_handler(kernel);
    have_handles = 0;
    asked = 0;
    shown_len = 0;
    shown[0] = '\0';
    packets = writes = reads = modes = reply_ports = fonts = 0;
    font_buf = NULL;
    font_length = 0;
    last_mode = -1;
    mode_result = 0;
    handler_gone = return_unhandled = 0;
    pending.msg = NULL;
}

static void set(int i, int kind, int value) {
    handles[i] = (struct std_handle){kind, value};
}

static int open_file(const char *path, int flags) {
    return (int)__syscall2(SYS_OPEN, (long)path, flags);
}

static void test_console(void) {
    reset();
    CHECK(printf("hi\n") == 3 && strcmp(fake_output(1, NULL), "hi\n") == 0,
          "with no standard handles from the kernel, stdout is the console");
    CHECK(asked == 1, "the kernel is asked on the first I/O");
    printf("again\n");
    fputs("err\n", stderr);
    CHECK(asked == 1, "and only once");
    CHECK(isatty(0) && isatty(1) && isatty(2), "the console is a console");
    errno = 0;
    CHECK(!isatty(3) && errno == EBADF && !isatty(-1), "other numbers are not");

    reset();
    have_handles = 1;
    set(0, STD_CONSOLE, 0);
    set(1, STD_CONSOLE, 0);
    set(2, STD_CONSOLE, 0);
    CHECK(isatty(1) && asked == 1, "isatty asks the kernel too");
    CHECK(printf("x\n") == 2 && strcmp(fake_output(1, NULL), "x\n") == 0, "console handles");
}

static void test_files(void) {
    reset();
    have_handles = 1;
    int out = open_file("out.txt", 0x101 | 0x200);  // O_WRONLY | O_CREAT | O_TRUNC
    CHECK(out >= 3, "open an output file");
    set(0, STD_CONSOLE, 0);
    set(1, STD_FILE, out);
    set(2, STD_CONSOLE, 0);
    printf("one\n");
    printf("two\n");
    size_t len = 99;
    CHECK(fake_file_data("out.txt", &len) != NULL && len == 0 && fake_writes(1) == 0,
          "stdout to a file is fully buffered: nothing written after two lines");
    fputs("on the console\n", stderr);
    CHECK(strcmp(fake_output(2, NULL), "on the console\n") == 0, "stderr stays the console");
    errno = 0;
    CHECK(!isatty(1) && errno == ENOTTY && isatty(0) && isatty(2), "a file is not a console");
    CHECK(fflush(stdout) == 0, "flush");
    const char *data = fake_file_data("out.txt", &len);
    CHECK(len == 8 && memcmp(data, "one\ntwo\n", 8) == 0, "the lines land in the file");

    reset();
    have_handles = 1;
    fake_put_file("in.txt", "hello\nworld\n", 12);
    int in = open_file("in.txt", 0);
    set(0, STD_FILE, in);
    set(1, STD_CONSOLE, 0);
    set(2, STD_CONSOLE, 0);
    char line[32];
    CHECK(fgets(line, sizeof line, stdin) != NULL && strcmp(line, "hello\n") == 0 &&
              fgets(line, sizeof line, stdin) != NULL && strcmp(line, "world\n") == 0,
          "stdin reads from a file");
    CHECK(fgets(line, sizeof line, stdin) == NULL && feof(stdin), "to its end");
    CHECK(__stdio_standard(0)->mode == _IOFBF, "a file stdin is read ahead a buffer at a time");

    // The caller's own buffering wins over the default for a file.
    reset();
    have_handles = 1;
    out = open_file("out.txt", 0x101 | 0x200);
    set(0, STD_CONSOLE, 0);
    set(1, STD_FILE, out);
    set(2, STD_CONSOLE, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);
    printf("line\n");
    data = fake_file_data("out.txt", &len);
    CHECK(len == 5, "setvbuf before the first output overrides the default (%zu)", len);
}

static void test_console_handler(void) {
    reset();
    have_handles = 1;
    set(0, STD_PORT, HANDLER_PORT);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_PORT, HANDLER_PORT);
    CHECK(printf("abc") == 3 && packets == 0, "a handler's stdout is line buffered");
    CHECK(printf("def\n") == 4 && packets == 1 && writes == 1 && strcmp(shown, "abcdef\n") == 0,
          "a line goes to the handler in one write packet");
    CHECK(fake_writes(1) == 0, "nothing reaches the kernel console");
    fputs("E", stderr);
    CHECK(packets == 2 && strcmp(shown, "abcdef\nE") == 0, "stderr goes to the handler at once");
    CHECK(reply_ports == 2, "one reply port per stream, made on first use (%u)", reply_ports);
    printf("more\n");
    CHECK(reply_ports == 2, "and kept");
    CHECK(isatty(0) && isatty(1) && isatty(2), "a handler is a console");

    typed = "yes\nno";
    char line[16];
    CHECK(fgets(line, sizeof line, stdin) != NULL && strcmp(line, "yes\n") == 0,
          "stdin reads from the handler");
    CHECK(reads == 4, "a byte per read request, as from the console (%u)", reads);
    CHECK(reply_ports == 3, "stdin has a reply port of its own");

    // A handler that is gone, or returns a packet unhandled: an I/O error.
    handler_gone = 1;
    errno = 0;
    CHECK(printf("lost\n") == -1 && ferror(stdout) && errno == EIO,
          "a write to a vanished handler fails with EIO");
    handler_gone = 0;
    clearerr(stdout);
    return_unhandled = 1;
    errno = 0;
    CHECK(fputs("x", stderr) == EOF && ferror(stderr) && errno == EIO,
          "a returned packet fails with EIO");
    return_unhandled = 0;
}

// freopen replaces a standard stream's handle, even before its first use.
static void test_freopen(void) {
    reset();
    have_handles = 1;
    set(0, STD_CONSOLE, 0);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_CONSOLE, 0);
    CHECK(freopen("log.txt", "w", stdout) == stdout, "freopen stdout before any output");
    printf("to the file\n");
    fflush(stdout);
    size_t len = 0;
    const char *data = fake_file_data("log.txt", &len);
    CHECK(packets == 0 && len == 12 && memcmp(data, "to the file\n", 12) == 0,
          "the file, not the handler, gets the output");

    reset();
    have_handles = 1;
    set(1, STD_PORT, HANDLER_PORT);
    printf("x\n");
    CHECK(packets == 1 && reply_ports == 1, "a handler's stdout");
    CHECK(freopen("log.txt", "w", stdout) == stdout, "freopen it");
    printf("y\n");
    fflush(stdout);
    CHECK(packets == 1, "the handler gets nothing more");
    fclose(stdout);
}

static void test_modes(void) {
    reset();
    CHECK(__con_mode(CON_RAW) == -1 && packets == 0, "the kernel console has no modes");
    reset();
    have_handles = 1;
    set(0, STD_FILE, open_file("modes.txt", 0x102));  // O_RDWR | O_CREAT
    set(1, STD_CONSOLE, 0);
    set(2, STD_CONSOLE, 0);
    CHECK(__con_mode(CON_RAW) == -1 && packets == 0, "nor has a file");
    reset();
    have_handles = 1;
    set(0, STD_PORT, HANDLER_PORT);
    set(1, STD_CONSOLE, 0);
    set(2, STD_CONSOLE, 0);
    CHECK(__con_mode(CON_RAW) == 0 && modes == 1 && last_mode == CON_RAW,
          "a handler's stdin gets a CON_MODE packet");
    CHECK(__con_mode(CON_COOKED) == 0 && modes == 2 && last_mode == CON_COOKED, "and back");
    mode_result = -1;
    CHECK(__con_mode(CON_RAW) == -1, "a handler without modes refuses");
    mode_result = 0;
    handler_gone = 1;
    CHECK(__con_mode(CON_RAW) == -1, "a handler that is gone");
}

// Bars go to stdout's handler; ESC as a break and the key events to stdin's.
static void test_bars_and_events(void) {
    reset();
    CHECK(__con_bar(CON_BAR_TOP, "x", 1) == -1 && __con_esc_break(1) == -1 &&
              __con_panel(20, "x", 1) == -1 && __con_events(ready_events, 3) == -1 &&
              packets == 0,
          "the kernel console has no bars, no panel, no ESC setting and no events");
    reset();
    have_handles = 1;
    set(0, STD_PORT, HANDLER_PORT);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_CONSOLE, 0);
    bars = esc_breaks = 0;
    printf("first");
    static const char text[] = "PY | F1 Help";
    CHECK(__con_bar(CON_BAR_BOTTOM, text, strlen(text)) == 0 && bars == 1 &&
              last_bar.which == CON_BAR_BOTTOM && last_bar.text == text &&
              last_bar.length == strlen(text),
          "a CON_BAR packet with the bar, its text in place");
    CHECK(strcmp(shown_before_font, "first") == 0, "what was written before is shown first");
    CHECK(__con_bar(CON_BAR_TOP, NULL, 0) == 0 && bars == 2 && last_bar.text == NULL,
          "NULL takes a bar away");
    panels = 0;
    static const char help[] = "Help: dir";
    CHECK(__con_panel(24, help, strlen(help)) == 0 && panels == 1 && last_panel.cols == 24 &&
              last_panel.text == help && last_panel.length == strlen(help),
          "a CON_PANEL packet with its width, its text in place");
    CHECK(__con_panel(0, NULL, 0) == 0 && panels == 2 && last_panel.text == NULL,
          "NULL takes the panel away");
    CHECK(__con_esc_break(1) == 0 && esc_breaks == 1 && last_esc == 1, "ESC as a break, on");
    CHECK(__con_esc_break(0) == 0 && esc_breaks == 2 && last_esc == 0, "and off");
    ready_events[0] = (struct con_key_event){0, 0x3E, 0};
    ready_events[1] = (struct con_key_event){'x', 0x1B, 0x02};
    ready_events[2] = (struct con_key_event){0, 0x29, 0};
    events_ready = 3;
    struct con_key_event got[2];
    CHECK(__con_events(got, 2) == 2 && events_read_length == sizeof got &&
              got[0].keycode == 0x3E && got[1].codepoint == 'x' && got[1].modifiers == 0x02,
          "a read of events, as many as there is room for");
    CHECK(__con_events(got, 0) == -1, "room for none is refused here");
    mode_result = -1;
    CHECK(__con_bar(CON_BAR_TOP, "x", 1) == -1 && __con_esc_break(1) == -1 &&
              __con_panel(20, "x", 1) == -1,
          "a handler that refuses them");
    mode_result = 0;
}

static void test_fonts(void) {
    static const char psf[] = "a font";
    reset();
    CHECK(__con_font(psf, 6) == -1 && packets == 0, "the kernel console has no fonts");
    reset();
    have_handles = 1;
    set(0, STD_PORT, HANDLER_PORT);
    set(1, STD_FILE, open_file("fonts.txt", 0x102));  // O_RDWR | O_CREAT
    set(2, STD_CONSOLE, 0);
    CHECK(__con_font(psf, 6) == -1 && packets == 0, "a file stdout has none, a handler's stdin aside");
    reset();
    have_handles = 1;
    set(0, STD_CONSOLE, 0);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_CONSOLE, 0);
    printf("before");
    CHECK(__con_font(psf, 6) == 0 && fonts == 1 && font_buf == psf && font_length == 6,
          "a handler's stdout gets a CON_FONT packet with the font, in place");
    CHECK(strcmp(shown_before_font, "before") == 0, "what was written before is shown first");
    CHECK(__con_font(NULL, 0) == 0 && fonts == 2 && font_buf == NULL && font_length == 0,
          "NULL: the built-in font");
    mode_result = -1;
    CHECK(__con_font(psf, 6) == -1, "a handler that refuses it");
    mode_result = 0;
    handler_gone = 1;
    CHECK(__con_font(psf, 6) == -1, "a handler that is gone");
}

// The size goes to stdout's handler, and its answer comes back.
static void test_sizes(void) {
    reset();
    struct con_size size = {320, 200, 0, 0, 0};
    CHECK(__con_size(&size) == -1 && packets == 0 && size.width == 320,
          "the kernel console has no screen to size");
    reset();
    have_handles = 1;
    set(0, STD_CONSOLE, 0);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_CONSOLE, 0);
    sizes = 0;
    size = (struct con_size){0, 0, 0, 0, 0};
    printf("asked");
    CHECK(__con_size(&size) == 0 && sizes == 1 && asked_size.width == 0 &&
              asked_size.height == 0 && size.width == 640 && size.height == 480 &&
              size.cols == 80 && size.rows == 60 && size.screen == 3,
          "0x0 asks the screen's size, the grid's and the screen's id");
    CHECK(strcmp(shown_before_font, "asked") == 0, "what was written before is shown first");
    size = (struct con_size){320, 200, 0, 0, 0};
    CHECK(__con_size(&size) == 0 && sizes == 2 && asked_size.width == 320 &&
              asked_size.height == 200 && size.width == 320 && size.height == 200 &&
              size.cols == 40 && size.rows == 25,
          "a size asked for, and the screen's new size back");
    mode_result = -1;
    size = (struct con_size){1, 1, 0, 0, 0};
    CHECK(__con_size(&size) == -1 && size.width == 1 && size.height == 1 && size.cols == 0,
          "refused: the size stays what was asked");
    mode_result = 0;
    handler_gone = 1;
    CHECK(__con_size(&size) == -1, "a handler that is gone");
}

// A row read back from stdout's handler, after what was written before.
static void test_rows(void) {
    reset();
    char text[8];
    struct con_row row = {0, 0, 0, 0, text, sizeof text, 0};
    CHECK(__con_row(&row) == -1 && packets == 0, "the kernel console has no grid to read");
    reset();
    have_handles = 1;
    set(0, STD_CONSOLE, 0);
    set(1, STD_PORT, HANDLER_PORT);
    set(2, STD_CONSOLE, 0);
    rows_read = 0;
    printf("written");
    row = (struct con_row){-1, 9, 9, 9, text, sizeof text, 9};
    CHECK(__con_row(&row) == 0 && rows_read == 1 && asked_row.row == -1 &&
              asked_row.text == text && asked_row.size == sizeof text && asked_row.length == 0 &&
              asked_row.wrapped == 0,
          "the row and the room asked for, nothing else");
    CHECK(row.length == 4 && memcmp(text, "line", 4) == 0 && row.wrapped == 1 &&
              row.cursor_col == 7 && row.cursor_row == 2 && row.text == text,
          "the handler's answer back");
    CHECK(strcmp(shown_before_font, "written") == 0, "what was written before is on the grid first");
    mode_result = -1;
    row = (struct con_row){99, 0, 0, 0, text, sizeof text, 0};
    CHECK(__con_row(&row) == -1 && row.row == 99 && row.length == 0, "refused: as asked");
    mode_result = 0;
    handler_gone = 1;
    CHECK(__con_row(&row) == -1, "a handler that is gone");
}

TEST_MAIN(test_console, test_files, test_console_handler, test_modes, test_fonts,
          test_bars_and_events, test_sizes, test_rows, test_freopen)  // last: it closes stdout
