// SPDX-License-Identifier: GPL-3.0-or-later
//
// The `_kora` module: KoraOS from Python, in C. Programs import `kora`
// (sys:python/kora.py), which takes all of this and adds what is better in
// Python: run(), capture(), status and the cmd wrappers.
//
//   uptime(), volumes(), assigns()   the system (KoraCLI step 0b)
//   key()                            the next key press, in mode(EVENTS): a
//                                    (char, key, modifiers) tuple; Ctrl+C or
//                                    ESC as a break raise KeyboardInterrupt
//   mode([m])                        the console's input mode: COOKED, RAW or
//                                    EVENTS
//   bar(which, text)                 a bar (TOP or BOTTOM) above or below the
//                                    console's grid; None takes it away
//   panel(cols, text)                a panel over the grid's last columns;
//                                    None takes it away
//   esc_break(on)                    ESC as a break (KeyboardInterrupt) for us
//   size()                           the console's (columns, rows), or None
//   repl()                           MicroPython's own REPL, until Ctrl+D
//   execute(argv, ...)               a program run, its output captured or
//                                    not, or started in the background
//   reap()                           background jobs that ended
//   wait(pid)                        one's end waited for, and reaped
//   serve_jobs(on)                   background jobs' output to us, held
//   job_output()                     what they wrote since: (pid, str) each
//   jobs_shown()                     and it has been printed
//   waiting()                        the jobs whose stdin waits for fg
//   fg(pid)                          one in front until it ends
//   kill(pid)                        end a program
//   assign(name[, target])           set an assign, or (no target) remove it
//   peek(a), peek16, peek32, peek64  memory: a byte, or a 16, 32 or 64-bit
//   poke(a, v), poke16, ...          number (little-endian), read or written
//   call(code, *args)                machine code run, x0 to x7 in, x0 back
//   address(buf)                     where a buffer's bytes are
//   machine()                        the board and the memory map
//   Fault                            the exception a fault in them raises
//   sound_info()                     the sound device: (rate, voices,
//                                    notes, outputs), or None
//   sound_play(voice, wave, pitch,   a note queued on a voice (the synth
//              volume, ms, flags     module's sound() wraps it)
//              [, sync])
//   sound_voice(v)                   the notes on voice v
//
// The console parts are KoraCLI's (step 1b, on step 1a's console); running
// programs is step 1c; memory and machine code are step 4b; sound, 5h.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "libk/koraos.h"
#include "py/mperrno.h"
#include "py/objexcept.h"
#include "py/objstr.h"
#include "py/mphal.h"
#include "py/runtime.h"
#include "shared/runtime/pyexec.h"

// A fixed-size field's text: up to its NUL, or all of it.
static mp_obj_t field_str(const char *s, size_t size) {
    const char *end = memchr(s, '\0', size);
    return mp_obj_new_str(s, end != NULL ? (size_t)(end - s) : size);
}

// uptime(): seconds since boot, a float.
static mp_obj_t kora_uptime(void) {
    return mp_obj_new_float((mp_float_t)clock() / CLOCKS_PER_SEC);
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_uptime_obj, kora_uptime);

