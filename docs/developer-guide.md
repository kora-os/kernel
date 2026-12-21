# Developer Guide

This guide captures the current build and run workflow for KoraOS. It focuses on the LLVM/Clang toolchain, the CMake-based build system, and how to exercise the kernel under QEMU and on real Raspberry Pi hardware.

## Toolchain Overview

KoraOS is built with the LLVM toolchain while targeting `aarch64-none-elf`. The CMake build system generates `compile_commands.json`, which keeps clangd and other tooling in sync with the cross-compilation flags.

### Required Packages

- LLVM/Clang (including `clang`, `ld.lld`, and `llvm-objcopy`)
- CMake 3.20 or newer
- Python 3 (shared-build coordination and regression tooling)
- [mtools](https://www.gnu.org/software/mtools/) (`mformat`, `mcopy`), used to
  build the embedded FAT32 filesystem image; the build fails without it
- QEMU (only for virtualization workflows)
- Optional: GNU Make (the legacy Makefile is still functional)

### Installing the Toolchain

macOS (Homebrew):

```bash
brew install llvm cmake qemu mtools
echo 'export PATH="/opt/homebrew/opt/llvm/bin:$PATH"' >> ~/.zprofile
```

Ubuntu/Debian:

```bash
sudo apt update
sudo apt install clang lld llvm llvm-objcopy cmake qemu-system-aarch64 mtools
```

After installation, confirm the tools are available:

```bash
clang --version
ld.lld --version
llvm-objcopy --version
```

### Generating `compile_commands.json`

Run `./build.sh` at least once. CMake writes `build/compile_commands.json`, which clangd automatically discovers via the repository's `.clangd` configuration.

## Building and selecting targets

```bash
./build.sh --target qemu_raspi3b
./build.sh --target qemu_raspi4b
./build.sh --target qemu_virt
./build.sh --target hw_raspi3b --release
./build.sh --target hw_raspi4b --release
./build.sh --target hw_raspi3b --target hw_raspi4b --release
./build.sh --target all
```

`--ramdisk SIZE` (e.g. `16M`, `512M`, `1G`; K, M or G) embeds a read-write
ramdisk holding the user programs and files, which becomes the boot volume.
The kernel image only grows by the used parts (a few hundred KB, even for
`1G`): the volume is laid out at boot in RAM taken from the page pool, and its
changes last until the machine stops. A Pi 3 build refuses `1G` (1 GB of RAM
in all); the kernel reports at boot if a ramdisk does not fit. Without
`--ramdisk` the kernel boots from the first volume that has `/bin/init`: on a
Pi the SD card (the install copies the programs onto it) or a USB drive, on
virt a VirtIO disk. For QEMU raspi runs without a disk, build with
`--ramdisk 16M`.

No target argument means all five. Repeated selections are deduplicated in
first-seen order. `--debug` (default) or `--release` applies to selected kernel
configurations. Each has its own cache and `kernel.elf`, `kernel.img`, and
`kernel.map` in `build/<debug|release>/<target>/`; `--build-dir` sets the root.
Every kernel embeds or boots the same userfs, `koraos.img`, which the kernel
does not build: [kora](https://github.com/kora-os/kora) assembles it from the
kernel's probes, userland and KoraCLI, all built with the SDK
(`writing-userland-programs.md`). `build.sh` takes it from `--userfs-dir DIR`,
else `KORAOS_USERFS_DIR`, else kora's `build/userfs` when this checkout is
kora's `kernel` submodule, and refuses to build without one.

`--clean` rebuilds selected configurations, preserving unselected
configurations and the userfs. Invalid arguments are rejected before cleanup.
`clean` removes selected generated configurations without rebuilding.

```bash
# In kora: the userfs, then a kernel around it (kernel/build.sh finds it)
./build.sh --userfs-only
kernel/build.sh --target qemu_virt
# Or name it
kernel/build.sh --target qemu_virt --userfs-dir build/userfs
```

A supplied `--userfs-dir` is a prepared artifact: the caller controls its contents
and freshness. Its `koraos.img` must exist and be nonempty; it is never written.

The first selected kernel's compilation database is copied to
`build/compile_commands.json`, matching `.clangd`. A custom build root needs a
matching clangd setting. Select the development target first for multi-target
builds.

## Running QEMU

```bash
./build.sh --target qemu_raspi3b --ramdisk 16M && ./run-qemu.sh --target qemu_raspi3b
KORA_QEMU_SD=build/sd-card.img ./run-qemu.sh --target qemu_raspi4b   # no ramdisk: boot from a card
./run-qemu.sh --target qemu_virt
KORA_QEMU_FB=1 ./run-qemu.sh --target qemu_virt
./run-qemu.sh --target qemu_virt --release --build-dir my-build -s -S
./run-qemu.sh --target qemu_virt --smp 4
```

`--smp N` (or `KORA_QEMU_SMP`) gives virt 1 to 4 cores (default 1); QEMU
raspi3b and raspi4b always have four.

`qemu_raspi4b` is the Pi 4 kernel built for QEMU's `raspi4b` machine (QEMU 9.0
or newer): the GIC-400, the PL011 console, the framebuffer and the SD card on
EMMC2, with USB left out (QEMU has no Pi 4 PCIe/xHCI). It covers the Pi 4 code
paths that `hw_raspi4b` otherwise only meets on real hardware.
`KORA_QEMU_SD=IMAGE` puts an SD card in either raspi machine's slot, through a
QEMU snapshot unless `KORA_QEMU_SD_WRITABLE=1`; on raspi3b,
`KORA_QEMU_USB=IMAGE` plugs in a USB drive the same way (`KORA_QEMU_USB_WRITABLE=1`). See [smp.md](smp.md). `--gic 3` selects a GICv3 for
virt (default 2).

On an Apple Silicon Mac, `--accel hvf` runs virt on the host's own cores
through Hypervisor.framework (`-cpu host`; hvf needs a GICv3, so it implies
`--gic 3`). The cores really run in parallel, with the CPU's weak memory
ordering, which TCG emulation does not reproduce: use it for anything touching
SMP and locking.

```bash
./run-qemu.sh --target qemu_virt --accel hvf --smp 4
# kora's smoke test, from kora, on the kernel in kernel/build
tests/run-qemu-smoke.py --build-dir kernel/build --target qemu_virt --gic 3 --accel hvf --smp 4
```

The launcher uses the matching configuration's `kernel.img` and forwards extra
QEMU arguments. Ctrl-A X quits. `KORA_QEMU_DISPLAY` overrides the native display
choice (cocoa on macOS, gtk on Linux). The build and launcher share target names,
build roots and configuration flags.

## Raspberry Pi deployment

```bash
./build.sh --target hw_raspi3b --target hw_raspi4b --release --install-to /Volumes/BOOT
```

All selected builds must succeed before installation starts. Only selected
hardware targets are installed, with firmware, DTBs, config and licence, plus
the user programs and files (`bin/`, `docs/`, `s/`, `README.TXT`; the
user's own `s/config.py` and `s/startup.py` are not KoraOS's, so they stay): a kernel built
without `--ramdisk` boots from the card's volume that has `/bin/init`.
`create-sd-image.sh` puts them in its image too. Existing
boot filenames remain `kernel8-rpi3.img` and `kernel8-rpi4.img`. Building alone
does not copy anything to an external volume. Low-level hardware configurations
retain `install_hw`, using their cached `BOOTMNT` destination.

```bash
# Package already-built hardware targets without mounting or root privileges
./create-sd-image.sh --target all --release --output build/koraos-boot.img
```

### Verifying the Image

List the files on the boot volume to ensure `kernel8-hw.img` is present, eject the volume safely, and boot the Raspberry Pi. The kernel prints `K` on the serial console, followed by its boot log.

On hardware the serial console and the user console are separate. The UART carries the kernel's diagnostic log (`printf`, `console_log`); the shell (KoraCLI, `docs/koracli.md`) runs on the HDMI screen and reads the USB keyboard: through the DWC2 controller on the Pi 3, and through the VL805 USB 3 (xHCI) controller behind PCIe on the Pi 4, on any of its four type-A ports (USB 2 or USB 3), directly or through a hub.

USB limitations: devices are enumerated once at boot, so plug the keyboard and any USB drives (or a hub with them) in before powering on; there is no hot-plug yet. On the Pi 4 only the four type-A ports are supported (the VL805 xHCI controller); the USB-C port is a different controller (DWC2) that the Pi 4 build does not include, and it normally powers the board anyway. On the Pi 3 a keyboard behind an extra hub does not work yet: low/full-speed devices behind a High Speed hub need split transactions, which the DWC2 has to schedule in software (the Pi 4's xHCI does this in hardware). Keyboard auto-repeat is not enabled yet.

Typing on the serial line talks to the kernel debug console (`koraos> `, `src/console.c`), always: the shell is on the screen only. The debug console is fed from the UART interrupt and from the boot thread's idle loop, not a task of its own, so its commands must not block. `type TEXT` types the text as keys, as a US keyboard would (`\n` is Enter; `\t`, `\e` for Escape, `\s` for a leading space, `\\` and `\xHH` too), into whoever takes the keys: the shell, or the program whose screen is in front; `key NAME...` presses keys by QEMU's sendkey names (`ret`, `esc`, `up`, `ctrl-c`, `shift-pgup`, `meta_l-m`). `mouse` is a mouse: `mouse DX DY` moves it, `mouse to X Y` puts it at a position as a tablet does (0 to 32767 across the display), `mouse down|up|click left|right|middle|side|extra` works its buttons and `mouse wheel N` turns its wheel. `conlog on` copies what the consoles show to the serial line, the kernel's and those of user programs (`newcon`), and stops the debug console's own echo and prompt so they do not mix in; `conlog off` brings them back. Besides `help` and `version`, `irqs` shows the interrupt controller in use (the legacy BCM controller on the Pi 3, the GIC-400 on the Pi 4), the system tick count next to the uptime (about 100 ticks per second when interrupts work), and how often each connected IRQ has fired. `keylog on` traces every key event as it is taken from the input queue, in the manner of X11's `xev`: the keyboard that sent it, who took it (the screen terminal and the program reading it, or a screen manager and the process in front) and the key, its modifiers and its character, or a mouse's movement or position, buttons and wheel; `keylog off` stops it. The trace is printed when the event is taken, so keys typed while nothing reads show up later.

Under QEMU the serial line is the debug console too, with conlog on: you see the shell's output there, and you type to it with `type` (the smoke test does). Without a display (virt with `KORA_QEMU_RAMFB=0`) there is no shell at all, only the debug console. QEMU's raspi3b models the Pi 3's DWC2 USB controller, so the raspi3b kernel enumerates there too (QEMU's `usb-kbd` and `usb-storage` devices work); raspi4b has no PCIe, so no Pi 4 USB. The keyboard layout defaults to US; pick another of Circle's keymaps at configure time with `-DKORAOS_KEYMAP=IT` (or UK, DE, FR, ES, DV).

Keyboards do not hand bytes to the terminal. The USB keyboard (`src/circle/circle_env.cpp`) and the VirtIO keyboard (`src/drivers/virtio_input.c`) post key events to the kernel's input event queue (`include/input/input.h`): key down and up, the key's position as a USB HID usage, the modifier state and the Unicode character the key types under the layout. For now the tasks reading the terminal turn those events back into bytes and xterm escape sequences (`src/input/input_tty.c`), the same ones on every target: arrows, Home, End, Insert, Delete and PageUp/PageDown send their sequences, Ctrl folds letters and punctuation to control codes, and Alt changes nothing. That adapter is temporary: `project_doc/console-plan.md` moves the terminal to user space, where a console reads the events itself. Serial input and the terminal's status replies are bytes already and skip the queue.

The screen terminal understands the xterm escape sequences that the `xterm-256color` terminfo entry uses: cursor movement and addressing, erase/insert/delete, scroll regions, SGR attributes with 16, 256 and 24-bit colour, the alternate screen, save/restore cursor, tab stops, DEC line drawing (and UTF-8 box characters), and the status/size reports. `termdemo` shows most of it. **Shift+PgUp / Shift+PgDn** scroll back through the history (`TERM_SCROLLBACK_LINES`, default 1000); new output returns to the live screen. The terminal is the console library's (`user/libconsole`, built into the kernel and linkable by user programs; `condemo` runs two of its consoles in windows). **Screens**: init starts the screen manager with the shell (`screens shell`), and the shell opens a full-size screen of its own, Amiga style, with a console on it; once the boot log has scrolled by, that is what the display shows. Programs open screens of their own beside it: `gfxdemo &` and `condemo &`, say. **Meta+M** (Command or the Windows key, with M) brings the next screen to front, the keys go to the program in front, and Escape closes condemo's, gfxdemo's and jobdemo's screens. The manager draws the **mouse pointer** over the front screen: typing hides it, moving the mouse (or clicking) shows it again, and the program in front gets the mouse's events at the pointer's position. The wheel scrolls a console's history. **Fonts**: `font` lists the fonts in `sys:fonts` (Spleen's 5x8, 6x12, 8x16, 12x24 and 16x32, converted from `third_party/spleen` at build time by `scripts/bdf2psf.py`), `font spleen-8x16` draws the console it runs in with one (or `font PATH` with any PSF2 file), and `font builtin` goes back to the built-in 8x8 font. The console resizes to the new cells and keeps its text; lines it no longer has room for go to its scrollback. Its cells hold Unicode code points, so accented letters, box drawing and the other characters the font has show as the font draws them (the built-in 8x8 font has ASCII only: the rest are '?'). **The shell's console** edits the line: Left/Right, Home/End, Backspace/Delete, Ctrl+U/K and Up/Down for the history; Enter hands a line over. **Ctrl+C** ends the program the shell runs in front; **Ctrl+D** on an empty line (or `exit`) ends the shell, and init starts it again. `newcon cat` runs `cat` in a console on a screen of its own (with no path, `cat` copies stdin until Ctrl+D: a console, or a file as in `cat < notes.txt`); Ctrl+C there kills the program. Programs that drive the display and the keyboard themselves borrow them from the manager (`screens_borrow` in `user/libscreen/screen.h`), as `inputprobe` does. The cursor is a block by default; set `TERM_DEFAULT_CURSOR` in `user/libconsole/term.h` to `TERM_CURSOR_UNDERLINE` or `TERM_CURSOR_BAR` (programs can also change it with `ESC [ n SP q`).

