# How Userland Works

This explains what actually happens when KoraOS runs a program: how a binary
goes from a file on the filesystem to executing code, where it lives in memory,
how several programs coexist, and, importantly, the fact that **there is no
memory protection**.

See also [writing-userland-programs.md](writing-userland-programs.md) (author's
view), [syscalls.md](syscalls.md), and [filesystem.md](filesystem.md).

## From a name to running code

When something calls `spawn("ls", …)` (the shell) or the kernel starts
`/bin/init`, the same pipeline runs, in [`src/proc/task.c`](../src/proc/task.c):

1. **Resolve the name.** A bare name becomes `/bin/<name>`; an absolute path is
   used as-is.
2. **Read the file.** The program is read off the FAT32 filesystem into a
   temporary page-aligned buffer (`frame_alloc_pages`).
3. **Load the ELF.** [`elf_load`](../src/user/elf.c) parses the buffer and lays
   the program out in memory (details below). The temporary buffer is freed
   immediately afterwards, `elf_load` has copied everything it needs out of it.
4. **Set up the process and its main thread.** A process slot takes the
   image and a copy of the parent's cwd; a one-page user stack and a 16 KB
   kernel stack are allocated, a task-table slot and pid are assigned, and
   `argv` is copied onto the top of the user stack. The task's initial EL0
   state (entry point,
   `SP_EL0` at the stack top, `x0`/`x1` = `argc`/`argv`) is written as a trap
   frame at the top of its kernel stack.
5. **Enter EL0.** The parent blocks until the child exits, and the scheduler
   switches to the child with `cpu_switch`
   ([`src/arch/entry.S`](../src/arch/entry.S)). A new task's first switch
   returns into `ret_to_user`, which restores that trap frame and `eret`s to
   the entry point.

The program runs until it returns from `main` (the entry stub then calls
`exit`) or calls `exit` directly, which ends its other threads too, marks it
exited once the last one is gone, wakes its parent and switches away for good.
`thread_create` makes further threads the same way, minus the loading: a
16 KB user stack, a kernel stack, a task slot and a trap frame that enters
libk's thread start with `fn` and `arg`.

## Where a binary is placed

All dynamic memory comes from a single **physical page allocator**
([`src/mm/frame_alloc.c`](../src/mm/frame_alloc.c)): a pool of 4 KB pages that
is all the RAM the board has past the kernel image, found at boot
([`src/mm/ram_detect.c`](../src/mm/ram_detect.c)). Because the MMU uses a **flat
identity map** (see below), a physical page returned by the allocator is usable
as-is at the same address by both the kernel and EL0, there is no separate
"map it into the process" step.

User programs are built as **position-independent executables** (`ET_DYN`), so
they can load anywhere. `elf_load`:

- finds the address span of the program's `PT_LOAD` segments,
- allocates that many contiguous pages from the pool, call the base `region`,
- computes `bias = region - link_base` and copies each segment to
  `p_vaddr + bias` (the BSS tail is already zeroed by the allocator),
- applies the `R_AARCH64_RELATIVE` relocations (each fixed-up pointer becomes
  `bias + addend`), and
- reports the absolute entry point `e_entry + bias`.

So each spawned program gets its **own distinct region** in the pool. A
program holds three kinds of memory, all from the same pool:

| Region | Size | Notes |
|--------|------|-------|
| image  | a few pages | code + data + BSS, placed by `elf_load` |
| stacks | 1 page (4 KB) for the main thread, 4 pages (16 KB) per other thread | `SP_EL0` starts at the top; `argv` lives on the main stack |
| page runs | any number | from `alloc_pages`, recorded per program; the libc's `malloc` pools live here |

When a program is reaped, all of them are returned to the pool, including page
runs the program never freed.

## The memory map

![The memory map of a 1 GB Pi 3: the kernel, the frame pool and what it holds, and the GPU's memory](images/memory-map.svg)

The map above is a 1 GB Pi 3, not to scale. From address 0 (the kernel's own
addresses change a little from build to build):

| Range | What | Size |
|-------|------|------|
| `0x0` | The firmware's page: the ARM stub, the secondary cores' spin table, the device tree's address. Read-only, so writes through `NULL` fault | 4 KB |
| `0x80000` to `0x200000` | Kernel code: the kernel, Circle and their constants, read-only and executable. The end is rounded up to 2 MB, the MMU's block size | 1.5 MB |
| `0x200000` to `0x849000` | Kernel data and BSS: the pool's bitmap, the page tables, the 2 MB coherent area for the mailbox and DMA, the 64 KB boot stack. Fixed when the kernel is linked | 6.3 MB |
| `0x849000` up to the GPU's share | The frame pool (`src/mm/frame_alloc.c`): every page anything allocates while running | about 950 MB |
| the GPU's share | The firmware's memory (`gpu_mem`), the framebuffer included, which the kernel maps non-cacheable | 64 MB by default |
| `0x3F000000` | Peripherals (MMIO) | 16 MB |

### What the pool holds

The pool is the only memory handed out at run time: pages of 4 KB, one bit
each (a static array, 32 KB a gigabyte), taken first-fit as contiguous runs.
Its size is the firmware's answer on a Pi (the ARM's share of the first
gigabyte, and the board revision for the RAM above) and the device tree's on
virt; the kernel prints the ranges at boot (`[memory]`). It holds:

