/* KoraOS userland API (libk): the OS calls and helpers that are not ISO C.
 * The C library itself (user/libc: <stdlib.h>, <string.h>, ..., malloc and the
 * program entry point) is included from here, so a program needs only this
 * header. Links against user/libk/syscall.S and the libc archive.
 *
 * The calls are shaped like their POSIX namesakes, but the numbering is
 * KoraOS-private (see abi.h). Not every call is serviced by the kernel yet;
 * unimplemented ones currently return -1.
 */
#pragma once

#include "abi.h"

#include <_libc/console.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef long ssize_t;

/* Framebuffer geometry, filled by fb_info(). With the flat identity map a user
 * program writes pixels directly to `addr`. */
struct fb_info {
    unsigned long addr;   /* framebuffer base (physical == virtual) */
    unsigned int width;
    unsigned int height;
    unsigned int pitch;   /* bytes per row */
    unsigned int bpp;     /* bits per pixel */
};

/* Filesystem. Paths support cwd, volume/device prefixes and assigns. Names
 * are UTF-8. The kernel mirrors these struct layouts in src/sys/syscall.c;
 * keep them in sync. */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2
#define O_CREAT  0x100
#define O_TRUNC  0x200
#define O_APPEND 0x400
#define O_EXCL   0x800

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* Max name length in UTF-8 bytes incl. NUL (255 UTF-16 units * 3); must match
 * the kernel's FAT32_NAME_MAX + 1. */
#define DIRENT_NAME_MAX 766

struct dirent {
    unsigned long size;
    int is_dir;
    char name[DIRENT_NAME_MAX];
};

struct stat {
    unsigned long size;
    int is_dir;
};

#define KORA_PATH_MAX 4128 // qualified path capacity including NUL
#define VOLUME_BOOT 1u
#define VOLUME_READ_ONLY 2u
#define ASSIGN_IMMUTABLE 1u

struct volume_info {
    char device[8];
    char label[12];
    unsigned int flags;
};

struct assign_info {
    char name[32];
    char target[KORA_PATH_MAX];
    unsigned int flags;
};

/* Console / I/O */
ssize_t write(int fd, const void *buf, size_t len);
ssize_t read(int fd, void *buf, size_t len);

/* Files: access is O_RDONLY, O_WRONLY or O_RDWR, plus optional create,
 * truncate, append and exclusive-create flags. Only pure O_RDONLY opens
 * directories. File cursors stay within EOF; readdir serves directory fds. */
int open(const char *path, int flags);
int close(int fd);
long lseek(int fd, long offset, int whence);
int readdir(int fd, struct dirent *out);   /* 1 = entry, 0 = end, <0 = error */
int stat(const char *path, struct stat *out);
/* Mutations and durable sync return 0 or -1. Rename never overwrites another
 * entry and rejects cross-volume moves; it is the libc's ISO rename()
 * (<stdio.h>), which also sets errno. */
int sync(void);
int unlink(const char *path);
int mkdir(const char *path);
int rmdir(const char *path);
int rename(const char *old_path, const char *new_path);

/* Message ports, as in AmigaOS Exec. A port is a queue of messages owned by
 * one program; a message is a block of the sender's own memory, which the
 * kernel queues by address and never reads or writes. The receiver handles it
 * and gives it back with port_reply(); it then goes to the reply port the
 * sender named, or nowhere. Neither side may touch a message while the other
 * has it, and a message is in flight once at a time.
 *
 *   port_create(name)  a new port, public under `name` (up to 15 bytes) or
 *                      anonymous for NULL or "": its id (> 0), or -1
 *   port_delete(port)  delete one of this program's ports: 0 or -1
 *   port_find(name)    the id of the port named `name`, or -1
 *   port_put(port, msg, reply_port)
 *                      queue msg on any port; reply_port is one of this
 *                      program's ports, or 0 for none: 0 or -1
 *   port_get(port, out)   take the oldest message on one of this program's
 *                      ports: 1, 0 if there is none, or -1
 *   port_wait(port, out)  the same, sleeping until there is one: 1, or -1
 *                      (also when the port is deleted or the program killed)
 *   port_reply(msg)    give back a PORT_MESSAGE received: 0 or -1
 *
 * When a program ends, its ports are deleted and the messages queued on them
 * go back to their senders as PORT_RETURNED; so do the messages it had taken
 * and not replied. Its own messages that a receiver holds keep its memory
 * alive until they are replied. */
#define PORT_MESSAGE 1   /* someone's message: handle it, then port_reply() */
#define PORT_REPLY 2     /* one of ours, back from its receiver */
#define PORT_RETURNED 3  /* one of ours, back unhandled */

struct port_message {
    void *msg;
    int kind;     /* PORT_MESSAGE, PORT_REPLY or PORT_RETURNED */
    int sender;   /* pid of the program that sent it */
};