### The display's size

On a Pi the kernel asks the firmware which size to make the framebuffer, before it has one (`src/video/display.c`), so the display is the monitor's own resolution, its pixels drawn one for one. The firmware's answer follows `config.txt`, which you edit by hand on the card's boot partition (KoraOS has no command for it):

- **`framebuffer_width` and `framebuffer_height`** set the framebuffer's size; the firmware scales it to the monitor, with black bands where the shapes differ. `framebuffer_width=1024` and `framebuffer_height=768` give the old 1024x768 on a 1920x1080 monitor.
- **`hdmi_group` and `hdmi_mode`** choose the mode the firmware drives the monitor in (group 1 for television modes, 2 for monitor modes; see the Raspberry Pi documentation for the numbers). Without them it takes the monitor's preferred mode, and the framebuffer that mode's size.

Put them under `[pi3]` or `[pi4]` for one board only, or under `[all]`. An answer outside 320x200 to 4096x2160, or none (no monitor at boot), gives 1024x768, and so does a size the firmware then cannot allocate. The boot log on the serial line says which: `video: display 1920x1080 (the firmware's)`. QEMU's raspi boards and virt always use 1024x768.

The firmware also reads the monitor's EDID, what it says about itself, which the kernel keeps (`display_edid`, syscall 72). `display` shows the display's size, the monitor (its maker, name and size, HDMI and audio) and the modes it lists, the preferred one marked; `display edid` prints the EDID in hex, for a bug report. QEMU gives none.