// volumes(): a (device, label, boot, read_only) tuple for each volume, as the
// shell's `volumes` lists them.
static mp_obj_t kora_volumes(void) {
    mp_obj_t list = mp_obj_new_list(0, NULL);
    struct volume_info v;
    for (unsigned i = 0; volume_info(i, &v) == 1; i++) {
        mp_obj_t items[4] = {
            field_str(v.device, sizeof v.device),
            field_str(v.label, sizeof v.label),
            mp_obj_new_bool(v.flags & VOLUME_BOOT),
            mp_obj_new_bool(v.flags & VOLUME_READ_ONLY),
        };
        mp_obj_list_append(list, mp_obj_new_tuple(4, items));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_volumes_obj, kora_volumes);

// assigns(): a (name, target, fixed) tuple for each assign, as `assign`
// lists them; a fixed one (sys:) cannot be changed or removed.
static mp_obj_t kora_assigns(void) {
    mp_obj_t list = mp_obj_new_list(0, NULL);
    static struct assign_info a;  // 4 KB of target: kept off the stack
    for (unsigned i = 0; assign_info(i, &a) == 1; i++) {
        mp_obj_t items[3] = {
            field_str(a.name, sizeof a.name),
            field_str(a.target, sizeof a.target),
            mp_obj_new_bool(a.flags & ASSIGN_IMMUTABLE),
        };
        mp_obj_list_append(list, mp_obj_new_tuple(3, items));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_assigns_obj, kora_assigns);

static void check(int result) {
    if (result != 0) {
        mp_raise_OSError(MP_EINVAL);
    }
}

// key(wait=True, output=False): the next key press, waiting for it;
// key(False) gives None when no key has come, and key(True, True) None when
// background jobs wrote something meanwhile (job_output() has it).
static mp_obj_t kora_key(size_t n_args, const mp_obj_t *args) {
    struct con_key_event event;
    int got = kora_read_key(&event, n_args == 0 || mp_obj_is_true(args[0]),
                            n_args > 1 && mp_obj_is_true(args[1]));
    if (got == -3 || got == -4) {
        return mp_const_none;
    }
    if (got == -1) {
        mp_raise_type(&mp_type_KeyboardInterrupt);
    }
    if (got == 0) {
        mp_raise_type(&mp_type_EOFError);
    }
    if (got < 0) {
        mp_raise_OSError(MP_EINVAL);  // not a console, or not in EVENTS mode
    }
    // The character as a str of one code point (UTF-8 inside).
    char utf8[4];
    size_t n = 0;
    uint32_t c = event.codepoint;
    if (c >= 0xD800 && c < 0xE000) {
        c = 0;  // a surrogate is no character
    }
    if (c == 0) {
    } else if (c < 0x80) {
        utf8[n++] = (char)c;
    } else if (c < 0x800) {
        utf8[n++] = (char)(0xC0 | (c >> 6));
        utf8[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        utf8[n++] = (char)(0xE0 | (c >> 12));
        utf8[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x110000) {
        utf8[n++] = (char)(0xF0 | (c >> 18));
        utf8[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
        utf8[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[n++] = (char)(0x80 | (c & 0x3F));
    }
    mp_obj_t ch = mp_obj_new_str(utf8, n);
    mp_obj_t items[3] = {ch, MP_OBJ_NEW_SMALL_INT(event.keycode),
                         MP_OBJ_NEW_SMALL_INT(event.modifiers)};
    return mp_obj_new_tuple(3, items);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(kora_key_obj, 0, 2, kora_key);

static mp_obj_t kora_mode(size_t n_args, const mp_obj_t *args) {
    if (n_args == 0) {
        return MP_OBJ_NEW_SMALL_INT(kora_console_get_mode());
    }
    check(kora_console_mode(mp_obj_get_int(args[0])));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(kora_mode_obj, 0, 1, kora_mode);

static mp_obj_t kora_bar(mp_obj_t which_in, mp_obj_t text_in) {
    int which = mp_obj_get_int(which_in);
    if (text_in == mp_const_none) {
        check(__con_bar(which, NULL, 0));
    } else {
        size_t length;
        const char *text = mp_obj_str_get_data(text_in, &length);
        check(__con_bar(which, text, length));
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2(kora_bar_obj, kora_bar);

// panel(cols, text): a panel over the console's last `cols` columns showing
// `text`, or (None) none (step 8c, F1's help). True if the console shows it,
// False if it cannot (too wide, or not KoraCLI's console).
static mp_obj_t kora_panel(mp_obj_t cols_in, mp_obj_t text_in) {
    int cols = mp_obj_get_int(cols_in);
    int r;
    if (text_in == mp_const_none) {
        r = __con_panel(0, NULL, 0);
    } else {
        size_t length;
        const char *text = mp_obj_str_get_data(text_in, &length);
        r = __con_panel(cols, text, length);
    }
    return mp_obj_new_bool(r == 0);
}
static MP_DEFINE_CONST_FUN_OBJ_2(kora_panel_obj, kora_panel);

static bool esc_on;  // ESC as a break, as last asked for

static mp_obj_t kora_esc_break(mp_obj_t on) {
    check(console_esc_break(mp_obj_is_true(on)));
    esc_on = mp_obj_is_true(on);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_esc_break_obj, kora_esc_break);

// size(): the console handler's grid (CON_SIZE), else asked in raw mode
// (CSI 18 t), the mode then put back.
static mp_obj_t kora_size(void) {
    struct con_size size = {0, 0, 0, 0, 0};
    if (console_size(&size) == 0) {
        mp_obj_t grid[2] = {MP_OBJ_NEW_SMALL_INT(size.cols), MP_OBJ_NEW_SMALL_INT(size.rows)};
        return mp_obj_new_tuple(2, grid);
    }
    int was = kora_console_get_mode();
    if (kora_console_mode(CON_RAW) != 0) {
        return mp_const_none;
    }
    mp_hal_stdout_tx_str("\x1b[18t");
    char answer[32];  // ESC [ 8 ; rows ; cols t
    size_t n = 0;
    while (n < sizeof answer - 1) {
        int c = mp_hal_stdin_rx_chr();
        if (c == 3 || c == 4) {  // Ctrl+C, Ctrl+D: no answer
            break;
        }
        answer[n++] = (char)c;
        if (c == 't') {
            break;
        }
    }
    answer[n] = '\0';
    kora_console_mode(was);
    unsigned rows, cols;
    if (sscanf(answer, "\x1b[8;%u;%ut", &rows, &cols) != 2) {
        return mp_const_none;
    }
    mp_obj_t items[2] = {MP_OBJ_NEW_SMALL_INT(cols), MP_OBJ_NEW_SMALL_INT(rows)};
    return mp_obj_new_tuple(2, items);
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_size_obj, kora_size);

// console_screen(): the id of the screen of stdout's console handler (its
// CON_SIZE answer), which the canvas sends its keys to; None without one.
static mp_obj_t kora_console_screen(void) {
    struct con_size size = {0, 0, 0, 0, 0};
    if (console_size(&size) != 0 || size.screen <= 0) {
        return mp_const_none;
    }
    return MP_OBJ_NEW_SMALL_INT(size.screen);
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_console_screen_obj, kora_console_screen);

// row(n): row n of the grid of stdout's console handler read back
// (CON_ROW; -1: the cursor's row) as (text, wrapped, cursor column, cursor
// row), or None: no such row, or no handler. A row is at most 240 cells
// (libconsole's TERM_MAX_COLS), each at most 4 bytes of UTF-8.
#define ROW_BYTES (240 * 4)
static mp_obj_t kora_row(mp_obj_t n) {
    vstr_t text;
    vstr_init(&text, ROW_BYTES);
    struct con_row info;
    if (console_row(mp_obj_get_int(n), text.buf, ROW_BYTES, &info) != 0) {
        vstr_clear(&text);
        return mp_const_none;
    }
    text.len = info.length;
    mp_obj_t items[4] = {mp_obj_new_str_from_vstr(&text), mp_obj_new_bool(info.wrapped),
                         MP_OBJ_NEW_SMALL_INT(info.cursor_col),
                         MP_OBJ_NEW_SMALL_INT(info.cursor_row)};
    return mp_obj_new_tuple(4, items);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_row_obj, kora_row);

// repl(): MicroPython's own line editor and REPL, KoraCLI's fallback, until
// Ctrl+D (or sys.exit()).
static mp_obj_t kora_repl(void) {
    for (;;) {
        int ret = pyexec_mode_kind == PYEXEC_MODE_RAW_REPL ? pyexec_raw_repl()
                                                            : pyexec_friendly_repl();
        if (ret & PYEXEC_FORCED_EXIT) {
            pyexec_mode_kind = PYEXEC_MODE_FRIENDLY_REPL;
            return mp_const_none;
        }
    }
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_repl_obj, kora_repl);

// Running programs ---------------------------------------------------------

#define MAX_ARGV 16  // the kernel's MAX_ARGS

// A captured stream: the port the child writes to, and what came.
typedef struct {
    int port, bit;
    vstr_t text;
} capture_t;

static bool capture_open(capture_t *c) {
    c->bit = sig_alloc(-1);
    c->port = c->bit >= 0 ? port_create(NULL) : -1;
    if (c->port <= 0 || port_signal(c->port, c->bit) != 0) {
        if (c->port > 0) {
            port_delete(c->port);
        }
        if (c->bit >= 0) {
            sig_free(c->bit);
        }
        return false;
    }
    vstr_init(&c->text, 64);
    return true;
}

// Serve the packets on the port: writes are kept, the rest refused (the
// child's stdin stays the console, so it never reads here).
static void capture_serve(capture_t *c) {
    struct port_message got;
    while (port_get(c->port, &got) == 1) {
        if (got.kind != PORT_MESSAGE) {
            continue;
        }
        struct con_packet *packet = got.msg;
        if (packet->op == CON_WRITE) {
            vstr_add_strn(&c->text, packet->buf, packet->length);
            packet->result = (long)packet->length;
        } else {
            packet->result = -1;
        }
        port_reply(packet);
    }
}

static void capture_close(capture_t *c) {
    capture_serve(c);  // what is still there
    port_delete(c->port);
    sig_free(c->bit);
}

// Background jobs' output (KoraCLI step 7b). Once serve_jobs(True) is
// called, a program started in the background writes its stdout and stderr
// to a port of ours instead of the console: one port a job, all setting one
// signal, jobs_bit, as does the job's end. What comes is held here, in its
// job's slot, until job_output() takes it, at most JOBS_HELD bytes in all:
// past that the jobs' writes wait unanswered (they block, as on a console
// that does not keep up). It is served where Python runs or waits: the VM
// hook, sleeps, the waits for keys and input (hal.c), a program run in
// front and wait(). A job's slot outlives its end until its text is taken.
//
// A write is answered once what came before it has been shown, as a
// console answers once it has drawn: when KoraCLI says it has printed it
// (jobs_shown()), at the next wait (for keys, input, a program, a sleep), or
// by the VM hook once JOBS_DEFER_US have passed while Python runs on. A job that
// forbid()s, holding the kernel's lock once answered, would otherwise hold
// up the drawing of its own line.
//
// Its stdin is the same port (step 7c): a read, and what goes with reading
// (CON_MODE, CON_ESC_BREAK), waits in the slot, unanswered, until the job is
// brought to the front (fg()); waiting() says which jobs have one. Other
// requests are refused while it is in the background. In front, fg() serves
// its port itself: writes printed at once, reads answered from our own stdin
// (hal.c's), the rest done on our console as for a program run in front.

#define JOBS_MAX 16
#define JOBS_HELD 65536
#define JOBS_DEFERRED 8
#define JOBS_DEFER_US 50000
#define JOB_REQUESTS 4

// A job's text is malloc'd, not on the GC heap: only the stack is a root
// (main.c's gc_collect), so a collection would free a buffer that only
// this static table points to.
typedef struct {
    char *buf;  // NULL until something comes
    size_t len, size;
} held_t;

static bool held_add(held_t *h, const char *s, size_t n) {
    if (n == 0) {
        return true;
    }
    if (h->len + n > h->size) {
        size_t size = h->size ? h->size : 64;
        while (size < h->len + n) {
            size *= 2;
        }
        char *buf = realloc(h->buf, size);
        if (buf == NULL) {
            return false;
        }
        h->buf = buf;
        h->size = size;
    }
    memcpy(h->buf + h->len, s, n);
    h->len += n;
    return true;
}

static void held_free(held_t *h) {
    free(h->buf);
    *h = (held_t){0};
}

static struct {
    int pid;   // 0 for a free slot
    int port;  // 0 once the job has been reaped
    held_t text;
    struct con_packet *request[JOB_REQUESTS];  // its stdin's, unanswered, oldest first
    int requests;
} jobs[JOBS_MAX];
static int fg_slot = -1;  // the slot of the job in front (fg()), which it serves
static int jobs_bit = -1;
static bool jobs_on;
static size_t jobs_held;
static bool jobs_new;  // text came since job_output() last took it
static struct con_packet *deferred[JOBS_DEFERRED];
static int deferred_count;
static clock_t deferred_since;

static void pipes_serve(void);
static void pipe_ended(int pid);
static bool pipe_member(int pid);

// The writes held unanswered until shown, answered.
void kora_jobs_release(void) {
    for (int i = 0; i < deferred_count; i++) {
        port_reply(deferred[i]);
    }
    deferred_count = 0;
}


// A port for a job about to start, in a free slot: its index, or -1 (the job
// then writes to the console, as before).
static int job_open(void) {
    if (!jobs_on) {
        return -1;
    }
    if (jobs_bit < 0 && (jobs_bit = sig_alloc(-1)) < 0) {
        return -1;
    }
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid == 0 && jobs[i].port == 0) {
            int port = port_create(NULL);
            if (port <= 0) {
                return -1;
            }
            if (port_signal(port, jobs_bit) != 0) {
                port_delete(port);
                return -1;
            }
            jobs[i].port = port;
            jobs[i].requests = 0;
            jobs[i].text = (held_t){0};
            return i;
        }
    }
    return -1;
}

// The slot's port when the job did not start.
static void job_abandon(int i) {
    port_delete(jobs[i].port);
    jobs[i].port = 0;
    held_free(&jobs[i].text);
}

// Serve one job's port: writes held (while there is room), reads and modes
// kept for fg(), the rest refused.
static void job_serve(int i) {
    struct port_message got;
    while (i != fg_slot && jobs[i].port > 0 && jobs_held < JOBS_HELD &&
           port_get(jobs[i].port, &got) == 1) {
        if (got.kind != PORT_MESSAGE) {
            continue;
        }
        struct con_packet *packet = got.msg;
        if (packet->op == CON_WRITE) {
            if (!held_add(&jobs[i].text, packet->buf, packet->length)) {
                packet->result = -1;  // no memory to hold it
                port_reply(packet);
                continue;
            }
            jobs_held += packet->length;
            jobs_new = jobs_new || packet->length > 0;
            packet->result = (long)packet->length;
            if (deferred_count < JOBS_DEFERRED) {
                if (deferred_count == 0) {
                    deferred_since = clock();
                }
                deferred[deferred_count++] = packet;  // answered once shown
                continue;
            }
        } else if ((packet->op == CON_READ || packet->op == CON_MODE ||
                    packet->op == CON_ESC_BREAK) && jobs[i].requests < JOB_REQUESTS) {
            jobs[i].request[jobs[i].requests++] = packet;  // until fg()
            jobs_new = true;  // for the note that it waits
            continue;
        } else {
            packet->result = -1;  // no console for it in the background
        }
        port_reply(packet);
    }
}

// The requests a job left waiting, refused: it has ended.
static void job_refuse(int i) {
    for (int k = 0; k < jobs[i].requests; k++) {
        jobs[i].request[k]->result = -1;
        port_reply(jobs[i].request[k]);
    }
    jobs[i].requests = 0;
}

static void jobs_serve(void) {
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid != 0) {
            job_serve(i);
        }
    }
    pipes_serve();  // on the same signal
}

// Job `pid` was reaped: what it wrote last served, its port deleted. The
// slot stays while it holds text.
static void job_reaped(int pid) {
    pipe_ended(pid);  // the last of a pipeline: its pipe's reader
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid == pid && jobs[i].port > 0) {
            job_serve(i);
            kora_jobs_release();
            job_refuse(i);
            port_delete(jobs[i].port);  // what is left unserved goes back
            jobs[i].port = 0;
            if (jobs[i].text.len == 0) {
                held_free(&jobs[i].text);
                jobs[i].pid = 0;
            }
        }
    }
}

unsigned kora_jobs_mask(void) {
    return jobs_bit >= 0 ? SIG_MASK(jobs_bit) : 0;
}

// For hal.c: serve the jobs if their signal is set (taking it); writes held
// unanswered for long, answered.
void kora_jobs_poll(void) {
    if (deferred_count > 0 && clock() - deferred_since >= JOBS_DEFER_US) {
        kora_jobs_release();
    }
    unsigned mask = kora_jobs_mask();
    if (mask && (sig_set(0, mask) & mask)) {
        jobs_serve();
    }
}

void kora_jobs_served(void) {
    jobs_serve();
}

bool kora_jobs_new(void) {
    return jobs_new;
}

// serve_jobs(on): background jobs started from now on write to us (True) or
// to the console (False, the default).
static mp_obj_t kora_serve_jobs(mp_obj_t on) {
    jobs_on = mp_obj_is_true(on);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_serve_jobs_obj, kora_serve_jobs);

// How many bytes at the end of `s` begin a UTF-8 character not complete yet.
static size_t utf8_cut(const char *s, size_t len) {
    for (size_t back = 1; back <= 3 && back <= len; back++) {
        unsigned char c = (unsigned char)s[len - back];
        if ((c & 0xC0) != 0x80) {  // a lead byte (or ASCII)
            size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
            return need > back ? back : 0;
        }
    }
    return 0;
}

// Bytes that are not UTF-8 made '?', in place: a str must be UTF-8.
static void utf8_mend(char *s, size_t len) {
    size_t i = 0;
    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        size_t need = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3
                    : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        size_t k = 1;
        while (need > 1 && k < need && i + k < len && ((unsigned char)s[i + k] & 0xC0) == 0x80) {
            k++;
        }
        if (need == 0 || k < need) {
            s[i] = '?';
            i++;
        } else {
            i += need;
        }
    }
}

// job_output(): what the jobs wrote since, a (pid, str) each that wrote
// something; a character cut in two waits for its end.
static mp_obj_t kora_job_output(void) {
    jobs_serve();
    jobs_new = false;
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid == 0) {
            continue;
        }
        size_t len = jobs[i].text.len;
        size_t keep = jobs[i].port > 0 ? utf8_cut(jobs[i].text.buf, len) : 0;
        if (len > keep) {
            utf8_mend(jobs[i].text.buf, len - keep);
            mp_obj_t items[2] = {MP_OBJ_NEW_SMALL_INT(jobs[i].pid),
                                 mp_obj_new_str_copy(&mp_type_str, (const byte *)jobs[i].text.buf,
                                                     len - keep)};
            mp_obj_list_append(list, mp_obj_new_tuple(2, items));
            memmove(jobs[i].text.buf, jobs[i].text.buf + len - keep, keep);
            jobs[i].text.len = keep;
            jobs_held -= len - keep;
        }
        if (jobs[i].port == 0) {
            jobs_held -= jobs[i].text.len;
            held_free(&jobs[i].text);
            jobs[i].pid = 0;
        }
    }
    jobs_serve();  // room again for writes held back
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_job_output_obj, kora_job_output);

// jobs_shown(): what job_output() gave has been printed: flushed, and the
// writes it came in answered.
static mp_obj_t kora_jobs_shown(void) {
    fflush(stdout);
    kora_jobs_release();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_jobs_shown_obj, kora_jobs_shown);

// A break for program `pid`, passed on from ours.
static void break_job(int pid) {
    if (sig_send(pid, SIG_MASK(SIG_BREAK)) != 0) {
        kill(pid);  // its main thread has ended: nobody takes a break
    }
}

// Pipes (KoraCLI step 8b2): the programs of a pipeline run together, each
// one's stdout a port of ours that is the next one's stdin, as AmigaOS's
// PIPE: is a handler and not the kernel's. A write waits, unanswered, until
// the reader has taken all of it, a read until there is something to take;
// the writer's end is the reader's end of file, and once the reader has
// ended a write fails and its writer gets a break (Unix's SIGPIPE). A pipe
// can be fed from text instead (a wrapper's result: execute(text=)), copied
// out of the GC heap, which only the stack roots. To a reader a pipe is a
// console that takes any mode (cat asks for the cooked one) and has nothing
// else. The ports set jobs_bit and are served with the jobs' (jobs_serve).
//
// Every program of a pipeline but the last is a member: the pipes reap it
// (pipes_reap, on its SPAWN_SIGNAL), and reap() leaves it out. The last is
// reaped as a program on its own is (execute(), or reap() as the job), and
// pipe_ended() then says so to its pipe.

#define PIPES_MAX 16
#define PIPELINE_MAX 8

static struct {
    int port;  // 0 for a free pipe
    int writer;  // the program writing, 0 for text
    int reader;  // the program reading
    int owner;  // the pipeline's last program
    bool reader_member;  // the reader is reaped here (not the last)
    bool writer_done, reader_done;
    struct con_packet *write;  // the write being taken, unanswered
    size_t taken;  // of it
    struct con_packet *read;  // the read waiting
    char *text;  // malloc'd, or NULL
    size_t text_len, text_at;
} pipes[PIPES_MAX];

// The signal the jobs' and the pipes' ports set: its bit, or -1.
static int serve_bit(void) {
    if (jobs_bit < 0) {
        jobs_bit = sig_alloc(-1);
    }
    return jobs_bit;
}

static int pipe_open(void) {
    if (serve_bit() < 0) {
        return -1;
    }
    for (int i = 0; i < PIPES_MAX; i++) {
        if (pipes[i].port == 0) {
            int port = port_create(NULL);
            if (port <= 0) {
                return -1;
            }
            if (port_signal(port, jobs_bit) != 0) {
                port_delete(port);
                return -1;
            }
            memset(&pipes[i], 0, sizeof pipes[i]);
            pipes[i].port = port;
            return i;
        }
    }
    return -1;
}

static void pipe_answer(struct con_packet **packet, long result) {
    if (*packet != NULL) {
        (*packet)->result = result;
        port_reply(*packet);
        *packet = NULL;
    }
}

// The pipe's packets answered (a write failed, a read at its end), its port
// deleted (what is left in it goes back unanswered: a failed request).
static void pipe_free(int i) {
    pipe_answer(&pipes[i].write, -1);
    pipe_answer(&pipes[i].read, 0);
    port_delete(pipes[i].port);
    free(pipes[i].text);
    memset(&pipes[i], 0, sizeof pipes[i]);
}

// Take what came to pipe `i`, move what can be moved, and free it once both
// ends are done.
static void pipe_serve(int i) {
    struct port_message got;
    while (port_get(pipes[i].port, &got) == 1) {
        if (got.kind != PORT_MESSAGE) {
            continue;
        }
        struct con_packet *packet = got.msg;
        if (packet->op == CON_WRITE && pipes[i].write == NULL && packet->length > 0 &&
            !pipes[i].reader_done) {
            pipes[i].write = packet;
            pipes[i].taken = 0;
        } else if (packet->op == CON_READ && pipes[i].read == NULL && packet->length > 0) {
            pipes[i].read = packet;
        } else {
            bool fails = packet->op == CON_WRITE && pipes[i].reader_done;
            packet->result = packet->op == CON_MODE || packet->op == CON_ESC_BREAK ? 0
                           : packet->op == CON_WRITE && !fails ? 0 : -1;
            port_reply(packet);
            if (fails && pipes[i].writer > 0 && !pipes[i].writer_done) {
                break_job(pipes[i].writer);
            }
        }
    }
    if (pipes[i].read != NULL) {
        const char *from = NULL;
        size_t there = 0;
        if (pipes[i].write != NULL) {
            from = (const char *)pipes[i].write->buf + pipes[i].taken;
            there = pipes[i].write->length - pipes[i].taken;
        } else if (pipes[i].text != NULL) {
            from = pipes[i].text + pipes[i].text_at;
            there = pipes[i].text_len - pipes[i].text_at;
        }
        if (there > 0) {
            size_t n = there < pipes[i].read->length ? there : pipes[i].read->length;
            memcpy(pipes[i].read->buf, from, n);
            pipe_answer(&pipes[i].read, (long)n);
            if (pipes[i].write != NULL) {
                pipes[i].taken += n;
                if (pipes[i].taken == pipes[i].write->length) {
                    pipe_answer(&pipes[i].write, (long)pipes[i].write->length);
                }
            } else if ((pipes[i].text_at += n) == pipes[i].text_len) {
                free(pipes[i].text);
                pipes[i].text = NULL;
                pipes[i].writer_done = true;
            }
        } else if (pipes[i].writer_done) {
            pipe_answer(&pipes[i].read, 0);  // its end of file
        }
    }
    if (pipes[i].reader_done) {
        if (pipes[i].write != NULL) {
            pipe_answer(&pipes[i].write, -1);
            if (pipes[i].writer > 0 && !pipes[i].writer_done) {
                break_job(pipes[i].writer);
            }
        }
        if (pipes[i].text != NULL) {
            free(pipes[i].text);
            pipes[i].text = NULL;
            pipes[i].writer_done = true;
        }
    }
    if (pipes[i].writer_done && pipes[i].reader_done) {
        pipe_free(i);
    }
}

// Program `pid` has ended (and been reaped): its pipes told.
static void pipe_ended(int pid) {
    for (int i = 0; i < PIPES_MAX; i++) {
        if (pipes[i].port == 0) {
            continue;
        }
        if (pipes[i].writer == pid) {
            pipes[i].writer_done = true;
        }
        if (pipes[i].reader == pid) {
            pipes[i].reader_done = true;
        }
        if (pipes[i].writer == pid || pipes[i].reader == pid) {
            pipe_serve(i);
        }
    }
}

// Whether `pid` is a pipeline's member still running.
static bool pipe_member(int pid) {
    for (int i = 0; i < PIPES_MAX; i++) {
        if (pipes[i].port != 0 && pid > 0 &&
            ((pipes[i].writer == pid && !pipes[i].writer_done) ||
             (pipes[i].reader == pid && pipes[i].reader_member && !pipes[i].reader_done))) {
            return true;
        }
    }
    return false;
}

// The members that ended, reaped.
static void pipes_reap(void) {
    for (int i = 0; i < PIPES_MAX; i++) {
        int pids[2] = {pipes[i].writer, pipes[i].reader_member ? pipes[i].reader : 0};
        for (int k = 0; k < 2; k++) {
            int code;
            if (pids[k] > 0 && pipe_member(pids[k])) {
                int got = waitpid(pids[k], &code, WNOHANG);
                if (got == pids[k] || got < 0) {  // ended, or reaped elsewhere
                    pipe_ended(pids[k]);
                }
            }
        }
    }
}

static void pipes_serve(void) {
    pipes_reap();
    for (int i = 0; i < PIPES_MAX; i++) {
        if (pipes[i].port != 0) {
            pipe_serve(i);
        }
    }
}

// The core we run on, for life (-1 if task_info does not say): a pipeline's
// programs run there unless told otherwise. The kernel wakes a task on
// another core only at that core's next tick (no IPIs, proc/task.c), which
// every line through a pipe would wait for, up to 10 ms each way; on our
// core it runs as soon as we wait.
static int own_core(void) {
    static int core = -2;
    if (core == -2) {
        core = -1;
        struct task_info t;
        for (unsigned i = 0; task_info(i, &t) == 1; i++) {
            if (t.tid == gettid()) {
                core = (int)t.core;
                break;
            }
        }
    }
    return core;
}

// The members of the pipeline whose last program is `pid`, ended.
static void pipes_kill(int pid) {
    for (int i = 0; i < PIPES_MAX; i++) {
        if (pipes[i].port != 0 && pipes[i].owner == pid && pipes[i].writer > 0 &&
            !pipes[i].writer_done) {
            kill(pipes[i].writer);
        }
    }
}

// execute(argv, stdin=None, stdout=None, append=False, core=-1,
//         background=False, capture=False, report=False, text=None): run the
// program argv[0] (a name from c:, or a path) with the arguments argv[1:];
// or, argv a list of such lists, a pipeline: those programs together, each
// one's stdout the next one's stdin (step 8b2, the pipes above).
//   - stdin, stdout: files to read from and write to (stdout appended to
//     with append) instead of the console: stdin the first program's,
//     stdout the last one's;
//   - text: a str the first program reads as its stdin instead (a pipe);
//   - core: the core they run on, -1 for the kernel's choice (for a
//     pipeline, or text: ours, own_core());
//   - background: start them and return the last one's pid at once (reap()
//     later); the others go with it, their errors too;
//   - capture: the last one's stdout and all their stderr kept instead of
//     shown: the result is (status, stdout, stderr), the texts as str;
//   - report: "[pid] exited with N" printed when the last ends in front,
//     "[pid] started" when it goes to the background, as KoraOS's shells say.
// Otherwise they run in front, with the console cooked for them, and the
// result is the last one's exit status, once all have ended. Ctrl+C
// meanwhile is passed on to them as a break (which ends a program unless it
// handles breaks), and ESC is a key again for them. A program that cannot
// start (none of that name, or no such core) is OSError(ENOENT, its index),
// the ones started before it ended.
static char *execute_argv[PIPELINE_MAX][MAX_ARGV + 1];  // kept off the stack

static mp_obj_t kora_execute(size_t n_args, const mp_obj_t *args, mp_map_t *kwargs) {
    enum { ARG_argv, ARG_stdin, ARG_stdout, ARG_append, ARG_core, ARG_background, ARG_capture,
           ARG_report, ARG_text };
    static const mp_arg_t allowed[] = {
        { MP_QSTR_argv, MP_ARG_OBJ | MP_ARG_REQUIRED, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_stdin, MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_stdout, MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
        { MP_QSTR_append, MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_core, MP_ARG_INT, {.u_int = -1} },
        { MP_QSTR_background, MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_capture, MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_report, MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_text, MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
    };
    mp_arg_val_t vals[MP_ARRAY_SIZE(allowed)];
    mp_arg_parse_all(n_args, args, kwargs, MP_ARRAY_SIZE(allowed), allowed, vals);

    size_t count;
    mp_obj_t *stages;
    mp_obj_get_array(vals[ARG_argv].u_obj, &count, &stages);
    bool pipeline = count > 0 && !mp_obj_is_str(stages[0]);
    if (!pipeline) {
        count = 1;
    }
    if (count == 0 || count > PIPELINE_MAX) {
        mp_raise_ValueError(MP_ERROR_TEXT("1 to 8 programs"));
    }
    int argcs[PIPELINE_MAX];
    for (size_t k = 0; k < count; k++) {
        size_t argc;
        mp_obj_t *items;
        mp_obj_get_array(pipeline ? stages[k] : vals[ARG_argv].u_obj, &argc, &items);
        if (argc == 0 || argc > MAX_ARGV) {
            mp_raise_ValueError(MP_ERROR_TEXT("1 to 16 arguments"));
        }
        for (size_t i = 0; i < argc; i++) {
            execute_argv[k][i] = (char *)mp_obj_str_get_str(items[i]);
        }
        execute_argv[k][argc] = NULL;
        argcs[k] = (int)argc;
    }
    mp_int_t core = vals[ARG_core].u_int;
    if (core < -1 || core > 3) {
        mp_raise_ValueError(MP_ERROR_TEXT("core 0 to 3"));
    }
    size_t text_len = 0;
    const char *text = NULL;
    if (vals[ARG_text].u_obj != mp_const_none) {
        if (vals[ARG_stdin].u_obj != mp_const_none) {
            mp_raise_ValueError(MP_ERROR_TEXT("stdin or text, not both"));
        }
        text = mp_obj_str_get_data(vals[ARG_text].u_obj, &text_len);
    }
    if (core == -1 && (count > 1 || text != NULL)) {
        core = own_core();  // the pipes' handovers at once, not at a tick
    }
    bool background = vals[ARG_background].u_bool;
    bool capturing = vals[ARG_capture].u_bool && !background;

    struct std_handle mine[3];
    if (std_handles(mine) != 0) {
        mp_raise_OSError(MP_EIO);
    }
    int in = -1, out = -1;
    if (vals[ARG_stdin].u_obj != mp_const_none) {
        in = open(mp_obj_str_get_str(vals[ARG_stdin].u_obj), O_RDONLY);
        if (in < 0) {
            mp_raise_OSError(MP_ENOENT);
        }
    }
    if (vals[ARG_stdout].u_obj != mp_const_none && !capturing) {
        out = open(mp_obj_str_get_str(vals[ARG_stdout].u_obj),
                   O_WRONLY | O_CREAT | (vals[ARG_append].u_bool ? O_APPEND : O_TRUNC));
        if (out < 0) {
            if (in >= 0) {
                close(in);
            }
            mp_raise_OSError(MP_EIO);
        }
    }
    capture_t cap[2];
    if (capturing) {
        if (!capture_open(&cap[0])) {
            goto no_ports;
        }
        if (!capture_open(&cap[1])) {
            capture_close(&cap[0]);
            vstr_clear(&cap[0].text);
            goto no_ports;
        }
    }
    // The pipes: joined[k] between programs k and k + 1, fed the text.
    int joined[PIPELINE_MAX], fed = -1;
    size_t opened = 0;
    for (; opened + 1 < count; opened++) {
        if ((joined[opened] = pipe_open()) < 0) {
            break;
        }
    }
    if (opened + 1 < count || (text != NULL && (fed = pipe_open()) < 0)) {
        for (size_t k = 0; k < opened; k++) {
            pipe_free(joined[k]);
        }
        if (capturing) {
            capture_close(&cap[0]);
            capture_close(&cap[1]);
            vstr_clear(&cap[0].text);
            vstr_clear(&cap[1].text);
        }
        goto no_ports;
    }
    if (fed >= 0) {
        pipes[fed].text = text_len > 0 ? malloc(text_len) : NULL;
        if (pipes[fed].text != NULL) {
            memcpy(pipes[fed].text, text, text_len);
            pipes[fed].text_len = text_len;
        } else {
            pipes[fed].writer_done = true;  // nothing (or no memory): its end at once
        }
    }

    int slot = background ? job_open() : -1;  // its output to us (serve_jobs)
    int end_bit = background ? -1 : sig_alloc(-1);
    int mode = kora_console_get_mode();
    bool esc = esc_on;
    if (!background) {
        kora_console_mode(CON_COOKED);  // the console as programs expect it
        if (esc) {
            console_esc_break(0);  // ESC is the program's key
        }
    }
    int pids[PIPELINE_MAX];
    size_t started = 0;
    for (; started < count; started++) {
        size_t k = started;
        bool first = k == 0, last = k + 1 == count;
        struct std_handle std[3] = {mine[0], mine[1], mine[2]};
        if (!first) {
            std[0] = (struct std_handle){STD_PORT, pipes[joined[k - 1]].port};
        } else if (in >= 0) {
            std[0] = (struct std_handle){STD_FILE, in};
        } else if (fed >= 0) {
            std[0] = (struct std_handle){STD_PORT, pipes[fed].port};
        } else if (slot >= 0) {
            std[0] = (struct std_handle){STD_PORT, jobs[slot].port};  // reads wait for fg()
        }
        if (!last) {
            std[1] = (struct std_handle){STD_PORT, pipes[joined[k]].port};
        } else if (capturing) {
            std[1] = (struct std_handle){STD_PORT, cap[0].port};
        } else if (out >= 0) {
            std[1] = (struct std_handle){STD_FILE, out};
        } else if (slot >= 0) {
            std[1] = (struct std_handle){STD_PORT, jobs[slot].port};
        }
        if (capturing) {
            std[2] = (struct std_handle){STD_PORT, cap[1].port};
        } else if (slot >= 0) {
            std[2] = (struct std_handle){STD_PORT, jobs[slot].port};
        }
        int flags = SPAWN_NOWAIT | (core >= 0 ? SPAWN_CORE(core) : 0);
        if (!last) {
            flags |= SPAWN_SIGNAL(jobs_bit);  // a member: the pipes reap it
        } else if (end_bit >= 0) {
            flags |= SPAWN_SIGNAL(end_bit);
        }
        int pid = spawn_std(execute_argv[k][0], argcs[k], execute_argv[k], flags, std);
        if (pid < 0) {
            break;
        }
        pids[k] = pid;
        if (!first) {
            pipes[joined[k - 1]].reader = pid;
            pipes[joined[k - 1]].reader_member = !last;
        } else if (fed >= 0) {
            pipes[fed].reader = pid;
            pipes[fed].reader_member = !last;
        }
        if (!last) {
            pipes[joined[k]].writer = pid;
        }
    }
    if (in >= 0) {
        close(in);  // the children have their own copies
    }
    if (out >= 0) {
        close(out);
    }
    int pid = started == count ? pids[count - 1] : -1;
    if (slot >= 0) {
        if (pid >= 0) {
            jobs[slot].pid = pid;
        } else {
            job_abandon(slot);
        }
    }
    int code = 0;
    if (pid < 0) {
        // One did not start: the ones before it ended, the pipes freed.
        for (size_t k = 0; k < started; k++) {
            kill(pids[k]);
            waitpid(pids[k], &code, 0);
        }
        for (size_t k = 0; k + 1 < count; k++) {
            pipe_free(joined[k]);
        }
        if (fed >= 0) {
            pipe_free(fed);
        }
    } else {
        for (size_t k = 0; k + 1 < count; k++) {
            pipes[joined[k]].owner = pid;
        }
        if (fed >= 0) {
            pipes[fed].owner = pid;
        }
    }
    if (pid >= 0 && !background) {
        kora_jobs_release();
        unsigned wait_mask = SIG_MASK(end_bit) | SIG_MASK(SIG_BREAK) | kora_jobs_mask();
        if (capturing) {
            wait_mask |= SIG_MASK(cap[0].bit) | SIG_MASK(cap[1].bit);
        }
        bool ended = false;
        for (;;) {
            if (!ended && waitpid(pid, &code, WNOHANG) == pid) {
                ended = true;
                pipe_ended(pid);  // its writer's writes fail from now on
            }
            jobs_serve();  // held for the prompt: the screen is theirs; the pipes
            kora_jobs_release();
            if (capturing) {
                capture_serve(&cap[0]);
                capture_serve(&cap[1]);
            }
            bool running = !ended;
            for (size_t k = 0; k + 1 < count; k++) {
                running = running || pipe_member(pids[k]);
            }
            if (!running) {
                break;
            }
            unsigned got = sig_wait(wait_mask);
            if (got & SIG_MASK(SIG_BREAK)) {
                for (size_t k = 0; k < count; k++) {
                    if (k + 1 == count ? !ended : pipe_member(pids[k])) {
                        break_job(pids[k]);
                    }
                }
            }
        }
    }
    if (end_bit >= 0) {
        sig_free(end_bit);
    }
    if (!background) {
        if (esc) {
            console_esc_break(1);
        }
        kora_console_mode(mode);
    }
    mp_obj_t result;
    if (capturing) {
        capture_close(&cap[0]);
        capture_close(&cap[1]);
        mp_obj_t items3[3] = {MP_OBJ_NEW_SMALL_INT(code), mp_obj_new_str_from_vstr(&cap[0].text),
                              mp_obj_new_str_from_vstr(&cap[1].text)};
        result = pid >= 0 ? mp_obj_new_tuple(3, items3) : mp_const_none;
    } else {
        result = MP_OBJ_NEW_SMALL_INT(background ? pid : code);
    }
    if (pid < 0) {
        mp_obj_t failed[2] = {MP_OBJ_NEW_SMALL_INT(MP_ENOENT), MP_OBJ_NEW_SMALL_INT(started)};
        nlr_raise(mp_obj_new_exception_args(&mp_type_OSError, 2, failed));
    }
    if (vals[ARG_report].u_bool) {
        printf(background ? "[%d] started\n" : "[%d] exited with %d\n", pid, code);
    }
    return result;

no_ports:
    if (in >= 0) {
        close(in);
    }
    if (out >= 0) {
        close(out);
    }
    mp_raise_OSError(MP_ENOMEM);
}
static MP_DEFINE_CONST_FUN_OBJ_KW(kora_execute_obj, 1, kora_execute);

// reap(): the background jobs that ended since, a (pid, status) each. A
// program run in front is reaped by execute() itself.
static mp_obj_t kora_reap(void) {
    mp_obj_t list = mp_obj_new_list(0, NULL);
    int code, pid;
    while ((pid = waitpid(-1, &code, WNOHANG)) > 0) {
        if (pipe_member(pid)) {
            pipe_ended(pid);  // not a job of its own
            continue;
        }
        job_reaped(pid);
        mp_obj_t items[2] = {MP_OBJ_NEW_SMALL_INT(pid), MP_OBJ_NEW_SMALL_INT(code)};
        mp_obj_list_append(list, mp_obj_new_tuple(2, items));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_reap_obj, kora_reap);

// wait(pid): wait for background program `pid` to end, and reap it:
// (True, its exit status), (True, None) when it is not there to reap (reaped
// already, or never ours), or (False, None) when the jobs' output held here is
// full (job_output() makes room, and the wait goes on: a job writing more
// than that would otherwise never end). It sleeps on an end watch
// (sig_on_end), not polling. A break meanwhile is KeyboardInterrupt; the
// program goes on.
static mp_obj_t wait_result(bool ended, int pid, int code) {
    mp_obj_t items[2] = {mp_obj_new_bool(ended), mp_const_none};
    if (pid > 0) {
        job_reaped(pid);
        items[1] = MP_OBJ_NEW_SMALL_INT(code);
    }
    return mp_obj_new_tuple(2, items);
}

static mp_obj_t kora_wait(mp_obj_t pid_obj) {
    int pid = mp_obj_get_int(pid_obj);
    int code = 0;
    int got = pid > 0 ? waitpid(pid, &code, WNOHANG) : -1;
    if (got != 0) {
        return wait_result(true, got == pid ? pid : 0, code);
    }
    kora_jobs_release();
    jobs_serve();
    if (jobs_held >= JOBS_HELD) {
        return wait_result(false, 0, 0);
    }
    int bit = sig_alloc(-1);
    if (bit < 0) {
        mp_raise_OSError(MP_ENOMEM);
    }
    bool broke = false, full = false;
    if (sig_on_end(pid, bit) == 0) {
        for (;;) {
            unsigned sigs = sig_wait(SIG_MASK(bit) | SIG_MASK(SIG_BREAK) | kora_jobs_mask());
            if (sigs & kora_jobs_mask()) {
                jobs_serve();  // its writes answered, or it would never end
                kora_jobs_release();
            }
            if (sigs & SIG_MASK(bit)) {
                break;  // it has ended: a zombie before the watch fires
            }
            if (sigs & SIG_MASK(SIG_BREAK)) {
                broke = true;
                break;
            }
            if (jobs_held >= JOBS_HELD) {
                full = true;
                break;
            }
        }
    }  // else it ended between waitpid and the watch
    sig_free(bit);  // drops the watch, if it is still there
    if (broke) {
        mp_raise_type(&mp_type_KeyboardInterrupt);
    }
    got = waitpid(pid, &code, WNOHANG);
    if (got == 0 && full) {
        return wait_result(false, 0, 0);
    }
    return wait_result(true, got == pid ? pid : 0, code);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_wait_obj, kora_wait);

// waiting(): the jobs whose stdin waits for fg(), by pid.
static mp_obj_t kora_waiting(void) {
    jobs_serve();
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid != 0 && jobs[i].port > 0 && jobs[i].requests > 0) {
            mp_obj_list_append(list, MP_OBJ_NEW_SMALL_INT(jobs[i].pid));
        }
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_waiting_obj, kora_waiting);

// One request of the job in front: true once answered, false while it waits
// (a read with nothing come yet).
static bool fg_request(int pid, struct con_packet *packet) {
    switch (packet->op) {
        case CON_WRITE:
            fwrite(packet->buf, 1, packet->length, stdout);
            fflush(stdout);
            packet->result = (long)packet->length;
            break;
        case CON_READ: {
            int got = packet->length > 0 ? kora_input_take(packet->buf, packet->length) : 0;
            if (got == -1) {
                break_job(pid);  // Ctrl+C: its break; the read goes on
                return false;
            }
            if (got == -3) {
                return false;
            }
            packet->result = got >= 0 ? got : -1;
            break;
        }
        case CON_MODE:
            packet->result = kora_console_mode((int)packet->length);
            break;
        case CON_ESC_BREAK:
            packet->result = console_esc_break((int)packet->length);
            break;
        case CON_FONT:
            packet->result = __con_font(packet->buf, packet->length);
            break;
        case CON_BAR: {
            const struct con_bar *bar = packet->buf;
            packet->result = __con_bar(bar->which, bar->text, bar->length);
            break;
        }
        case CON_SIZE:
            packet->result = __con_size(packet->buf);
            break;
        case CON_PANEL: {
            const struct con_panel *panel = packet->buf;
            packet->result = __con_panel(panel->cols, panel->text, panel->length);
            break;
        }
        case CON_ROW:
            fflush(stdout);
            packet->result = __con_row(packet->buf);
            break;
        default:
            packet->result = -1;
    }
    port_reply(packet);
    return true;
}

// Serve the job in front, in order: what waited first, then its port.
static void fg_serve(int i, int pid) {
    for (;;) {
        while (jobs[i].requests > 0) {
            if (!fg_request(pid, jobs[i].request[0])) {
                return;
            }
            jobs[i].requests--;
            memmove(jobs[i].request, jobs[i].request + 1,
                    (size_t)jobs[i].requests * sizeof jobs[i].request[0]);
        }
        struct port_message got;
        if (port_get(jobs[i].port, &got) != 1) {
            return;
        }
        if (got.kind == PORT_MESSAGE) {
            jobs[i].request[jobs[i].requests++] = got.msg;
        }
    }
}

// fg(pid): background program `pid` in front until it ends: what it writes
// shown at once, our stdin its (a read that waited answered now), Ctrl+C
// passed on to it as a break, the console cooked for it, as for a program
// run in front (execute()); the other jobs' output held meanwhile. As
// wait(): (True, its exit status), or (True, None) when it is not there to
// reap. What it wrote before is printed first, if job_output() has not
// taken it.
static mp_obj_t kora_fg(mp_obj_t pid_obj) {
    int pid = mp_obj_get_int(pid_obj);
    int code = 0;
    int got = pid > 0 ? waitpid(pid, &code, WNOHANG) : -1;
    if (got != 0) {
        return wait_result(true, got == pid ? pid : 0, code);
    }
    int bit = sig_alloc(-1);
    if (bit < 0) {
        mp_raise_OSError(MP_ENOMEM);
    }
    sig_on_end(pid, bit);  // if it has ended already, waitpid below says so
    int slot = -1;
    for (int i = 0; i < JOBS_MAX; i++) {
        if (jobs[i].pid == pid && jobs[i].port > 0) {
            slot = i;
        }
    }
    if (slot >= 0) {
        job_serve(slot);  // what it wrote before, in order
        if (jobs[slot].text.len > 0) {
            fwrite(jobs[slot].text.buf, 1, jobs[slot].text.len, stdout);
        }
        jobs_held -= jobs[slot].text.len;
        jobs[slot].text.len = 0;
        fg_slot = slot;
    }
    fflush(stdout);
    kora_jobs_release();
    int mode = kora_console_get_mode();
    bool esc = esc_on;
    kora_console_mode(CON_COOKED);  // the console as programs expect it
    if (esc) {
        console_esc_break(0);
    }
    unsigned mask = SIG_MASK(bit) | SIG_MASK(SIG_BREAK) | kora_jobs_mask() | kora_input_mask();
    for (;;) {
        if (slot >= 0) {
            fg_serve(slot, pid);
        }
        jobs_serve();  // held for the prompt: the screen is this job's
        kora_jobs_release();
        if (waitpid(pid, &code, WNOHANG) == pid) {
            break;
        }
        if (sig_wait(mask) & SIG_MASK(SIG_BREAK)) {
            break_job(pid);
        }
    }
    fg_slot = -1;
    sig_free(bit);
    console_esc_break(esc);  // as it was, whatever the job asked
    kora_console_mode(mode);
    return wait_result(true, pid, code);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_fg_obj, kora_fg);

// kill(pid): end program `pid` (and the pipeline it ends). False if there
// is none.
static mp_obj_t kora_kill(mp_obj_t pid) {
    pipes_kill(mp_obj_get_int(pid));  // a pipeline's other programs with it
    return mp_obj_new_bool(kill(mp_obj_get_int(pid)) == 0);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_kill_obj, kora_kill);

// assign(name, target): `name:` is the existing directory `target` from now
// on; assign(name) removes it (sys: is fixed). OSError if refused.
static mp_obj_t kora_assign(size_t n_args, const mp_obj_t *args) {
    const char *target = n_args > 1 && args[1] != mp_const_none ? mp_obj_str_get_str(args[1]) : NULL;
    check(assign(mp_obj_str_get_str(args[0]), target) < 0 ? -1 : 0);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(kora_assign_obj, 1, 2, kora_assign);

// Machine access (KoraCLI step 4b; the kernel's part is 4a, docs/syscalls.md).
//
// peek and poke take an address in the memory map (machine_info): RAM and the
// devices' registers, and for peek the code too, which is read-only. Anything
// else is refused with ValueError before it is tried. A fault all the same
// (an alignment fault on a device, machine code that goes wrong) is caught by
// the thread's fault handler, armed around the access, and raised as Fault:
// the interpreter goes on. With no memory protection, what machine code
// writes before it faults stays written.

MP_DEFINE_EXCEPTION(Fault, Exception)

static struct machine_info machine;
static bool machine_known;

static const struct machine_info *the_machine(void) {
    if (!machine_known) {
        if (machine_info(&machine) != 0) {
            mp_raise_OSError(MP_EIO);
        }
        machine_known = true;
    }
    return &machine;
}

// The kind of the region holding `addr` (MEM_), or 0.
static unsigned region_kind(uint64_t addr) {
    const struct machine_info *m = the_machine();
    for (unsigned i = 0; i < m->region_count && i < MACHINE_REGIONS_MAX; i++) {
        const struct machine_region *r = &m->regions[i];
        if (addr >= r->base && addr - r->base < r->size) {
            return r->kind;
        }
    }
    return 0;
}

enum { USE_READ, USE_WRITE, USE_RUN };

// `addr_in` as an address `width` bytes may be used at: refused (ValueError)
// unless all of them are in RAM or a device (also code to read it, and RAM or
// code to run it).
static uintptr_t checked_address(mp_obj_t addr_in, unsigned width, int use) {
    mp_int_t a = mp_obj_get_int(addr_in);
    if (a < 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("negative address"));
    }
    uint64_t addr = (uint64_t)a;
    unsigned first = region_kind(addr), last = region_kind(addr + width - 1);
    unsigned kind = first == last ? first : 0;
    bool ok = kind == MEM_RAM || (kind == MEM_DEVICE && use != USE_RUN) ||
              (kind == MEM_CODE && use != USE_WRITE);
    if (!ok) {
        if (first == MEM_CODE || last == MEM_CODE) {
            mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("0x%lx is code, which is read-only"),
                              (unsigned long)addr);
        }
        if (use == USE_RUN && first == MEM_DEVICE) {
            mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("0x%lx is a device, not code"),
                              (unsigned long)addr);
        }
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("0x%lx is not RAM or a device"),
                          (unsigned long)addr);
    }
    return (uintptr_t)addr;
}