int port_create(const char *name);
int port_delete(int port);
int port_find(const char *name);
int port_put(int port, void *msg, int reply_port);
int port_get(int port, struct port_message *out);
int port_wait(int port, struct port_message *out);
int port_reply(void *msg);

/* Signals, as in AmigaOS Exec: each thread has 32 signal bits, which say that
 * something happened, and a thread can sleep until any of several is set.
 * That is how one thread waits on several ports, its children and other
 * threads at once: give each source a bit, then wait for all of them.
 *
 *   sig_alloc(bit)     allocate signal `bit` (8..31) of this thread, or for -1
 *                      its highest free one, and clear it: the bit, or -1.
 *                      Bits 0 to 7 are kept for the system.
 *   sig_free(bit)      free it; ports that set it stop: 0 or -1
 *   sig_wait(mask)     sleep until any signal in `mask` is set, then clear
 *                      those and return them (SIG_MASK(bit) makes a mask).
 *                      Returns at once with those already set; 0 for 0.
 *   sig_set(values, mask)  set the signals in `mask` to those of `values` and
 *                      return what all of them were: sig_set(0, 0) only looks,
 *                      sig_set(0, m) clears m
 *   sig_send(tid, mask)    set signals of any thread (a thread id, which is
 *                      the pid for a main thread): 0, or -1 for none such
 *   port_signal(port, bit) set this thread's signal `bit` whenever a message
 *                      arrives on one of this program's ports (at once if one
 *                      is waiting), or -1 to stop: 0 or -1
 *
 * A child's end sets a signal too: spawn it with SPAWN_SIGNAL(bit), below.
 *
 * A signal counts once however often it was set before the wait: after a
 * port's signal, take every message on the port (port_get until it returns
 * 0), and be ready to find none. */
#define SIG_MASK(bit) (1u << (bit))

/* The break signal: Ctrl+C on a console, as AmigaOS's SIGBREAKF_CTRL_C.
 * The program serving a console sends it with sig_send to the program it
 * runs, when that program asked for it (console_run in
 * <libscreen/console.h>); the shell does, and passes it on to its foreground
 * program.
 *
 * A break sent with sig_send ends the program it goes to, unless that thread
 * has allocated the bit with sig_alloc(SIG_BREAK), the one system bit a
 * program may allocate (sig_alloc(-1) never picks it): it then only sets the
 * bit, and the program checks it when it likes (sig_set(0, 0), or
 * sig_wait(SIG_MASK(SIG_BREAK))). A break arriving while the previous one is
 * still set ends even such a program, so two presses stop a stuck one; clear
 * it (sig_wait, or sig_set(0, SIG_MASK(SIG_BREAK))) once it is handled.
 * sig_free(SIG_BREAK) gives breaks back their default. */
#define SIG_BREAK 0

int sig_alloc(int bit);
int sig_free(int bit);
unsigned sig_wait(unsigned mask);
unsigned sig_set(unsigned values, unsigned mask);
int sig_send(int tid, unsigned mask);
int port_signal(int port, int bit);
int sig_on_end(int pid, int bit);

/* Screen managers. A screen manager takes the screen and the keyboard from
 * the kernel's console and gives them to programs of its own; the kernel
 * gives them back to the console when it ends, crashed or not.
 *
 *   sig_on_end(pid, bit)  set this thread's signal `bit` when process `pid`
 *                      ends (any process, as SPAWN_SIGNAL does for a child),
 *                      once; -1 stops watching: 0, or -1 for a bit not
 *                      allocated or a process already gone
 *   input_claim(bit)   this thread takes the input events from now on: each
 *                      one queued sets signal `bit` (at once if some wait),
 *                      and the console gets none. -1 gives them back: 0, or
 *                      -1 if another thread holds them
 *   input_read(events, max)  take up to `max` (1..32) queued events, oldest
 *                      first: how many (0 for none), -1 without the claim
 *   input_focus(pid)   tell the kernel which process the events go on to
 *                      (the front screen's owner), for the debug console's
 *                      keylog only: 0, or -1 without the claim
 *   fb_claim(on)       1 takes the screen: the console stops drawing (it
 *                      keeps the text printed meanwhile) and fb_info's
 *                      framebuffer is the caller's; 0 gives it back and the
 *                      console redraws it: 0, or -1 if another holds it
 *
 * An event is what a key did: its position (a USB HID usage, KEY_*), the
 * modifiers after it, and the character it types under the layout. Or what a
 * mouse did (INPUT_EVENT_MOUSE): a movement (x, y), the buttons held after it
 * and a turn of the wheel; the screen manager keeps the pointer's position. */
#define INPUT_EVENT_KEY_DOWN 1
#define INPUT_EVENT_KEY_UP 2
#define INPUT_EVENT_MOUSE 3
#define INPUT_FLAG_REPEAT 0x01    /* key down: an auto-repeat */
#define INPUT_FLAG_ABSOLUTE 0x02  /* mouse: x, y are a position, 0..INPUT_ABS_MAX */
#define INPUT_ABS_MAX 32767