The display has two buffers, and **frames** pace them: the program holding the display draws into the one not shown and flips (`display_flip`), and any program can have a signal at every frame (`display_frames`), so a game draws once a frame (`docs/syscalls.md`, "The display"). On a Pi a frame is the monitor's vertical blank, the interrupt of the pixel valve that feeds the display (`src/video/vblank.c`). Without one, and under QEMU, a 60 Hz timer paces frames. The debug console's `frames` says which: `frames: 1234 by the vertical blank, 60 Hz`, with the blanks seen and the longest flip. `frameprobe bars` draws white bars moving over black for ten seconds, a picture a flip: a flash of red or a broken bar would be a flip that tears. On a Pi it also counts the pictures painted while the display still read their buffer: none should be. `frameprobe late` measures it on a Pi: it asks for flips from 4 ms to a quarter of one before the blank and reads from the display's registers how often the old buffer was still shown in the frame the flip named.

**The CPU's speed** is adaptive: the kernel sets the cores' clock to its maximum while there is work and to its minimum (600 MHz) after a second with little, and a program can ask for full speed while it runs (`turbo`, `docs/syscalls.md`, "The CPU's speed"). For full speed always, remove the `#` from **`#force_turbo=1`** in `config.txt`: the kernel then leaves the clock alone. That is not overclocking, but the Pi runs warmer. The boot log says which: `[clock] CPU 600 to 1500 MHz, adaptive`, or `fixed at 1500 MHz (force_turbo=1)`. The debug console's `clock` shows the rates set and measured, the load and the programs holding turbo, and `clockprobe` times a fixed piece of work with and without it. QEMU runs programs as fast as the computer it is on, whatever the clock.