// An int as 64 bits: from -2**63 to 2**64 - 1 (OverflowError beyond).
static uint64_t int_bits(mp_obj_t v) {
    if (mp_obj_is_small_int(v)) {
        return (uint64_t)MP_OBJ_SMALL_INT_VALUE(v);
    }
    if (!mp_obj_is_int(v)) {
        return (uint64_t)mp_obj_get_int(v);  // raises the TypeError
    }
    if (mp_obj_is_true(mp_binary_op(MP_BINARY_OP_LESS, v, MP_OBJ_NEW_SMALL_INT(0)))) {
        return (uint64_t)mp_obj_int_get_checked(v);
    }
    return mp_obj_int_get_uint_checked(v);
}

// The fault caught while the handler was armed, kept for the exception.
static jmp_buf fault_jump;
static volatile unsigned fault_kind_seen;
static volatile uintptr_t fault_addr_seen, fault_pc_seen;

static void on_fault(unsigned kind, uintptr_t addr, uintptr_t pc, uint64_t esr) {
    (void)esr;
    fault_kind_seen = kind;
    fault_addr_seen = addr;
    fault_pc_seen = pc;
    longjmp(fault_jump, 1);
}

static const char *fault_text(unsigned kind) {
    switch (FAULT_KIND(kind)) {
    case FAULT_DATA: return "data abort";
    case FAULT_EXEC: return "instruction abort";
    case FAULT_ALIGN: return "alignment fault";
    case FAULT_UNDEF: return "undefined instruction";
    case FAULT_BREAK: return "breakpoint";
    default: return "fault";
    }
}