#define INPUT_BUTTON_LEFT 0x01
#define INPUT_BUTTON_RIGHT 0x02
#define INPUT_BUTTON_MIDDLE 0x04
#define INPUT_BUTTON_SIDE 0x08
#define INPUT_BUTTON_EXTRA 0x10

#define INPUT_MOD_LEFT_CTRL 0x0001
#define INPUT_MOD_LEFT_SHIFT 0x0002
#define INPUT_MOD_LEFT_ALT 0x0004
#define INPUT_MOD_LEFT_GUI 0x0008   /* Meta: Command, or the Windows key */
#define INPUT_MOD_RIGHT_CTRL 0x0010
#define INPUT_MOD_RIGHT_SHIFT 0x0020
#define INPUT_MOD_RIGHT_ALT 0x0040  /* AltGr where the layout has one */
#define INPUT_MOD_RIGHT_GUI 0x0080
#define INPUT_MOD_CAPS_LOCK 0x0100
#define INPUT_MOD_NUM_LOCK 0x0200
#define INPUT_MOD_CTRL (INPUT_MOD_LEFT_CTRL | INPUT_MOD_RIGHT_CTRL)
#define INPUT_MOD_SHIFT (INPUT_MOD_LEFT_SHIFT | INPUT_MOD_RIGHT_SHIFT)
#define INPUT_MOD_ALT (INPUT_MOD_LEFT_ALT | INPUT_MOD_RIGHT_ALT)
#define INPUT_MOD_GUI (INPUT_MOD_LEFT_GUI | INPUT_MOD_RIGHT_GUI)

#define KEY_A 0x04  /* letters follow in order, to KEY_A + 25 */
#define KEY_M 0x10
#define KEY_ENTER 0x28
#define KEY_ESCAPE 0x29
#define KEY_F1 0x3A  /* F1 to F12 follow in order, to KEY_F1 + 11 */
#define KEY_LEFT_CTRL 0xE0  /* the modifiers follow, to KEY_RIGHT_GUI */
#define KEY_LEFT_GUI 0xE3
#define KEY_RIGHT_GUI 0xE7

struct input_event {
    unsigned char type;       /* INPUT_EVENT_* */
    unsigned char flags;      /* INPUT_FLAG_* */
    unsigned short modifiers; /* INPUT_MOD_* after the event */
    unsigned int time_ms;     /* uptime when it was queued */
    union {
        unsigned short keycode;   /* KEY_*: the key's position */
        short x;                  /* mouse: the movement right, or the position */
    };
    unsigned char source;     /* the device that sent it */
    union {
        unsigned char reserved;
        unsigned char buttons;    /* mouse: INPUT_BUTTON_* held after it */
    };
    union {
        unsigned int codepoint;   /* key down: the Unicode character, or 0 */
        struct {
            short y;              /* mouse: the movement down, or the position */
            signed char wheel;    /* mouse: the wheel's turn, away from you > 0 */
            unsigned char unused;
        };
    };
};

#define INPUT_READ_MAX 32

int input_claim(int bit);
int input_read(struct input_event *events, int max);
int input_focus(int pid);
int fb_claim(int on);

// Change cwd, or copy its volume-qualified canonical spelling (including NUL).
// Both return 0 on success and -1 on failure; failed chdir preserves cwd.
int chdir(const char *path);
int getcwd(char *buf, size_t size);
// Enumerators return 1 for an item, 0 at end, -1 on failure.
int volume_info(unsigned int index, struct volume_info *out);
int assign_info(unsigned int index, struct assign_info *out);
// Assign a directory target; NULL target removes an assign. sys is fixed.
int assign(const char *name, const char *target);

/* Memory. alloc_pages() returns `count` contiguous zeroed pages (NULL on
 * failure); free_pages() takes the base address back (0, or -1 if the run is
 * not yours). Pages a program does not free are reclaimed when it is reaped.
 * The libc's malloc() and friends build a heap on top: 16-byte aligned blocks
 * from pools of pages, so the heap grows as long as the system has free pages.
 * Every thread of a program may use them at once. */
#define KORAOS_PAGE_SIZE 4096

void *alloc_pages(size_t count);
int free_pages(void *base);

/* Heap diagnostics, walked from the pools (for tests and curious programs;
 * user/libk/heap.c over the libc's malloc). */
struct kheap_info {
    size_t pools;          /* page-run pools backing malloc */
    size_t pool_bytes;     /* their total size */
    size_t used_blocks;    /* live malloc blocks in the pools */
    size_t used_bytes;     /* their size, headers included */
    size_t free_bytes;     /* free space in the pools */
    size_t direct_allocs;  /* large blocks with page runs of their own */
    size_t direct_bytes;
    size_t bad_frees;      /* misaligned or double frees ignored */
    size_t corrupt;        /* inconsistencies found in the pools (should be 0) */
};
void kheap_info(struct kheap_info *out);