- **the kernel heap** (`kmalloc`), which the kernel and Circle's USB stack
  allocate from, and the DMA buffers (`dma_alloc`);
- **a 16 KB kernel stack** for every thread;
- **each program's memory** (the table in the previous section): its image,
  its stacks, its page runs from `alloc_pages`, where the libc's `malloc`
  pools and MicroPython's heap live, and its screen's pixels. A screen is the
  display's size, so about 8 MB at 1920x1080. The framebuffer the monitor
  shows is not in the pool: the firmware allocates it in the GPU's share,
  twice the display's size for its two buffers;
- **the ramdisk**, when the kernel is built with `--ramdisk SIZE`: taken at
  boot and kept, so it leaves that much less to programs.

### How much one program can have

Everything above shares the pool, so a program can have what the others
leave: on a 1 GB Pi 3, with KoraCLI on a 1920x1080 display, over 900 MB. One
allocation also needs one contiguous run, because there is no paging to join
scattered pages: as programs come and go, the longest free run can be shorter
than the free total (the debug console's `heap` prints both). A `malloc`
above 256 KB gets a run of its own; smaller ones come from 64 KB pools. A
stack is at most 1 MB (`-Wl,-z,stack-size=N` for the main thread,
`thread_create_stack` for the others).

`alloc_pages` hands out zeroed pages, and zeroing hundreds of MB takes a
noticeable part of a second. Interrupts stay open meanwhile, but the kernel
does nothing else: other programs wait at their next system call.

### Low memory

Not every device reaches all the RAM of a Pi 4 with more than 1 GB: the
firmware and the older DMA engines take 30-bit addresses, and the USB
controller cannot safely use the fourth gigabyte. So the pool has a **low**
part, the first gigabyte, as an Amiga had chip memory:

- the kernel, its heap, Circle's drivers and `dma_alloc` take pages there
  only;
- programs (their images, stacks and page runs) and the ramdisk get the RAM
  above it first, and low memory when that is full.

A board with 1 GB or less has only the low part, which all share. A driver
that is given a program's buffer asks `frame_is_low` before a device
transfers into it, and goes through a buffer of its own otherwise, as the USB
drives do.

### On a Pi 4 and on virt

- **Pi 4:** the same layout. Its coherent area is 4 MB (Circle's xHCI driver
  needs it), so the pool starts about 2 MB higher. Its peripherals are at
  `0xFE000000`, mapped from `0xFC000000` with the PCIe bridge. The pool is the
  RAM below the GPU's share and the RAM from 1 GB up to `0xFC000000`. The MMU
  maps the low 4 GB, so an 8 GB board uses a little under 4 GB.
- **virt:** RAM starts at `0x40000000` and the kernel at `0x40080000`; the
  device tree gives the RAM's size and the devices. The framebuffer (ramfb,
  4 MB) is in the kernel's BSS. The pool is all the RAM after the kernel,
  without the device tree and the ranges it reserves, up to the 4 GB the MMU
  maps. Nothing on virt needs low memory; its first gigabyte counts as that,
  so a machine with more is used as a Pi 4 is.

## Several programs at once

A program is a **process** (`struct process` in
[`include/proc/task.h`](../include/proc/task.h)): its image, page runs, cwd,
open files, parent and exit code. It runs as one or more **threads**, each a
task. Each task has its own kernel stack, with its EL0 registers saved in a trap
frame at the top and its kernel context (callee-saved registers and stack
pointer) saved by `cpu_switch` when it is switched out
([`src/proc/task.c`](../src/proc/task.c)). The boot thread, which runs
`kernel_main`, is task 0. Scheduling is **preemptive, on every core**:

