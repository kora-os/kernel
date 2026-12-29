# Writing a Userland Program

This describes how to write, build, and run a userland program for KoraOS **as
it is today**: there is no on-device compiler and the C library is still
small. Programs are
cross-compiled on the host into position-independent ELF executables, installed
onto the FAT32 image under `/bin`, and loaded from there at runtime.

## The environment you get

A program runs in EL0 with a deliberately small runtime:

- **A small C library.** [`user/libc`](../user/libc) provides
  the freestanding headers (`<stddef.h>`, `<stdint.h>`, `<limits.h>`,
  `<stdbool.h>`, `<stdarg.h>`, `<float.h>`, ...), `<string.h>`, `<ctype.h>`,
  `<errno.h>`, `<stdlib.h>` (conversions, `qsort`/`bsearch`, `rand`,
  `atexit`, the heap) and `<stdio.h>` (`printf` and friends, `fopen`,
  `fgets`, `fread`, `fwrite`, `fseek`, `remove`, `rename`; `stdout` is line
  buffered, `stderr` is unbuffered but sends each `fprintf` in one write,
  `exit` flushes and closes everything; `sscanf` and `fscanf` read numbers
  and fields back, `scanf` reads the raw console described below),
  `<setjmp.h>`,
  `<signal.h>` (`signal` and `raise` only: a handler runs when the program
  itself raises the signal, nothing arrives from outside) and `<math.h>`
  (the C99 functions for `double` and `float`, from musl; the `long double`
  ones compute at double precision; no `M_PI`, which is not ISO C) and
  `<time.h>` (`clock` counts microseconds since boot; `mktime`, `gmtime`,
  `strftime` and the rest work in UTC; `time` returns -1, since there is no
  wall clock yet), `<assert.h>` (a failed assertion reports on `stderr` and
  aborts) and `<inttypes.h>`. `stdin`
  is the shell's console, which hands over whole lines (below). See
  [libc-plan.md](../project_doc/libc-plan.md) for what is still missing.
  Programs print through `stdout` and report errors on `stderr`; they never
  name the console by file descriptor (`write(1, ...)`), which
  `tests/check-console-fds.py` enforces. libk
  ([`user/libk/koraos.h`](../user/libk/koraos.h)) flushes `stdout` where the
  console changes hands: before `spawn` starts a child (which writes to the
  console directly). A program
  that draws with escape sequences and no newline ends each frame with
  `fflush(stdout)`. `koraos.h` includes
  `<stddef.h>`, `<stdio.h>`, `<stdlib.h>` and `<string.h>`. The KoraOS calls
  themselves are in [syscalls.md](syscalls.md).
- **Floating point.** C code may use `float` and `double`: the kernel keeps
  each task's FP/SIMD registers and switches them lazily. `long double` is
  IEEE binary128, which the hardware cannot compute with, and there is no
  compiler-rt: avoid arithmetic in it (the link fails on `__addtf3` and
  friends). `strtold` and `%Lf` work at double precision.
- **A ~4 KB stack, unless you ask for more.** A program's main thread gets a
  single-page user stack (other threads get 16 KB), so keep large buffers off
  the stack (use `malloc`, or static arrays). Nothing protects what lies below
  it: a larger frame writes over kernel memory and the kernel faults later,
  somewhere else. The build refuses a function whose frame passes 2 KB
  (`-Wframe-larger-than=2048`); a path (`KORA_PATH_MAX`, 4128 bytes) alone
  passes it. A program that needs more (an interpreter, say) declares its
  main thread's stack when it is linked, `-Wl,-z,stack-size=N` (in
  its `koraos_add_program`'s `FLAGS`), and gets `N` bytes rounded
  up to whole pages, up to 1 MB; a larger request makes the spawn fail. A
  thread asks for its own with `thread_create_stack(fn, arg, core, size)`.
  `task_info` reports each thread's stack (`stack_base`, `stack_size`).
- **A heap that grows with the system's free memory.** `malloc`, `free`,
  `calloc` and `realloc` (16-byte aligned) come from the libc
  ([`user/libc/src/stdlib/malloc.c`](../user/libc/src/stdlib/malloc.c)), a
  TLSF allocator over 64 KB
  pools of pages; blocks over 256 KB get page runs of their own. For whole
  pages, call `alloc_pages`/`free_pages` directly. Whatever you do not free is
  reclaimed when your program is reaped. `kheap_info()` reports the heap's
  pools and usage. The heap is shared by all your threads, behind one lock.