// Fault, worded as the kernel's report is: "data abort reading 0x...", and
// for machine code where it was (", pc 0x...").
static MP_NORETURN void raise_fault(bool with_pc) {
    unsigned kind = fault_kind_seen;
    const char *what = fault_text(kind);
    unsigned k = FAULT_KIND(kind);
    if (k == FAULT_DATA || k == FAULT_ALIGN) {
        const char *how = kind & FAULT_WRITE ? "writing" : "reading";
        if (with_pc) {
            mp_raise_msg_varg(&mp_type_Fault, MP_ERROR_TEXT("%s %s 0x%lx, pc 0x%lx"), what, how,
                              (unsigned long)fault_addr_seen, (unsigned long)fault_pc_seen);
        }
        mp_raise_msg_varg(&mp_type_Fault, MP_ERROR_TEXT("%s %s 0x%lx"), what, how,
                          (unsigned long)fault_addr_seen);
    }
    if (k == FAULT_EXEC) {
        mp_raise_msg_varg(&mp_type_Fault, MP_ERROR_TEXT("%s at 0x%lx"), what,
                          (unsigned long)fault_addr_seen);
    }
    mp_raise_msg_varg(&mp_type_Fault, MP_ERROR_TEXT("%s, pc 0x%lx"), what, (unsigned long)fault_pc_seen);
}