- Each task runs on one core for life, chosen when it is created: the online
  core with the fewest tasks, or the one asked for (`SPAWN_CORE(n)`, the
  shell's `cmd @n`). Each core runs only its own tasks, so programs on
  different cores run in parallel; a core with nothing to do runs its idle task
  in `WFI`. A task woken from another core (a message, a signal, a child's
  end) gets its core a reschedule IPI, so it runs within microseconds, not
  at that core's next tick.
- Each core's 100 Hz timer tick ends the running task's time slice; the switch
  to that core's next runnable task (round robin) happens on its way back to EL0. The kernel
  itself is not preemptible: a task in a syscall runs until it returns or
  blocks.
- A task **blocks** instead of spinning when it waits: for a child to exit
  (`spawn`, `wait`), for console input (`read` sleeps on a wait queue and is
  woken by the UART, VirtIO or USB keyboard interrupt), or in `msleep`. With
  nothing runnable the core waits for an interrupt (`wfi`).
- `spawn` is create plus wait: it creates the child and, unless asked for a
  background job (`SPAWN_NOWAIT`, the shell's `cmd &`), blocks the caller until
  the child has exited. The child gets the caller's standard handles (stdin,
  stdout, stderr: the console, a file or a console handler's port), or those
  `spawn_std` names, as the shell's `cmd < in > out` does.
- A program lives until its **last thread** ends. `exit()` from any thread,
  or `kill`, marks the other threads killed; each dies on its own core, on its
  next syscall or on its way back to EL0 (a blocked one is woken to give up
  its call), so no core interrupts another.
- A finished program becomes a **zombie** (its memory stays allocated so its
  exit code remains valid) until the parent reaps it with `wait`. If the
  parent exits first, its children become orphans that the kernel reaps
  itself. An ended thread stays until another thread joins it, or until its
  program is reaped.
- Up to `MAX_TASKS` (32) tasks (threads) and `MAX_PROCS` (16) programs can be
  live at once, including unreaped zombies.

Because of the identity map, **every task's image, stack, and heap are mapped
and addressable at the same time** (there is no address-space switch between
tasks). Distinct tasks simply occupy distinct regions of the one pool. `yield`
gives the rest of the time slice to another runnable task, if there is one.

**FP/SIMD registers are per task.** The kernel, the Circle USB code included,
is integer-only, so the registers only ever hold EL0 state, and they are
switched lazily ([`src/arch/fpsimd.c`](../src/arch/fpsimd.c)): the first
FP/SIMD instruction a task executes after a switch traps, the kernel saves the
previous owner's registers and loads this task's (zeroed on its first use), and
the instruction is retried. Tasks that never use FP never pay for it. The
debug console's `tasks` command lists the tasks with their state and kernel
stack high-water mark.

## Memory model, no protection, by design

The MMU ([`src/mm/mmu.c`](../src/mm/mmu.c)) installs a **flat identity map of the
low 4 GB** with 2 MB blocks: **virtual address == physical address**,
everywhere. The mappings distinguish code, ordinary RAM, coherent RAM and devices:

| Region | Covers | EL1 | EL0 | Executable |
|--------|--------|-----|-----|------------|
| code   | kernel/static text blocks, bounded by the target load address and `text_end` | read-only | read-only | yes |
| normal | the rest of RAM (the page pool, kernel data/stack/heap, the page tables, loaded programs) | read/write | **read/write** | at EL0 only |
| coherent | DMA pool/framebuffer (Normal non-cacheable) | read/write | read/write | yes |
| device | platform MMIO outside the selected RAM window | read/write | read/write | no |

On virt, RAM starts at `0x40000000`; the DTB supplies its size and device
locations. Code mappings cover the aligned kernel text range, while other RAM
holds loaded EL0 programs. Coherent DMA/framebuffer blocks are Normal
non-cacheable memory. The allocator's pool is the RAM after the image,
excluding DTB/reserved regions. These platform differences preserve the same flat, open memory model and process ABI.

The only hardware-enforced protections are:

- the **code region is read-only**, so nothing can scribble over kernel or
  static program text; and
- ordinary EL0-writable RAM pages are forced **PXN** (privileged-execute-never), which is why
  a program loaded into normal RAM runs at EL0 but the *kernel* cannot execute
  it, and why the kernel's own code lives in the separate read-only code block.

**Everything else is wide open, on purpose.** In particular:

> **There is no memory protection between programs, or between a program and the
> kernel.** Any EL0 program can read and write *all* of normal RAM: its own
> image, every other process's image/stack/heap, the kernel's data, stack, and
> heap, and even the MMU's own page tables. Device memory (peripherals) is
> reachable from EL0 too. There are no per-process address spaces, no guard
> pages, and no `NULL`-page trap.

This is not a limitation on the way to something stricter, **it is the model,
and it is meant to stay that way.** KoraOS is built in the spirit of the home
computers of the 1970s–90s: the Amiga, the Atari ST, the early Macintosh, the
DOS-era PC, machines with no MMU-enforced protection, where the whole system
was open to whoever was sitting in front of it. Nothing here is walled off from
you either. From a plain user program you can read and write kernel memory,
patch a running system call, poke a peripheral, or scribble over the page
tables, because that is exactly the kind of play the system is for.

The intended audience is the **user/developer** (to borrow Terry Davis'
phrase): someone who wants to *play* with the machine, understand it end to end,
and change it while it runs, not someone who needs a hardened OS to sandbox
untrusted apps. KoraOS is not trying to compete with Linux or a "professional"
OS; it deliberately sits in that older, opener space.

The flip side is the obvious one, and it is part of the fun: a single stray
pointer can take the whole system down. When that happens, you reboot and try
again, think of it as an Amiga guru meditation. Have fun, and keep a finger
near the reset button. :)
