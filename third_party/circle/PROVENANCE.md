# Vendored: Circle USB stack

This directory holds a **subset** of [Circle](https://github.com/rsta2/circle),
Rene Stange's C++ bare-metal environment for the Raspberry Pi, vendored into
KoraOS to provide the USB host stack (see the project [CREDITS](../../CREDITS.md)).

- **License:** GNU GPL v3 or later (see `LICENSE`), compatible with KoraOS's
  GPL-3.0-or-later. Original per-file copyright headers are preserved.
- **Upstream:** https://github.com/rsta2/circle
- **Tracked via our pinned fork:** https://github.com/kora-os/circle
- **Pinned commit:** `6177984e30fac5e65582d171d43f1563368a94ac`

## What was vendored

Only the files needed for a Raspberry Pi 3 (DWC2) USB HID keyboard, computed as
the `#include` closure of the DWC2 host controller + USB core + standard hub +
HID/keyboard drivers + their leaf utilities:

- `lib/usb/` — DWC2 host controller (`dwhci*`), USB core (`usbdevice`,
  `usbendpoint`, `usbrequest`, `usbfunction`, `usbhostcontroller`,
  `usbconfigparser`, `usbdevicefactory`, `usbstring`, `usbsubsystem`), and the
  device drivers `usbstandardhub`, `usbhiddevice`, `usbkeyboard`, `usbmouse`.
- `lib/` — leaf utilities and the device model: `string`, `ptrlist`,
  `ptrlistfiq`, `numberpool`, `classallocator`, `device`, `devicenameservice`,
  `machineinfo`, `bcmmailbox`, `bcmpropertytags`, `koptions`, `time`,
  `synchronize`, `synchronize64`, `spinlock`.
- `lib/input/` — cooked keyboard input: `keymap`, `keyboardbehaviour`,
  `keyboardbuffer`; the generic mouse device `mouse` and `mousebehaviour`
  (added for console step 5; KoraOS uses the mouse's raw mode only, and
  draws its own pointer).
- `include/circle/` — the header closure of the above.

Added for the Raspberry Pi 4 (VL805 xHCI behind PCIe), again as the `#include`
closure, which only needed two new headers (`bcm2711.h`, `pci_regs.h`):

- `lib/usb/` — the xHCI host controller (`xhci*`: device, MMIO space, rings,
  event/command/slot managers, endpoints, root hub and ports, USB device, shared
  memory allocator).
- `lib/` — `bcmpciehostbridge` (the BCM2711 PCIe root complex) and
  `devicetreeblob` (reads the firmware's device tree; `CMachineInfo` takes the
  PCIe DMA window from it).

Added for USB mass storage (milestone 10), again as the `#include` closure:

- `lib/usb/`: `usbmassdevice` (bulk-only transport, SCSI commands) and
  `usbfloppydevice` (UFI floppy drives, which the device factory pairs with it).
- `lib/fs/`: `partitionmanager` and `partition`: the mass storage driver
  publishes a drive's MBR partitions as Circle devices. KoraOS does not use
  them; its block layer probes the whole drive itself.
- `include/circle/`: `fs/fsdef.h` and `new.h` (the heap-typed `new` the
  driver uses for its DMA bounce buffer, provided by `src/circle/memory.cpp`).

Added for sound on the audio jack (KoraCLI step 5g), again as the
`#include` closure of the PWM sound device:

- `lib/sound/`: `pwmsoundbasedevice` (both PWM channels on GPIO 40 and 41,
  the audio jack on a Pi 3 and a Pi 4), `soundbasedevice` (the queue that
  `Write()` fills, and the conversion to the PWM's range) and
  `dmasoundbuffers` (a DMA channel fed from two buffers in turn).
- `lib/`: `gpioclock` (the PWM's clock) and `gpiopin` (the pins'
  function).
- `include/circle/`: `sound/pwmsoundbasedevice.h`, `sound/soundbasedevice.h`,
  `sound/dmasoundbuffers.h`, `sound/soundcontroller.h`, `dmachannel.h`,
  `dmacommon.h`, `dma4channel.h` and `gpiomanager.h` (headers only: the
  sound buffers program their DMA channel themselves, so `dmachannel.cpp`
  is not needed, and KoraOS stubs the GPIO manager's two interrupt calls
  in `src/circle/gpiomanager.cpp`, since it asks for no pin interrupts).

Added for sound on HDMI (KoraCLI step 5j), again as the `#include`
closure of the HDMI sound device:

- `lib/sound/`: `hdmisoundbasedevice` (the HDMI block's audio FIFO, fed
  in IEC958 frames; HDMI0 only on a Pi 4).
- `lib/`: `dmachannel` (the DMA channel it runs, until now headers only)
  and `dma4channel` (the Pi 4's large-address DMA engines, behind a DMA
  channel there; left out of the Pi 3's build).
- `include/circle/`: `sound/hdmisoundbasedevice.h`.

## What was NOT vendored

Circle's HAL that KoraOS replaces with its own is **not** used: Circle's boot,
MMU, exception handling, memory manager, interrupt controller, timer, logger,
and scheduler. KoraOS bridges its own interrupt controller, generic timer, frame
allocator, and console to Circle's `CInterruptSystem` / `CTimer` / memory /
`CLogger` interfaces via adapters in `src/circle/` (added in step 3b-ii). Also
excluded: gadget mode and the net/graphics/filesystem/scheduler
subsystems, and of sound all but the PWM and HDMI devices (no I2S,
VCHIQ or USB sound yet).

## Build configuration

The `circle_usb` CMake library compiles this tree together with the KoraOS
bridge adapters in `src/circle/` (`-DAARCH=64 -DRASPPI=<board> -DSTDLIB_SUPPORT=0`,
where the board is `RPI_VERSION`). Circle's USB core is built for one host
controller family, so the Pi 3 build leaves out the xHCI/PCIe/device-tree
sources and the Pi 4 build leaves out the DWC2 (`dwhci*`) sources.
Circle's USB device factory is built with only the keyboard, mouse and mass
storage drivers via `-DEXCLUDE_USB_*` for every other class (gamepads, audio,
net, serial, printer, bluetooth, midi, touchscreen), so their drivers need not
be vendored.

Circle is built multi-core (`-DARM_ALLOW_MULTI_CORE`): filesystem calls reach
USB storage from tasks on any core, which Circle supports for USB in that
mode (real spinlocks, enabled by `circle_usb_init()`, and per-core critical
sections). Every USB interrupt still goes to core 0.

Circle is built `-mgeneral-regs-only -DKORAOS_INTEGER_ONLY`, like the rest of
the kernel: FP/SIMD registers belong to EL0 tasks, and Circle code runs in
interrupt handlers that can interrupt any task.

## Local changes

- `lib/string.cpp`: the `%f` case of `CString::FormatV`, its `double` local
  and `CString::ftoa` are wrapped in `#ifndef KORAOS_INTEGER_ONLY`, the only
  floating point in the vendored tree (the USB code never formats floats).
  Re-apply when updating the pin.

- `lib/synchronize64.cpp`: in the multi-core `EnterCritical`, the assertion
  that the caller is not already on `FIQ_LEVEL` is wrapped in
  `#ifndef KORAOS_NO_FIQ`. KoraOS never uses FIQs and keeps them masked, so
  a set F bit does not mean FIQ level there; debug builds (QEMU) would
  otherwise stop at the first critical section. Re-apply when updating the pin.

- `lib/gpioclock.cpp`: `StartRate` works out the clock's divider in
  12-bit fixed point under `KORAOS_INTEGER_ONLY` (the same truncation as
  its `double` arithmetic, kept for other builds), since the kernel has no
  floating point. Re-apply when updating the pin.

- `lib/sound/soundbasedevice.cpp`: the two `SoundFormatFloat32`
  conversions are wrapped in `#ifndef KORAOS_INTEGER_ONLY`. KoraOS writes
  16-bit samples, so the float format is never asked for. Re-apply when
  updating the pin.

- `lib/sound/hdmisoundbasedevice.cpp`: upstream's
  `rational_best_approximation` is Linux's `lib/math/rational.c`, which is
  GPL-2.0-only and so cannot be combined with KoraOS (GPL-3.0-or-later).
  It is replaced by KoraOS's own: every denominator up to the limit tried,
  the closest fraction kept. Same declaration; on the clocks tried (the
  Pi 4's 108 MHz audio clock and nine pixel and HSM clocks, over 48000)
  it gives Linux's fractions. The rest of the file,
  including the portions from Linux's `clk-bcm2835.c` (GPL-2.0-or-later),
  is unchanged. Re-apply when updating the pin.

## Updating the pin

Re-vendor from a new `kora-os/circle` commit by re-running the closure and copy,
then update the pinned commit above. Do not edit vendored files in place except
where a change is unavoidable; record any such change here.
