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
| `user_mem_test.c` | `src/proc/user_mem.c`: per-task page-run records behind `alloc_pages`/`free_pages`, foreign and double frees, reclaim on teardown, no leaks on failure |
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
| `input_test.c` | `src/input/input.c`, the input event queue: order, the uptime stamp, a wake-up for each queued event and none with the queue's lock held, a full queue dropping and counting the newest events while it keeps the others, wraparound from several ring positions; a mouse event carrying the modifiers of the last key event (Shift+click), its own movement, buttons and wheel kept |
| `input_tty_test.c` | `src/input/input_tty.c`, the adapter from key events to console bytes: characters, Enter/Tab/Backspace/Escape, the xterm sequences of the navigation keys, Ctrl folding of letters and punctuation, Alt and GUI ignored, Shift+PageUp/PageDown as scrollback requests, key up and repeat |
| `hid_keyboard_test.c` | `src/input/hid_keyboard.c`, the USB keyboard's boot reports as key transitions: presses and releases across slots, the eight modifier keys one at a time, the order within a report, rollover reports, error codes and duplicate usages |
| `virtio_keymap_test.c` | `src/drivers/virtio_keymap.c` with `src/input/input_tty.c`: the US layout, modifiers, Caps Lock and repeats must type the bytes the VirtIO keyboard typed before events existed; then the events themselves (HID usage of every evdev key, modifier bits, repeat flag, characters) |
| `virtio_input_test.c` | `src/drivers/virtio_input.c` and `virtio_pointer.c` on fake VirtIO devices whose config space answers by its selection: discovery, queue setup, one event posted for each key transition, receive buffers reposted, malformed completions stopping the device; a keyboard, a mouse and a tablet together, each with its IRQ, context, queues and source: a mouse's movements added up to its report, buttons and the wheel, an empty report making nothing, a tablet's positions scaled from its range and clamped, a broken device stopping alone |
| `port_test.c` | `src/ipc/port.c` with a stubbed scheduler: names (unique, at most 15 bytes, exact match) and generation-carrying ids that a deleted port's successor does not reuse, the port limit, FIFO order with sender pids, the in-flight rules (no message 0, a reply port of one's own, one flight at a time, 128 at most), replies and releases, `port_wait` sleeping until a put and giving up when killed or its port is deleted, a deleted port returning its messages, and process exit: ports deleted, queued messages withdrawn, held ones returned, an ended sender handed back to the scheduler only when its last held message is replied; the port lock balanced and never nested |
| `font_test.c` | `user/libconsole/font.c`: the built-in font's bitmaps (ASCII, symbols, a heavy line as a light one, '?' for the rest); PSF2 fonts made in memory (their size, the map: one entry for each code point, sorted, the first glyph kept, too little room refused; several code points to a glyph, sequences skipped and UTF-8 of every length; the fallbacks: a heavy, double or scan line as the font's light one, the built-in symbol scaled, a no-break space as a space, the '?'; fonts without a table or naming nothing) and every malformed one refused; then Spleen 8x16 as the build converts it (its 'A', a glyph for every symbol, e acute, u umlaut and the euro sign of its own, '?' for CJK) |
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

## MicroPython tests (`tests/micropython/`)

Python code for KoraOS runs on the host on MicroPython itself, not CPython:
the unix port of the vendored MicroPython (`third_party/micropython`), built
with KoraOS's variant (`user/micropython/unix/koraos`), which has the
language of KoraOS's port. Each `NAME.py` there must print exactly
`NAME.py.exp`:

```bash
tests/run-micropython-tests.sh
```

