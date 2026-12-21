# KoraOS

[![CI](https://github.com/kora-os/kernel/actions/workflows/ci.yml/badge.svg)](https://github.com/kora-os/kernel/actions/workflows/ci.yml)

KoraOS is a bare-metal AArch64 kernel for Raspberry Pi 3/4 and QEMU
(`raspi3b` and `virt`). It runs an EL0 shell and utilities from a FAT32 user
filesystem with volume paths, assigns and file management tools. Writable
VirtIO media supports create, copy, append, truncate, rename and removal; on the
Pis the SD card and USB drives are volumes too (writable, unless built
`--storage-read-only`), and an optional read-write ramdisk (`--ramdisk 16M`, up
to `1G` and more on a Pi 4) can hold the system instead of the card. Read the
[Manifesto](https://github.com/kora-os/kora/blob/main/MANIFESTO.md) for the
project's direction.

This repository is the kernel and the SDK user programs build with (the libc,
libk, libconsole, libscreen). The rest of KoraOS lives beside it, and the
whole system is built and tested from [kora](https://github.com/kora-os/kora),
where this repository is the `kernel` submodule:

| Repository | What |
| --- | --- |
| [kora](https://github.com/kora-os/kora) | The umbrella: builds everything, assembles the userfs, the QEMU smoke tests |
| kernel (here) | The kernel, the SDK, the probes the smoke test runs, host tests |
| [userland](https://github.com/kora-os/userland) | init, screens, the consoles, the commands, the demos, the fonts |
| [koracli](https://github.com/kora-os/koracli) | KoraCLI, the shell, and MicroPython |
| [emulator-zx](https://github.com/kora-os/emulator-zx), [emulator-c64](https://github.com/kora-os/emulator-c64) | `gozx` and `go64` |

## Quick start

Install LLVM/Clang, CMake 3.20+, Python 3, and mtools; install QEMU to emulate.
Work from a kora checkout: the kernel boots the userfs kora assembles.

```bash
git clone --recurse-submodules https://github.com/kora-os/kora.git
cd kora
./build.sh --userfs-only         # the userfs, in build/userfs
cd kernel

# One development target
./build.sh --target qemu_virt
./run-qemu.sh --target qemu_virt

# Show ramfb and use the virtual keyboard
KORA_QEMU_FB=1 ./run-qemu.sh --target qemu_virt

# Raspberry Pi 3 and Pi 4 under QEMU (raspi4b needs QEMU 9.0 or newer)
./build.sh --target qemu_raspi3b
./run-qemu.sh --target qemu_raspi3b
./build.sh --target qemu_raspi4b
./run-qemu.sh --target qemu_raspi4b

# All five targets (also the default when no target is specified)
./build.sh --target all
```

Targets are `qemu_raspi3b`, `qemu_raspi4b`, `qemu_virt`, `hw_raspi3b`, and
`hw_raspi4b`.
Repeat `--target` to select a subset. `--release` changes the kernel build
configuration; `--build-dir DIR` changes the build root.

Each kernel owns `build/<debug|release>/<target>/kernel.{elf,img,map}` and its
CMake cache. All targets consume the same prepared FAT32 image, `koraos.img`:
from `--userfs-dir DIR`, else `KORAOS_USERFS_DIR`, else kora's `build/userfs`
when this checkout is kora's submodule. The kernel builds none of its own.

The QEMU smoke test and the disposable filesystem write tests are kora's
(`tests/run-qemu-smoke.py`, `tests/run-qemu-write.py`,
`tests/run-qemu-storage-write.py` there). See [Filesystem](docs/filesystem.md)
for `cp`, `rm`, `mkdir`, `rmdir`, `mv`, `sync`, quoting and volume paths.
Write tests never use a Pi firmware card.

## Hardware installation

```bash
# Build both boards and copy a complete boot payload onto a mounted volume
./build.sh --target hw_raspi3b --target hw_raspi4b --release --install-to /Volumes/BOOT
```

Installation is explicit. It copies only selected hardware kernels, GPU boot
firmware, device trees, `config.txt`, and the firmware licence. The installed
names remain `kernel8-rpi3.img` and `kernel8-rpi4.img`; one card can serve both
boards. Eject the volume before inserting the card into the Pi.

To create a FAT32 boot image from already-built release kernels:

```bash
./create-sd-image.sh --target all --release --output build/koraos-boot.img
```

The firmware is loaded before KoraOS and is not linked into it; see
[firmware/README.md](firmware/README.md).

## Userfs and tooling

```bash
./build.sh --target qemu_virt --userfs-dir ../build/userfs
```

`--userfs-dir` names a prepared image directory; the image is never written.
Kernel Debug and Release share it.

`build/compile_commands.json` reflects the first selected kernel target for
clangd. For a multi-target build, put the development target first. With a custom
build root, configure clangd to use that root's compilation database.

Old `--qemu`, `--virt`, and `--hw` flags are deprecated aliases; their outputs
also use the new directory layout. `RPI_VERSION` is needed only by the old `--hw`
alias. Target selection and installation no longer need environment variables.

## Documentation

- [Developer guide](docs/developer-guide.md): toolchain, targets, QEMU and hardware.
- [Filesystem](docs/filesystem.md): the userfs image, FAT32 and block backends.
- [Userland model](docs/how-userland-works.md): ELF loading, allocation, the memory map and processes.
- [System calls](docs/syscalls.md): syscall ABI.
- [Writing programs](docs/writing-userland-programs.md): the SDK, for programs here and in other repositories.
- [KoraCLI](https://github.com/kora-os/koracli/blob/main/docs/koracli.md): user reference for the shell.
- [Tests](tests/README.md): host, build CLI and QEMU verification.

## License

KoraOS is GPL-3.0-or-later. See [LICENSE](LICENSE) and [CREDITS.md](CREDITS.md).
