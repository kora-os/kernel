#include "arch/cxx.h"
#include "arch/exception.h"
#include "arch/irq.h"
#include "arch/percpu.h"
#include "arch/smp.h"
#include "arch/systick.h"
#ifdef KORAOS_VIRT
#include "platform/virt.h"
#include "drivers/virtio_input.h"
#else
#include "circle_env.h"
#endif
#include "console.h"
#include "fs/blkdev.h"
#include "fs/fat32.h"
#include "fs/namespace.h"
#include "mm.h"
#include "mm/frame_alloc.h"
#include "mm/kmalloc.h"
#include "mm/mmu.h"
#include "proc/task.h"
#include "lib/panic.h"
#include "lib/printf.h"
#include "lib/stdlib.h"
#include "mini_uart.h"
#include "tty.h"
#include "utils.h"
#include "video/console_fb.h"
#include "video/display.h"

void putc(void *p, char c) {
  if (c == '\n') {
    uart_putc('\r');
  }

  uart_putc(c);  // kernel log is UART-only; the screen belongs to the tty
}

void kernel_main(uintptr_t dtb) {
  // Per-CPU data first: spinlocks and the scheduler find this core through it.
  // No spinlock may be taken before mmu_init() below (see src/arch/spinlock.c).
  percpu_init(0);

#ifdef KORAOS_VIRT
  if (!virt_platform_init(dtb)) {
    for (;;) { asm volatile("wfi"); }
  }
#endif
  uart_init();
  // First words on the UART: which kernel this is, down to the commit, so a
  // log always shows whether the board runs the build you think it does.
  uart_puts("KoraOS " KORAOS_VERSION " (");
  uart_puts(koraos_build_id);
  uart_puts(")\n");

  init_printf(NULL, putc);  // unlocked until printf_lock_init() below

  // Run C++ global constructors now that printf is available. (Constructors
  // must not allocate yet: the frame allocator is brought up further down.)
  cxx_init();

  // Install EL1 exception vectors before doing anything that could trap.
  exception_init();

  // Enable the MMU with a flat, fully-permissive identity map, then bring up
  // the physical page allocator for later user-stack allocation.
  mmu_init();

  // Caches are on: spinlocks work. kernel_main becomes task 0, holding the
  // big kernel lock, and printf starts taking its lock.
  task_init_boot();
  printf_lock_init();

  frame_alloc_init();
#ifndef KORAOS_VIRT
  // The firmware's device tree (x0 at entry) may lie in the pool: Circle
  // reads it at USB bring-up, after the heap has taken pages.
  if (dtb != 0 && dtb % 8 == 0 && dtb < frame_alloc_pool_end()) {
    const uint8_t *fdt = (const uint8_t *)dtb;
    uint32_t magic = (uint32_t)fdt[0] << 24 | (uint32_t)fdt[1] << 16 | (uint32_t)fdt[2] << 8 | fdt[3];
    uint32_t size = (uint32_t)fdt[4] << 24 | (uint32_t)fdt[5] << 16 | (uint32_t)fdt[6] << 8 | fdt[7];
    if (magic == 0xd00dfeed && size <= 1024 * 1024) {
      frame_alloc_reserve(dtb, size);
    }
  }
#endif

  // Exercise the kernel heap once before anything depends on it.
  int heap_rc = kmalloc_stress(2000, 1);
  if (heap_rc != 0) {
    printf("[heap] self-test FAILED (check %d)\n", heap_rc);
  } else {
    printf("[heap] self-test ok, %u of %u pages free\n",
           (unsigned)frame_alloc_free_count(), (unsigned)frame_alloc_total_count());
  }

  // Prove the freestanding C++ toolchain and runtime work end to end (static
  // ctors, virtual dispatch, operator new via the kernel heap). This is
  // scaffolding for the Circle USB stack; remove once real C++ drivers land.
  cxx_selftest();

  // Bring up KoraOS's interrupt controller, start the 100 Hz system tick, and
  // unmask IRQs. This is KoraOS's own interrupt layer; the vendored USB stack
  // is bridged onto it in a later step.
  irq_init();
  systick_init(100);
  irq_enable();

  // Bring up the other cores: each turns its MMU on, sets up its own
  // interrupt controller interface and tick, and idles. Device interrupts and
  // Circle stay on this core.
  smp_start_secondaries();

  // Bring up the vendored Circle USB stack on the KoraOS HAL bridge and
  // enumerate a keyboard and storage drives. QEMU's raspi3b models the Pi 3's
  // USB controller; its raspi4b has no PCIe, so no xHCI to enumerate.
#ifndef KORAOS_VIRT
#if defined(QEMU_TESTING) && RPI_VERSION == 4
  circle_usb_init(0);
#else
  circle_usb_init(1);
#endif
#ifndef QEMU_TESTING
  circle_sound_init();
#endif
#endif

  // Bring up the block devices (the ramdisk if built with one, SD card, USB
  // drives, VirtIO) and mount their volumes, so the file syscalls have a
  // filesystem to serve. Without a ramdisk or a VirtIO disk, the boot volume
  // is the first one that has /bin/init.
  blkdev_init();
  int fs_rc = blkdev_root_search() ? fs_mount_registered_search("/bin/init")
                                   : fs_mount_registered(blkdev_root());
  if (fs_rc != 0) {
    printf(blkdev_root_search() ? "fat32: no volume has /bin/init: %d\n" : "fat32: mount failed: %d\n",
           fs_rc);
  } else {
    for (unsigned i = 0; i < fs_volume_count(); i++) {
      const fs_volume_info_t *v = fs_volume_get(i);
      if (v->boot) {
        printf("fat32: booting from %s: (%s)\n", v->device, v->label);
      }
    }
  }

  // Persist the screen console for the lifetime of the kernel and make it the
  // active screen, so printf output and the write/fb_info syscalls reach it.
  // The display's size: on a Pi the firmware's (config.txt's
  // framebuffer_width and framebuffer_height, or the monitor's mode), else
  // 1024x768, which is also tried if the firmware's cannot be had.
  static fb_console_t fb_console;
  uint32_t display_width, display_height;
  bool firmware_size = display_boot_size(&display_width, &display_height);
  printf("video: display %ux%u (%s)\n", display_width, display_height,
         firmware_size ? "the firmware's" : "the default");
  bool fb_ok = fb_console_init(&fb_console, display_width, display_height, 32);
  if (!fb_ok && firmware_size) {
    printf("video: no %ux%u framebuffer, trying %ux%u\n", display_width, display_height,
           DISPLAY_DEFAULT_WIDTH, DISPLAY_DEFAULT_HEIGHT);
    fb_ok = fb_console_init(&fb_console, DISPLAY_DEFAULT_WIDTH, DISPLAY_DEFAULT_HEIGHT, 32);
  }
  display_read_edid();
  size_t edid_bytes = display_edid(NULL, 0);
  if (edid_bytes != 0) {
    printf("video: the monitor's EDID, %u bytes\n", (unsigned)edid_bytes);
  } else {
    printf("video: no EDID from the monitor\n");
  }
  if (!fb_ok) {
    printf("video: framebuffer init failed (no HDMI output)\n");
  } else {
    printf("video: framebuffer %ux%ux%u pitch %u at 0x%lx\n", fb_console.fb.width,
           fb_console.fb.height, fb_console.fb.depth, fb_console.fb.pitch,
           (unsigned long)(uintptr_t)fb_console.fb.buffer);
    fb_console_make_active(&fb_console);
    fb_console_write(&fb_console, "KoraOS\n");
    fb_console_write(&fb_console, "Hello from framebuffer console.\n");
  }

#ifdef KORAOS_VIRT
  console_log("KoraOS is running on QEMU virt!\n");
#elif RPI_VERSION == 4
#if QEMU_TESTING
  console_log("KoraOS is running on a Raspberry Pi 4 in QEMU!\n");
#else
  console_log("KoraOS is running on a Raspberry Pi 4!\n");
#endif
#else
#if QEMU_TESTING
  console_log("KoraOS is running on a Raspberry Pi 3 in QEMU!\n");
#else
  console_log("KoraOS is running on a Raspberry Pi 3!\n");
#endif
#endif

  printf("Current EL: %d\n", get_el());

  // The kernel debug console lives on the UART alongside the shell on the
  // screen: fed from the UART interrupt (and the terminal's idle loop), not a
  // task of its own. Hooked only now so it does not interleave with boot output.
  console_init();
  tty_serial_init();
#ifdef KORAOS_VIRTIO_INPUT
  printf("[virtio-input] keyboard %s\n", virtio_input_init() ? "ready" : "absent");
  unsigned mice, tablets;
  virtio_input_pointers(&mice, &tablets);
  if (mice > 0) {
    printf("[virtio-input] mouse ready\n");
  }
  if (tablets > 0) {
    printf("[virtio-input] tablet ready\n");
  }
#endif

  // Start /bin/init as the first (and only) user program the kernel launches.
  // init owns userland policy from here: it spawns the shell, which spawns
  // further programs -- all loaded from the filesystem.
  int pid = task_spawn("init", 0, 0, 0, NULL);  // the console for its standard handles
  if (pid < 0) {
    printf("kernel: failed to load /bin/init\n");
  } else {
    int code = task_wait(pid);  // reap init (its parent is the kernel)
    printf("init (pid %d) exited with code %d\n", pid, code);
  }
  task_reap_all();  // release anything left unreaped

  // Nothing left to run: the serial line (the debug console) is served by its
  // receive interrupt for as long as the machine is up, without the BKL. Wait
  // for interrupts with them open (as since irq_enable above), not spinning:
  // a poll loop would empty the UART before its interrupt is taken, keep the
  // core busy and leave the interrupt path untried. The poll after each wake
  // only picks up a byte the interrupt may have left behind.
  bkl_release_for_good();
  for (;;) {
    tty_poll_serial();
    asm volatile("wfi" ::: "memory");
  }
}