/* Process control. Scheduling is preemptive: every runnable thread gets time
 * slices of one 10 ms tick in turn on its core.
 *
 * spawn_flags() starts a child; without SPAWN_NOWAIT it returns only once the
 * child has exited, with SPAWN_NOWAIT at once (a background job). Either way
 * the child must then be reaped: waitpid() collects child `pid` (or any child
 * for -1), storing its exit code in *code (may be NULL) and returning its pid;
 * with WNOHANG it returns 0 instead of blocking if none has exited yet. Both
 * return -1 on failure (no such program, or no such child). spawn() and wait()
 * are the simple forms: run to completion, then collect the exit code. A child
 * whose parent exits first is reaped by the kernel. */
#define SPAWN_NOWAIT 1
/* Run the child on core n (0..3); without it the kernel picks the online core
 * with the fewest tasks. A task stays on its core for life. */
#define SPAWN_CORE(n) ((((n) + 1) & 0xf) << 8)
/* Set signal `bit` of the spawning thread (one it allocated) when the child
 * ends; it still has to be reaped with waitpid(). */
#define SPAWN_SIGNAL(bit) ((((bit) + 1) & 0x3f) << 12)
#define WNOHANG 1

/* exit() (<stdlib.h>) ends the whole program, from any of its threads
 * (returning from main calls it): its other threads die too. */
int libk_spawn_flags(const char *name, int argc, char *const argv[], int flags); /* raw */

/* The console is shared, and the child writes straight to it: what this
 * program still holds in stdout's buffer goes out first, so the text comes
 * out in the order it was written. */
static inline int spawn_flags(const char *name, int argc, char *const argv[], int flags) {
    fflush(stdout);
    return libk_spawn_flags(name, argc, argv, flags);
}

/* Standard handles. A program's stdin, stdout and stderr are each the kernel
 * console (STD_CONSOLE), one of its open files (STD_FILE, value = the fd) or
 * a console handler's message port (STD_PORT, value = the port id); see
 * <_libc/console.h>, also for the packets a handler serves. A child gets its
 * parent's, files duplicated with their cursors, unless spawn_std() names
 * others: this program's own fds and ports. std_handles() fills out[0..2]
 * (0, or -1); the libc reads them itself, so programs rarely need it. */
int std_handles(struct std_handle out[3]);

struct spawn_request {
    const char *name;
    int argc;
    int flags;            /* as for spawn_flags() */
    char *const *argv;
    struct std_handle std[3];
};
int libk_spawn_std(const struct spawn_request *request); /* raw */

/* spawn_flags() with the child's standard handles: pid, or -1 (also for a file
 * or port this program does not have). */
static inline int spawn_std(const char *name, int argc, char *const argv[], int flags,
                            const struct std_handle std[3]) {
    struct spawn_request request = {name, argc, flags, argv,
                                    {std[0], std[1], std[2]}};
    fflush(stdout);
    return libk_spawn_std(&request);
}

/* Whether stdin (0), stdout (1) or stderr (2) is a console: the kernel's or a
 * console handler's, not a file. From the libc; any other number is not. */
int isatty(int fd);
/* A console handler's input mode, for stdin: CON_COOKED (the default: whole
 * lines, edited and echoed by the console), CON_RAW (each key as typed, no
 * echo), as AmigaOS's CON: and RAW:, or CON_EVENTS (each key press as an
 * event: console_events). 0, or -1 when stdin is not a handler that has the
 * mode (the kernel console is always raw). */
static inline int console_mode(int mode) {
    return __con_mode(mode);
}
/* A console handler's font, for stdout: a PSF2 font (`size` bytes at `psf`,
 * which the handler copies), or NULL for its built-in 8x8 font. The console
 * resizes to the cells the font gives. 0, or -1 when stdout is not a handler
 * that has fonts, or the font is not one it can use. */
static inline int console_font(const void *psf, unsigned long size) {
    return __con_font(psf, size);
}
/* A bar of stdout's console handler, outside its text grid: CON_BAR_TOP or
 * CON_BAR_BOTTOM, showing `text` (UTF-8, in reverse video, cut at the
 * width), or NULL to take it away. The grid loses a row for each bar, and
 * programs asking its size get the rest. 0, or -1 when stdout is not a
 * handler that has bars. */
static inline int console_bar(int which, const char *text) {
    return __con_bar(which, text, text != NULL ? strlen(text) : 0);
}
/* A panel of stdout's console handler over its text grid's last `cols`
 * columns, as tall as the grid, showing `text` (UTF-8, '\n' a new line,
 * escapes as on the grid), or NULL to take it away. The grid's text under
 * it stays, and shows again. 0, or -1 when it is too wide (the grid keeps 8
 * columns) or stdout is not a handler that has a panel (KoraCLI's F1). */