static uint64_t read_width(uintptr_t a, unsigned width) {
    switch (width) {
    case 1: return *(volatile uint8_t *)a;
    case 2: return *(volatile uint16_t *)a;
    case 4: return *(volatile uint32_t *)a;
    default: return *(volatile uint64_t *)a;
    }
}

static void write_width(uintptr_t a, unsigned width, uint64_t v) {
    switch (width) {
    case 1: *(volatile uint8_t *)a = (uint8_t)v; break;
    case 2: *(volatile uint16_t *)a = (uint16_t)v; break;
    case 4: *(volatile uint32_t *)a = (uint32_t)v; break;
    default: *(volatile uint64_t *)a = v; break;
    }
}

static mp_obj_t peek_width(mp_obj_t addr_in, unsigned width) {
    uintptr_t a = checked_address(addr_in, width, USE_READ);
    volatile uint64_t v = 0;
    if (setjmp(fault_jump) != 0) {
        raise_fault(false);  // the handler was disarmed as it ran
    }
    fault_handler(on_fault);
    v = read_width(a, width);
    fault_handler(NULL);
    return mp_obj_new_int_from_uint(v);
}

// poke: the value fits the width, signed or not (poke(a, -1) writes 0xff).
// What is written to RAM is synced for machine code at once, so code poked
// in runs with call().
static mp_obj_t poke_width(mp_obj_t addr_in, mp_obj_t value_in, unsigned width) {
    uintptr_t a = checked_address(addr_in, width, USE_WRITE);
    uint64_t v;
    if (width < 8) {
        mp_int_t s = mp_obj_get_int(value_in);
        mp_int_t top = (mp_int_t)1 << (8 * width);
        if (s < -top / 2 || s >= top) {
            mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("value does not fit in %d bits"),
                              (int)(8 * width));
        }
        v = (uint64_t)s;
    } else {
        v = int_bits(value_in);
    }
    if (setjmp(fault_jump) != 0) {
        raise_fault(false);
    }
    fault_handler(on_fault);
    write_width(a, width, v);
    fault_handler(NULL);
    if (region_kind(a) == MEM_RAM) {
        code_sync((const void *)a, width);
    }
    return mp_const_none;
}

