# Tests

## Host unit tests (`tests/host/`)

Pure-logic kernel code (code that does not touch hardware registers) is compiled
with the **host** compiler and run directly on your machine, under
AddressSanitizer and UndefinedBehaviorSanitizer. No cross toolchain, QEMU or
Raspberry Pi is needed, and a run takes a few seconds.

```bash
tests/run-host-tests.sh
```

Requires `clang` (the default `CC`; Apple's clang works), Python 3 and mtools
(`mformat`, `mmd`, `mcopy`) and dosfstools (`fsck.fat`) for real FAT32 fixtures. GCC is not supported:
it rejects the kernel's own `strlen` declaration under `-Werror`.

### Writing a test

- Add `tests/host/<name>_test.c` and a `run_test <name> <kernel sources...>` line
  in `tests/run-host-tests.sh`. Set `TEST_FLAGS` around the line for extra
  compiler flags (the spinlock and kmalloc tests use it).
- Include `test.h` and the kernel header under test. Do **not** include system
  headers: the kernel's `common.h` defines its own fixed-width types, which
  clash with `<stdint.h>`. `test.h` declares the few libc functions tests need.
- Provide stubs for kernel services the code under test calls (for example the
  frame allocator), in the test file itself.
- Use `CHECK(cond, "message %d", ...)` and end the file with
  `TEST_MAIN(test_a, test_b, ...)`.

Current suites:

| Test | Covers |
|------|--------|
| `fat_namespace_test.c` | Create/exclusive-create, Greek/astral/maximal LFNs, strict UTF-8 and FAT names, short-alias collisions and lookup, directory growth/slot reuse, unlink/mkdir/rmdir/rename, object/cwd/assign guards, relative and qualified paths, cross-volume rejection, observed-allocation OOM sweeps, transient/persistent I/O recovery, raw VFAT/dot-link validation and fsck/mtools checks |
| `fat_write_test.c` | Existing-file writes on disposable 64 MiB mtools media: sector preservation, append, fragmented chains, first allocation, shared handle metadata, truncate and freed-cluster reuse, disk full, partition-view write/flush capabilities, FAT mirroring/active FAT/high bits, stale FSInfo, dirty eviction, retry after injected read/write/flush errors, cold remount, fsck and host readback |
| `user_mem_test.c` | `src/proc/user_mem.c`: per-task page-run records behind `alloc_pages`/`free_pages`, foreign and double frees, reclaim on teardown, no leaks on failure, zeroing with interrupts open |
| `filesystem_test.c` | `src/fs/fat32.c` and `src/fs/namespace.c` on mtools-made volumes: independent geometry/caches, root/BPB labels, duplicate labels/device collisions, relative paths, cwd isolation, retained handles, malformed geometry/chains/LFN, allocation and I/O errors, assign snapshots/replacement/removal/capacity, c-only command lookup and shadowed-label cwd, owned cwd/assign ancestor pins, busy reset and flush-failed reset preservation/retry |
| `blkdev_test.c` | `src/fs/blkdev.c`: bare FAT32 and mixed MBR discovery, hidden FAT32 types, invalid/range/overlap tables, partition-relative bounded read/write/flush, read-only and unsupported I/O, registry capacity |
| `fault_test.c` | `src/proc/fault.c`: the kind of a program's fault from its syndrome (a read, a write, FnV with no address, alignment of a load, a store, the PC and the SP, an instruction abort, UDF, a trapped system register, BRK, anything else) and the names a report gives them |
| `machine_test.c` | `src/sys/machine.c`, what `machine_info` reports: Pi boards from their revision codes (and the generic name for the rest), the Pi 3's map, the Pi 4's with 8 GB, 1 GB and RAM unknown, virt's with and without RAM below the kernel's code, up to 4 GB |
| `sound_follow_test.c` | `src/drivers/sound_follow.c`, HDMI following the jack's mix: frames repeated and dropped where they should be (spread through the frames, at most four, none among too few), the plan's cases (silence when dry, nothing inside the band, slips beyond it, one odd level averaged away, far too many skipped), and ten minutes of the jack's fills and HDMI's chunks at clocks up to 0.3 % apart, its queue never dry or full and the slips matching the clocks' difference |
| `synth_test.c` | `src/drivers/synth.c`, the kernel's synthesizer: notes checked (voice, wave, pitch, volume, flags, reserved words), square waves frame by frame (1000 Hz, the note's length to the frame, silence after), notes in turn on a voice with a rest between and the phase carried on, a full queue of 16 and room made as a note starts, the order kept round the ring, a note for ever with the next one waiting, a flush silencing a voice and one playing at once on a full queue, voices added (four in step reaching the full scale), white noise held between shifts and the same each time, notes of no length skipped, the volumes 2 dB apart, notes in sync (a chord starting together, a voice waiting for another's note to end, too few voices, a waiting note flushed) |
| `display_test.c` | `src/video/display.c`: the display's size from the firmware's answer (its size, 1024x768 for none, 0x0 or a size outside 320x200 to 4096x2160), the EDID's length from its base block (extensions counted, capped at 512, not EDID's header), and the copy `display_edid` (syscall 72) gives |
| `placement_test.c` | `src/proc/placement.c`: least-loaded core with ties to the lowest, offline cores skipped, even spreading, pinned requests honoured or refused (offline or nonexistent core) |
| `spinlock_test.c` | `src/arch/spinlock.c`: one thread per simulated core; lock/trylock/irqsave bookkeeping, panics on recursive locking and foreign unlock (in forked children), and a contended counter with no lost updates or overlapping critical sections. Runs twice: on arm64 hosts the real `LDAXR`/`STXR` code, and the compiler-atomic fallback (`SPINLOCK_PORTABLE`) |
| `kmalloc_test.c` | `src/mm/kmalloc.c`, `src/mm/kmalloc_stress.c`: alignment, zeroing, cache-line separation, block reuse, slab release, page runs, over-aligned blocks, exhaustion, invalid and double frees, balanced IRQ masking, seeded stress |
| `frame_alloc_test.c` | `src/mm/frame_alloc.c` over host memory: ranges with gaps between them, low and high memory (the kernel's pages low only, programs' high first), runs across the boundary, the longest run, zeroing, bad frees, random runs against a model |
| `cpu_policy_test.c` | `src/proc/cpu_policy.c` on a simulated CPU at four boards' speeds: slow after a quiet second and not before, fast within two ticks of steady work, no frame late and no going to and fro for a program with 0.2 to 16 ms of work a frame, bursts, the cores' work added up, late ticks |
| `cpu_speed_test.c` | `src/proc/cpu_speed.c` over a simulated firmware and four cores: the clock set when the load changes and only then, turbo over the policy and the policy back after it, the clock left alone when fixed, with `force_turbo=1` and without a firmware, and a firmware that refuses |
| `frame_test.c` | `src/video/frame.c`: watchers signalled at every frame, a new bit, stopped and dropped (bit freed, thread ended), a full table; flips only by the display's holder, one at a time, done at the frame they name (one later when a frame passed during the firmware's call), refused by the firmware; the console's buffer shown again; one buffer, or none |
| `vblank_test.c` | `src/video/vblank.c`, built for each Pi, over simulated pixel valves: the running one found, the firmware's interrupts left alone, blanks acknowledged; their pace trusted at a display's rate, the rate right despite late and missed interrupts, strays, gaps and an interrupt that does not clear |
| `ram_test.c` | `src/mm/ram.c`: reserved ranges cut out of the free RAM, a Pi's RAM from its revision code, its free ranges for 1, 2 and 4 GB boards |
| `input_test.c` | `src/input/input.c`, the input event queue: order, the uptime stamp, a wake-up for each queued event and none with the queue's lock held, a full queue dropping and counting the newest events while it keeps the others, wraparound from several ring positions; a mouse event carrying the modifiers of the last key event (Shift+click), its own movement, buttons and wheel kept |
| `input_tty_test.c` | `src/input/input_tty.c`, the adapter from key events to console bytes: characters, Enter/Tab/Backspace/Escape, the xterm sequences of the navigation keys, Ctrl folding of letters and punctuation, Alt and GUI ignored, Shift+PageUp/PageDown as scrollback requests, key up and repeat |
| `hid_keyboard_test.c` | `src/input/hid_keyboard.c`, the USB keyboard's boot reports as key transitions: presses and releases across slots, the eight modifier keys one at a time, the order within a report, rollover reports, error codes and duplicate usages |
| `virtio_keymap_test.c` | `src/drivers/virtio_keymap.c` with `src/input/input_tty.c`: the US layout, modifiers, Caps Lock and repeats must type the bytes the VirtIO keyboard typed before events existed; then the events themselves (HID usage of every evdev key, modifier bits, repeat flag, characters) |
| `virtio_input_test.c` | `src/drivers/virtio_input.c` and `virtio_pointer.c` on fake VirtIO devices whose config space answers by its selection: discovery, queue setup, one event posted for each key transition, receive buffers reposted, malformed completions stopping the device; a keyboard, a mouse and a tablet together, each with its IRQ, context, queues and source: a mouse's movements added up to its report, buttons and the wheel, an empty report making nothing, a tablet's positions scaled from its range and clamped, a broken device stopping alone |
| `port_test.c` | `src/ipc/port.c` with a stubbed scheduler: names (unique, at most 15 bytes, exact match) and generation-carrying ids that a deleted port's successor does not reuse, the port limit, FIFO order with sender pids, the in-flight rules (no message 0, a reply port of one's own, one flight at a time, 128 at most), replies and releases, `port_wait` sleeping until a put and giving up when killed or its port is deleted, a deleted port returning its messages, and process exit: ports deleted, queued messages withdrawn, held ones returned, an ended sender handed back to the scheduler only when its last held message is replied; the port lock balanced and never nested |
| `font_test.c` | `user/libconsole/font.c`: the built-in font's bitmaps (ASCII, symbols, a heavy line as a light one, '?' for the rest); PSF2 fonts made in memory (their size, the map: one entry for each code point, sorted, the first glyph kept, too little room refused; several code points to a glyph, sequences skipped and UTF-8 of every length; the fallbacks: a heavy, double or scan line as the font's light one, the built-in symbol scaled, a no-break space as a space, the '?'; fonts without a table or naming nothing) and every malformed one refused; then Spleen 8x16 as userland converts it (`tests/host/fixtures`; its 'A', a glyph for every symbol, e acute, u umlaut and the euro sign of its own, '?' for CJK) |
| `term_render_test.c` | `user/libconsole/term_render.c`: glyphs from the 8x8 font and `term_glyph()`, a 12x4 font (two bytes a row, bold across the byte boundary, its underline and cursor), SGR colours, reverse/underline/strike/bold, the three cursor shapes and the old cursor erased, a hidden cursor and none in the history view, only dirty rows redrawn, clip rectangles cutting cells, terminals at negative coordinates and past the surface's edges, row padding untouched |
| `term_test.c` | `user/libconsole/term.c`, built as the kernel builds it: the host hooks (two allocations, junk memory still giving blank screens, no history, too little memory, no reply hook, clamped size), autowrap, scrollback and its view, scroll regions, insert/delete/erase, alternate screen, status replies, colours (16/256/24-bit, bce), UTF-8 into code points (2 to 4 bytes; combining marks, zero-width characters and C1 controls dropped; overlong forms, surrogates, past U+10FFFF, cut-short sequences and stray bytes as '?') and DEC special graphics as code points, tabs, origin mode, cursor style/visibility, OSC, REP; resizing (the cursor's line and the text above it kept, the rest to the scrollback, lines cut and padded with default blanks, the alternate screen too, margins and view reset, old buffers given back, too little memory leaving it as it was or with no scrollback); rows read back (`term_row_text`: the live grid whatever the view, the end's blanks left out, UTF-8 cut at a whole character) and the mark of a wrapped row (`term_row_wrapped`: set by a wrap, not by a row ended by CR LF or without autowrap, scrolled with its row, gone when erased, written again or the width changes) |