static inline int console_panel(int cols, const char *text) {
    return __con_panel(cols, text, text != NULL ? strlen(text) : 0);
}
/* The size of the screen of stdout's console handler (struct con_size):
 * with size->width and size->height not 0, it is given that size in pixels
 * first, and the console's text grid laid out again in it, as for a font
 * (KoraCLI's `display WxH`); the screen manager scales it to the display.
 * 0 with the screen's size, the grid's columns and rows and the screen's
 * id with the screen manager (libscreen's screen_keys) in *size, or -1
 * when stdout is not a handler with a screen, or it cannot have that size. */
static inline int console_size(struct con_size *size) {
    return __con_size(size);
}
/* Read back row `row` of the text grid of stdout's console handler, as its
 * screen shows it now, after what this program wrote before (-1: the
 * cursor's row): its text in UTF-8 at `text`, at most `size` bytes of
 * whole characters and no NUL, the blanks at its end left out unless the
 * row wrapped. The answer in *info (struct con_row): the text's length,
 * whether the row wrapped (text went on past its end into the next row, so
 * the two are one line) and the cursor's column and row. 0, or -1 when
 * stdout is not a handler with a grid, or there is no such row. */
static inline int console_row(int row, char *text, unsigned long size, struct con_row *info) {
    struct con_row asked = {row, 0, 0, 0, text, size, 0};
    if (__con_row(&asked) != 0) {
        return -1;
    }
    *info = asked;
    return 0;
}
/* In CON_EVENTS mode, wait for key presses and take up to `max` (at least
 * 1) of them, oldest first: how many, 0 at the end of input, or -1 when stdin
 * is not a handler in that mode. Each is a struct con_key_event: the key's
 * position (KEY_*), the modifiers held (INPUT_MOD_*) and the character it
 * types (0 for none). Shift+PageUp and Shift+PageDown still scroll the
 * console, and Ctrl+C is still its break, not an event. A program reading
 * events does not read stdin with stdio meanwhile. */
static inline long console_events(struct con_key_event *events, unsigned long max) {
    return __con_events(events, max);
}
/* ESC as a break for this program (1) or a key again (0), for stdin's console
 * handler: while it is on, pressing ESC sends the program the break signal
 * (SIG_BREAK) instead of reaching it as a key, and the kernel ends a program
 * that does not handle breaks. It goes off when the program ends. 0, or -1
 * when stdin is not a handler that has the setting. */
static inline int console_esc_break(int on) {
    return __con_esc_break(on);
}

int waitpid(int pid, int *code, int flags);
int getpid(void);  /* the program's pid, the same in all its threads */
int gettid(void);  /* the calling thread's id (the pid in the main thread) */
/* With the debug console's conlog on, copy a console's text to the serial
 * line ('\n' as CR LF), as the kernel console's is: what console handlers
 * show (libscreen/console.c), for whoever reads the line (the smoke test).
 * Returns the bytes copied, 0 with conlog off. */
long conlog(const char *text, size_t length);
void yield(void);
void msleep(unsigned long ms);  /* at least ms milliseconds (up to a 10 ms tick more) */

/* forbid()/permit(), after AmigaOS's Forbid()/Permit(): forbid() takes the big
 * kernel lock and keeps it until the matching permit(), so no other core can
 * be inside the kernel meanwhile, and this task is not preempted (interrupts
 * still run). Use it to look at or poke kernel structures safely. Calls nest
 * and return the new depth (permit: -1 if not forbidden). Blocking (read,
 * msleep, wait) breaks the forbid until the task runs again, as Wait() does on
 * the Amiga; exiting ends it. */
int forbid(void);
int permit(void);

/* kill() ends program `pid` from outside, as if it had called exit(-9): its
 * threads die on their own cores, a blocked one as soon as it is woken for
 * it. It must still be reaped by its parent. Returns 0, or -1 if there is no
 * such running program. There are no signals: a program cannot catch it. */
#define EXIT_KILLED (-9)
int kill(int pid);

/* Faults. A program that faults (reads or writes an address with nothing
 * there or that it may not write, runs an undefined instruction or a BRK,
 * jumps to a misaligned address...) ends with EXIT_FAULT, and the kernel
 * says why on the serial line; the rest of the system goes on.
 *
 * A thread can catch its next fault instead: fault_handler(fn) arms it, and
 * the fault then runs fn(kind, addr, pc, esr) on the thread's own stack in
 * place of the instruction that faulted. `kind` is a FAULT_ value, with
 * FAULT_WRITE added for a write; `addr` the address that faulted (for
 * FAULT_DATA and FAULT_EXEC; 0 for the others), `pc` the instruction's,
 * `esr` the raw syndrome (ESR_EL1). The registers it had are lost, so fn
 * must not return (it would jump to 0): it ends the program or longjmps
 * back. Arming is for one fault: delivering it disarms the handler, so a
 * fault inside fn ends the program; fn arms again if it wants the next.
 * fault_handler(NULL) disarms. Returns 0. */