#define PEEK_POKE(name, width) \
    static mp_obj_t kora_peek##name(mp_obj_t a) { return peek_width(a, width); } \
    static MP_DEFINE_CONST_FUN_OBJ_1(kora_peek##name##_obj, kora_peek##name); \
    static mp_obj_t kora_poke##name(mp_obj_t a, mp_obj_t v) { return poke_width(a, v, width); } \
    static MP_DEFINE_CONST_FUN_OBJ_2(kora_poke##name##_obj, kora_poke##name);
PEEK_POKE(, 1)
PEEK_POKE(16, 2)
PEEK_POKE(32, 4)
PEEK_POKE(64, 8)

// address(buf): where a bytearray's (or any buffer's) bytes are, for peek,
// poke and machine code. They stay there while the buffer lives and keeps
// its size.
static mp_obj_t kora_address(mp_obj_t buf_in) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(buf_in, &buf, MP_BUFFER_READ);
    return mp_obj_new_int_from_uint((uintptr_t)buf.buf);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_address_obj, kora_address);

typedef uint64_t (*machine_code_t)(uint64_t, uint64_t, uint64_t, uint64_t,
                                   uint64_t, uint64_t, uint64_t, uint64_t);

// call(code, *args): machine code run, as a C function of up to eight
// 64-bit arguments (x0 to x7), its x0 back as a signed number. `code` is an
// address in RAM (or the code), or a buffer holding the code, which is synced
// for running first; an argument is an int or a buffer (its address).
static mp_obj_t kora_call(size_t n_args, const mp_obj_t *args) {
    if (n_args > 9) {
        mp_raise_TypeError(MP_ERROR_TEXT("at most 8 arguments"));
    }
    uint64_t x[8] = { 0 };
    for (size_t i = 1; i < n_args; i++) {
        mp_buffer_info_t buf;
        if (!mp_obj_is_int(args[i]) && mp_get_buffer(args[i], &buf, MP_BUFFER_READ)) {
            x[i - 1] = (uintptr_t)buf.buf;
        } else {
            x[i - 1] = int_bits(args[i]);
        }
    }
    uintptr_t a;
    mp_buffer_info_t code;
    if (!mp_obj_is_int(args[0]) && mp_get_buffer(args[0], &code, MP_BUFFER_READ)) {
        a = (uintptr_t)code.buf;
        code_sync(code.buf, code.len);
    } else {
        a = checked_address(args[0], 4, USE_RUN);
    }
    volatile uint64_t result = 0;
    if (setjmp(fault_jump) != 0) {
        raise_fault(true);
    }
    fault_handler(on_fault);
    result = ((machine_code_t)a)(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]);
    fault_handler(NULL);
    return mp_obj_new_int((mp_int_t)result);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR(kora_call_obj, 1, kora_call);

// machine(): (board, revision, ram, peripherals, regions), each region a
// (base, size, kind) tuple, kind "ram", "code" or "device". kora.py makes
// kora.machine of it.
static mp_obj_t kora_machine(void) {
    const struct machine_info *m = the_machine();
    static const char *const kinds[] = { "", "ram", "code", "device" };
    mp_obj_t regions = mp_obj_new_list(0, NULL);
    for (unsigned i = 0; i < m->region_count && i < MACHINE_REGIONS_MAX; i++) {
        const struct machine_region *r = &m->regions[i];
        const char *kind = r->kind < 4 ? kinds[r->kind] : "";
        mp_obj_t t[3] = {
            mp_obj_new_int_from_uint(r->base), mp_obj_new_int_from_uint(r->size),
            mp_obj_new_str(kind, strlen(kind)),
        };
        mp_obj_list_append(regions, mp_obj_new_tuple(3, t));
    }
    mp_obj_t info[5] = {
        field_str(m->board, sizeof(m->board)), mp_obj_new_int_from_uint(m->revision),
        mp_obj_new_int_from_uint(m->ram_bytes), mp_obj_new_int_from_uint(m->periph_base), regions,
    };
    return mp_obj_new_tuple(5, info);
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_machine_obj, kora_machine);

// sound_info(): the sound device, (rate, voices, notes, outputs), or None
// without one (QEMU, virt).
static mp_obj_t kora_sound_info(void) {
    struct sound_info in;
    if (sound_info(&in) != 0) {
        return mp_const_none;
    }
    mp_obj_t items[4] = {
        mp_obj_new_int_from_uint(in.rate),
        mp_obj_new_int_from_uint(in.voices),
        mp_obj_new_int_from_uint(in.notes),
        mp_obj_new_int_from_uint(in.outputs),
    };
    return mp_obj_new_tuple(4, items);
}
static MP_DEFINE_CONST_FUN_OBJ_0(kora_sound_info_obj, kora_sound_info);

// sound_play(voice, wave, pitch, volume, ms, flags[, sync]): a note queued
// on its voice (pitch in millihertz, ms SOUND_FOREVER for ever, sync the
// other voices it starts with), waiting while the voice's queue is full. A break meanwhile is KeyboardInterrupt (the note
// not queued); a bad note or no sound device, OSError.
static mp_obj_t kora_sound_play(size_t n_args, const mp_obj_t *args) {
    struct sound_note note = {
        .voice = (unsigned int)mp_obj_get_int(args[0]),
        .wave = (unsigned int)mp_obj_get_int(args[1]),
        .pitch = (unsigned int)mp_obj_get_int_truncated(args[2]),
        .volume = (unsigned int)mp_obj_get_int(args[3]),
        .ms = (unsigned int)mp_obj_get_int_truncated(args[4]),
        .flags = (unsigned int)mp_obj_get_int(args[5]),
        .sync = n_args > 6 ? (unsigned int)mp_obj_get_int(args[6]) : 0,
    };
    int got = sound_play(&note);
    if (got == 1) {
        sig_set(0, SIG_MASK(SIG_BREAK));  // taken: the VM's hook would raise it again
        mp_raise_type(&mp_type_KeyboardInterrupt);
    }
    check(got);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(kora_sound_play_obj, 6, 7, kora_sound_play);

// sound_voice(v): the notes on voice v, the one playing among them.
static mp_obj_t kora_sound_voice(mp_obj_t voice) {
    int n = sound_voice((unsigned int)mp_obj_get_int(voice));
    if (n < 0) {
        mp_raise_OSError(MP_EINVAL);
    }
    return MP_OBJ_NEW_SMALL_INT(n);
}
static MP_DEFINE_CONST_FUN_OBJ_1(kora_sound_voice_obj, kora_sound_voice);

static const mp_rom_map_elem_t kora_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__kora) },
    { MP_ROM_QSTR(MP_QSTR_execute), MP_ROM_PTR(&kora_execute_obj) },
    { MP_ROM_QSTR(MP_QSTR_reap), MP_ROM_PTR(&kora_reap_obj) },
    { MP_ROM_QSTR(MP_QSTR_wait), MP_ROM_PTR(&kora_wait_obj) },
    { MP_ROM_QSTR(MP_QSTR_fg), MP_ROM_PTR(&kora_fg_obj) },
    { MP_ROM_QSTR(MP_QSTR_waiting), MP_ROM_PTR(&kora_waiting_obj) },
    { MP_ROM_QSTR(MP_QSTR_serve_jobs), MP_ROM_PTR(&kora_serve_jobs_obj) },
    { MP_ROM_QSTR(MP_QSTR_job_output), MP_ROM_PTR(&kora_job_output_obj) },
    { MP_ROM_QSTR(MP_QSTR_jobs_shown), MP_ROM_PTR(&kora_jobs_shown_obj) },
    { MP_ROM_QSTR(MP_QSTR_kill), MP_ROM_PTR(&kora_kill_obj) },
    { MP_ROM_QSTR(MP_QSTR_assign), MP_ROM_PTR(&kora_assign_obj) },
    { MP_ROM_QSTR(MP_QSTR_uptime), MP_ROM_PTR(&kora_uptime_obj) },
    { MP_ROM_QSTR(MP_QSTR_volumes), MP_ROM_PTR(&kora_volumes_obj) },
    { MP_ROM_QSTR(MP_QSTR_assigns), MP_ROM_PTR(&kora_assigns_obj) },
    { MP_ROM_QSTR(MP_QSTR_key), MP_ROM_PTR(&kora_key_obj) },
    { MP_ROM_QSTR(MP_QSTR_mode), MP_ROM_PTR(&kora_mode_obj) },
    { MP_ROM_QSTR(MP_QSTR_bar), MP_ROM_PTR(&kora_bar_obj) },
    { MP_ROM_QSTR(MP_QSTR_panel), MP_ROM_PTR(&kora_panel_obj) },
    { MP_ROM_QSTR(MP_QSTR_esc_break), MP_ROM_PTR(&kora_esc_break_obj) },
    { MP_ROM_QSTR(MP_QSTR_size), MP_ROM_PTR(&kora_size_obj) },
    { MP_ROM_QSTR(MP_QSTR_console_screen), MP_ROM_PTR(&kora_console_screen_obj) },
    { MP_ROM_QSTR(MP_QSTR_row), MP_ROM_PTR(&kora_row_obj) },
    { MP_ROM_QSTR(MP_QSTR_repl), MP_ROM_PTR(&kora_repl_obj) },
    { MP_ROM_QSTR(MP_QSTR_peek), MP_ROM_PTR(&kora_peek_obj) },
    { MP_ROM_QSTR(MP_QSTR_peek16), MP_ROM_PTR(&kora_peek16_obj) },
    { MP_ROM_QSTR(MP_QSTR_peek32), MP_ROM_PTR(&kora_peek32_obj) },
    { MP_ROM_QSTR(MP_QSTR_peek64), MP_ROM_PTR(&kora_peek64_obj) },
    { MP_ROM_QSTR(MP_QSTR_poke), MP_ROM_PTR(&kora_poke_obj) },
    { MP_ROM_QSTR(MP_QSTR_poke16), MP_ROM_PTR(&kora_poke16_obj) },
    { MP_ROM_QSTR(MP_QSTR_poke32), MP_ROM_PTR(&kora_poke32_obj) },
    { MP_ROM_QSTR(MP_QSTR_poke64), MP_ROM_PTR(&kora_poke64_obj) },
    { MP_ROM_QSTR(MP_QSTR_call), MP_ROM_PTR(&kora_call_obj) },
    { MP_ROM_QSTR(MP_QSTR_address), MP_ROM_PTR(&kora_address_obj) },
    { MP_ROM_QSTR(MP_QSTR_machine), MP_ROM_PTR(&kora_machine_obj) },
    { MP_ROM_QSTR(MP_QSTR_sound_info), MP_ROM_PTR(&kora_sound_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_sound_play), MP_ROM_PTR(&kora_sound_play_obj) },
    { MP_ROM_QSTR(MP_QSTR_sound_voice), MP_ROM_PTR(&kora_sound_voice_obj) },
    { MP_ROM_QSTR(MP_QSTR_Fault), MP_ROM_PTR(&mp_type_Fault) },
    { MP_ROM_QSTR(MP_QSTR_COOKED), MP_ROM_INT(CON_COOKED) },
    { MP_ROM_QSTR(MP_QSTR_RAW), MP_ROM_INT(CON_RAW) },
    { MP_ROM_QSTR(MP_QSTR_EVENTS), MP_ROM_INT(CON_EVENTS) },
    { MP_ROM_QSTR(MP_QSTR_TOP), MP_ROM_INT(CON_BAR_TOP) },
    { MP_ROM_QSTR(MP_QSTR_BOTTOM), MP_ROM_INT(CON_BAR_BOTTOM) },
};
static MP_DEFINE_CONST_DICT(kora_globals, kora_globals_table);

const mp_obj_module_t kora_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&kora_globals,
};
MP_REGISTER_MODULE(MP_QSTR__kora, kora_module);