The scratch MBR fixture suite is independent of cross compilation and QEMU:

```bash
tests/run-mbr-image-tests.py
```

It checks aligned multi-partition layout, byte-for-byte source preservation,
invalid-input rejection and preservation of an existing output on failure.

`tests/run-filesystem-tests.sh` also runs independently. It creates disposable
2 MiB and 4 MiB mtools images with distinct content and labels, then makes
narrowly corrupted copies for chain and LFN tests. Fixtures live under
`build/host-tests/fs-fixtures`; the shared userfs is never used as writable media.

The write suite also runs independently:

```bash
tests/run-fat-write-tests.sh
```

It creates a pristine 64 MiB image, hashes it, and mutates disposable in-memory
copies. Three normal images cover valid, unknown and stale FSInfo metadata;
24 additional images cover interrupted allocation and shrink transport writes.
After recovery and cold remount, every exported image must pass `fsck.fat -n`
and exact mtools content readback. The source SHA256 must remain unchanged.
Forced disk-full BAD-cluster reservations and corrupt chains are separate
in-memory fault fixtures with no filesystem-integrity claim. All fixtures live
under `build/host-tests/write-fixtures`; the immutable shared userfs image is
never writable media.

## libc unit tests (`user/libc/tests/`)

The libc is its own CMake project. One script cross-compiles it for AArch64
(with `-Werror`), links the whole archive into a user-style PIE so that any
undefined symbol fails (for example a compiler-rt helper such as `__multf3`,
which KoraOS does not have), and then builds and runs the host unit tests
under ASan/UBSan. CI runs it in the `Host unit tests` job:

```bash
tests/run-libc-tests.sh
```

The script also compiles every public header on its own for AArch64 in C99,
C11 and C17 with `-pedantic-errors` (`libc_header_check`).

Inside a configured kernel build directory the same targets exist
(`cmake --build build --target koraos_libc libc_link_check libc_header_check libc_tests`).

Each `<name>_test.c` is built with the libc sources it covers; add one with
`libc_host_test(<name> SOURCES ...)` in `user/libc/CMakeLists.txt`. The libc
headers shadow the host's, and `host_rename.h` renames every libc symbol
(`malloc` becomes `kora_malloc`, and so on) so the code under test never
collides with, or is silently replaced by, the host libc or the sanitizer's
interceptors. Code that makes syscalls goes through the single `__syscall()`
entry; tests link `fake_syscall.c`, a fake kernel serving page runs (with a
page budget to simulate exhaustion), `yield`, `exit`, a console (captured
fd 1 and 2 with optional short or failing writes, scripted fd 0), a small
in-memory filesystem with the kernel's rules (with optional short reads and
writes and writes that start failing, `mkdir`) and a counted `sync`, in
place of `src/sys/syscall.S`. `fake_screen` is fd 1 and 2 together in the
order written, for checks on what comes out first. A test can install a handler for the calls the fake
kernel does not serve (`fake_set_handler`). `test.h` reaches the host's own `printf` and `fflush` by
symbol name (`test_printf`), since the libc's are renamed for the code under
test.