The display's size never changes while KoraOS runs. A screen can still have a size of its own (`display 1280x720` for the console it runs in, `screen_open_size` and `screen_resize` for a program): the screen manager scales it to the display, its aspect kept and centred between black bands, by a whole factor when it fits twice or more. `display full` makes the console's screen as large as the display again.

### Sound

Sound plays on the audio jack and, when the display takes sound, on HDMI (`src/circle/sound.cpp`; `docs/syscalls.md`). The firmware decides at boot whether the display gets HDMI with sound or DVI without, from its EDID (`display` shows whether it claims audio). **`hdmi_drive=2`** in `config.txt` forces HDMI with sound, for a display the firmware drives as DVI; `hdmi_drive=1` forces DVI, which leaves HDMI silent. On a Pi 4 only HDMI0 carries sound, the micro HDMI port next to the power input. The boot log says what plays: `sound: audio jack and HDMI, 48000 Hz, 4 voices`, or `audio jack` alone, after Circle's `sndhdmi: Requires HDMI display with audio support` when the display takes none. A display plugged in after boot stays silent until the next boot. `tone info` lists the outputs too.

## Tests

Pure-logic kernel code has host-side unit tests that run on your machine under AddressSanitizer/UndefinedBehaviorSanitizer, with no QEMU or hardware:

```bash
tests/run-host-tests.sh
```

Kora's QEMU smoke test boots the kernel and drives the shell over serial, checking the output and framebuffer screenshots. From kora:

```bash
kernel/build.sh --target qemu_raspi3b --ramdisk 16M --build-dir build/kernel
tests/run-qemu-smoke.py --target qemu_raspi3b --ramdisk 16
```

See `tests/README.md` for the kernel's tests and how to add them; kora's
README for the system's.

## Further Documentation

- [Emulators](https://github.com/kora-os/kora/blob/main/docs/emulators.md) – using `gozx`, adding media, and porting other machines.
- [filesystem.md](filesystem.md) – FAT32 volumes, reads/writes, the ramdisk and disposable write testing.
- [how-userland-works.md](how-userland-works.md) – what happens when a program is loaded, where it lives in memory, the memory map (with a drawing), how processes coexist, and the (deliberate) lack of memory protection.
- [syscalls.md](syscalls.md) – the full system-call ABI.
- [writing-userland-programs.md](writing-userland-programs.md) – how to write, build, and run a userland program (no compiler or libc on the device yet).


## QEMU virt development profile

```bash
./build.sh --target qemu_virt
KORA_QEMU_FB=1 ./run-qemu.sh --target qemu_virt
KORA_QEMU_DISK=../build/userfs/koraos.img ./run-qemu.sh --target qemu_virt
```

The supported profile is one cortex-a72 CPU, GICv2 and TCG, with 256 MiB RAM
below 4 GiB. `KORA_QEMU_RAM=128M` changes RAM. The kernel discovers RAM/device
locations from QEMU's DTB; use raw `kernel.img` for boot and `kernel.elf` for
symbols. Pi GPIO, mailbox and Circle USB are excluded from virt.

ramfb provides a 1024x768 XRGB8888 screen and `fb_info`; `KORA_QEMU_RAMFB=0`
omits it for serial fallback. The VirtIO keyboard uses a US keymap with
Shift/Ctrl/Caps; its keys reach the terminal as input events, like the Pi's.
`KORA_QEMU_KEYBOARD=0` omits it. A VirtIO tablet is the mouse, so the host's pointer moves the guest's in a QEMU window (`KORA_QEMU_MOUSE=0` omits it); a VirtIO mouse (relative, as a USB mouse is) works too. On raspi3b, `KORA_QEMU_MOUSE=1` plugs in a USB mouse. With conlog on (the default under QEMU) the UART carries the consoles' output, and `type` and `key` type into them. Without
ramfb there is no shell, only the debug console. Pi USB layouts still use the Circle keymap setting.

An external disk uses modern VirtIO MMIO and defaults to read-only media.
`KORA_QEMU_DISK_READONLY=off` enables FAT32 file writes on a supplied disposable
image. Never enable writes on the shared
`koraos.img` artifact or a card containing Pi firmware. A
configured disk is the boot volume; a broken one does not silently fall back to
the ramdisk. Without a disk, a kernel built `--ramdisk` boots from it. See
`filesystem.md`.

For an end-to-end write test, install dosfstools (`fsck.fat`) alongside
mtools, and run kora's (from kora):

```bash
kernel/build.sh --target qemu_virt --ramdisk 16M --build-dir build/kernel
tests/run-qemu-write.py
```

This creates a fresh 64 MiB scratch root, runs EL0 writes and quoted file tools,
then verifies it with fsck and exact mtools readback after the VM closes. The
immutable shared image hash is checked before and after the run. `cp` creates
new destinations only; `mv` does not overwrite or move across volumes. All
mutating tools sync before reporting success. Other programs' changes reach
the disk when they close their files (or end) and with each directory change;
the shell's `sync` command flushes a file a program still holds open. Names use UTF-8, while interactive
console input currently accepts ASCII; quotes handle spaces in ASCII paths.

### SD card (Pi 3, Pi 4, QEMU raspi3b and raspi4b)

The Pi kernels read the SD card through the SoC's SDHCI controller (the
Arasan controller on the Pi 3, EMMC2 on the Pi 4): the
card's FAT32 partitions show up in `volumes` next to the ramdisk, if there is
one. On hardware that is the boot card, so its `KORAOS` partition becomes
browsable, and without a ramdisk it is the boot volume. The card is writable:
what is written reaches it when a file is closed and when a change returns
(see [filesystem.md](filesystem.md)). Build with `--storage-read-only` for a
kernel that never writes to a card or a USB drive.

