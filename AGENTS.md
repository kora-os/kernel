# Agent Handbook

Use this file when you drop into the workspace so you can ramp quickly and keep changes aligned with project conventions.

The kernel is one component of [kora](https://github.com/kora-os/kora), KoraOS's
umbrella repository, where it is the `kernel` submodule beside `userland`
(init, screens, the consoles, the commands, the fonts), `koracli` (KoraCLI
and MicroPython) and the emulators. Kora assembles the userfs, holds the
QEMU smoke and write tests, the feature status list (`features.yaml`) and
the roadmap; each component has its own handbook.

## Project Snapshot
- **Target**: QEMU AArch64 virt (independent development target), plus Bare-metal Raspberry Pi kernel (Pi 3 and Pi 4, also via QEMU raspi3b/raspi4b)
- **Current Capabilities**: EL0/FAT32 reads/writes, volume/assign paths, Pi USB keyboards, mice and drives, Pi 3/Pi 4 SD card, audio jack and HDMI sound; SMP threads and jobs; virt PL011/GICv2/v3, ramfb, VirtIO storage/input and CI development profiles
- **Toolchain**: LLVM/Clang cross-compilation managed by CMake (`./build.sh`)
- **Here**: the kernel; the SDK the user programs build with (the libc,
  libk, libconsole, libscreen and `cmake/koraos-sdk.cmake`); the probes the
  smoke test runs (`tests/user`); the host tests; the image and fixture tools.

## Where To Look
- `README.md` – entry point with quick-start build/run commands.
- `docs/developer-guide.md` – detailed toolchain setup, build variants, QEMU usage, hardware deployment.
- `docs/repository-guidelines.md` – coding style, directory layout, and contribution workflow.
- `docs/writing-userland-programs.md` – the SDK, for programs here and in other repositories.
- `project_doc/virt-plan.md` – virt target milestones and delivery verification.
- `project_doc/console-plan.md` – proposal for the console and screen: input events, message ports, a user-space console library and a screen manager task; the base for KoraCLI.
- kora's `project_doc/roadmap.md` (milestones) and `project_doc/features.yaml`
  (the feature status the website reads): a PR here that changes a
  feature's status goes with a kora PR of the same branch name that updates it.

## Working Guidelines
- Follow the clang-flavored C style already in the tree (four-space indent, same-line braces, snake_case identifiers).
- Keep headers self-contained; prefer `const` pointers for memory-mapped peripherals.
- Build with `./build.sh --target <name>`; repeated targets select a subset, and
  `all` selects qemu_raspi3b, qemu_raspi4b, qemu_virt, hw_raspi3b and hw_raspi4b. The first
  selected kernel supplies `build/compile_commands.json` for clangd.
- The kernel consumes a prepared userfs (`DIR/koraos.img`) and builds none:
  `--userfs-dir DIR`, else `KORAOS_USERFS_DIR`, else kora's `build/userfs`
  when this checkout is kora's submodule (`scripts/userfs-dir.sh`). Kora
  makes it (`./build.sh --userfs-only` there, or its `./build.sh`, which
  builds the kernels too).
- Use `build.sh --target qemu_virt` and `run-qemu.sh --target qemu_virt` for
  independent development; raspi3b is `qemu_raspi3b`, raspi4b (QEMU 9.0+, no USB)
  is `qemu_raspi4b`.
- Programs build with the SDK, `cmake/koraos-sdk.cmake` (the libraries as
  targets `koraos_libc`, `koraos_k`, `koraos_console`, `koraos_screen`,
  built in `user/sdk`, and `koraos_add_program`), from a kernel checkout
  named by `KORAOS_KERNEL`: the probes (`cmake/probes`, over
  `tests/user/probes.cmake`), userland, KoraCLI and the emulators. A change
  to the SDK is tested by kora's system workflow with all of them.
- User programs link the libc (`user/libc`, ISO C headers, entry point,
  malloc, stdio) and libk (`user/libk`, the KoraOS API only: what the libc
  provides is not duplicated there). `tests/run-libc-tests.sh`
  cross-builds the libc, checks its link and headers and runs its host tests;
  the plan is `project_doc/libc-plan.md`. `tests/run-sdk-tests.sh` runs the
  host tests of the SDK's libraries (`user/tests`) on that libc and its fake
  kernel; userland's tests of its programs use the same. Programs use
  `stdin`, `stdout` and `stderr`, never fds 0, 1 and 2
  (`tests/check-console-fds.py` here, and its copies in userland and
  KoraCLI), and flush `stdout` before the console changes hands (libk's
  `spawn` does).
- CI (`.github/workflows/ci.yml`) runs the host tests here, then kora's
  system workflow with this change in its submodule; "Build kernels + QEMU
  smoke test" passes when the whole system run did. A change that needs
  smoke steps, or changes in another component, uses the same branch name in
  each of your forks: the system workflow picks them up together. Merge the
  kernel first.
- FAT32 writes are developed on disposable QEMU images only: virt disks
  (kora's `tests/run-qemu-write.py`) and raspi3b/raspi4b SD and raspi3b USB
  scratch drives (kora's `tests/run-qemu-storage-write.py`), both with
  fsck/mtools verification. SD cards and USB drives are writable unless the
  kernel is built with `--storage-read-only`. Circle runs
  multi-core (USB storage is called from any core); see `docs/locking.md`.
  The shared `koraos.img` is immutable; never attach it writable or test
  writes on a Pi firmware card. Mutating user tools must surface sync
  failures. The ramdisk (`--ramdisk SIZE`) is read-write and lives in RAM only.
- Kernels built without `--ramdisk` boot from the first volume with
  `/bin/init` (SD card, USB drive; a VirtIO disk on virt), so QEMU raspi runs
  need `--ramdisk 16M` or a card/drive from `tests/create-sd-card-image.py`.
- The terminal (escape parser, grid, renderer) is the console library
  `user/libconsole`: one source built into the kernel (`KORAOS_KERNEL`, glue in
  `src/video/console_fb.c`) and linked by user programs (userland's
  `condemo`). Keep it free of kernel calls; what it needs comes through
  `term_host_t`.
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
- The page pool is all the RAM the board has past the kernel, found at boot
  (`src/mm/ram_detect.c`, `ram.c`; `src/mm/frame_alloc.c`,
  `tests/host/frame_alloc_test.c`). Its first gigabyte is low memory, which
  every device reaches: the kernel heap, Circle and `dma_alloc` take pages
  there, programs get `FRAME_HIGH`. A driver that hands a program's buffer to
  a device checks `frame_is_low` first.
- The display's size is the firmware's on a Pi (`src/video/display.c`:
  `config.txt`'s `framebuffer_width`/`framebuffer_height`, else the
  monitor's mode; 1024x768 under QEMU and on virt, or without an answer).
  Frames pace its two buffers (`src/video/frame.c`, `frame_clock.c`,
  `tests/host/frame_test.c`, the `frameprobe` probe): the vertical blank
  on a Pi (`vblank.c`, the pixel valve's interrupt), else a 60 Hz timer; `display_flip`,
  `display_frames` and `display_state` (syscalls 77 to 79).
- The CPU's speed (`src/proc/cpu_speed.c`, `tests/host/cpu_speed_test.c`): the
  firmware's maximum while there is work, its minimum after a quiet second
  (`cpu_policy.c`, `tests/host/cpu_policy_test.c`), the maximum while a program
  holds `turbo` (syscall 80), and left alone with `force_turbo=1`. Core 0's
  tick decides; the boot thread makes the firmware call (`task_wait_serving`,
  `task_wake_kernel`), as it can any work an interrupt may not do. The debug
  console's `clock` and the `clockprobe` probe show it.
- The kernel keeps the monitor's EDID (`display_edid`, syscall 72);
  `user/libscreen/edid.c` decodes it (`user/tests/edid_test.c`) and
  userland's `display` tool shows it.
- `user/libscreen/palette.c` is VGA's palette, indexes to pixels and flood
  fill (`user/tests/palette_test.c`), under KoraCLI's canvas; an indexed
  screen starts with VGA's palette, so `screen.c` needs it too.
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
  syscall 74, waiting while it is full; `src/drivers/sound.c`); userland's
  `tone` plays a square wave. The kernel's synthesizer
  (`src/drivers/synth.c`, `tests/host/synth_test.c`) has four voices, each
  a queue of notes (`sound_play`, 75; `sound_voice`, 76), mixed with that
  queue in the jack's DMA interrupt (`sound_fill`).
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
- The screen manager is userland's `screens`; its clients use
  `user/libscreen` (`screen_open`, `screen_damage`, `screen_event`,
  `screen_gone`, `screen_open_size`, `screen_resize`, and for indexed
  screens, a byte a pixel through a palette, `screen_open_indexed` and
  `screen_palette`; `screen_pixel_shape` gives pixels that are not square,
  and `modes.c` is the table of the home computers' and PCs' modes,
  `screen_open_mode`, `user/tests/modes_test.c`). Neither side writes
  into the other's memory (no MMU to catch it): a screen's pixels are its
  program's, which the manager only reads; keys are the manager's messages
  on the screen's port. `screen_damage` waits for the display's frame when
  the last picture is not shown yet; a program that must go on meanwhile (a
  console) uses `screen_damage_start`. A program that claims the display or the keyboard
  itself borrows them first (`screens_borrow`), as `inputprobe` does.
- A console on a screen (`user/libscreen/console.c`: userland's `newcon` and
  KoraCLI's) serves its programs' packets; line editing is
  `user/libconsole/edit.c` and key bytes `keys.c`, both pure (built into the
  kernel too, like `term.c`) and tested on the host
  (`tests/host/edit_test.c`). For KoraCLI it also has a key-event mode
  (`CON_EVENTS`, libk `console_events`), bars above and below the grid
  (`CON_BAR`, `console_bar`) and ESC as a break for the program that asks
  (`CON_ESC_BREAK`, `console_esc_break`); `keyprobe` shows them, and
  `user/tests/console_test.c` tests them. `CON_SIZE` (libk `console_size`)
  gives its screen a size of its own and lays the grid out again; it also
  answers the grid's columns and rows. `CON_ROW` (libk `console_row`) reads
  a row of the grid back, with whether it wrapped into the next: the
  terminal marks that on the row's last cell (`TERM_ATTR_WRAPPED`,
  `term_row_wrapped`, `term_row_text`), the base of KoraCLI's full-screen
  editor.
- Fonts (`user/libconsole/font.c`): the built-in 8x8 font or PSF2. A
  console takes one through a `CON_FONT` packet (libk `console_font`) and
  resizes (`term_resize`). The fonts in `sys:fonts` are userland's (Spleen,
  converted at build time); `tests/host/fixtures` keeps one for the font
  test. Cells hold Unicode code points; a font finds each through a sorted
  map, and the built-in one draws ASCII and a few symbols (`term_symbol`).
- The serial line is the kernel debug console (on QEMU too). With `conlog on`
  (the default under QEMU) it carries a copy of what the consoles show, and
  the debug console neither echoes nor prompts; `type TEXT` and `key NAME`
  post key events. Kora's smoke test drives the shell that way (`q.send`
  types, `q.debug` runs a debug console command, `q.key` presses keys).
- Use `run-qemu.sh` for rapid UART smoke tests; see the developer guide for hardware installation steps.
- Documentation lives under `docs/`; do not store temporary todos there—use `project_doc/` for roadmap-level planning instead.

## Housekeeping
- Kernel artifacts use `build/<config>/<target>/kernel.{elf,img,map}`.
  Script cleanup preserves unselected targets and never touches the
  prepared userfs.
- Hardware installation requires explicit `--install-to`; retain firmware boot
  filenames.
- SD card images can be staged or created with `create-sd-image.sh` once the hardware kernel variant exists.
- Keep ARM system register definitions, exception vectors, and interrupt bring-up work in sync with the roadmap before adding new subsystems.

If you uncover missing instructions or new best practices, update this handbook alongside the relevant docs so future agents stay aligned.