| Test | Covers |
|------|--------|
| `string_test.c`, `ctype_test.c` | `src/string/string.c`, `src/ctype/ctype.c` |
| `string_search_test.c` | `src/string/search.c`: `memchr` at every position and length, `strchr`/`strrchr` (the NUL is searchable, bytes above 127), `strspn`/`strcspn`/`strpbrk`, `strtok` with changing delimiter sets, `strcoll`/`strxfrm` in the C locale |
| `stdlib_convert_test.c` | `ato*`, `strto*`: white space, signs, bases 0/2–36 and prefixes (a bare `0x` is `0`), end pointers (at the start when there are no digits), clamping with `ERANGE` at every limit, `EINVAL` for a bad base, errno untouched on success. The float conversions have their own test |
| `headers_test.c` | The freestanding headers (`stddef.h`, `stdint.h`, `limits.h`, `stdbool.h`, `stdarg.h`, `float.h`, `stdalign.h`, `iso646.h`): static assertions in `headers_static_checks.h` (also compiled for AArch64) plus runtime checks such as `va_arg` past the register arguments and `va_copy` |
| `errno_test.c` | `errno` storage, distinct codes, `strerror` for every code and the unknown fallback |
| `binary128_test.c` | `src/internal/binary128.h`: the integer-only double/binary128 conversions behind `strtold` and `%Lf`. Widening (normals, signed zeros, subnormals, infinities, NaN payloads) and narrowing (ties to even, carries, overflow, subnormal results), as bit patterns; 100 000 random round trips |
| `stdlib_exit_test.c` | `exit`, `_Exit`, `quick_exit` and `abort` reach `SYS_EXIT` with the right status; `atexit`/`at_quick_exit` handlers run last first and once, a handler may register another, the 32-handler limit, `_Exit`/`abort` run none |
| `signal_test.c` | `signal` and `raise`: handlers installed and returned for the six ISO signals, other numbers and `SIG_ERR` rejected with `EINVAL`, `raise` calls the handler in the caller and leaves it installed, `SIG_IGN`, the default action (exit code minus the signal number), a handler raising its own signal or installing another; `abort` raises `SIGABRT` and ends the program even if the handler returns or the signal is ignored, unless the handler jumps out |
| `setjmp_test.c` | `src/setjmp/setjmp.S`, on arm64 hosts only (it is AArch64 assembly; no sanitizers): return values, `longjmp(env, 0)` giving 1, a jump out of 40 frames, independent buffers, and `tests/setjmp_registers.S`, which fills x19 to x28 and d8 to d15, jumps and reports every register, frame pointer or stack pointer that did not come back. libcprobe runs the same checks on the target, which is where CI (x86-64 hosts) covers them |
| `math_test.c` | `<math.h>` (`src/math`, musl's libm). By hand: the special values of C11 Annex F for every function (signed zeros, infinities, NaNs, domain errors, poles), results that must be exact, `lgamma` against correctly rounded values, the classification and comparison macros for all three types, `nexttoward`, and each `long double` function against its `double` one. Differential (`math_test_impl.h`, once for `double` and once for `float`): about two million results against the host's libm over special values, random bit patterns and random arguments in each function's interesting range; bit for bit for the fully specified functions (`sqrt`, `fma`, `fmod`, `remainder`, `remquo`, the roundings, `frexp`, `ldexp`, `modf`, `nextafter`, ...), within 4 to 16 units in the last place for the others (the largest seen is 6). It found a bug in musl 1.2.5 (`acosh` of a negative number), fixed by taking musl's later version. On hosts that are not arm64 the fifteen single-instruction functions come from the host (`math_host_arch.c`), so there they are only covered on the target, by libcprobe |
| `stdlib_sort_test.c` | `qsort` over 15 sizes and 6 input shapes (sorted permutation, at most about 2 n log2 n comparisons), 1-byte, 3-byte, 24-byte and unaligned elements; `bsearch` hits and misses at every position |
| `stdlib_misc_test.c` | `abs`/`div` families at the limits (no signed-overflow UB), `rand`/`srand` sequences, range and rough uniformity, `getenv` |
| `stdio_snprintf_test.c` | The `snprintf` family, mostly differential: about 490 000 combinations of flags, width and precision (literal and `*`), length modifier and edge values for `d i o u x X c s`, and about 250 000 for `f e E g G a A` (halfway cases, carries, extremes, random doubles, `%.40f` expansions), must match the host libc's `snprintf` byte for byte. By hand: inf/nan, `%a` subnormals and ties (the host libcs disagree there), `(null)`, `%p`, unknown conversions, truncation and return values, every `%n` length, UTF-8 for `%lc`/`%ls` (precision never splits a character, `EILSEQ`), `EOVERFLOW`. libcprobe repeats a many-argument `snprintf` on the target, whose AAPCS64 `va_list` the hosts do not use |
| `stdlib_strtod_test.c` | `strtod`/`strtof` against the host's (correctly rounded) ones, bits and end pointer: hand-picked hard cases, 40 000 random decimal strings, round trips of random doubles in six formats, and exact midpoints between neighbouring doubles (up to 767 digits, also just above and below them). By hand: inf/nan forms, hex edge cases, errno, inputs past the 800 kept digits |
| `stdio_write_test.c` | Stream output over the fake console: when line, full and no buffering write (including the caller's `setvbuf` buffer and writes larger than it), a formatted message to an unbuffered stream (`fprintf(stderr, ...)`, `perror`) going out in a single write, short writes retried, failing writes (`EIO`, error indicators, per-call return values), `fflush(NULL)`, `perror`, `exit` flushing after the `atexit` handlers and `_Exit` not flushing, and 4 threads printing 1 200 lines with none torn |
| `stdio_handles_test.c` | The standard streams on the standard handles the fake kernel hands out: the console when it has none (asked once, on the first I/O), a file for stdout (fully buffered, `isatty` 0 with `ENOTTY`, the caller's `setvbuf` winning) and for stdin (read ahead), and a console handler's port for all three (a line per write packet, stderr at once, one reply port per stream, a byte per read packet, a vanished handler or a returned packet as `EIO`); `CON_FONT`, `CON_BAR`, `CON_PANEL` (the width and text, NULL taking it away), `CON_SIZE` (the size asked, changed, refused, the grid's columns and rows and the screen's id back) and `CON_ROW` (the row and room asked, the answer back, refused) on stdout's handler, after what was written before; `CON_ESC_BREAK` and reads of key events (`CON_EVENTS`) on stdin's |
| `stdio_file_test.c` | File streams over the fake kernel's in-memory filesystem (the kernel's open-flag rules, no seeking past the end, 16 fds): every `fopen` mode, `fgets`/`fgetc`/`fread` (block reads past the buffer, binary data), update streams switching between reading and writing without `fseek`, `fseek`/`ftell`/`fgetpos`/`fsetpos`, `ungetc`, errno for failed opens (`ENOENT`, `EEXIST`, `EISDIR`, `EACCES`, `EINVAL`), the 16-file limit, `remove`/`rename`, short kernel reads and writes completed, a refused write reported as `EIO`, `exit` flushing and closing open files, `stdin` (prompt flushed first, raw bytes), `freopen` of `stdin` and `stdout` |
| `stdio_scanf_test.c` | The `scanf` family. By hand: every conversion and length modifier (each stores a value of its own size and nothing more), widths, `*`, `%n`, scan sets (ranges, negation, `]` and `-` as members), literals and white space in the format, the count returned or `EOF`, clamping out of range, `%p` reading what `printf` writes, and the items that begin like a number but are not one (`0x`, `1e+`, `infin`, `nan(`), which fail as the standard defines. Floats against the libc's own `strtod`, bit for bit: 40 000 random numbers, and items of thousands of digits, since the engine hands `strtod` a shortened text. Differential: 140 000 well-formed inputs (integers in every notation and size, floats, words, sets, `%c`) against the host's `sscanf`: return value, stored value and characters read. Streams: `fscanf` over a 1500-row file with whole and short reads, what an item leaves for the next `fgetc`, and `scanf` on the fake console one byte per read |
| `time_test.c` | `<time.h>` (`src/time`). By hand: known dates from year 0 to 9999, the first and last second a `struct tm` can hold and the failure one second beyond (`EOVERFLOW`), `mktime` carrying fields out of range in both directions, every `strftime` conversion on the standard's example date, the `E` and `O` modifiers, years of other than four digits, ISO 8601 weeks at twenty turns of the year, short buffers, `asctime` and `ctime`, `difftime` at the ends of the range, `time` and `timespec_get` reporting no wall clock, and `clock` over a counter the test supplies (ten years of uptime without overflow). Differential: 200 000 times over two million years against the host's `gmtime_r`, 100 000 sets of fields in and out of range against `timegm`, 100 000 round trips through `mktime`, and all conversions of `strftime`, with `asctime`, on every day from 1999 to 2030 and on 100 000 random moments of the years 1000 to 9999 |
| `assert_test.c` | `<assert.h>`: a true assertion does nothing, a false one writes its report to `stderr` in one write and aborts (status -6) after evaluating its expression once, a long report is cut short and still ends its line, and `NDEBUG` switches `assert` off and on again at each inclusion of the header |
| `inttypes_test.c` | `<inttypes.h>`: every group of `PRI` and `SCN` macros at the limits of its type through the libc's `snprintf` and `sscanf`, `imaxabs`, `imaxdiv`, `strtoimax`, `strtoumax`, and the wide conversions against the narrow ones on 20 000 random strings in every base. `tests/inttypes_format_check.c`, compiled for AArch64 by `libc_header_check` with `-Wformat -Werror`, checks each of the 154 macros against its type on the target |
| `malloc_test.c` | `src/stdlib/malloc.c`: alignment, neighbour separation, coalescing, pool growth and release, direct page-run blocks, bad and double frees, `realloc`/`calloc`, exhaustion and failed `realloc`, a 200 000-round stress with `__malloc_info` consistency checks |
| `malloc_threads_test.c` | The same heap under four concurrent pthreads (malloc/realloc/free, direct blocks), then a pool consistency check |

## SDK library tests (`user/tests/`)

The SDK's libraries (libk, libscreen's console, EDID decoder and palette
surfaces) are tested on the host on top of the KoraOS libc, not the host's: the libc is compiled for the host
as in its own tests (headers first on the include path, symbols renamed) and
the kernel is the same fake one. libk's syscall stubs get a C twin,
`libk_host.c`, which passes each call to the fake kernel; `libk_host_rename.h`
renames them (`read` becomes `libk_read`) so they never meet a host function
of the same name. A program's `printf`, its file streams and its raw `read`
then all end in one fake console and one in-memory filesystem, which the test
scripts and inspects. `tests/run-host-tests.sh` runs them; on their own:

```bash
tests/run-sdk-tests.sh
```

Userland tests its programs the same way, from a kernel checkout (its
`tests/run-tests.sh`): a test includes a program's source with `main`
renamed (`#define main cp_main`), calls it, and flushes `stdout` before
looking at the console. Calls the fake kernel does not serve (spawn,
waitpid, cwd, volumes) come to a handler in the test. Here, add
`user/tests/<name>_test.c` and a `run_test <name>` line in the script. `tests/check-syscall-abi.py` keeps `libk_host.c` and the rename
header in step with `user/libk/syscall.S`.

| Test | Covers |
|------|--------|
| `libk_console_test.c` | The flush rule: a program's buffered text comes out before its child's (`spawn`, `spawn_flags`) |
| `libk_threads_test.c` | libk under threads, with pthreads standing in for KoraOS threads behind the fake kernel's handler: every atomic operation hammered by 8 threads with no lost update, the mutex excluding and `mutex_trylock`, 16 jobs across cores with their results, a job on a core that does not exist, and no heap block left behind (`kheap_info`) |
| `edid_test.c` | The EDID decoder (`user/libscreen/edid.c`), over EDIDs built in the test (userland's `display_test.c` runs the `display` tool on the same): a 1920x1200 monitor (established, standard and detailed timings, its name and size, a mode given twice kept once and preferred), an HDMI television (CTA-861 video codes, native among them, an unknown one skipped, HDMI's vendor block, audio, detailed timings in the extension, 1080i), a bad extension skipped, bytes past the announced extensions ignored, a bad base block, too short, EDID 1.2's square aspect |
| `palette_test.c` | Palette surfaces (`user/libscreen/palette.c`): VGA's 256 colours (the EGA 16, the greys rising, the hues' steps in each of the nine groups, black at the end); indexes rendered through a palette into pixels with a wider pitch, a rectangle only; flood fills on pictures drawn in the test with padding that must stay untouched: a box's inside, its outside, not through a corner, down and back up round a wall, nothing from outside or with the start's colour; with a border (GW-BASIC's PAINT), stopped by the fill's colour, nothing from the border; a 1920x1080 comb (a seed for each tooth) and a whole display |
| `modes_test.c` | The table of modes (`user/libscreen/modes.c`): sizes, colours and pixels' shapes in range, the PCs' exactly 4:3, names found whole and in any case, each palette and black past it; `screen_open_mode` against a stand-in screen manager: size, shape and colours asked for, square pixels, shapes out of range refused, the screen closed again when the manager refuses |
| `console_test.c` | A console on a screen (`user/libscreen/console.c`), the screen and the manager played by the test: writes, reads, modes, key events, bars, the panel (too wide, its text and escapes, the grid clipped beside it and its cells kept, taken away), fonts, `CON_SIZE` (asked, with the screen's id, a new size through the manager on new pixels, too narrow, refused by the manager, a bad packet, the text kept), `CON_ROW` (the cursor's row and position, a row above, a wrapped row, a short buffer, rows off the grid and a short packet refused), `console_run` and the manager's end |

## Console fd check

```bash
tests/check-console-fds.py
```

User programs reach the console through `stdin`, `stdout` and `stderr`, never
through `read(0, ...)` or `write(1, ...)`: the console plan
(`project_doc/console-plan.md`) turns a program's stdin and stdout into
handles to a console, and only the streams will follow. The check scans
`user/libk` and the probes, `tests/user`, for a literal 0, 1 or 2 as the fd
(userland and KoraCLI run their own copy on their programs).
It has a short list of lasting exceptions with their reasons, and a list of
programs the migration to the libc has not reached yet; an entry that is no
longer needed fails the check until it is removed, so that list only
shrinks. `tests/run-host-tests.sh` runs it.

## Integer-only kernel check

```bash
tests/check-kernel-fp.py build/debug/*/kernel.elf
```

Disassembles every object built for each kernel (Circle included) and fails on
any instruction naming an FP/SIMD register, or FPCR/FPSR, outside the
save/restore routines in `src/arch/fpsimd.S`. FP/SIMD registers belong to EL0
tasks and are switched lazily, so kernel code (above all interrupt handlers)
must not touch them; such a bug would corrupt user registers, typically only on
real hardware. Needs `llvm-objdump` (or `OBJDUMP=...`). CI runs it on the debug
and release builds.

The namespace suite also runs independently:

```bash
tests/run-fat-namespace-tests.sh
```

It creates a separate valid 64 MiB mtools source and checks its immutable SHA256.
Normal operations and 72 write/flush interruption cases are exported, plus one
consolidated allocation-recovery image per operation and four persistent-error
images. Every result must pass `fsck.fat -n`, exact mtools readback through short
aliases, FAT mirror equality and an independent raw directory parser checking
UTF-16, LFN ordinals/checksums/padding and dot links. An observed-allocation
sweep fails every heap allocation in each operation and checks previous names,
free-cluster counts and object ownership before retry. Directory extension,
read failures and failed rollback retention are covered too. A valid external
LFN resembling a generated short alias verifies that alias creation reserves
both naming forms. Full-disk BAD reservations remain isolated malformed fault
fixtures without an integrity claim. Images live under
`build/host-tests/namespace-fixtures`.

## Build regression tests

```bash
tests/run-build-tests.py
```

The CLI suite uses fake tool binaries to check repeatable/all target
selection, Debug/Release isolation, first-target compilation database, paths
with spaces, deprecated aliases, validation before cleanup, the prepared
userfs (from `--userfs-dir`, `KORAOS_USERFS_DIR` or a kora checkout, and no
build without one), failure-before-install gates, launcher argument
forwarding and SD image publication. It requires Python 3 and runs without
cross-compiling or touching an SD volume.

The probes build with the SDK as kora builds them:

```bash
cmake -S cmake/probes -B build/probes && cmake --build build/probes
```

## QEMU smoke test

The QEMU smoke test, the write tests and their profiles are kora's
([kora-os/kora](https://github.com/kora-os/kora), `tests/README.md` there):
they boot a kernel on the userfs kora assembles, drive KoraCLI, the probes
(`tests/user`, built here) and the tools over the serial line, and check the
output and the screen. A kernel change that needs a new smoke step comes with
a kora branch of the same name that adds it; the kernel's CI picks it up.

## CI coverage

`.github/workflows/ci.yml` runs the host suites (kernel, SDK libraries), the
libc's cross build and tests, the MBR image and build tests and the probes'
build, then kora's system workflow with this change in the `kernel`
submodule: the userfs built once and passed to kernel jobs; every target,
both hardware Release payloads and a FAT32 SD image; raspi3b smoke on a 16M
ramdisk; raspi3b storage (scratch SD cards and USB drives, read and
written); raspi4b with its EMMC2 card; the virt profiles (embedded graphics,
128 MiB external disk/keyboard, MBR boot, two labeled partitions, 64 MiB
serial-only, EL2 entry, GICv3, writable scratch root, no ramdisk); and the
emulators. "Build kernels + QEMU smoke test" passes when that whole run did.
UART logs and screenshots are uploaded on failure.

QEMU cannot validate real Pi USB, HDMI, caches or boot firmware. Hardware testing
remains separate. Pi 3 USB IRQ counters include idle frame processing; compare
controller-specific behavior rather than interpreting them as keystroke counts.