#define EXIT_FAULT (-11)
enum {
    FAULT_DATA = 1,   /* a load or store: nothing mapped there, or read-only */
    FAULT_EXEC = 2,   /* an instruction fetched from where none may run */
    FAULT_ALIGN = 3,  /* a misaligned PC, SP or access */
    FAULT_UNDEF = 4,  /* an undefined instruction, or one EL0 may not run */
    FAULT_BREAK = 5,  /* a BRK instruction */
    FAULT_OTHER = 6,
};
#define FAULT_WRITE 0x100  /* added to FAULT_DATA (or FAULT_ALIGN) for a store */
#define FAULT_KIND(kind) ((kind) & 0xff)
typedef void (*fault_fn)(unsigned kind, uintptr_t addr, uintptr_t pc, uint64_t esr);
int fault_handler(fault_fn fn);

/* Machine code a program wrote into memory (any RAM it can write, which it
 * may also run) runs only once the caches are told: code_sync() after the
 * last write and before the first call. */
void code_sync(const void *addr, size_t length);

/* The machine and its memory map, as machine_info() reports it: the board,
 * its revision code (the Pi's; 0 on virt), all of its RAM (some of it maybe
 * not mapped), the base of the Pi's peripherals (BCM's "ARM physical"
 * address; 0 on virt), and the mapped ranges, lowest first. A program reads
 * and writes RAM, reads CODE (the kernel's and the programs' code, page 0
 * included: writes fault), and reads and writes DEVICE (the peripherals'
 * registers; an address there with no device may fault, or stop the
 * machine). Everything else faults. Returns 0, or -1 for a bad pointer. */
#define MACHINE_REGIONS_MAX 6
enum { MEM_RAM = 1, MEM_CODE = 2, MEM_DEVICE = 3 };
struct machine_region {
    unsigned long base;
    unsigned long size;
    unsigned int kind;  /* MEM_ */
    unsigned int reserved;
};
struct machine_info {
    char board[32];              /* "Raspberry Pi 3 Model B+", "QEMU virt" */
    unsigned int revision;
    unsigned int region_count;
    unsigned long ram_bytes;
    unsigned long periph_base;
    struct machine_region regions[MACHINE_REGIONS_MAX];
};
int machine_info(struct machine_info *out);

/* The monitor's EDID as the firmware read it at boot (the base block and up
 * to three extensions, 128 bytes each): up to `size` bytes copied into
 * `buf`. Returns its whole length, 0 without one (QEMU, virt, no monitor),
 * or -1 for a bad pointer. <libscreen/edid.h> decodes it. */
long display_edid(void *buf, size_t size);

/* The sound device: the Pi's audio jack, and HDMI when the display takes
 * sound (none under QEMU or on virt). It plays one mix, on every output, of what programs write and of the synthesizer's voices.
 * A program writes 16-bit signed stereo frames (left, then right) at
 * `rate`; they are queued and played in turn. Each voice plays the notes
 * queued on it in turn (sound_play). Silence when nothing is left.
 * sound_info() returns 0, or -1 without a sound device or for a bad
 * pointer. sound_write() queues `count` frames, waiting while the queue is
 * full: it returns the frames queued, all of them unless a break (Ctrl+C)
 * stopped the wait, or -1 without a sound device or for a bad pointer.
 * sound_play() queues a note on its voice, waiting while the voice's queue
 * is full: 0 once queued, 1 when a break stopped the wait (not queued), -1
 * for a bad note or without a sound device. sound_voice() is the notes on
 * a voice (the one playing among them), or -1. */
enum { SOUND_OUTPUT_JACK = 1, SOUND_OUTPUT_HDMI = 2 };
struct sound_info {
    unsigned int rate;           /* frames a second: 48000 */
    unsigned int channels;       /* 2 */
    unsigned int queue_frames;   /* the written frames' queue (100 ms) */
    unsigned int queued_frames;  /* written frames waiting to be played */
    unsigned int outputs;        /* SOUND_OUTPUT_ */
    unsigned int voices;         /* the synthesizer's voices: 4 */
    unsigned int notes;          /* the notes a voice's queue holds: 16 */
    unsigned int reserved;
};
enum { SOUND_SQUARE = 0, SOUND_NOISE = 1 };  /* a note's wave */
enum { SOUND_FLUSH = 1 };  /* the voice emptied and silenced first */
#define SOUND_VOLUME_MAX 15         /* 2 dB a step; 0 is a rest */
#define SOUND_PITCH_MAX 24000000u   /* millihertz */
#define SOUND_FOREVER 0xFFFFFFFFu   /* a length: until the voice is flushed */
struct sound_note {
    unsigned int voice;        /* 0 to voices - 1 */
    unsigned int wave;         /* SOUND_SQUARE or SOUND_NOISE (a new value
                                  `pitch` times a second) */
    unsigned int pitch;        /* millihertz, 0 to SOUND_PITCH_MAX */
    unsigned int volume;       /* 0 (a rest) to SOUND_VOLUME_MAX */
    unsigned int ms;           /* its length, or SOUND_FOREVER */
    unsigned int flags;        /* SOUND_FLUSH */
    unsigned int sync;         /* 0, or the other voices (1 to 3) it starts
                                  with, waiting until they have a note of
                                  the same sync */
    unsigned int reserved;     /* 0 */
};
int sound_info(struct sound_info *out);
long sound_write(const short *frames, size_t count);
int sound_play(const struct sound_note *note);
int sound_voice(unsigned int voice);