| Test | Covers |
|------|--------|
| `basics.py` | The interpreter runs a script: integers past 64 bits, floats, generators, dicts, formatting, exceptions, Unicode string lengths |
| `kora_screen.py` | The console's text read back (step 6b, `user/python/kora.py`): `kora.screen_line` over a stand-in for `_kora.row`, joining the rows a line wrapped across (from any of them, the cursor's row by default, down to the grid's last row, past its top); `row`, `cursor` and `screen_line` are None on the host |
| `kora_jobs.py` | Background jobs (step 7a, `user/python/kora.py`) over a stand-in `_kora` (programs started, ended by the test): `run`, `capture` and `!cmd &` giving `kora.Job`s (pid, command with a quoted word, running, status, repr), `kora.jobs()` in the order started, `kora.reap()` giving each ended job once, `wait()` (its status; Ctrl+C stopping it with the job still running), `kill()` (True, then False; one that ended first), neither reported; a pid without a Job, a wrapper run in front, `!nosuch &`; the prompt's `[pid] done, exit N` and OS mode's `jobs`; `help(job)` by its type; their output (step 7b): `.output` (the last `OUTPUT_KEPT`), whole lines for the shell, a job's last line at its end, a wait whose output fills what `_kora` holds, lines not shown trimmed, the prompt's output before its `done` lines, `shell.show_output` aside and held while the cursor is out on the screen, the writes answered once shown; their input (step 7c): `job.waiting`, the note `[pid] waiting for input` once, `fg()` printing what waited (the job's unended line too) and giving its status, not reported, OS mode's `fg` (the last waiting, else the last started, by pid, its mistakes) |
| `kora_machine.py` | `kora.Machine` (`user/python/kora.py`, step 4b): the board, revision, RAM and peripheral base a Pi 3 and virt report, the region holding an address (edges included, nothing past the map), the map printed; `kora.machine` is None on the host |
| `koracli_pipes.py` | Pipelines (steps 8b1 and 8b2, `user/koracli/bang.py`, `user/python/kora.py` and `user/koracli/commands.py`): `|` parsed into stages, where `<` and `>` may go and the mistakes, the Python a `!` line becomes, OS mode's line; pipelines over a stand-in for programs: a program's output to the filters, its core and status, `File`s through `grep`, `sort` and `head` staying `Files`, `< file` into a filter, `>` and `>>` from a wrapper, `x = !a \| b`, the refusals (a pipe into a wrapper that does not read one, `&` ending with a wrapper), nothing run when one is refused, a program that does not start named; over a stand-in for `_kora.execute` (8b2), programs next to each other in one run, a wrapper's result as their text (a str as it is), `<` to the first program and `>` from the last, a run captured before a wrapper, `&` with the programs at the end (a `Job` with the whole line); a wrapper of one's own with `pipe=True`, filters from code |
| `koracli_compile.py` | Classic BASIC's lines compiled to Python (steps 8d1 and 8d2, `user/koracli/classic.py`'s `Translator`, `basic.Runtime`'s run of line functions): every program run as closures and as Python, printing the same: operators and precedence, `%` and its overflow, strings, `IF`/`THEN`/`ELSE` nested and with line numbers, `GOTO`, `GOSUB`, `RETURN`, `FOR`/`NEXT` (STEP down, `NEXT I,J`, in one line and over several, inside `IF`), `NEXT WITHOUT FOR`, `END`, `STOP` and `CONT` mid-line, errors and their lines; arrays (dimensions, strings and %, without DIM) and their mistakes, the built-in functions and their mistakes, `PRINT` (zones, `TAB`, `SPC`, what came before an error), `WHILE`/`WEND` and their mistakes, `ON GOTO`/`ON GOSUB`; the statements still closures, a break mid-line and `CONT`; then the line functions made, `set_python`, Python's variables and lists read again after `SYS`, BASIC's written to the namespace, an edited line compiled again |
| `koracli_compile_bbc.py` | BBC BASIC's lines compiled to Python (steps 8e1 and 8e2, `user/koracli/bbc.py`'s `Translator` over `basic.LineTranslator`): every program run as closures and as Python, printing the same: integers wrapping in 32 bits, `*` of integers too big becoming a real, reals kept finite, `/`, `^`, `DIV`, `MOD`, shifts, the logical operators, comparisons, joins, and their mistakes; `=`, `+=`, `-=`; `IF` on one line and over several; `GOTO`/`GOSUB` to a line or a computed one; `FOR`/`NEXT` (a `NEXT` alone after its line's `FOR` or another's); `REPEAT`/`UNTIL` and their mistakes; `STOP` and `CONT`; procedures, `LOCAL`, a recursive `FN`, a Python `FN`, `ON ERROR`; Python's variables read, newer ones after a Python `FN`, BASIC's written to the namespace; step 8e2's: the built-in functions and their mistakes, array elements read and written (`+=`, `-=`, made without a `DIM`, out of range), `PRINT`'s fields, `@%`, `~`, `TAB`, `SPC` and an FN's value of either kind, `WHILE`/`ENDWHILE`, `CASE`, `IF` over several lines, `ON GOTO`/`ON GOSUB` with `ELSE` and computed lines, and the calls (parameters, `RETURN` parameters, `LOCAL`, recursion, wrong arguments) |
| `koracli_panel.py` | The F1 help panel (step 8c, `user/koracli/helppanel.py`) over stand-ins for `kora.panel` and `kora.size`: its width for a grid, `help.txt`'s lines wrapped to it, an entry as pages as tall as the grid (title, border, keys), F1 opening the overview or an entry, F1 again paging then closing, another word replacing it, `close()`, no panel (too narrow, not KoraCLI's console) meaning F1 prints, `refresh()` after the grid's size changed |
| `koracli_commands.py` | Objects from the built-in commands (step 8a, `user/koracli/commands.py` and `user/python/kora.py`): `kora.files()` over a directory made in `/tmp` (the directories first, each group by name; `File`'s path, size, dir, str and repr), the listing and its summary line, relative paths and how they are joined, `!dir` and its mistakes, `x = !dir`, `{files}` giving paths; `volumes` and `assign` as `Volume`s and `Assign`s over a stand-in for `_kora`'s lists, shown as before; `pwd`'s str; an empty list showing nothing |
| `koracli_bang.py` | KoraCLI's `!` (`user/koracli/bang.py`) and kora's command helpers (`user/python/kora.py`, loaded without `_kora`): words, quotes, `{expr}` with `{{ }}`, errors, redirection glued or not, `&` and `@N` only as bare trailing words; `!` lines translated at a statement's start and not inside brackets or comparisons, capture by assignment; the arguments at run time (a list alone expanded, a value joined into a word, a list inside a word refused); wrappers registered, found, never for a path, run and captured, shown at the prompt, listed and taken away; the captured `str` |
| `koracli_basic.py` | KoraCLI's Classic BASIC (`user/koracli/classic.py`, `basic.py`): the program store (keywords in capitals, `?` as PRINT, a number alone deleting its line, line numbers to 63999); numbers as PRINT and STR$ give them; `VAL` and INPUT's numbers; type-in listings whose output (`.exp`) is what a C64 would print: loops, zones, TAB and SPC, operator precedence, names containing keywords, case, GOSUB, ON, IF with ELSE, arrays, DATA with READ and RESTORE, DEF FN, the string and number functions, WHILE and WEND, integers and SWAP, a sieve and a bubble sort; the errors by line; lines typed without a number (GOTO, RUN 30, STOP and CONT, LIST ranges); ESC as a break and CONT, which an edit stops; INPUT with `??`, REDO FROM START and EXTRA IGNORED; GET |
| `koracli_bbc.py` | KoraCLI's BBC BASIC (`user/koracli/bbc.py`): the program store (abbreviations written in full, not in strings or REM; small letters are names), numbers in `@%`'s formats (integers whole, nine digits, exponents from 1E9 and below 0.1, F and E, STR$), type-in listings with what BBC BASIC V prints (PRINT's fields, `;`, `'`, `~`, TAB and SPC; DIV, MOD, wrapping `+`, `*` becoming real, hex and binary, shifts, the bitwise operators, NOT's precedence, `+=` and `-=`; the functions with and without brackets; GOTO, GOSUB, ON with ELSE, FOR, IF with and without THEN, a computed GOTO; DATA to the line's end; arrays and SWAP), No such variable and A% to Z% kept by CLEAR, case-sensitive names, BBC's errors with ERR and ERL, STOP and Escape with CONT, INPUT's prompts and INPUT LINE, INKEY, INKEY$ and GET$, Python's variables read and written by exact name, LIST's columns and ranges; the constructs over several lines (IF THEN with ELSE and ENDIF, CASE with WHEN, OTHERWISE and ENDCASE, REPEAT UNTIL, WHILE ENDWHILE: nested, on one line, a statement after REPEAT without a colon) and each one's mistakes; PROC and FN (parameters, LOCAL, RETURN parameters, recursion, one-line and string FNs, loops left in a call, END inside one), the calls' mistakes, Python's functions standing in for undefined ones, ON ERROR with ERR, ERL and REPORT, ERROR, ON ERROR LOCAL with LOCAL ERROR, and ESC caught once but not twice within a second; star commands and OSCLI (BBC names mapped, a stand-in host), SAVE, LOAD and CHAIN (A% to Z% kept, LOAD in a program ending it, a Classic file raising OtherDialect, a bad file), RENUMBER (joined keywords, ON's lists, a computed GOTO left alone, Failed at), AUTO and LISTO |
| `koracli_shared.py` | The variables Python and Classic BASIC share (spec §7): BASIC's writes in the namespace with Python's types under the spelling first written, a name Python has written by BASIC, Python's names read exactly then without regard to case, `?AMBIGUOUS NAME`, collisions kept apart in BASIC, Python's changes seen at the next read, the type rules (int, bool, a dict, an int too big for `%`), arrays as lists (DIM, Python's lists read and written, nested, too few indices), FOR's variable, FN's parameters, CLR taking away only what BASIC made, SYS calling a function, an OS command, nothing, a function that raises and one that makes a name |
| `koracli_memory.py` | Classic BASIC's machine access (step 4c) over a stand-in `_kora` (RAM, a device register that counts its reads, one that faults, machine code understood from `mov w0, #n`): PEEK and POKE (hex addresses, toward zero, keywords without spaces, a name starting with POKE), values and addresses refused as ILLEGAL QUANTITY writing nothing, a fault printed and a FAULT error with the program kept and CONT refused, machine code poked in from DATA and run by USR and SYS, an undefined instruction, eight arguments (signed and unsigned 64 bits) and too many, a string argument, a device as code, SYS "name" still Python's, WAIT with and without XOR, a mask that cannot match, ESC in a WAIT and CONT after it, no memory access at all; BBC BASIC's (step 4d): `DIM P% n` (a string or a negative size refused, RUN giving the bytes back), `?`, `!`, `\|` and `$` read and assigned, unary and binary, little-endian and unaligned, `$` to the CR and writing one, the low byte, `+=` through `!`, precedence, too long a string or a character past 255, a type mismatch, addresses refused (`Bad address`) and from 2^31 (negative integers), machine code written with `!` and run by USR and CALL, A% to H% zero-extended and x0 back as 32 bits, CALL's parameters refused, a fault as an error and caught by ON ERROR (REPORT$, ERL), SYS calling Python and refusing a number |
| `koracli_gpio.py` | GPIO (step 4e): `gpio.Pins` over a stand-in for a Pi 3's and a Pi 4's GPIO registers (each write in order, a level register following GPSET and GPCLR): an output in GPFSEL with the pins beside it kept, driven and read back (`True` and `False` too), an input with a pull clocked in on the Pi 3 (GPPUD, GPPUDCLK0, both cleared) and set in GPIO_PUP_PDN_CNTRL on the Pi 4, pins 14 and 15, 28 and -1 refused, bad levels, modes, pulls and argument counts, nothing written for a refused call, `NoGPIO` on virt and on the host; Classic BASIC's PIN (`PIN n = v` with any value but 0 high, a comparison as the value, toward zero, OUT, IN with UP and DOWN in any case and crunched, the errors, a name starting with PIN, a loop, NO GPIO by line) and BBC BASIC's (TRUE, `PIN n` without brackets, `Bad pin`, small letters as names, `No GPIO` caught by ON ERROR) |
| `canvas_surface.py` | The palette surface (step 5c): `_canvas.Surface` (`user/micropython/modcanvas.c`, compiled into the unix port by `unix/koraos/canvas.c`), no screen on the host: VGA's palette, colours set and `vga()` again; sizes, colours and arguments refused; `framebuf` drawing on `s.buffer` (GS8); flood fills inside and outside a box, from outside the surface, with a border (a line of the fill's colour stopping it); the indexes rendered through the palette into a bytearray with a wider pitch (8x8 text, a redefined colour, the padding untouched), a rectangle clipped to the surface, pitches and buffers refused; `resize` giving new indexes |
| `koracli_sound.py` | Sound in both BASICs (step 5i) over a stand-in for the synth module: Classic BASIC's SOUND (hertz and ticks, 32767 a rest, above 24000 at the top, 0 stopping it, the next SOUND waiting until one is left, the limits, a crunched name) and BEEP; BBC BASIC's SOUND (pitches in quarter semitones, amplitudes, envelopes loud, for ever, flush, sync, hold, the noise's eight kinds and channel 1's rate, values as bytes), SOUND ON and OFF, ADVAL(-5) to ADVAL(-8) and the others 0, errors and small letters; a program in each |
| `synth_sound.py` | Sound from Python (step 5h, `sys:python/synth.py`) over a stand-in for `_kora`'s sound calls: the notes `sound()`, `rest()` and `quiet()` queue (hertz to millihertz, seconds to milliseconds, `None` for ever, volume, voice, noise, flush), `notes()` and `info()` (the jack, and HDMI with it), arguments refused before anything is played, and no sound device (silent, arguments still checked) |
| `canvas_draw.py` | The canvas from Python (step 5d, `sys:python/canvas.py`), no screen on the host: drawing before `mode()` opening a 320x200 canvas, `mode()` clearing and putting VGA's palette back; points, lines, rectangles, circles and ellipses (filled too), flood fills with and without a border, 8x8 text, `point()` off the canvas, each as indexes and with the rectangle it marks to show (`_surface.flush()`); the background and `cls()`, the palette redefined and put back (all of the canvas to show), `autoshow(False)` and `show()`, colours and arguments refused, `running()` and `at_prompt()` |
| `koracli_bbc_graphics.py` | BBC BASIC's graphics (step 5f, `user/koracli/bbcgfx.py`) on the canvas, looked at through its indexes in pictures of its corner and through `POINT`: every `MODE`'s size, colours and palette (text modes closing it, `Bad MODE`, drawing without one opening `MODE 12`'s and keeping `ORIGIN` and `VDU 5`); `PLOT`'s lines (dotted, without first or last points), points, the background and inverse colours; `LINE`, `ORIGIN` and 16-bit coordinates; `GCOL`'s eight actions, EOR shapes plotting each pixel once, colours wrapping at the mode's; `COLOUR`'s three forms, `VDU 19` and `VDU 20`; triangles, rectangles, parallelograms, the four row fills, both floods; circles, upright, slanted and sheared ellipses, arcs, segments and sectors; `RECTANGLE ... TO` copying and moving; `VDU` bytes and words, sequences over two statements, cursor and text codes; `VDU 5`'s text, ending with the command and before an error; a program, abbreviations, crunched lines, names starting with the new keywords; Python's canvas seen in units |
| `koracli_graphics.py` | Classic BASIC's graphics (step 5e, `user/koracli/classicgfx.py`) on the canvas, looked at through its indexes in pictures of its corner and through `POINT`: `SCREEN`'s modes and sizes (CGA's colours in 1 and 2, pages refused, 0 closing it, drawing without one opening 320x200); `PSET` and `PRESET` with `STEP`, rounding, off the canvas; `LINE` from the last point, boxes, filled boxes, styles (`&HF0F0` and -3856) and a styled box; `CIRCLE` whole, flatter and taller, arcs with and without radii; `PAINT` up to its colour and to a border; `COLOR`, `CLS 1` and `CLS 2`, `PALETTE`'s three forms; every `DRAW` command (`B`, `N`, `A`, `TA`, `S`, `C`, `P`, `M` both ways, `=name;`, `Xname;`) and its errors; `POINT(n)`; a program; names starting with the new keywords, crunched lines; Python's drawing seen by `POINT` |
| `koracli_files.py` | Classic BASIC's files and line tools (spec §12), in a directory under `/tmp`: SAVE's file (the header, then the program as LIST shows it; `.BAS` added; a name with an extension; `,8`), LOAD replacing the program and clearing the variables, the header taken away, a program's own line 0 kept, a hand-written file (no header, blank lines, CRLF, keywords in any case), the file's mistakes (missing, no number, past 63999, an unknown dialect) leaving the program as it was, a BBC file raising OtherDialect for KoraCLI to ask, a missing name, a failed write; LOAD in a program chaining with the variables kept; RENUM (GOTO, GOSUB and ON's lists, THEN, ELSE, RESTORE, RUN, joined to the number or not, strings and REM untouched, line 0 staying, a line not there warned about, too big a number refused); AUTO (the next number, the line there, a number typed, the number alone ending it, past 63999) |
| `koracli_config.py` | KoraCLI's configuration (step 6a, `user/koracli/config.py`), in a directory under `/tmp`: the default keys giving the bars of every mode and dialect, Run hidden in OS mode, keys moved, taken away, with text and with a function, an action's repr; bad settings (dialect, mode, editor, prompt, font, display, keys, F13, keys not a dict) reported and back to their defaults; the text `config.save()` writes (only what is not at its default, a function key left out and named), read back the same, a missing file, a write that fails; the startup file run in a namespace, its names and settings there, its exception passed on |
| `koracli_runtime.py` | The runtime KoraCLI's BASIC dialects share (`user/koracli/basic.py`, `basic.Runtime`) under a toy dialect of a few words: lines run in order, GOTO, GOSUB and RETURN, FOR and NEXT, WHILE ending at the dialect's word, DATA in line order, the dialect's error and break messages, CONT after STOP and after a break (and not after a break in a line typed without a number), Python's values read and written through `Runtime.scalar` (a number converting, a string a type mismatch), SAVE with the dialect's header, RENUM through the dialect's references with its warning, LOAD refusing another dialect's file |
| `koracli_editor.py` | KoraCLI's editor and dispatcher (`user/koracli`, on the module path): a line that runs, a compound block that keeps one blank line and ends at the second, open brackets and triple-quoted strings going on, Ctrl+Enter, prefixed first lines running at Enter, the editing keys across a block's lines, block history by PgUp, PgDn and Up past the first line, Ctrl+D, F1, F2, the redraw of a wrapped line and the cursor moved back up; the dispatcher's routes in Python, BASIC and OS mode, compound statements, a block's value printed |

On the target, the QEMU smoke test runs `micropython` in the shell and
types into its REPL (`print(1+1)`, big integers, a float), ends it with
Ctrl+D and checks the shell's console is cooked again. It presses Ctrl+C at
the REPL's prompt (a new line, twice, and the REPL lives) and in a loop
typed there (`KeyboardInterrupt`). Then it runs the Python probes the image
carries in `sys:tests` (from `tests/user/*.py`): `mpprobe.py break` catches
Ctrl+C in a loop and in a sleep and ends with 130 on one it does not catch;
`mpprobe.py repl` runs `kora.repl()`, KoraCLI's fallback, until Ctrl+D;
`mpprobe.py files` checks `sys.argv`, `sys.path` and a module beside it,
`os` over volumes and assigns, `kora`, `time`, a 3 MB allocation on the
growing heap and the stack check, writes, reads, renames and removes files
where the boot volume is writable, and ends with `sys.exit(3)`.
`memprobe.py` checks memory and machine code from Python (KoraCLI step
4b): `kora.machine` (a buffer's address in RAM), peek and poke in 8, 16, 32
and 64 bits on a bytearray (values that do not fit refused), addresses
outside RAM and the devices refused, code read but not written, an
unaligned access to a device raised as `kora.Fault` (reading and writing;
an older QEMU, such as CI's 8.2, lets the read through and the probe says
so),
and machine code from a buffer, with up to eight arguments, poked in and
rewritten, and faulting (an unmapped load, UDF, BRK, a jump to nothing),
the script going on. In KoraCLI, the smoke test peeks a bytes object and
sees a fault at the prompt as an exception.
`gpioprobe.py` checks GPIO from Python (KoraCLI step 4e): on raspi3b and
raspi4b pin 17 an output in GPFSEL1 with the pins beside it kept, driven
high and low and read back, an input again, pin 4's pulls (read back on
the Pi 4), pins 14, 15 and 28 refused writing nothing; on virt `NoGPIO`.
Run on a Pi, it is part of the hardware test. In KoraCLI, the smoke test
drives pin 17 with `PIN` in both BASICs (`No GPIO` on virt).
`soundprobe.py` checks sound from Python (KoraCLI step 5h): under QEMU no
device, `sound()` silent and `_kora`'s calls refused; notes out of range
refused by `synth` and by the kernel; on a Pi, a C major scale on voice 1
with a noise beat on voice 0 played out, a chord on voices 1 to 3 in
sync, a voice's queue of 16 notes
behind one for ever, and `quiet()` emptying every voice. Run on a Pi, it
is part of the hardware test.
`jobprobe.py` checks job objects from Python (KoraCLI step 7a):
`kora.run(..., background=True)` giving a Job listed by `kora.jobs()`,
`job.wait()` sleeping until a job (the script again, as `jobprobe.py
sleep`) ends with 5, a wait on `conprobe hang` stopped by the smoke test's
Ctrl+C with the job still running, `job.kill()` and nothing left for
`kora.reap()`; with `kora.serve_jobs()` (step 7b) the sleeper's output in
`.output` and `new_output()` (its last line, without a newline, ended), and
a flood of 100 KB waited for past the 64 KB `_kora` holds. `jobprobe.py
ask` (step 7c) asks a question and reads a line, which waits for `fg` in
the background.
`pipeprobe.py` checks pipes between programs (KoraCLI step 8b2,
`_kora.execute` with a list of programs): `echo | cat` captured, text fed
to `cat`, three programs, 100000 bytes through `cat | cat` unchanged, a
file as the first one's stdin, a reader that ends without reading
(`echo`) ending the writer that floods it (the script again, as
`pipeprobe.py flood`), a program that does not start (its index in the
`OSError`, the others ended), a pipeline in the background waited for,
and one that never ends killed with its first program, no member left for
`reap()`.
`canvasprobe.py` checks the palette surface on a screen (KoraCLI step 5c):
`framebuf` draws 320x200 indexes (VGA's blue, a white box flood filled
red, a colour redefined, yellow text) and `_canvas` shows them on a screen
of their own; the smoke test checks a screendump (the manager scales it 3
times between black bands), presses Meta+M and Ctrl+C to end its wait, and
the probe resizes the surface to 160x100, shows it, closes it and finds
`show()` refused after.
The `koracli config` step (KoraCLI step 6a) finds `s:` in `assign`'s list,
gives F9 text (`!echo f9 key` and Enter) and F10 a function, presses both,
sets a bad `config.mode` (reported) and `config.ready = "Ok"` (BASIC's F4
prints it); when the boot volume is writable (the ramdisk) it writes
`s:startup.py` and saves the settings (F10's function named as not saved),
and the last step's restart shows the startup file's line and F9's text
again.
The `koracli screen` step (KoraCLI step 6b) prints a line three characters
wider than the grid and reads it back with `kora.screen_line` as one line
of two rows, the cursor at the start of the next row (`kora.cursor`, an
empty `kora.row()`), then reads back `!echo`'s output, which KoraCLI never
saw, with `kora.row`.
The `koracli full-screen editor` step (KoraCLI step 6c) turns on
`config.editor = "full"` in Python mode, goes Up to `print(v + 1)`, changes
it to `print(v + 2)` there and presses Enter (43 printed, the changed row
read back in place); then lists a program, changes its line 10 in place and
runs it, in whichever dialect is in use, and goes back to the line editor.
The `koracli help` step (KoraCLI step 6d) asks for help each way: `help(plot)`
and `circle?` in Python, `%HELP GCOL`, F1 on `sound` (its entry, then the
line typed back at the prompt) and `help pin` in OS mode, each checked by a
line of its entry.
The `koracli jobs` step (KoraCLI step 7a) runs `jobprobe.py` in OS mode
(`job.wait()` woken by a job's end, a wait on `conprobe hang` stopped by
Ctrl+C, the job killed), then at the prompt keeps `j = !conprobe hang &`,
sees it in OS mode's `jobs`, kills it with `j.kill()` (no `done` line at
the next prompt) and checks that `kora.jobs()` is empty; then (step 7b)
starts `jobprobe.py tick &` and types a line while its ticks come, each
printed above the line, which is drawn again under it, runs whole and
finds the ticks in `j.output`; then (step 7c) starts `jobprobe.py ask &`,
sees `[pid] waiting for input` above the prompt, brings it to the front
with `j.fg()`, answers its question and gets its status (3); and in OS
mode `fg` brings `conprobe hang &` to the front, where Ctrl+C ends it
(`exited with -9`), with no job left in `jobs`.
The `koracli pipes` step (KoraCLI step 8b2) runs `pipeprobe.py` in OS
mode, then `dir /bin | grep hel | cat` (a listing as text into a
program) and `echo piped along | cat &`, whose output and end come above
the prompt, with no job left in `jobs`.
The `koracli basic compiled` step (KoraCLI steps 8d and 8e) runs a
Classic BASIC program with a loop in one line, one over three lines and a
`WHILE` loop over an array, then a BBC BASIC one with integer and real
`FOR` loops, a `REPEAT` loop and a `WHILE` loop over an array, each as closures
(`config.compile_basic = False`) and as Python, checks the sums are the
same and prints both times (`TI`) to the log.
The `koracli canvas` step draws on the canvas (KoraCLI step 5d) at
KoraCLI's prompt in Python mode, a disc, a line and text, and checks a
screendump: the canvas stays in front after the command. The next command's
first key brings KoraCLI back (the manager's `in front (koracli)` line).
While a command waits in `input()` with the canvas in front, the keys
typed reach it and the canvas stays in front (a second screendump); ESC
and Ctrl+C break a loop drawing on the canvas.
The boot lines include the kernel's `video: display 1024x768 (the default)`
and `video: no EDID from the monitor` (QEMU has neither a monitor nor the
firmware's answer), and the `display` step runs the tool: the size, the
shell's screen, no EDID, and `display edid` ending with 1. After the fonts,
`display 512x384`, `320x200` and `640x480` resize the shell's screen: the
grid's size (`conprobe size`) and screendumps of the scaling (2x2 and 3x3
blocks, the 320x200 screen's black bands and where its bar is), then a
refused size and `display full`. The `sound` step runs `tone` and `tone
info`, which say there is no sound device (the audio jack is started on
a Pi only) and end with 1, then `soundprobe.py`.

## User program tests (`user/tests/`)

The user programs themselves, and libk's console code, are tested on the host
on top of the KoraOS libc, not the host's: the libc is compiled for the host
as in its own tests (headers first on the include path, symbols renamed) and
the kernel is the same fake one. libk's syscall stubs get a C twin,
`libk_host.c`, which passes each call to the fake kernel; `libk_host_rename.h`
renames them (`read` becomes `libk_read`) so they never meet a host function
of the same name. A program's `printf`, its file streams and its raw `read`
then all end in one fake console and one in-memory filesystem, which the test
scripts and inspects. `tests/run-host-tests.sh` runs them; on their own:

```bash
tests/run-user-tests.sh
```

A test includes the program's source with `main` renamed (`#define main
cp_main`), calls it, and flushes `stdout` before looking at the console,
since `main` returns to the test instead of going through `exit`. Calls the
fake kernel does not serve (spawn, waitpid, cwd, volumes) come to a handler
in the test. Add `user/tests/<name>_test.c` and a `run_test <name>` line in
the script. `tests/check-syscall-abi.py` keeps `libk_host.c` and the rename
header in step with `user/libk/syscall.S`.

| Test | Covers |
|------|--------|
| `libk_console_test.c` | The flush rule: a program's buffered text comes out before its child's (`spawn`, `spawn_flags`) |
| `libk_threads_test.c` | libk under threads, with pthreads standing in for KoraOS threads behind the fake kernel's handler: every atomic operation hammered by 8 threads with no lost update, the mutex excluding and `mutex_trylock`, 16 jobs across cores with their results, a job on a core that does not exist, and no heap block left behind (`kheap_info`) |
| `tools_test.c` | The small tools, each run with an argv and checked for its exit status, stdout, stderr (messages go there) and effect on the filesystem. `echo` and `hello`; `cat` (several files, a missing one reported in order with the output around it, a directory, binary data through short reads and writes); `ls` (directories with a slash, UTF-8 names, missing directory, failing `readdir`); `mkdir`, `rmdir`, `rm` (never a directory) and `mv` (never over an existing file), each carrying on after a failure, syncing once and reporting a failed sync; `ps` (aligned columns, unknown state); `font` (lists `sys:fonts`, sends a whole font file or none to stdout's console, paths, missing files and directories, a console that refuses it or has no fonts); `init` (no shell without a display; with one, `screens koracli`, started again as it ends until it ends within a second three times in a row (a run that lasts starts the count again), and its exit code; a manager that cannot start) |
| `demos_test.c` | The demos, with the test standing in for a framebuffer (host memory), the clock (`uptime_us`, which `koraos.h` leaves to the test under `LIBK_HOST_TEST`), threads (run to completion when created) and child programs (recorded). `gfxdemo`: gradient and colour fills inside the picture's width, no framebuffer. `termdemo`: its escape sequence stream is byte for byte the one of the original `write()`-per-piece version, in a few dozen writes. `jobdemo`: the result line (cores, times, two decimals of speedup, "1 core"), one job then one per core, bands adding up, the picture on its own pixels, copied by a stand-in screen manager at the damage, inside its width, Enter arriving as the manager's message and replied, the screen closed at Enter; `gfxdemo` ending when the manager has ended, with no request sent to it; a job that cannot start, usage. `pindemo`: rounds and flags of each worker, one line per worker in one write, a worker on the wrong core or killed, a worker that cannot start, the defaults on four and two cores, bad specs, worker mode |
| `condemo_test.c` | `condemo` with the console library built as user programs build it (the libc's headers). As a console handler: the program spawned in the background with condemo's stdin and its port for stdout and stderr, write packets answered with their length and drawn (a newline starts a line), reads refused, every packet replied and the port deleted, a program that cannot start. The two-window demo: its report line, the left console's blue screen, DEC box, 16 colours, attributes and cursor where it reported it, the right console filling its window and clipped at it, frames, and no pixel drawn anywhere else; no framebuffer, a 16-bit one, a screen too small |
| `cp_test.c` | The actual `cp`, on file streams: short reads and writes, an existing destination refused and left untouched, a refused write leaving a partial destination, a failing sync, missing and directory sources, usage; both files closed and one sync on every path |
| `edid_test.c` | The EDID decoder (`user/libscreen/edid.c`) and the actual `display` tool, over EDIDs built in the test: a 1920x1200 monitor (established, standard and detailed timings, its name and size, a mode given twice kept once and preferred), an HDMI television (CTA-861 video codes, native among them, an unknown one skipped, HDMI's vendor block, audio, detailed timings in the extension, 1080i), a bad extension skipped, bytes past the announced extensions ignored, a bad base block, too short, EDID 1.2's square aspect; the tool's size, monitor and modes, no EDID, one that does not decode, `display edid`'s hex, usage, sizes that are not one, and `display WxH` and `display full` on the kernel console, which has no screen to size |
| `screens_test.c` | The screen manager (`user/screens.c`) on the fake kernel, the display host memory with padding that must stay untouched: requests (sizes in range, rows as long as the width), damage, Meta+M, keys and mouse events as messages, closing, lending, the pointer; screens of their own size scaled to the display (whole factors, a fractional one, larger than the display, centred between black bands), damage scaled to the display's pixels, resizing (refused sizes, another program's request, a screen behind), and mouse positions in the screen's pixels; a screen's keys sent to another screen's program (`SCREEN_KEYS`: refused ids, the mouse kept, a key bringing that screen to front but not a modifier or a release, closing either screen) |
| `tone_test.c` | The `tone` tool (`user/tone.c`) on a fake sound device that keeps what it is given: 440 Hz for half a second in blocks (its edges counted), square waves of whole frames checked frame by frame on both channels (1000, 8000 and 12000 Hz), a write stopped short as a break does it, no sound device (QEMU, virt), `tone info`'s rate, queue and outputs (the jack, HDMI, both), and usage (out of range, not a number) |
| `palette_test.c` | Palette surfaces (`user/libscreen/palette.c`): VGA's 256 colours (the EGA 16, the greys rising, the hues' steps in each of the nine groups, black at the end); indexes rendered through a palette into pixels with a wider pitch, a rectangle only; flood fills on pictures drawn in the test with padding that must stay untouched: a box's inside, its outside, not through a corner, down and back up round a wall, nothing from outside or with the start's colour; with a border (GW-BASIC's PAINT), stopped by the fill's colour, nothing from the border; a 1920x1080 comb (a seed for each tooth) and a whole display |
| `console_test.c` | A console on a screen (`user/libscreen/console.c`), the screen and the manager played by the test: writes, reads, modes, key events, bars, the panel (too wide, its text and escapes, the grid clipped beside it and its cells kept, taken away), fonts, `CON_SIZE` (asked, with the screen's id, a new size through the manager on new pixels, too narrow, refused by the manager, a bad packet, the text kept), `CON_ROW` (the cursor's row and position, a row above, a wrapped row, a short buffer, rows off the grid and a short packet refused), `console_run` and the manager's end |

## Console fd check

```bash
tests/check-console-fds.py
```

User programs reach the console through `stdin`, `stdout` and `stderr`, never
through `read(0, ...)` or `write(1, ...)`: the console plan
(`project_doc/console-plan.md`) turns a program's stdin and stdout into
handles to a console, and only the streams will follow. The check scans
`user/*.c`, `user/libk` and `tests/user` for a literal 0, 1 or 2 as the fd.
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

## Feature status file

```bash
tests/check-features.py
```

Validates `project_doc/features.yaml` (field names, statuses, dates, platforms,
PR numbers, and milestone numbers against `project_doc/roadmap.md`). Needs
PyYAML: `apt install python3-yaml`, or run it with
`uv run --no-project --with pyyaml python tests/check-features.py`.

## Build and shared-image regression tests

```bash
tests/run-build-tests.py
tests/run-userfs-tests.py
```

The CLI suite uses fake tool binaries to check repeatable/all target selection,
shared generation, Debug/Release isolation, first-target compilation database,
paths with spaces, deprecated aliases, validation before cleanup, prepared-image
consumption, failure-before-install gates and launcher argument forwarding. It
also exercises lock lifetime when the wrapper receives SIGTERM or SIGKILL.
It requires Python 3 and runs without cross-compiling or touching an SD volume.

The producer suite uses real Clang/CMake/mtools in an isolated temporary source
copy. It verifies no-op reuse, removed program registrations, header/fsroot
additions/removals, compiler-flag invalidation, Debug/Release userfs reuse and
atomic image failure that preserves the previous valid filesystem. CI runs it
in the userfs-producing job.

## QEMU smoke test

```bash
./build.sh --target qemu_raspi3b
tests/run-qemu-smoke.py --target qemu_raspi3b

./build.sh --target qemu_raspi4b      # QEMU 9.0 or newer
tests/run-qemu-smoke.py --target qemu_raspi4b

./build.sh --target qemu_virt
tests/run-qemu-smoke.py --target qemu_virt --keyboard --disk build/userfs/aarch64/koraos.img --repeat 256
```

The serial line is the kernel debug console, with `conlog on` (the default
under QEMU): the test types every shell command through the debug console's
`type` (`q.send`), presses named keys with `key` (`q.key`), sends debug
console commands as they are (`q.debug`), and reads what the consoles show
from the copy conlog puts on the line. A typing error (a dropped event, a
character no key types) fails the step at once. Steps that test a keyboard
itself type with QEMU's `sendkey` instead.

The test checks the boot line's build identifier (the git commit), the
boot-time kernel heap self-test, and that every core came online (`--smp N`
on virt, 1 to 4; raspi3b always has four; `--gic 3` for a GICv3 and, on an
Apple Silicon Mac, `--accel hvf` to run on the host's cores). Without a
display (`--no-graphics`) init starts no shell: the test checks that and runs
the debug console's checks only (`version`, `irqs`, `cpus`, `heap` and
`heaptest`, below). With one it boots to the shell, KoraCLI, which init runs
under the screen manager on a screen of its own (`screens koracli`); the
test presses F4 and F2 for its OS mode (through BASIC mode's `READY.`),
where it types its commands, then
runs filesystem/argv/exit-code checks plus an EL0 namespace probe (child cwd
inheritance and isolation, failed path handling, descriptors retained across
chdir, volume/assign enumeration and assign syscall updates), checks shell
`cd`/`pwd`/`volumes`/`assign`, current-directory `ls`, and excess-argument
rejection followed by a valid command, switches to the debug console,
verifies timer/UART IRQ progress, checks with `cpus` that every core is online
running its idle task (cores 1 and up) and that each core's own timer ticks,
runs `heaptest` (seeded kernel heap stress)
and checks that `heap` reports no leaks or bad frees, runs `fpprobe` (a parent
and child each fill all 32 vector registers and FPCR; the child must start from
zeroed registers and the parent's must survive), runs `libcprobe` (the libc
on the target: the binary128 `strtold` path, FP through libc code, `errno`,
`qsort`/`bsearch`, the `rand` sequence, the heap, float formatting and
`strtod`, a many-argument `snprintf`, `setjmp`/`longjmp` with a check of
every callee-saved register, a signal handler that jumps out of `abort`,
`sscanf` (ten conversions through the `va_list`, a float item of a thousand
digits on the 4 KB stack; `libcprobe files` reads its file back with
`fscanf`), `<inttypes.h>` and a passing `assert`, `<time.h>` (`clock` on the real generic timer across a sleep, a
date formatted and normalized), `<math.h>` (the single-instruction functions, some forty results that must
have the same bits as on the hosts, and the `long double` functions and
`nexttoward` on real binary128 values), and a fully buffered `stdout` that only
`exit` flushes, after the `atexit` handler; on writable roots also
`libcprobe files`: file streams through the real FAT32 layer, then `sync`),
checks `tasks` (init and the shell's interpreter
asleep, kernel stack high-water mark under three quarters), runs `schedprobe`
(`msleep(300)` takes at least 300 ms; a background job busy-looping without
syscalls must not stop the shell from running `echo`, so the tick preempts it;
the job is reported as done at a later prompt), runs `forbidprobe` (`forbid()`
nests and survives `msleep`; with a spinner competing, the task loses the CPU
for whole time slices normally but not while forbidden; a held `forbid()`
shows in `tasks` as the BKL holder, which is free again afterwards), checks `ps`
and placement (with more than one core: `@N` pins a job to core N, two
unpinned jobs land on different cores, and two spinners lose whole time slices
when they share a core but not on separate cores; with one core, `@1` fails),
and checks terminal
colors and graphics pixels using QEMU screenshots (`condemo`: two consoles
of the console library in windows, with the right one clipped). The debug
console's `mouse` moves, clicks, drags, positions and turns the wheel, each
traced by keylog to the screen manager; with `--mouse` (a VirtIO mouse and
tablet on virt, found at boot, or a USB mouse on raspi3b) QEMU's monitor
moves and clicks the mouse the same way. `--keyboard` types a
command through a keyboard, a VirtIO one on virt and QEMU's USB keyboard
(the Circle path of the Pi) on raspi3b: Shift/release, Left, Backspace,
Enter and scrollback, all of it travelling through the kernel's input event
queue. UART observes output. With a writable root, the shell's redirections
write and append to a file and read one back (`libcprobe handles` reports
`isatty` and its first stdin line from a file); `condemo echo ...` shows
echo's output in its window through message ports and not on the kernel
console. `portprobe` passes messages between processes:
100 round trips and a pipeline, a sender that ends while its message is held
(it stays in `sysinfo().procs` until the reply, and every page comes back),
a receiver that ends holding a message (it comes back `PORT_RETURNED`), and a
program killed while it sleeps in `port_wait`. `sigprobe` checks signals:
allocation, set, clear and wait, a thread waking another (on another core
when there is one), 50 messages and a child's end served from one
`sig_wait`, as a console handler does, and a program killed in `sig_wait`.
`wakeprobe` measures wake-ups across cores: two threads pass a message back
and forth over two ports, 200 round trips on one core, then on two idle
cores and with the receiver's core busy running a spinner; the smoke test
prints the averages and worst cases, and it fails if a round trip across
cores averages a quarter of a tick (the reschedule IPI makes it tens of
microseconds; without it, one to two ticks).
`faultprobe` checks machine access (KoraCLI step 4a): the memory map from
`machine_info` (its regions listed, its stack and heap in RAM, nothing past
4 GB, the Pi's peripherals a device region), a handler catching a read of
an unmapped address, a write to code, UDF, BRK and a jump to nothing (with
the kind, the address and the pc), machine code written to RAM and run
after `code_sync`, rewritten and run again with arguments, and children
ended by an uncaught fault (plain, disarmed, inside the handler, in a second
thread) with `EXIT_FAULT`; the smoke test also checks the kernel's
`[fault]` report on the serial line.
`inputprobe` checks what a screen manager takes from the kernel: a signal at
any process's end (a child, another program's orphan, a watch stopped or
whose bit is freed), the input queue and the screen, each claimed, refused to
another program and taken back at the holder's end; it borrows the display
and the keyboard from the screen manager first, paints the screen red while
it holds it, and the step checks that the shell's screen was drawn again
once the manager took the display back. With `--keyboard`, the debug
console's `keylog` traces typed keys to the screen manager with the shell in
front, then Meta+M to `inputprobe keys 4`, which borrows and claims the
queue. `jobdemo`, `condemo` and `gfxdemo` draw on screens of their own,
closed with Enter or Escape; `termdemo` draws on the shell's console. A
second `screens` is refused. Two `screenprobe`s, each filling a screen with
a colour, run in the background beside the shell: the front screen fills
the display, a key typed with `key` goes to the front probe only, Meta+M goes
round the screens (the shell's first), a probe ending with its screen open
(x) has it closed at once and the next brought to front, and the shell's is
in front at the end. A probe in front gets the debug console's mouse at the
pointer's position in pixels (moved, clicked, the wheel turned); a
screendump finds the pointer drawn there, and gone again once a key is
typed. Ctrl+C ends the shell's program in front (`conprobe
hang`), and at the prompt drops the line for a new prompt without touching the
next program; more of them at the prompt leave the shell running.
`koracli` starts KoraCLI on a screen of its own: its banner, a two-line
`def` typed with the editor's indentation and ended by two blank lines,
`f(21)` printing 42, both bars found on a screendump, a program line taken
quietly, a list's value printed, `while True: pass` stopped by ESC with
`KeyboardInterrupt`, an exception's traceback, F2 from BASIC mode to OS
mode (it runs a line as a command, `{x}` kept as typed), F2 back to BASIC
mode and F3 to Python, and Ctrl+D ending it. OS commands from Python: `!echo` live and `kora.status`, a capture with
`{6 * 7}` and its `.lines` and `.status`, a list expanded, a redirection to
a file and back on a writable volume, a wrapper registered with a
decorator and run, a background job reported when it ends, and Ctrl+C
passed on to `conprobe hang` (status -9). Keys are typed while commands
run, so type-ahead is covered too.
`newcon keyprobe` shows a console's new parts for KoraCLI: its size with a
top and a bottom bar (two rows fewer, and a screendump finds the top bar
drawn), the key-event mode (F1, Ctrl+F5, Shift+A and ESC as events, with
their keys, modifiers and characters; Shift+PgUp not one), and ESC as a
break for it, then as a key again.
`breakprobe` handles breaks itself (`sig_alloc(SIG_BREAK)`): the first Ctrl+C
reaches it as a signal, and once it is stuck the second ends it.
`font` lists the fonts, and switches the shell's console to Spleen 8x16 and
16x32 and back to the built-in font: `conprobe size` asks the console its
size each time (128x96, 128x48, 64x24); a missing font and a file that is
not one are refused. In 8x16, `conprobe utf8` prints U+00E9, U+2500, U+20AC
and U+00FC in the top left cells, and the screendump matches them pixel for
pixel with Spleen's BDF.
With `--keyboard`, a key goes to the front probe only, Meta+M switches,
Escape closes each, and Meta+M goes round `condemo`'s and `gfxdemo`'s
screens and the shell's. With `--keyboard`, `newcon conprobe` runs a program
in a console: a line edited with an arrow, recalled with Up, edited with
Backspace and Home, Ctrl+D as the end of input and raw mode's bytes, each
reported by `conprobe` on the serial line; then Ctrl+C kills `conprobe
hang`, and `cat` copies typed lines until Ctrl+D. `cat` alone in the shell's
console copies a typed line until Ctrl+D, and `cat < file` copies the file.
Then `screens` is killed from the shell while gfxdemo runs, as a crash
would end it: the old shell and gfxdemo end with it, and init starts a new
shell. The last step types `exit`: the shell and the screen manager end, and
init starts them again. `--repeat N` runs `allocprobe` N times: page runs, a `malloc`
heap grown to about 1.5 MiB with churn and `realloc`, a nested child while it is
live, and deliberate leaks. The kernel heap's live count and the free page count
must be the same after the last run as after the first, so everything a reaped
task held, leaked or not, came back.

Use `--release` and `--build-dir` to match the build configuration. `--kernel`
and `--out` override the image and artifact locations. Defaults are the selected
`build/debug/<target>/kernel.img` and its `qemu-smoke/` directory. `--machine`
remains a deprecated alias for target selection. `--no-graphics` omits ramfb on
virt: no display, so no shell, and only the kernel's checks run. `--disk-writable` negotiates writable test media;
file writes require a writable file descriptor. Use writable media only on
disposable scratch images.

On raspi3b and raspi4b, `--sd IMAGE` puts a scratch card from
`tests/create-sd-card-image.py` in the SD slot, and on raspi3b `--usb-stick
IMAGE` (made with `--label USBSTICK`) plugs it into QEMU's USB next to a QEMU
USB keyboard. Each drive's steps find its volume, checksum an odd-sized file
with `sumprobe` from core 0 (where USB interrupts arrive) and from the last
core, run a program from it, and check that `mkdir` is refused. With
`--sd-writable` / `--usb-stick-writable` and a `--storage-writable` kernel they
copy files, make a directory and sync instead; `tests/run-qemu-storage-write.py
--media sd|usb|both` wraps that and checks each drive on the host afterwards
with `fsck.fat`, mtools readback and identical FAT copies.

An external disk may contain a bare FAT32 volume or primary MBR FAT32
partitions. The first supported partition supplies the boot root. To exercise
partition offsets using a separate scratch image:

```bash
tests/create-mbr-image.py --output build/mbr-root.img build/userfs/aarch64/koraos.img
tests/run-qemu-smoke.py --target qemu_virt --disk build/mbr-root.img --repeat 64
```

The `--multi-volume` profile additionally requires a second labeled partition:

```bash
tests/create-multivolume-image.py --output build/multi-root.img build/userfs/aarch64/koraos.img
tests/run-qemu-smoke.py --target qemu_virt --disk build/multi-root.img --multi-volume
```

The fixture copies the shared image, relabels its copies as BOOT and EXTRAS,
forces stale BPB labels, gives EXTRAS distinct README content and a private
`extrahello` command, and verifies the source SHA256 remains unchanged. The
profile assigns `c:` to EXTRAS while cwd remains on BOOT, executes `extrahello`
and `c:/hello`, then verifies missing or removed `c:` does not fall back to
BOOT `/bin`. It restores `c:` before subsequent checks.

The writable profile runs the complete VM-to-host integrity check:

```bash
./build.sh --target qemu_virt
tests/run-qemu-write.py
```

It creates a fresh 64 MiB FAT32 root from `fsroot` and registered prepared ELF
names, excluding stale ELF leftovers. The shared 2 MiB image is hashed and
never used as writable media. `writeprobe` covers creation, exclusive create,
read-only create, zero-byte permissions, large-length rejection, full fd-table
failure before mutation, data growth, partial-sector overwrite, shared append,
truncate, UTF-8 names, namespace and busy guards. Quoted CLI file utilities
exercise durable sync. After QEMU closes, `fsck.fat -n` and mtools verify exact
contents and removed paths; raw checks compare FAT mirrors and clean/error bits.
Logs and `verification.json` live in `build/debug/qemu_virt/qemu-write` by default.
`--out`, `--build-dir`, `--userfs-dir` and `--release` select other artifacts.

`--expect-root-failure --disk <zeroed-image>` requires a selected VirtIO disk,
failed mount and failed init load, so silent ramdisk fallback cannot pass.
Without `--disk` it requires a kernel built without `--ramdisk` to report that
no volume has `/bin/init`.

`--ramdisk MB` tells the smoke test the kernel was built `--ramdisk` with that
size: it checks the boot line, and when the ramdisk is the root (no `--disk`)
runs the EL0 write steps (`writeprobe` and the quoted file tools) on it.
Kernels built without a ramdisk boot from a `--sd` card or `--usb-stick` drive
(their FAT32 copy of the userfs has `/bin/init`). `writeprobe df0:` adds checks
that a read-only volume refuses writes, creates and renames.

`tests/run-ramdisk-image-tests.py` (run by `tests/run-host-tests.sh`) checks
`create-ramdisk-image.py`: size parsing, the blob format, and that the volume
keeps the userfs contents, names and directory order.

`tests/run-font-tests.py` (run by `tests/run-host-tests.sh`) checks
`scripts/bdf2psf.py`, the BDF to PSF2 converter: a small BDF made in the test
(a glyph's box placed by its offsets and clipped, a glyph with no code point
left out, two bytes a row, the Unicode table), BDFs it refuses, and each
vendored Spleen font converted bit for bit, the same twice.

## CI coverage

One producer job publishes `koraos.img` and user ELF symbols under a shared
AArch64 artifact. Consumers download it and use `--userfs-dir` without invoking
userland compilation or filesystem generation. The all-target job builds four
Debug kernels, stages both hardware Release payloads into a temporary directory,
creates a FAT32 SD image, and runs raspi3b smoke on a 16M ramdisk. A raspi3b storage job reads
and writes scratch SD cards and USB drives, and a raspi4b job covers the Pi 4
kernel with its EMMC2 card. Separate virt profiles cover
embedded graphics, 128 MiB external disk/keyboard, primary MBR boot, two labeled
partitions with namespace navigation and assign command lookup, 64 MiB
serial-only, EL2 entry and writable scratch-root integrity. UART/screenshots are uploaded on failure. Pure host
sanitizer suites stay
independent of the producer and kernel jobs.

QEMU cannot validate real Pi USB, HDMI, caches or boot firmware. Hardware testing
remains separate. Pi 3 USB IRQ counters include idle frame processing; compare
controller-specific behavior rather than interpreting them as keystroke counts.
