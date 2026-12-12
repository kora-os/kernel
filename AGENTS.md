# Agent Handbook

Use this file when you drop into the workspace so you can ramp quickly and keep changes aligned with project conventions.

## Project Snapshot
- **Target**: QEMU AArch64 virt (independent development target), plus Bare-metal Raspberry Pi kernel (Pi 3 and Pi 4, also via QEMU raspi3b/raspi4b)
- **Current Capabilities**: EL0/FAT32 reads/writes and file tools, volume/assign paths, Pi USB keyboards, mice and drives, Pi 3/Pi 4 SD card, audio jack and HDMI sound; SMP threads and jobs; virt PL011/GICv2/v3, ramfb, VirtIO storage/input and CI development profiles
- **Toolchain**: LLVM/Clang cross-compilation managed by CMake (`./build.sh`)

## Where To Look
- `README.md` – entry point with quick-start build/run commands.
- `docs/developer-guide.md` – detailed toolchain setup, build variants, QEMU usage, hardware deployment.
- `docs/repository-guidelines.md` – coding style, directory layout, and contribution workflow.
- `project_doc/virt-plan.md` – virt target milestones and delivery verification.
- `project_doc/roadmap.md` – milestones 6 to 12: kernel heap, SMP scheduler and threads, volumes, FAT32 write, storage drivers, hotplug, libc.
- `project_doc/console-plan.md` – proposal for the console and screen: input events, message ports, a user-space console library and a screen manager task; the base for koracli.
- `project_doc/features.yaml` – feature status list read by the project website; update it in any PR that changes a feature's status, and run `tests/check-features.py`.
- `project_doc/koracli-spec.md` – what KoraCLI is (revised in place as points settle), and `project_doc/koracli-plan.md` its steps; `docs/koracli.md` is its user reference: every KoraCLI PR updates it, with the differences between modes and dialects, and the section status (planned or working).

## Working Guidelines
- Follow the clang-flavored C style already in the tree (four-space indent, same-line braces, snake_case identifiers).
- Keep headers self-contained; prefer `const` pointers for memory-mapped peripherals.
- Build with `./build.sh --target <name>`; repeated targets select a subset, and
  `all` selects qemu_raspi3b, qemu_raspi4b, qemu_virt, hw_raspi3b and hw_raspi4b. The first
  selected kernel supplies `build/compile_commands.json` for clangd.
- Use `build.sh --target qemu_virt` and `run-qemu.sh --target qemu_virt` for
  independent development; raspi3b is `qemu_raspi3b`, raspi4b (QEMU 9.0+, no USB)
  is `qemu_raspi4b`. User programs/FS generation
  live in `cmake/userfs.cmake` and `cmake/userfs`; kernels consume shared userfs.
  Programs build with the SDK, `cmake/koraos-sdk.cmake` (the libraries as
  targets `koraos_libc`, `koraos_k`, `koraos_console`, `koraos_screen`,
  built in `user/sdk`, and `koraos_add_program`); the emulators include it
  from a kernel checkout (`KORAOS_KERNEL`), and so will userland and KoraCLI
  once they move to repositories of their own.