/* Frames. The display shows one of its two buffers while the program
 * holding it (fb_claim) draws into the other, then flips: display_flip()
 * shows the other from the next frame on and returns that frame's number,
 * or -1 (the caller does not hold the display, it has one buffer, or the
 * last flip still waits for its frame). A frame is the display's vertical
 * blank where the board reports one, else a tick of a timer at
 * DISPLAY_TIMER_HZ. display_frames(bit) has the calling thread's signal
 * `bit` set at every frame (-1 stops it), for any program, to draw once a
 * frame: 0, or -1 for a bit not allocated or too many watchers.
 * display_state() reports the frame count, the buffers and which is shown:
 * 0, or -1 for a bad pointer. The kernel's console draws into buffers[0],
 * fb_info()'s address, and shows it again when the display comes back: a
 * flip too, so a new holder waits while `pending` is set. */
enum { DISPLAY_FRAMES_NONE = 0, DISPLAY_FRAMES_TIMER = 1, DISPLAY_FRAMES_VSYNC = 2 };
#define DISPLAY_TIMER_HZ 60
struct display_state {
    unsigned long frame;        /* frames since boot */
    unsigned long buffers[2];   /* the buffers; buffers[1] is 0 with one */
    unsigned long flip_frame;   /* the frame the last flip shows from */
    unsigned int shown;         /* the buffer shown, 0 or 1 */
    unsigned int pending;       /* the last flip waits for its frame */
    unsigned int source;        /* DISPLAY_FRAMES_ */
    unsigned int hz;            /* frames a second */
    unsigned int width, height, pitch, bpp;
};
int display_frames(int bit);
int display_state(struct display_state *out);
long display_flip(void);

/* The CPU's speed is the system's to choose: full while there is work, the
 * minimum after a second or so with little. turbo(1) asks for full speed
 * whatever the program does, busy or waiting, and has it when it returns: for
 * a game or anything else that must not start slowly. turbo(0) gives it back;
 * so does the program's end. One wish per program, not a count; full speed
 * lasts until every program that asked gave it back. Returns 0, also where
 * the speed is fixed (config.txt's force_turbo=1, QEMU). */
int turbo(int on);

/* One task (a thread of a program), as task_info() reports it (`ps`). */
#define TASK_NAME_MAX 16
enum { TASK_RUNNING = 0, TASK_READY, TASK_SLEEPING, TASK_ZOMBIE };
struct task_info {
    int pid;                   /* its program */
    int ppid;                  /* 0: started by the kernel, or orphaned */
    unsigned core;             /* the core it runs on, for life */
    unsigned state;            /* TASK_RUNNING .. TASK_ZOMBIE (exited) */
    char name[TASK_NAME_MAX];
    int tid;                   /* the thread; == pid for the main thread */
    unsigned long stack_base;  /* the lowest address of its stack (0: a kernel task) */
    unsigned long stack_size;  /* its size in bytes */
};

/* Fill *out with the index-th live task (0, 1, ...): 1 if there is one, 0
 * past the last, -1 on a bad pointer. Not a snapshot across calls: tasks may
 * come and go in between. */
int task_info(unsigned index, struct task_info *out);

/* The machine at a glance: sysinfo() fills *out (0, or -1 on a bad pointer). */
struct sysinfo {
    unsigned int cpus;          /* cores online: use 0 .. cpus - 1 */
    unsigned int cpus_max;      /* cores the kernel manages */
    unsigned int tick_hz;       /* scheduler ticks per second */
    unsigned int page_size;
    unsigned int tasks;         /* live tasks (threads), zombies included */
    unsigned int tasks_max;
    unsigned int procs;         /* live programs, zombies included */
    unsigned int procs_max;
    unsigned long pages_total;  /* the page pool programs allocate from */
    unsigned long pages_free;
    unsigned long ticks;        /* ticks since boot */
};
int sysinfo(struct sysinfo *out);