In QEMU, `tests/create-sd-card-image.py` makes a disposable card (64 MiB is
presented as a standard-capacity card, 4096 MiB as SDHC) and kora's smoke
test attaches it with `--sd` through a QEMU snapshot, so the image never
changes (on raspi4b to EMMC2, where the Pi 4's slot is); add
`--storage-read-only` to the test for a kernel built that way. From kora:

```bash
kernel/tests/create-sd-card-image.py build/userfs/koraos.img --output build/sd-card.img --size-mib 4096
tests/run-qemu-smoke.py --target qemu_raspi3b --sd build/sd-card.img
```

To keep what was written and check it, let the wrapper attach a scratch card
writable and check it with `fsck.fat` and mtools after QEMU exits (add
`--target qemu_raspi4b` to both for the Pi 4):

```bash
kernel/build.sh --target qemu_raspi3b --build-dir build/kernel
tests/run-qemu-storage-write.py
```

### USB drives (Pi 3, Pi 4, QEMU raspi3b)

USB sticks and drives plugged in at boot work through Circle's mass storage
(bulk-only) driver, on any port the keyboard works on. Each drive's FAT32
partitions show up in `volumes` next to the ramdisk and the SD card, and
without a ramdisk or a card with `/bin/init` a drive can be the boot volume.
Drives
are writable unless the kernel is built with `--storage-read-only`, the same
flag as the SD card's. Drives must use 512-byte sectors and be at most
2 TB; GPT and exFAT are not supported (as for any volume). The FAT32 layer
transfers one sector at a time and each USB command takes a few USB frames,
so the driver reads ahead 16 KB per command. Writes stay one sector per
command: in QEMU (full speed) copying a 300 KB file takes about a minute.

In QEMU raspi3b kora's smoke test plugs a disposable drive into QEMU's USB,
next to a QEMU USB keyboard, and reads it from core 0 and from the last core.
From kora:

```bash
kernel/tests/create-sd-card-image.py build/userfs/koraos.img --output build/usb-stick.img --label USBSTICK
tests/run-qemu-smoke.py --target qemu_raspi3b --usb-stick build/usb-stick.img
tests/run-qemu-storage-write.py --media usb    # or both
```

CI runs the host tests, then kora's system workflow with the change in the
kernel submodule: it builds the userfs once and passes it to kernel jobs. It builds
all four targets, both hardware release targets, a complete SD payload, and
retains host sanitizer/CLI tests and raspi3b smoke. Independent virt profiles
cover embedded graphics, external disk/keyboard at 128 MiB, no display (no shell) at 64 MiB,
EL2 entry, writable scratch-root integrity, and repeated EL0 page/malloc allocation and nested-process lifetime. A raspi3b
storage job reads standard and high-capacity scratch cards and a USB drive
with a `--storage-read-only` kernel, and writes a card alone and a card and a
USB drive together with the default one. A raspi4b job (in a Debian container, for QEMU 10) runs
the smoke test with stress and the EMMC2 card reads and writes. Logs and
screenshots are retained on failure. QEMU does not validate real Pi USB, HDMI,
cache behavior or firmware. The current virt profile has no SMP, GICv3, PCI,
networking, audio or VirtIO GPU; scheduling remains cooperative.

## Migration and direct CMake

`--qemu`, `--virt`, `--hw` and `--variant` remain deprecated aliases. Hardware
aliases use `RPI_VERSION`, while canonical names select the board explicitly.
Aliases produce the new directory layout too. `BOOTMNT` does not implicitly
install; use `--install-to`. Direct legacy CMake variant options remain available,
but normal development should use the orchestrating script.

Kernel CMake configurations receive `KORAOS_TARGET` and `KORAOS_USERFS_DIR`;
they only consume the prepared image. User programs build with the SDK
(`cmake/koraos-sdk.cmake`), in their own repositories; the probes here are
registered in `tests/user/probes.cmake` and built by `cmake/probes`.
Cross-target static libraries use LLVM ar/ranlib. Use a fresh build directory
when changing archive tools in an existing CMake cache.