- User programs link the libc (`user/libc`, ISO C headers, entry point,
  malloc, stdio) and libk (`user/libk`, the KoraOS API only: what the libc
  provides is not duplicated there). `tests/run-libc-tests.sh`
  cross-builds the libc, checks its link and headers and runs its host tests;
  the plan is `project_doc/libc-plan.md`. `tests/run-user-tests.sh` runs the
  host tests of the user programs (`user/tests`) on that libc and its fake
  kernel. Programs use `stdin`, `stdout` and `stderr`, never fds 0, 1 and 2
  (`tests/check-console-fds.py`), and flush `stdout` before the console
  changes hands (libk's `spawn` does).
- FAT32 writes are developed on disposable QEMU images only: virt disks
  (`tests/run-qemu-write.py`) and raspi3b/raspi4b SD and raspi3b USB scratch
  drives from a `--storage-writable` build (`tests/run-qemu-storage-write.py`),
  both with fsck/mtools verification. SD cards and USB drives are read-only in
  normal builds. Circle runs multi-core (USB storage is called from any core);
  see `docs/locking.md`. The
  shared `build/userfs/aarch64/koraos.img` is immutable; never attach it writable
  or test writes on a Pi firmware card. Mutating user tools must surface sync
  failures. The ramdisk (`--ramdisk SIZE`) is read-write and lives in RAM only.
- Kernels built without `--ramdisk` boot from the first volume with
  `/bin/init` (SD card, USB drive; a VirtIO disk on virt), so QEMU raspi runs
  need `--ramdisk 16M` or a card/drive from `tests/create-sd-card-image.py`.
- The terminal (escape parser, grid, renderer) is the console library
  `user/libconsole`: one source built into the kernel (`KORAOS_KERNEL`, glue in
  `src/video/console_fb.c`) and linked by user programs (`condemo`). Keep it
  free of kernel calls; what it needs comes through `term_host_t`.
- MicroPython (KoraCLI's Python) is vendored, a pinned subset, in
  `third_party/micropython` (`PROVENANCE.md`, upstream files unchanged);
  KoraOS's port is `user/micropython`, built by `cmake/micropython.cmake`
  into the `micropython` program (REPL, or `micropython script.py`; files,
  `os` and `kora` are the port's own; Ctrl+C is `KeyboardInterrupt`). Python
  code is tested on the unix port from the same tree
  (`tests/run-micropython-tests.sh`), not on CPython; the smoke test's
  Python probes (`tests/user/*.py`) ship in `sys:tests`.
- KoraCLI (`docs/koracli.md`, `project_doc/koracli-plan.md`) is `koracli`
  (`user/koracli.c`, the console task) running `micropython
  sys:koracli/main.py`; its Python side is `user/koracli/*.py`, shipped to
  `sys:koracli`. The `kora` module is `user/python/kora.py` (`sys:python`)
  over the C module `_kora` (`user/micropython/modkora.c`): `kora.run`,
  `kora.capture` and `kora.cmd` are Python; `!` lines are translated by
  `user/koracli/bang.py`; the built-in commands (`user/koracli/commands.py`)
  give objects that show as they list (`kora.Listing`, `File` from `dir`,
  `Volume`, `Assign`; `tests/micropython/koracli_commands.py`); `a | b`
  pipes objects between wrappers and a program's output as text
  (`kora._pipeline`, the filters `grep`, `head`, `tail`, `sort`, `wc` in
  `commands.py`; `koracli_pipes.py`); programs next to each other run
  together, joined by `_kora`'s pipes (`modkora.c`, a port each served
  with the jobs', no kernel pipe; `tests/user/pipeprobe.py`). Background jobs are `kora.Job`s (a job table in
  `kora.py` over `_kora`'s `execute`, `reap`, `wait` and `kill`; tested by
  `tests/micropython/kora_jobs.py` and `tests/user/jobprobe.py`). In
  KoraCLI their stdout and stderr come to `_kora` (`serve_jobs`, a port a
  job, served in `hal.c`'s waits and VM hook, a write answered once shown)
  and the shell prints them above the line being typed (`Editor.aside`);
  so does their stdin: a read waits in the job's slot until `_kora.fg`
  serves the job in front (`job.fg()`, OS mode's `fg`), its reads from
  KoraCLI's own (`kora_input_take` in `hal.c`). The editor is pure Python over key
  events and tested on the unix port (`tests/micropython/koracli_editor.py`); its full-screen
  style (`config.editor = "full"`) reads the screen back through
  `kora.screen_line` and is tested over a stand-in terminal
  (`koracli_fullscreen.py`). Help is one text file,
  `user/koracli/help.txt` (shipped with `sys:koracli`), read by
  `helptext.py` for `help()`, `?`, BASIC's `HELP`, OS mode's `help` and F1,
  which shows it in the console's panel (`CON_PANEL`, `console.c`, laid
  out by `helppanel.py`, `koracli_panel.py`);
  `koracli_help.py` checks that every keyword and prompt name has an entry,
  so a new keyword or name needs one. Classic BASIC is
  `user/koracli/classic.py`, a dialect over `basic.Runtime` (what the
  dialects share: the run, the stack, DATA, CONT, Python's variables, the
  program commands; tested under a toy dialect in `koracli_runtime.py`),
  loaded when BASIC is first used and tested with type-in listings on the
  unix port (`tests/micropython/koracli_basic.py`). Its lines are compiled
  to Python the first time they run (`classic.py`'s `Translator`, one
  function per line kept with it; `config.compile_basic`; step 8d), so the
  closures and the Python must stay alike: `koracli_compile.py` runs every
  program both ways. BBC BASIC's lines are too (step 8e, `bbc.py`'s
  `Translator`, `koracli_compile_bbc.py`); what both Translators share is
  `basic.LineTranslator`. KoraOS's MicroPython keeps its frames on a pystack
  (`mpconfigport.h` says why). Its variables are
  KoraCLI's Python namespace (spec §7, `koracli_shared.py`); SAVE, LOAD,
  RENUM and AUTO are tested in `koracli_files.py`. BBC BASIC is
  `user/koracli/bbc.py`, a second dialect over `basic.Runtime` (F4 in
  BASIC mode switches), tested in `koracli_bbc.py`. Classic BASIC's
  graphics are GW-BASIC's, parsed in `classic.py` and drawn on the canvas
  by `user/koracli/classicgfx.py`, tested in `koracli_graphics.py`. BBC
  BASIC's graphics are BASIC V's, parsed in `bbc.py` as VDU codes and drawn
  by `user/koracli/bbcgfx.py` (the VDU driver: graphics units, PLOT codes,
  GCOL actions through `_canvas`'s `combine`, VDU 5), tested in
  `koracli_bbc_graphics.py`. KoraCLI's settings are `config`
  (`user/koracli/config.py`, no kernel calls, tested on the unix port in
  `koracli_config.py`; `shell.py` applies them): read at start from
  `s:config.py` (`config.save()`) and the startup file `s:startup.py`, run
  in KoraCLI's namespace; `s:` is `sys:s`, assigned by init, shipped with a
  `README.TXT` only. The function keys are `config.keys`, F1 to F12. Every KoraCLI PR
  updates `docs/koracli.md` and the `koracli` category of `features.yaml`.
- Message ports (`src/ipc/port.c`, syscalls 48 to 54) carry pointers to the
  sender's memory; the kernel never touches a message and keeps an ended
  sender's memory until its held messages are replied (`docs/syscalls.md`).
- Signals (`src/proc/task.c`, syscalls 57 to 62) are Exec's: 32 bits per
  thread (8 to 31 allocatable), set by other threads, a port's arrivals
  (`port_signal`) and a child's end (`SPAWN_SIGNAL`), waited for together
  with `sig_wait`. A server waits that way, never by polling. Bit 0 is the
  break (`SIG_BREAK`): Ctrl+C, sent by a console's server (`console_run`).
  A break from `sig_send` ends its program unless the thread allocated the
  bit (`sig_alloc(SIG_BREAK)`, as the shell does); a second one arriving
  while the first is still set ends even that one.
- stdin, stdout and stderr are per-process handles (`struct std_handle` in
  `proc/task.h`, `<_libc/console.h>`): the kernel console, a file or a console
  handler's port, set at spawn (`spawn_std`). The libc reads them on first
  I/O (`user/libc/src/stdio/handle.c`); raw fds 0/1/2 stay the kernel console.
- A fault in a program (EL0) ends only that program, with `EXIT_FAULT`
  and a `[fault]` line on the serial line (`src/arch/exception.c`); a
  thread can catch its next one with `fault_handler` (syscall 70), which
  KoraCLI's PEEK, POKE and machine code build on. `machine_info` (71) is
  the board and the memory map (`src/sys/machine.c`); libk's `code_sync`
  makes machine code a program wrote runnable (EL0 cache maintenance,
  `SCTLR_EL1.UCI`/`UCT`). `faultprobe` tests them.
  Python's `peek`, `poke` and `call` (`_kora`, `user/micropython/modkora.c`)
  check addresses against that map and arm the handler around each access,
  raising `kora.Fault`; `tests/user/memprobe.py` tests them. BASIC reaches
  them through `basic.Runtime.machine` (a fault is a FAULT error, a
  refused address the dialect's REFUSED error: ILLEGAL QUANTITY, or BBC
  BASIC's `Bad address`), tested over a stand-in `_kora` in
  `tests/micropython/koracli_memory.py`; BBC BASIC's indirection
  operators, `DIM P% n`, CALL and USR are in `bbc.py` (`_indirect`).
  GPIO is Python over `peek32`/`poke32` (`user/python/gpio.py`, the Pi 3's
  and Pi 4's pulls apart; `kora.pin`), BASIC's `PIN` through
  `basic.Runtime.pin`; tested by `tests/micropython/koracli_gpio.py` and
  `tests/user/gpioprobe.py`.
  The canvas's palette surface is `_canvas` (`user/micropython/modcanvas.c`)
  over `user/libscreen/palette.c` (VGA's palette, indexes to pixels, flood
  fill; `user/tests/palette_test.c`), with MicroPython's `framebuf` drawing
  the indexes; the unix port has both (`unix/koraos/canvas.c`), without the
  screen. Tested by `tests/micropython/canvas_surface.py` and
  `tests/user/canvasprobe.py`. The canvas itself is `user/python/canvas.py`
  (`mode()`, `plot()` and the rest, in KoraCLI's namespace; tested by
  `tests/micropython/canvas_draw.py` and the smoke step `koracli canvas`):
  what it draws shows by itself (`_canvas`'s `damage`, and `canvas_poll`
  from `hal.c`), and its keys go to KoraCLI's console (`screen_keys`, the
  console's screen id from `CON_SIZE`). The shell calls `canvas.running()`
  and `canvas.at_prompt()` around each command: at the prompt a key on the
  canvas brings KoraCLI back. After changing `modcanvas.c`, touch
  `unix/koraos/canvas.c`, which includes it: the unix port's QSTR scan
  goes by that file's date.
- The display's size is the firmware's on a Pi (`src/video/display.c`:
  `config.txt`'s `framebuffer_width`/`framebuffer_height`, else the
  monitor's mode; 1024x768 under QEMU and on virt, or without an answer).
  The kernel keeps the monitor's EDID (`display_edid`, syscall 72);
  `user/libscreen/edid.c` decodes it and the `display` tool shows it
  (`user/tests/edid_test.c`).
- Sound is the Pi's audio jack, Circle's PWM sound
  (`third_party/circle/lib/sound`, two local changes for integer-only
  builds), and HDMI when the display takes sound, Circle's HDMI sound
  (its Linux-derived fraction helper replaced, `PROVENANCE.md`); both
  started at boot by `src/circle/sound.cpp`, never under QEMU (its DMA
  would loop on the circular control blocks). The jack leads the mix;
  HDMI follows, its queue held level by a frame repeated or dropped now
  and then (`src/drivers/sound_follow.c`,
  `tests/host/sound_follow_test.c`). Programs write
  16-bit stereo frames at 48000 Hz to a 100 ms queue (`sound_write`,
  syscall 74, waiting while it is full; `src/drivers/sound.c`); the `tone`
  tool plays a square wave (`user/tests/tone_test.c`). The kernel's
  synthesizer (`src/drivers/synth.c`, `tests/host/synth_test.c`) has four
  voices, each a queue of notes (`sound_play`, 75; `sound_voice`, 76),
  mixed with that queue in the jack's DMA interrupt (`sound_fill`).
  Python's `sound()`, `rest()` and `quiet()` are `user/python/synth.py`
  over `_kora` (`tests/micropython/synth_sound.py`,
  `tests/user/soundprobe.py`), silent without a device. Both BASICs'
  `SOUND` (BBC's `ADVAL`, Classic's `BEEP`) go through
  `basic.Runtime.synth` (`tests/micropython/koracli_sound.py`).
- Keyboards post key events, and mice (USB through Circle, VirtIO mouse and
  tablet, the debug console's `mouse`) mouse events, to the input event queue
  (`src/input`, `include/input/input.h`); only input that is bytes already
  (the terminal's status replies) calls `tty_input_push`. `int8_t` is signed:
  plain `char` is unsigned on AArch64. The adapter that turns
  events into console bytes (`src/input/input_tty.c`) is temporary: see
  `project_doc/console-plan.md`.
- A screen manager claims the input queue (`input_claim`, signalled per
  event) and the screen (`fb_claim`); the kernel gives both back to its
  console when the claimer ends. The debug console's `keylog on` traces
  events, xev style (`src/input/keylog.c`); it prints only with no spinlock
  held, so keep its notes and its printing apart.
- The screen manager is the user program `screens` (`user/screens.c`); its
  clients use `user/libscreen` (`screen_open`, `screen_damage`,
  `screen_event`, `screen_gone`). Neither side writes into the other's memory
  (no MMU to catch it): a screen's pixels are its program's, which the
  manager only reads; keys are the manager's messages on the screen's port.
  Meta+M is its hotkey. It keeps the mouse pointer, drawn over the front
  screen (hidden by typing), and sends mouse events at its position.
  A screen is the display's size or its own (`screen_open_size`,
  `screen_resize`, `SCREEN_RESIZE`): the manager scales the front one to
  the display (aspect kept, centred between black bands, a whole factor
  when it fits twice), and gives mouse positions in the screen's pixels.
  init runs `screens koracli` with a display (no shell without one) and
  starts it again when it ends. A program that claims the display or the keyboard
  itself borrows them first (`screens_borrow`), as `inputprobe` does.
- A console on a screen (`user/libscreen/console.c`, `newcon`, and
  KoraCLI's, which `koracli` opens and runs the interpreter on) serves its
  programs' packets; line editing is `user/libconsole/edit.c` and key bytes
  `keys.c`, both pure (built into the kernel too, like `term.c`) and tested
  on the host (`tests/host/edit_test.c`). For KoraCLI it also has a
  key-event mode (`CON_EVENTS`, libk `console_events`), bars above and
  below the grid (`CON_BAR`, `console_bar`) and ESC as a break for the
  program that asks (`CON_ESC_BREAK`, `console_esc_break`); `keyprobe`
  shows them, and `user/tests/console_test.c` tests them. `CON_SIZE`
  (libk `console_size`, `display WxH`) gives its screen a size of its own
  and lays the grid out again; it also answers the grid's columns and
  rows, which `kora.size()` asks after each KoraCLI command. `CON_ROW`
  (libk `console_row`, Python `kora.row`, `kora.cursor` and
  `kora.screen_line`) reads a row of the grid back, with whether it
  wrapped into the next: the terminal marks that on the row's last cell
  (`TERM_ATTR_WRAPPED`, `term_row_wrapped`, `term_row_text`), the base of
  the full-screen editor.
- Fonts (`user/libconsole/font.c`): the built-in 8x8 font or PSF2. A
  console takes one through a `CON_FONT` packet (libk `console_font`, the
  `font` tool) and resizes (`term_resize`). The fonts in `sys:fonts` are
  Spleen's BDFs (`third_party/spleen`), converted by `scripts/bdf2psf.py`
  at build time. Cells hold Unicode code points; a font finds each through
  a sorted map, and the built-in one draws ASCII and a few symbols
  (`term_symbol`).
- The serial line is the kernel debug console (on QEMU too). With `conlog on`
  (the default under QEMU) it carries a copy of what the consoles show, and
  the debug console neither echoes nor prompts; `type TEXT` and `key NAME`
  post key events. The smoke test drives the shell that way (`q.send` types,
  `q.debug` runs a debug console command, `q.key` presses keys).
- Use `run-qemu.sh` for rapid UART smoke tests; see the developer guide for hardware installation steps.
- Documentation lives under `docs/`; do not store temporary todos there—use `project_doc/` for roadmap-level planning instead.

## Housekeeping
- Kernel artifacts use `build/<config>/<target>/kernel.{elf,img,map}`; userfs
  uses `build/userfs/aarch64`. Script cleanup preserves unselected targets.
- Hardware installation requires explicit `--install-to`; retain firmware boot
  filenames. Prepared external userfs is never cleaned by the orchestrator.
- SD card images can be staged or created with `create-sd-image.sh` once the hardware kernel variant exists.
- Keep ARM system register definitions, exception vectors, and interrupt bring-up work in sync with the roadmap before adding new subsystems.

If you uncover missing instructions or new best practices, update this handbook alongside the relevant docs so future agents stay aligned.