/* Threads. A thread runs fn(arg) inside this program, sharing its memory, heap,
 * open files and cwd, with a 16 KB stack and FP/SIMD registers of its own. It
 * stays on `core` (0..3) for life; -1 picks the online core with the fewest
 * tasks. thread_create() returns its id, or -1 (no such core, out of memory
 * or task slots, or the program is exiting). thread_create_stack() gives the
 * thread `stack_size` bytes of stack instead (rounded up to 4 KB pages, at
 * most 1 MB; 0 is the 16 KB default). Nothing guards a stack's end: a thread
 * that outgrows it writes over other memory. Returning from fn, or calling
 * thread_exit(), ends the thread; thread_join() waits for one, stores its
 * result in *value (may be NULL), frees it and returns 0, or -1 for no such
 * thread of this program (or one already joined). An unjoined thread is freed
 * with its program. The program lives until its last thread ends (exit()
 * ends them all), with exit code 0 if nobody called exit(). */
typedef long (*thread_fn)(void *arg);
int thread_new(void (*start)(void), thread_fn fn, void *arg, int core,
               unsigned long stack_size);  /* raw */
void thread_exit(long value) __attribute__((__noreturn__));
int thread_join(int tid, long *value);

void libk_thread_start(void);  /* user/libk/syscall.S */

static inline int thread_create(thread_fn fn, void *arg, int core) {
    return thread_new(libk_thread_start, fn, arg, core, 0);
}

static inline int thread_create_stack(thread_fn fn, void *arg, int core,
                                      unsigned long stack_size) {
    return thread_new(libk_thread_start, fn, arg, core, stack_size);
}

/* A program's main thread has one 4 KB page of stack unless the program
 * declares more when it is linked: -Wl,-z,stack-size=N (N bytes, rounded up
 * to whole pages, at most 1 MB; cmake/userfs.cmake takes it as a program's
 * FLAGS). The kernel reads it from the ELF's PT_GNU_STACK at spawn. */

/* Atomics, for data the threads of a program share, on any int, long or
 * pointer object. Every operation is sequentially consistent except
 * atomic_get (an acquire load) and atomic_set (a release store). The names
 * stay clear of C11's <stdatomic.h>. On the Cortex-A53 they compile to
 * load-acquire/store-exclusive loops.
 *   atomic_get(p)            *p
 *   atomic_set(p, v)         *p = v
 *   atomic_add(p, v)         *p += v, returns the new value (v may be < 0)
 *   atomic_inc(p), atomic_dec(p)   the same with 1 and -1
 *   atomic_swap(p, v)        *p = v, returns the old value
 *   atomic_cas(p, old, new)  if *p == old, *p = new; returns 1 if it did
 * cpu_relax() belongs in a spin-wait loop: it tells the core it is waiting. */
#define atomic_get(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define atomic_set(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define atomic_add(p, v) __atomic_add_fetch((p), (v), __ATOMIC_SEQ_CST)
#define atomic_inc(p) atomic_add((p), 1)
#define atomic_dec(p) atomic_add((p), -1)
#define atomic_swap(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define atomic_cas(p, old, new) __sync_bool_compare_and_swap((p), (old), (new))

static inline void cpu_relax(void) {
#if defined(__aarch64__)
    __asm__ volatile("yield" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
}

/* A lock for data the threads of a program share (user/libk/mutex.c). The
 * holder should keep it briefly: waiters spin, then yield() their core. */
typedef struct {
    volatile int locked;
} mutex_t;
#define MUTEX_INIT {0}
void mutex_lock(mutex_t *m);
int mutex_trylock(mutex_t *m);  /* 1 if it took the lock */
void mutex_unlock(mutex_t *m);

/* Jobs, after TempleOS (user/libk/job.c): queue a function to a core and
 * collect its result later. job_queue() starts fn(arg) on `core` (-1: the
 * least-loaded core) and returns at once, or returns NULL if it cannot (no
 * such core, or out of task slots or memory: about 32 tasks exist system-wide,
 * so collect results before queueing many more). job_result() waits for the
 * job, frees it and returns fn's result. Every job must be collected once. */
typedef struct job job_t;
job_t *job_queue(thread_fn fn, void *arg, int core);
long job_result(job_t *job);

static inline int spawn(const char *name, int argc, char *const argv[]) {
    return spawn_flags(name, argc, argv, 0);
}

/* Exit code of child `pid` once it has exited, or -1 if there is no such child. */
static inline int wait(int pid) {
    int code;
    return waitpid(pid, &code, 0) > 0 ? code : -1;
}

/* Microseconds since boot, from the generic timer's virtual counter (readable
 * at EL0, no syscall). Host tests (LIBK_HOST_TEST) supply their own clock. */
#ifdef LIBK_HOST_TEST
unsigned long uptime_us(void);
#else
static inline unsigned long uptime_us(void) {
    unsigned long count, freq;
    __asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(count));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    return count / freq * 1000000u + count % freq * 1000000u / freq;
}
#endif

/* Graphics */
int fb_info(struct fb_info *out);