- **A flat identity map.** Pointers are physical addresses; e.g. `fb_info()`
  hands you the framebuffer address and you write pixels to it directly.
- **Preemptive processes on every core.** Each program runs on one core for
  life, the least-loaded one unless you choose (`SPAWN_CORE(n)`, or `cmd @n`
  in the shell); programs on different cores run in parallel, and those on one
  core get 10 ms time slices in turn. `ps` lists them. `spawn` runs a child to completion before returning (then `wait` reaps
  it); `spawn_flags(..., SPAWN_NOWAIT)` starts it in the background, and
  `waitpid(-1, &code, WNOHANG)` collects finished children without blocking.
  `spawn_std` also sets the child's stdin, stdout and stderr (a file of
  yours, or a console handler's port: see `condemo`); `isatty(1)` tells
  whether your stdout is a console. To wait for several things at once (your
  ports, a child's end, another thread), give each a signal bit and sleep in
  `sig_wait` (`port_signal`, `SPAWN_SIGNAL`, `sig_on_end`, `sig_send`);
  `condemo` serves its program's packets and notices its end that way.
  `msleep(ms)` sleeps; `uptime_us()` reads a microsecond clock without a
  syscall. `forbid()`/`permit()` keep the CPU and the kernel to yourself while
  you poke at kernel structures (see [locking.md](locking.md)). `kill(pid)`
  (the shell's `kill <pid>`) ends another program.
- **Threads and jobs.** `thread_create(fn, arg, core)` runs `long fn(void
  *arg)` in a new thread of your program, on `core` for life (`-1`: the
  least-loaded core); everything but the stack and registers is shared.
  `thread_join(tid, &result)` waits for it and collects `fn`'s return value
  (or `thread_exit(value)`'s). Guard shared data with a `mutex_t`
  (`mutex_lock`/`mutex_unlock`). On top, the TempleOS-style job API queues a
  function to a core and collects the result later: `job_t *job =
  job_queue(fn, arg, core)`, then `long r = job_result(job)`. `exit()` from any
  thread (or returning from `main`) ends the whole program, all threads
  included; if the main thread calls `thread_exit` instead, the program runs
  on until its last thread ends. About 32 tasks exist system-wide, so join
  threads before starting many more. `sysinfo()` tells how many cores are
  online. For lock-free counters and flags, libk has atomics on any `int`,
  `long` or pointer: `atomic_get`/`atomic_set` (acquire/release),
  `atomic_add` (returns the new value), `atomic_inc`/`atomic_dec`,
  `atomic_swap` and `atomic_cas`, plus `cpu_relax()` for spin loops.
  userland's [`jobdemo.c`](https://github.com/kora-os/userland/blob/main/src/jobdemo.c) and [`pindemo.c`](https://github.com/kora-os/userland/blob/main/src/pindemo.c)
  are worked examples of jobs and of pinned sub-processes.
- **Screens.** Under the screen manager (`screens prog [args] + prog
  [args]`, userland's [`screens.c`](https://github.com/kora-os/userland/blob/main/src/screens.c)) a program opens a screen
  of its own with libscreen ([`user/libscreen/screen.h`](../user/libscreen/screen.h)):
  `screen_t *s = screen_open("title")` gives a pixel buffer as large as the
  display (`s->pixels`, `s->width`, `s->height`, `s->pitch`), your program's
  own memory, which the manager only reads; NULL when no manager runs.
  `screen_open_size("title", 320, 200)` gives one of a size of its own
  (8x8 to 4096x2160), and `screen_resize(s, w, h)` changes it (new black
  pixels to draw again): the manager scales the screen to the display, its
  aspect kept and centred between black bands, by a whole factor when it
  fits twice or more, so pixel art stays sharp. Draw into it, then `screen_damage(s, x, y, w, h)`: the
  manager copies that rectangle while the screen is in front, and the
  display shows it from the next frame on, whole: it never shows a picture
  half copied. Report a picture's changes in one call, as each may wait for a
  frame: `screen_damage` returns once the rectangle is copied, which is at
  the next frame when the display does not show the last one yet. For an
  animation, `screen_frames(s, 1)` sets a signal at every frame
  (`screen_frame_signal(s)`): wait for it with the screen's own, and draw one
  picture each time. A program with more to do than draw uses
  `screen_damage_start` and goes on, leaving the pixels alone until
  `screen_damage_done(s)` (the screen's signal says when to look); consoles
  do, so their programs' text is not held to a write a frame.
  Meta+M brings the next screen to front; the keys go to the front screen's
  program as events, read with `screen_event` after
  `sig_wait(screen_signal(s))`. So do the mouse's (`INPUT_EVENT_MOUSE`): the
  manager draws the pointer, and `x` and `y` are its position on your
  screen, in your screen's pixels however it is scaled (its nearest edge
  over a band), with the buttons held and the wheel's turn. `screen_keys(s,
  id, flags)` sends the keys typed on your screen to another screen's
  program instead (the mouse stays yours), and with `SCREEN_KEYS_FRONT` a
  key brings that screen to front: KoraCLI's canvas sends them to KoraCLI's
  console, whose screen's id `console_size()` answers. If the manager ends, `screen_gone(s)` says so
  (the same signal wakes you): close the screen and stop. `screen_close`, or
  the program's end, closes it. Userland's [`gfxdemo.c`](https://github.com/kora-os/userland/blob/main/src/gfxdemo.c) is the smallest example,
  and `gfxdemo bars` its animation, a picture a frame.
  An **indexed screen**, `screen_open_indexed("title", 320, 200)`, has a
  byte a pixel instead (`s->indexes`, `s->pitch` bytes a row, `s->pixels`
  NULL), a colour's number from 0 to 255, and a palette of 256 colours
  (`s->palette`, VGA's to begin with) that the manager looks each one up in
  as it copies it, as a VGA's mode 13h or an Amiga's screens did.
  `screen_palette(s, first, count, colours)` changes colours and shows them
  at once, all over the screen, without your program drawing again: colour
  cycling and fades cost it nothing (`gfxdemo palette` turns its palette a
  frame at a time). Change the palette with it only, never by writing into
  `s->palette`, which the manager reads; an indexed screen also uses a
  quarter of the memory.
  The home computers' and PCs' **modes** are in
  [`user/libscreen/modes.h`](../user/libscreen/modes.h):
  `screen_open_mode("title", screen_mode_named("vga"), 0)` opens an indexed
  screen with a mode's size, colours and pixels' shape. The names are `cga`,
  `cga-hi`, `ega`, `ega-hi`, `vga`, `vga-x`, `vga-hi`, `amiga`, `amiga-hi`,
  `c64`, `c64-multi`, `spectrum`, `bbc0`, `bbc1` and `bbc2`; `screen_mode(i)`
  goes through them, and `gfxdemo modes` shows them. A VGA's 320x200 filled
  a 4:3 monitor, so its pixels are 5 wide to 6 tall, and the manager shows
  them so; where the display has no whole blocks of nearly that shape they
  differ a little in size. `SCREEN_SQUARE` instead of 0 asks for square
  pixels, and `screen_pixel_shape(s, width, height)` sets the shape of any
  screen's pixels, whenever you like.
  Programs that keep track of held keys can call `screen_watch_focus(s)`.
  On `SCREEN_EVENT_FOCUS_LOST` from `screen_event()`, release every held key
  because the matching key-up events may be sent to a different screen.
  For pictures of 8-bit colour indexes, [`user/libscreen/palette.h`](../user/libscreen/palette.h)
  has VGA's palette, `palette_render` (indexes through a palette into the
  screen's pixels) and `palette_flood` (flood fill), with no system calls. A
  program that drives the display and the keyboard itself (`fb_claim`,
  `input_claim`) first borrows them from the manager with `screens_borrow()`,
  and gives them back with `screens_return()` or by ending.
- **Consoles.** A console on a screen (`user/libscreen/console.h`) is a
  terminal its programs use as stdin, stdout and stderr: the shell runs on
  one, so your program does too, and `newcon program` runs one in a console
  of its own. Reads are cooked by default: the console edits the line
  (arrows, Home/End, history with Up/Down) and a read gets it once Enter is
  pressed, with Ctrl+D as the end of input. `console_mode(CON_RAW)` hands
  your program each key as typed instead, unechoed (arrows as xterm escape
  sequences), and `console_mode(CON_COOKED)` goes back.
  `console_font(psf, size)` draws the console your stdout is in a PSF2
  font (NULL: the built-in 8x8 one), as the `font` command does; the
  console resizes, so ask for its size again (`ESC [ 18 t`, or
  `console_size`) if you lay text out by it. `console_size(&size)`, with a
  `struct con_size`, gives the console's screen a size in pixels (as
  `display WxH` does; both 0 only asks) and answers its size and the
  grid's columns and rows. `console_row(row, text, size, &info)` reads a
  row of the grid back as the screen shows it, whoever wrote it (-1: the
  cursor's row), with whether it wrapped into the next row and where the
  cursor is (`struct con_row`). F1 to F12 come as xterm's sequences (`ESC O P` to
  `ESC O S`, then `ESC [ 15 ~` to `ESC [ 24 ~`).
  `console_mode(CON_EVENTS)` hands your program each key press as an
  event instead, read with `console_events(events, max)`: a `struct
  con_key_event` with the key's position (`KEY_*`), the modifiers held
  (`INPUT_MOD_*`) and the character it types, so ESC, the F-keys and
  modified keys need no parsing (Shift+PgUp/PgDn still scroll, Ctrl+C is
  still a break). `console_bar(CON_BAR_TOP or CON_BAR_BOTTOM, text)` shows
  a bar above or below the text grid, in reverse video, which output never
  overwrites; the grid loses a row for each, and `NULL` takes the bar
  away. `console_esc_break(1)` makes ESC a break for your program instead
  of a key (allocate `SIG_BREAK` first, or it ends you), until
  `console_esc_break(0)` or your end. Ctrl+C ends the
  program: the shell sends the one it runs in front a break, which ends it,
  and newcon kills its own. A program that wants to stop cleanly instead
  calls `sig_alloc(SIG_BREAK)` and checks the bit (`sig_set(0, 0)`) or waits
  for it; a second Ctrl+C while the first is still set ends it anyway. In
  cooked mode Ctrl+C also drops the line being typed and ends a waiting read
  with an empty line. On the
  kernel console these do nothing: it is always raw, with no
  editing at all.
- **`main` signature.** Either `int main(void)` or `int main(int argc, char
  **argv)`; the libc's entry stub
  [`user/libc/src/crt/crt0.S`](../user/libc/src/crt/crt0.S) calls `main` and
  passes its return value to `exit`, which runs the `atexit` handlers.

## The smallest program

```c
/* src/greet.c */
#include "libk/koraos.h"

int main(int argc, char **argv) {
    printf("hello");
    for (int i = 1; i < argc; i++) {
        printf(" %s", argv[i]);
    }
    printf("\n");
    return 0;
}
```

`koraos.h` brings in `<stdio.h>`, and the line reaches the console at its
newline, in one write. Look at userland's programs for patterns:
[`hello.c`](https://github.com/kora-os/userland/blob/main/src/hello.c) (minimal), [`echo.c`](https://github.com/kora-os/userland/blob/main/src/echo.c) (argv),
[`cat.c`](https://github.com/kora-os/userland/blob/main/src/cat.c) and [`ls.c`](https://github.com/kora-os/userland/blob/main/src/ls.c) (the file syscalls),
[`init.c`](https://github.com/kora-os/userland/blob/main/src/init.c) (spawning), [`gfxdemo.c`](https://github.com/kora-os/userland/blob/main/src/gfxdemo.c) (framebuffer),
and [`condemo.c`](https://github.com/kora-os/userland/blob/main/src/condemo.c) (consoles of the console library,
`user/libconsole`, drawn in windows on the framebuffer or on a screen; its
registration in userland's `CMakeLists.txt` shows how a program links the
libraries, `LIBS koraos_screen`).

## Building it

Programs live outside the kernel: KoraOS's own in
[userland](https://github.com/kora-os/userland), a bigger one in a
repository of its own (see below). In userland, add it to the list in
`CMakeLists.txt` that suits it, next to the existing ones:

```cmake
foreach(name hello init echo greet ...)
    koraos_add_program(${name} SOURCES "${SRC}/${name}.c")
```

That is all. `koraos_add_program` builds it with the SDK
([`cmake/koraos-sdk.cmake`](../cmake/koraos-sdk.cmake)): it compiles the
source and links it with libk (`syscall.S`, the mutex, jobs and heap
diagnostics), libconsole and the libc archive (entry point, C library,
malloc) into a standalone **position-independent** ELF (`-fPIE -Wl,-pie`),
using the same cross toolchain as the kernel:

```
--target=aarch64-none-elf -mcpu=cortex-a72 -ffreestanding -nostdlib
-fno-builtin -fno-stack-protector -fPIE -O2 -Wall
-Wframe-larger-than=2048 -Werror=frame-larger-than -isystem user/libc/includes
```

A program that opens screens or consoles on them names libscreen:
`koraos_add_program(newcon SOURCES newcon.c LIBS koraos_screen)`.

Extra flags for one program go after `FLAGS`, for example
`koraos_add_program(fpprobe SOURCES fpprobe.c FLAGS -mgeneral-regs-only)`.

The linker is told to emit classic `DT_RELA` relocations
(`--pack-dyn-relocs=none`), because the kernel's ELF loader
([`src/user/elf.c`](../src/user/elf.c)) only handles `ET_DYN` images with
`R_AARCH64_RELATIVE` relocations, no dynamic linking, no other reloc types.

Build from [kora](https://github.com/kora-os/kora) as usual (`mtools` is
required so the FS image can be assembled):

```bash
./build.sh --target qemu_virt
```

Userland installs `greet.elf` as `bin/greet` (the `.elf` suffix is
stripped), and kora writes it onto the FAT32 image as `/bin/greet` and
rebuilds the kernels around it. See [filesystem.md](filesystem.md) for how
the image is put together.

### In a repository of its own

The SDK is what every program builds against: the kernel's probes here,
userland, KoraCLI and the emulators. A CMake project with a cross
toolchain for `aarch64-none-elf` (this repository's
`cmake/aarch64-toolchain.cmake`, or its own) includes it from a kernel
checkout and gets the libraries as targets (`koraos_libc`, `koraos_k`,
`koraos_console`, `koraos_screen`, with their include directories), the
flags (`KORAOS_USER_COMPILE_FLAGS`, `KORAOS_USER_LINK_FLAGS`) and
`koraos_add_program`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(greet C ASM)
include("${KORAOS_KERNEL}/cmake/koraos-sdk.cmake")
koraos_add_program(greet SOURCES greet.c LIBS koraos_screen)  # greet.elf
```

```bash
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=$KERNEL/cmake/aarch64-toolchain.cmake \
    -DKORAOS_KERNEL=$KERNEL
cmake --build build
```

A project that builds with `add_executable` instead (and a toolchain that
links through the compiler driver) links the library targets with
`target_link_libraries` and sets the user flags itself.

## Running it

Boot and use the shell (from kora, `./build.sh --run` builds and boots):

```bash
kernel/run-qemu.sh --target qemu_virt --build-dir build/kernel
```

```
$ greet world
hello world
$ ls /bin
```

The shell resolves a bare command name to `/bin/<name>` and `spawn`s it, so
`greet world` runs `/bin/greet` with `argv = {"greet", "world"}`. You can also
spawn by absolute path.

## Shipping non-program files

To put data files on the image (not programs), install them: userland's
`fsroot/` is mirrored into the image root, and a project of its own installs
its files where the volume should have them (`install(FILES ... DESTINATION
...)`, as KoraCLI installs `koracli/` and `python/`). Read them from a program
with `open` / `read` / `close`.

## Constraints to keep in mind

- Names/paths are **UTF-8**; a `struct dirent` name can be up to 765 bytes.
- `argv` is capped at 16 entries.
- A program the shell runs in the foreground keeps the shell waiting until it
  exits; run long jobs with `&`. Only one program should read the console at
  a time: concurrent readers would take turns getting characters.
- The filesystem is **read-only**, a program cannot create or modify files yet.
