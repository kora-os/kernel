# System Calls

KoraOS has a small, KoraOS-private syscall ABI. The calls are *shaped* like
their POSIX namesakes to ease a future libc shim, but the numbering is our own.

## Calling convention

`x8` holds the syscall number; arguments go in `x0` to `x3` (AAPCS order),
and for `thread_new` alone a fifth in `x4`; `svc #0` traps into the kernel;
the return value comes back in `x0`.

The numbers are defined in two places that **must stay in sync**:
[`include/sys/syscall.h`](../include/sys/syscall.h) (kernel) and
[`user/libk/abi.h`](../user/libk/abi.h) (userland). Userland C prototypes and
the `struct` layouts are in [`user/libk/koraos.h`](../user/libk/koraos.h); the
assembly stubs are in [`user/libk/syscall.S`](../user/libk/syscall.S). The
kernel dispatches them in [`src/sys/syscall.c`](../src/sys/syscall.c).

## Summary

| # | Name | Prototype | Returns |
|---|------|-----------|---------|
| 0 | `write` | `ssize_t write(int fd, const void *buf, size_t len)` | bytes written, or `-1` |
| 1 | `exit` | `void exit(int status)` | does not return (ends every thread) |
| 2 | `read` | `ssize_t read(int fd, void *buf, size_t len)` | bytes read, `0` at EOF, or `-1` |
| 3 | (retired) | was `sbrk` | `-1` |
| 4 | `spawn` | `int spawn_flags(const char *name, int argc, char *const argv[], int flags)` | child pid, or `-1` |
| 5 | `wait` | `int waitpid(int pid, int *code, int flags)` | child pid, `0` (`WNOHANG`, none yet), or `-1` |
| 6 | `getpid` | `int getpid(void)` | the program's pid (the same in every thread) |
| 7 | `yield` | `void yield(void)` | `0`, after letting other runnable tasks run |
| 8 | `fb_info` | `int fb_info(struct fb_info *out)` | `0`, or `-1` |
| 9 | `open` | `int open(const char *path, int flags)` | fd (≥ 3), or `-1` |
| 10 | `close` | `int close(int fd)` | `0`, or `-1` |
| 11 | `lseek` | `long lseek(int fd, long offset, int whence)` | new offset, or `-1` |
| 12 | `readdir` | `int readdir(int fd, struct dirent *out)` | `1` entry, `0` end, `-1` error |
| 13 | `stat` | `int stat(const char *path, struct stat *out)` | `0`, or `-1` |
| 14 | `alloc_pages` | `void *alloc_pages(size_t count)` | base of `count` zeroed pages, or `NULL` |
| 15 | `free_pages` | `int free_pages(void *base)` | `0`, or `-1` |
| 16 | `msleep` | `void msleep(unsigned long ms)` | `0`, after at least `ms` milliseconds |
| 17 | `forbid` | `int forbid(void)` | new forbid depth |
| 18 | `permit` | `int permit(void)` | new forbid depth, or `-1` if not forbidden |
| 19 | `task_info` | `int task_info(unsigned index, struct task_info *out)` | `1` entry, `0` past the last, `-1` bad pointer |
| 20 | `thread_new` | `int thread_new(void (*start)(void), thread_fn fn, void *arg, int core, unsigned long stack_size)` | thread id, or `-1` (use libk's `thread_create`) |
| 21 | `thread_exit` | `void thread_exit(long value)` | does not return |
| 22 | `thread_join` | `int thread_join(int tid, long *value)` | `0`, or `-1` |
| 23 | `kill` | `int kill(int pid)` | `0`, or `-1` if there is no such running program |
| 24 | `sysinfo` | `int sysinfo(struct sysinfo *out)` | `0`, or `-1` bad pointer |
| 32 | `chdir` | `int chdir(const char *path)` | `0`, or `-1` |
| 33 | `getcwd` | `int getcwd(char *buf, size_t size)` | `0`, or `-1` |
| 34 | `volume_info` | `int volume_info(unsigned int index, struct volume_info *out)` | `1` item, `0` end, `-1` error |
| 35 | `assign` | `int assign(const char *name, const char *target)` | `0`, or `-1` |
| 36 | `assign_info` | `int assign_info(unsigned int index, struct assign_info *out)` | `1` item, `0` end, `-1` error |
| 37 | `sync` | `int sync(void)` | `0`, or `-1` |
| 38 | `unlink` | `int unlink(const char *path)` | `0`, or `-1` |
| 39 | `mkdir` | `int mkdir(const char *path)` | `0`, or `-1` |
| 40 | `rmdir` | `int rmdir(const char *path)` | `0`, or `-1` |
| 41 | `rename` | `int rename(const char *old_path, const char *new_path)` | `0`, or `-1` |
| 48 | `port_create` | `int port_create(const char *name)` | port id (> 0), or `-1` |
| 49 | `port_delete` | `int port_delete(int port)` | `0`, or `-1` |
| 50 | `port_find` | `int port_find(const char *name)` | port id, or `-1` |
| 51 | `port_put` | `int port_put(int port, void *msg, int reply_port)` | `0`, or `-1` |
| 52 | `port_get` | `int port_get(int port, struct port_message *out)` | `1` message, `0` none, `-1` error |
| 53 | `port_wait` | `int port_wait(int port, struct port_message *out)` | `1` message, or `-1` |
| 54 | `port_reply` | `int port_reply(void *msg)` | `0`, or `-1` |
| 55 | `std_handles` | `int std_handles(struct std_handle out[3])` | `0`, or `-1` |
| 56 | `spawn_std` | `int spawn_std(const char *name, int argc, char *const argv[], int flags, const struct std_handle std[3])` | child pid, or `-1` |
| 57 | `sig_alloc` | `int sig_alloc(int bit)` | the bit, or `-1` |
| 58 | `sig_free` | `int sig_free(int bit)` | `0`, or `-1` |
| 59 | `sig_wait` | `unsigned sig_wait(unsigned mask)` | the signals received of `mask`, now cleared |
| 60 | `sig_set` | `unsigned sig_set(unsigned values, unsigned mask)` | the signals before the change |
| 61 | `sig_send` | `int sig_send(int tid, unsigned mask)` | `0`, or `-1` if there is no such thread |
| 62 | `port_signal` | `int port_signal(int port, int bit)` | `0`, or `-1` |
| 63 | `sig_on_end` | `int sig_on_end(int pid, int bit)` | `0`, or `-1` |
| 64 | `input_claim` | `int input_claim(int bit)` | `0`, or `-1` if another thread holds it |
| 65 | `input_read` | `int input_read(struct input_event *events, int max)` | events taken, or `-1` without the claim |
| 66 | `input_focus` | `int input_focus(int pid)` | `0`, or `-1` without the claim |
| 67 | `fb_claim` | `int fb_claim(int on)` | `0`, or `-1` if another program holds the screen |
| 68 | `gettid` | `int gettid(void)` | the calling thread's id, the pid in a program's main thread |
| 69 | `conlog` | `long conlog(const char *text, size_t length)` | bytes copied to the serial line, `0` with the debug console's conlog off |
| 70 | `fault_handler` | `int fault_handler(fault_fn fn)` | `0` |
| 71 | `machine_info` | `int machine_info(struct machine_info *out)` | `0`, or `-1` bad pointer |
| 72 | `display_edid` | `long display_edid(void *buf, size_t size)` | the EDID's length (`0`: none), or `-1` bad pointer |
| 73 | `sound_info` | `int sound_info(struct sound_info *out)` | `0`, or `-1` no sound device or bad pointer |
| 74 | `sound_write` | `long sound_write(const short *frames, size_t count)` | frames queued (all unless a break), or `-1` no sound device or bad pointer |
| 75 | `sound_play` | `int sound_play(const struct sound_note *note)` | `0` queued, `1` a break stopped the wait, or `-1` bad note, no sound device or bad pointer |
| 76 | `sound_voice` | `int sound_voice(unsigned int voice)` | the notes on the voice, or `-1` no such voice or no sound device |
| 77 | `display_frames` | `int display_frames(int bit)` | `0`, or `-1` bit not allocated or too many watchers |
| 78 | `display_state` | `int display_state(struct display_state *out)` | `0`, or `-1` bad pointer |
| 79 | `display_flip` | `long display_flip(void)` | the frame the flip shows from, or `-1` not the display's holder, one buffer, or a flip waits |
| 80 | `turbo` | `int turbo(int on)` | `0` |

## Notes per call

- **`write`**: fd 1 and 2 go to the kernel console, whatever the program's
  standard handles are (the libc writes to those itself; see below). A writable file
  descriptor at fd 3 or above writes at its cursor; append selects current EOF
  for every call. Returns accepted bytes, possibly a short write on exhaustion,
  or `-1`. `sync` reports durable completion.
- **`read`**: `fd` 0 reads raw bytes from the kernel console: it blocks until at least one
  arrives, then returns those already queued, up to `len`. Nothing is echoed,
  buffered into lines or translated (Enter arrives as `\r`, cursor keys as VT
  escape sequences). Line editing is a console handler's
  (`user/libscreen/console.c`). `fd ≥ 3` reads from an open file.
- **`alloc_pages`** / **`free_pages`**: Amiga-style memory: a run of `count`
  contiguous, zeroed 4 KB pages (`KORAOS_PAGE_SIZE`) anywhere in RAM, returned
  by its base address. The kernel records each run against the calling
  program (any of its threads may free it), so `free_pages` needs no size,
  rejects addresses the program does not own, and everything still allocated
  is reclaimed when the program is reaped. libk's
  `malloc` builds on these (see
  [writing-userland-programs.md](writing-userland-programs.md)). There is no
  `sbrk`: with one flat address space, memory after a heap is usually someone
  else's, so a contiguous break cannot grow reliably.
- **`exit`**: ends the whole program, whichever thread calls it (returning
  from `main` calls it). Its other threads are marked killed and die on their
  own cores (see `kill`); the program is finished, and can be reaped, once the
  last of them is gone.
- **`spawn`**: creates a process for the program, with one (main) thread. Without `SPAWN_NOWAIT` (flags
  0) it blocks the caller until the child has exited, then returns the child's
  pid; with `SPAWN_NOWAIT` it returns the pid at once and the child runs
  alongside (a background job). Either way, reap the child with `waitpid`.
  `SPAWN_CORE(n)` runs the child on core `n` for life (it fails if that core
  does not exist or is offline); without it the kernel puts the child on the
  online core with the fewest tasks. `SPAWN_SIGNAL(bit)` sets signal `bit` of
  the calling thread when the child ends (see Signals below); it fails if the
  thread has not allocated the bit. libk's `spawn(name, argc, argv)` is the
  flags-0 form. `name` is resolved to a filesystem path: a bare
  name is looked up through `c:` (initially `sys:bin`), with no fallback to
  `/bin` if the assign or command is missing; other names use the caller's
  volume-aware path resolver (see
  [filesystem.md](filesystem.md)). `argv` entries are copied onto the child's
  stack and delivered as `main(argc, argv)`.
- **`wait`**: reaps an exited child, `pid` or any child for `-1`, storing its
  exit code in `*code` (which may be `NULL`) and returning its pid. It blocks
  until one exits, unless `WNOHANG` is set, in which case it returns `0` if
  none has. `-1` means the caller has no such child. Children belong to the
  program, so any of its threads may reap them. libk's `wait(pid)`
  returns the exit code directly. A child whose parent exits first becomes an
  orphan and is reaped by the kernel.
- **`task_info`**: the `index`-th live task, one per thread (0, 1, ...): the
  program's pid, its parent pid (0 for the kernel or an orphan), core, state
  (`TASK_RUNNING`, `TASK_READY`, `TASK_SLEEPING`, `TASK_ZOMBIE` for an exited
  thread), name, and the thread id (`tid`, equal to `pid` for the main
  thread), and its user stack (`stack_base`, `stack_size`; 0 for a kernel
  task). Each call is consistent; tasks may come and go between calls.
  `/bin/ps` prints the list.
- **`thread_new`**: starts a thread of the calling program at `start` (in
  EL0) with `x0 = fn` and `x1 = arg`, on a fresh stack of `stack_size` bytes
  (in `x4`; rounded up to 4 KB pages, at most 1 MB; `0` gives 16 KB), on
  `core` for life (`-1`: the online core with the fewest tasks). It shares
  everything else with the program: memory, heap, open files, cwd. libk's
  `thread_create(fn, arg, core)` and `thread_create_stack(fn, arg, core,
  size)` pass their own `start`, which calls `fn(arg)` and hands the result
  to `thread_exit`. Fails for a missing or offline core, a stack over 1 MB,
  when the task table (32 tasks system-wide) or memory runs out, or while the
  program is exiting.
- **The main thread's stack** is not a syscall: a program declares it at
  link time (lld's `-z stack-size=N`, the ELF's `PT_GNU_STACK`), and spawn
  gives it that many bytes rounded up to pages, one page when it declares
  nothing, and fails above 1 MB.
- **`thread_exit`**: ends the calling thread with `value` for `thread_join`.
  The last thread to end finishes the program, with exit code 0 unless `exit`
  or `kill` set one.
- **`thread_join`**: waits until thread `tid` of the calling program has
  ended, stores its value in `*value` (which may be `NULL`) and frees it. Each
  thread can be joined once; `-1` for an unknown thread, one of another
  program, the caller itself, or one already joined. Unjoined threads are
  freed with their program.
- **`kill`**: ends program `pid` as if it had called `exit(EXIT_KILLED)`
  (`-9`). Nothing interrupts another core: each thread notices on its own
  core, on its next syscall or on its way back to EL0 after its tick, and a
  thread blocked in `read`, `msleep`, `wait` or `thread_join` is woken to give
  up its call. A forbidden thread keeps the BKL, so `kill` waits until it
  permits. There are no signals: the program cannot catch it. Its parent
  still reaps it. The shell's `kill <pid>` uses it.
- **`sysinfo`**: the machine at a glance: cores online (use cores `0` to
  `cpus - 1` with `SPAWN_CORE` and `thread_create`) and the most the kernel
  manages, the tick rate and ticks since boot, the page size and the page
  pool's total and free pages, and live tasks and programs (zombies included)
  with their limits.
- **`msleep`**: blocks for at least `ms` milliseconds: its deadline is a time
  on the generic timer, checked on every tick of the task's core, so it wakes
  up to one 10 ms tick after that (never early, even if a tick interrupt was
  late); other tasks run meanwhile. `msleep(0)` yields.
- **`forbid`** / **`permit`**: after AmigaOS's `Forbid()`/`Permit()`. `forbid`
  keeps the big kernel lock across returns to EL0 until the matching `permit`,
  so no other core can be in the kernel meanwhile, and stops this task being
  preempted (interrupts still run). They nest; blocking breaks the forbid only
  while the task sleeps; exiting ends it. See [locking.md](locking.md).
- **`open`**: accepts one access mode (`O_RDONLY`, `O_WRONLY`, `O_RDWR`) and
  create/exclusive/truncate/append flags below. Exclusive requires create;
  truncate and append require writable access. Create alone preserves an
  existing file and may create a read-only handle on writable media. Directories
  accept only plain `O_RDONLY`. The kernel reserves a descriptor before
  creating or truncating, so a full table cannot mutate the file. fds 0/1/2
  are the console; real files start at 3.
- **`lseek`**: `whence` is `SEEK_SET` / `SEEK_CUR` / `SEEK_END`; the new offset
  must land within `[0, size]`. Not valid on directory fds.
- **`readdir`**: returns one entry per call from a directory fd. Skips deleted
  entries, the volume label, and `.` / `..`. `name` is UTF-8.
- **`stat`**: reports size and whether the path is a directory.
- **`chdir`**: changes only the calling program's current directory. Supports
  device/volume prefixes, current-volume absolute paths, relative paths, `.` and
  `..`. The target must be a directory; failure preserves cwd. Children inherit
  cwd at spawn and can change it independently.
- **`getcwd`**: writes a NUL-terminated canonical path such as `boot:docs`, using
  a unique volume label or the device slot when that label is ambiguous or
  collides with another namespace name. The supplied byte capacity must include
  the terminator; invalid or undersized buffers return `-1`. Returns `0` on
  success, rather than a pointer.

- **`volume_info`**: enumerate mounted FAT32 volumes by zero-based index. Reports
  the device slot, volume label, boot-volume flag and read-only flag. Returns
  `1` for an item and `0` at the end; invalid output pointers return `-1`.
- **`assign`**: create or replace a global, single-target assign to an existing
  directory. Relative targets use the caller's cwd. A NULL target removes an
  assign; removing an unknown assign fails. `sys:` is immutable; `c:` can be
  replaced or removed. Targets are resolved snapshots, and failed replacements
  preserve the previous target. Device-slot names remain reserved.
- **`assign_info`**: enumerate assigns by zero-based index. Reports the name,
  canonical qualified target and immutable flag. Returns `1` for an item,
  `0` at the end or `-1` for invalid output pointers.

- **`sync`**: flushes every writable mounted volume, including cached data,
  allocation tables, directory metadata and FSInfo. Read-only volumes are
  skipped. It attempts later volumes even if an earlier one failed and returns
  `-1` if any flush failed. Most programs never need it: closing a descriptor
  opened for writing syncs its volume (`close` returns `-1` if that failed,
  the descriptor is closed either way), and so do `unlink`, `mkdir`, `rmdir`
  and `rename`, and a process's end for files it left open. `sync` is for a
  file still open.
- **`unlink`**: removes a file and its clusters. Directories, read-only files
  and live handles are rejected.
- **`mkdir`**: creates one directory with `.` and `..` entries. Its parent must
  exist; it does not create a chain of missing parents.
- **`rmdir`**: removes an empty directory. Root, cwd/assign pins, live directory
  handles and nonempty directories are rejected.
- **`rename`**: renames within one volume. Existing destination entries are
  preserved, apart from a case-only update of the same source. Open handles,
  cwd/assign pins, cross-volume moves and moving a directory under itself fail.

File I/O validates descriptor permissions even for zero bytes. Valid file
zero-byte calls may use a NULL buffer; console output retains its pointer
checks. File lengths above `UINT32_MAX`, invalid buffers and invalid flags
return `-1`. The kernel API retains detailed errors; user syscalls map them to
`-1`.

File paths for `open`, `stat`, `chdir` and explicit `spawn` paths use the same
namespace rules; `/` selects the current volume's root. Syscall numbers 14 to
31 belong to the scheduler/memory track; filesystem additions use 32 to 47;
message ports, standard handles, signals and the console work use 48 and up.

### Message ports (48 to 54)

Ports follow AmigaOS Exec (`src/ipc/port.c`, `include/ipc/port.h`). A port is
a queue owned by one program; a message is a block of the sender's own memory,
which the kernel queues by address and never reads or writes.

- **`port_create`** makes a port owned by the calling program. With a name (up
  to 15 bytes, unique, case-sensitive) others can find it; `NULL` or `""` makes
  an anonymous one, such as a reply port. At most 32 ports exist at a time.
- **`port_find`** returns the id of a named port. An id carries a generation:
  once its port is deleted, the id names nothing, even when the slot is reused.
- **`port_put`** queues `msg` on any port. `reply_port` must be one of the
  sender's own ports, or `0` for no reply. The same message cannot be in flight
  twice; at most 128 messages are in flight system-wide.
- **`port_get`** and **`port_wait`** take the oldest message from one of the
  caller's ports into `struct port_message`: the message, its kind and the
  sender's pid. `port_wait` sleeps until there is one; it returns `-1` if the
  port is deleted meanwhile or the program is killed.
- **`port_reply`** hands back a `PORT_MESSAGE` the caller took. It goes to its
  reply port as a `PORT_REPLY`, or is simply released. Until then the receiver
  may read and write the message; after that, neither it nor anyone else but
  the sender may touch it.
- **When a program ends** its ports are deleted, and the messages queued on
  them go back to their senders as `PORT_RETURNED`; so do the messages it had
  taken and not replied. Its own messages still queued elsewhere are withdrawn.
  Those a receiver holds keep the program's memory, and its process slot,
  until they are replied: a receiver never touches freed memory. Meanwhile the
  program counts in `sysinfo().procs` but cannot be found, waited for or
  killed.

### Signals (57 to 62)

Signals follow AmigaOS Exec (`Wait()`, `Signal()`, `AllocSignal()`), in the
scheduler (`src/proc/task.c`, `include/proc/task.h`). Each thread has 32
signal bits. Other threads, its ports and the end of its children set them,
and it sleeps until any of several is set: that is how one thread waits on
several ports, a port and a child, or a port and another thread at once.

- **`sig_alloc`** allocates bit `bit` of the calling thread, or for `-1` its
  highest free one, and clears it. Bits 0 to 7 are kept for the system, so a
  thread has 24. Bit 0 is the break (`SIG_BREAK` in libk): Ctrl+C on a
  console, which the program serving the console sends to the program it
  runs when that program asked for it (`console_run`); the shell does, and
  passes it on to its foreground program. Bit 0 is the one system bit a
  thread may allocate, by asking for it (`-1` never picks it): see the break,
  below. The others are not used yet.
- **`sig_free`** frees an allocated bit and clears it; a port tied to it stops
  setting it, the thread's end watches on it (`sig_on_end`) stop, and an input
  claim on it is given back.
- **`sig_wait`** sleeps until a signal in `mask` is set, then clears those of
  `mask` that are set and returns them. It returns at once if one is set
  already, and returns `0` for an empty mask. A killed program dies in it.
- **`sig_set`** sets the signals in `mask` to those of `values` and returns
  what all of them were before: `sig_set(0, 0)` only looks, `sig_set(0, m)`
  clears `m`.
- **`sig_send`** sets signals of any live thread, of any program, waking it if
  it waits for one. A thread id is the pid for a main thread, and the value
  `thread_create` returns otherwise. A break (bit 0) has a default action:
  it ends the thread's program instead, unless the thread allocated bit 0,
  which says it handles breaks itself. Even then, a break arriving while the
  previous one is still set (not yet waited for or cleared) ends it, so two
  presses of Ctrl+C stop a program that is stuck. A program that handles
  breaks clears the bit once it has seen one (`sig_wait`, or
  `sig_set(0, SIG_MASK(SIG_BREAK))`); `sig_free(SIG_BREAK)` gives it back its
  default. Signals set by ports, ends and input claims never end anyone.
- **`port_signal`** ties one of the program's ports to bit `bit` of the
  calling thread: every message arriving on it (a message, a reply or a
  returned one) sets the bit, and so does one already waiting when it is
  tied. `-1` unties it. A port has one signal; tying it again replaces it.

A signal records that something happened, not how often: set twice before a
wait it is returned once. So after a port's signal, take every message on it
(`port_get` until `0`), and expect to find none at times, since `port_wait`
and `port_get` take messages without clearing the signal. Signals are
protected by the scheduler's lock, which interrupt handlers take: the input
queue signals its claimer from the keyboard's interrupt (below).

### Screen managers (63 to 67)

A screen manager takes the screen and the keyboard from the kernel's console
and gives them to programs of its own, Amiga style (console step 4b,
[`project_doc/console-plan.md`](../project_doc/console-plan.md)). The kernel
gives both back to its console when the program that took them ends, crashed
or not. Nobody is checked: as
everywhere in KoraOS, any program may take them.

- **`sig_on_end`** sets bit `bit` of the calling thread when process `pid`
  ends, any process and not only a child (`SPAWN_SIGNAL` is that for one's
  own), once. Watching it again changes the bit, `-1` stops. It fails for a
  bit not allocated, a process already ended or never started, or a full
  table (64 watches in all). A screen manager watches its clients this way.
- **`input_claim`** makes the calling thread the input queue's consumer:
  every key event queued from then on sets bit `bit` (set at once if events
  are waiting, which are now the thread's), and the kernel console reads no
  keys. Claiming again changes the bit; `-1` gives the queue back. The claim
  is given back too when the thread ends or frees the bit; the console then
  takes the events left.
- **`input_read`** takes up to `max` (1 to 32) events, oldest first, and
  returns how many, `0` for none: it never sleeps, `sig_wait` does that.
- **`input_focus`** tells the kernel which process the claimer sends the
  events on to (the front screen's owner), or `0` for none. It is for the
  debug console's `keylog` only.
- **`fb_claim(1)`** hands the screen to the calling program, which then draws
  into `fb_info`'s framebuffer itself: the kernel console keeps taking text
  but draws nothing. `fb_claim(0)`, or the program's end, gives it back, and
  the console redraws all of it with what was printed meanwhile. Claiming it
  twice is once.

An event (`struct input_event`, below) is what a key did: down or up, its
position as a USB HID usage (`KEY_*`, whatever the layout prints on the key),
the modifiers after it (`INPUT_MOD_*`, Meta being `INPUT_MOD_*_GUI`), the
character it types under the layout, and the device that sent it. The kernel
gives it no meaning.

The debug console's `keylog on` traces every event as it is taken, in the
manner of X11's `xev`: the device, who took it (the console with the program
reading it, or the claimer and its focus) and the key.

```
KeyDown from usb-keyboard to inputprobe (pid 107) -> front: inputprobe (pid 107)
    time 25912 ms, keycode 0x10 (M), modifiers 0x0008 (LGUI)
    char U+006D "m", repeat no
```

### Standard handles (55 and 56)

A program's stdin, stdout and stderr are handles, as AmigaOS's `pr_CIS` and
`pr_COS`: each is the kernel console (`STD_CONSOLE`), one of the program's open
files (`STD_FILE`, value = its fd) or a message port that a console handler
serves (`STD_PORT`, value = the port id). The structs and the handler protocol
are in [`<_libc/console.h>`](../user/libc/includes/_libc/console.h), which
`koraos.h` includes.

- **`std_handles`** fills `out[0..2]` with the caller's handles.
- **`spawn_std`** is `spawn` with the child's handles, which must be the
  caller's own fds and ports (libk's wrapper flushes `stdout` first and packs
  the arguments into a `struct spawn_request`, the call's one argument). A
  plain `spawn` passes the caller's own handles on. Files are duplicated into
  the child with their cursors, so either side may close its copy; one file for
  several handles is one fd in the child. It fails for a file the caller has
  not open (or a directory), or a port that does not exist. The kernel gives
  its own children (`init`) the console.
- **The libc** asks for the handles on its first I/O. A console's stream
  behaves as before; a file's stdout is fully buffered; a handler's stream
  sends it one `struct con_packet` per read or write (`CON_READ`, `CON_WRITE`,
  a buffer, a length) on a reply port of its own, and takes the `result` the
  handler fills in before replying, as AmigaOS DOS packets. `CON_MODE`
  (`length` = `CON_COOKED` or `CON_RAW`) switches a console's input mode:
  libk's `console_mode()` sends it for stdin. `CON_FONT` (`buf` a PSF2 font
  of `length` bytes, which the handler copies, or NULL for its built-in
  font) changes a console's font, and with it its size in characters:
  libk's `console_font()` sends it for stdout. `isatty(0..2)`
  (libk) says whether a standard stream is a console, the kernel's or a
  handler's. Raw `read(0)` and `write(1)` still reach the kernel console.
  For KoraCLI (`project_doc/koracli-plan.md`, step 1a) a console on a screen
  also has `CON_MODE` `CON_EVENTS`, where a read gets whole `struct
  con_key_event` records, one per key press (`console_events()`, which
  reads stdin's handler directly, not through stdio); `CON_BAR` (`buf` a
  `struct con_bar`: top or bottom, and text the handler copies, or NULL to
  take the bar away), for stdout (`console_bar()`); and `CON_ESC_BREAK`
  (`length` 1 or 0), which makes ESC a break signal for the program that
  sent it instead of a key (`console_esc_break()`). `CON_SIZE` (`buf` a
  `struct con_size`), for stdout (`console_size()`, KoraCLI step 5b), gives
  the console's screen a size of its own in pixels, which the screen
  manager scales to the display, and lays its grid out again (both 0 only
  asks); the handler writes back the screen's size, the grid's columns
  and rows, and the screen's id with the screen manager, which KoraCLI's
  canvas sends its keys to (`screen_keys`, step 5d). `CON_ROW` (`buf` a
  `struct con_row`), for stdout (`console_row()`, KoraCLI step 6b), reads a
  row of the grid back as the screen shows it (-1: the cursor's row): the
  handler writes its text as UTF-8 into the sender's buffer (whole
  characters, no NUL, the blanks at its end left out unless the row
  wrapped) and answers its length, whether text written past the row's end
  went on into the next row (so the two are one line), and the cursor's
  column and row. The protocol is in `<_libc/console.h>`.

### Machine access (70 and 71)

For KoraCLI's phase 4 (`PEEK`, `POKE`, machine code;
`project_doc/koracli-plan.md`), where a program reads and writes memory
by address, and may get one wrong.

- **A fault ends only its program.** A program that faults (reads or
  writes an address with nothing mapped there, writes to code, runs an
  undefined instruction or a `BRK`, jumps to a misaligned address...)
  ends with exit code `EXIT_FAULT` (`-11`), all its threads with it, and
  the kernel reports it on the serial line:

  ```
  [fault] faultprobe (pid 115, thread 115): data abort reading 0x200000008, pc 0x41773c24, ESR 0x92000005: program ended
  ```

  Before step 4a a fault stopped the whole machine. With no memory
  protection, a program can still overwrite the kernel or another program
  before it faults: what is caught is the fault itself. An SError (an
  asynchronous external abort, as a peripheral address with nothing behind
  it may cause on a Pi) still stops the machine.
- **`fault_handler`** arms the calling thread to catch its next fault:
  instead of the program ending, `fn(kind, addr, pc, esr)` runs on the
  thread's stack (aligned to 16 bytes) in place of the faulting
  instruction. `kind` is a `FAULT_` value, `FAULT_WRITE` added for a
  store; `addr` the address that faulted for data and instruction aborts
  and a misaligned PC (0 otherwise); `pc` the instruction's address;
  `esr` the raw syndrome. The kinds come from the syndrome
  (`src/proc/fault.c`):

  | Kind | Syndrome (EC) |
  |---|---|
  | `FAULT_DATA` (1) | data abort (0x24), alignment faults aside |
  | `FAULT_EXEC` (2) | instruction abort (0x20) |
  | `FAULT_ALIGN` (3) | misaligned PC (0x22) or SP (0x26), or a data alignment fault |
  | `FAULT_UNDEF` (4) | unknown (0x00) or a trapped system instruction (0x18) |
  | `FAULT_BREAK` (5) | `BRK` (0x3c) |
  | `FAULT_OTHER` (6) | anything else |

  The faulting registers are gone (x0 to x3 hold the arguments, x30 is 0),
  so `fn` must not return: it ends the program or `longjmp`s back, as
  `faultprobe` does. Arming is for one fault: delivering it disarms the
  handler, so a fault inside `fn` ends the program, and `fn` arms again
  for the next. `fault_handler(NULL)` disarms. Each thread has its own; a
  new thread starts unarmed. The kernel checks nothing about `fn`: a bad
  one faults in turn, unarmed.
- **Machine code** a program writes into RAM (all of it is EL0-executable)
  runs after libk's `code_sync(addr, length)`, which cleans the data cache
  and invalidates the instruction cache over it. A program may do that
  itself because the kernel sets `SCTLR_EL1.UCI` and `UCT` (cache
  maintenance by address and `CTR_EL0` at EL0).
- **`machine_info`** describes the machine: the board's name (a Pi's from
  its revision code, as `Raspberry Pi 3 Model B+`; `QEMU virt`), the
  revision code, all its RAM in bytes, the base of the Pi's peripherals
  (`PBASE`; 0 on virt), and up to `MACHINE_REGIONS_MAX` (6) mapped ranges,
  lowest first, from `src/sys/machine.c`:

  | Target | Regions |
  |---|---|
  | Pi 3 | code from 0 to the end of the kernel's text, RAM to `0x3F000000`, devices to `0x40040000` (the peripherals and the ARM's local ones) |
  | Pi 4 | code, RAM to the end of the RAM or `0xFC000000` (the MMU maps the low 4 GB only), devices from `0xFC000000` to 4 GB |
  | virt | devices below the RAM, then the RAM with the kernel's code in it, up to 4 GB |

  A program reads and writes `MEM_RAM`, reads `MEM_CODE` (writes fault;
  page 0 is in it), and reads and writes `MEM_DEVICE`, where an address
  with no device may fault or, on a Pi, stop the machine. Anything else
  faults.

```c
#define EXIT_FAULT (-11)
typedef void (*fault_fn)(unsigned kind, uintptr_t addr, uintptr_t pc, uint64_t esr);

#define MACHINE_REGIONS_MAX 6
enum { MEM_RAM = 1, MEM_CODE = 2, MEM_DEVICE = 3 };
struct machine_region {
    unsigned long base;
    unsigned long size;
    unsigned int kind;  /* MEM_ */
    unsigned int reserved;
};
struct machine_info {      /* 200 bytes */
    char board[32];
    unsigned int revision;
    unsigned int region_count;
    unsigned long ram_bytes;
    unsigned long periph_base;
    struct machine_region regions[MACHINE_REGIONS_MAX];
};
```

### The display

The framebuffer's size (`fb_info`) is chosen at boot: on a Pi the
firmware's, which follows `config.txt` or the monitor's mode, else
1024x768 (`src/video/display.c`; the developer guide's "The display's
size"). The firmware also reads the monitor's EDID, which the kernel keeps
as it was read at boot:

- **`display_edid`** copies up to `size` bytes of it into `buf` (the base
  block and up to three extensions, 128 bytes each, at most 512) and
  returns its whole length, so `display_edid(NULL, 0)` asks for the length
  alone. `0` means no EDID: QEMU, virt, or no monitor at boot. The bytes
  are the monitor's, unchecked but for the base block's header; a
  program decodes them with `user/libscreen/edid.c` (`edid_decode`), as
  the `display` tool does.

The display has two buffers where the board can show either (a Pi's
framebuffer twice the display's height, two ramfb buffers on virt), and
**frames** pace them (`src/video/frame.c`, `frame_clock.c`). A frame is the
display's vertical blank where the board reports one: on a Pi, the interrupt
of the pixel valve that feeds the display (`src/video/vblank.c`). Elsewhere,
and on a Pi until three blanks have come at a display's rate, the virtual
timer ticks frames at `DISPLAY_TIMER_HZ` (60); should the blanks stop, it
paces them again.

- **`display_frames(bit)`** sets the calling thread's signal `bit` at every
  frame, for any program, so it can draw once a frame: `sig_wait` on it.
  Asking again changes the bit; `-1` stops it, as do freeing the bit and the
  thread's end. At most 32 threads watch at once.
- **`display_state`** fills `struct display_state`: the frames counted since
  boot, which source paces them and at what rate, the buffers' addresses
  (`buffers[1]` is `0` with one buffer), which is shown, and the frame the
  last flip shows from, with `pending` set until that frame has begun.
- **`display_flip`**, by the program holding the display (`fb_claim`), shows
  the buffer not shown from the next frame on, and returns that frame's
  number. The program then draws into the other buffer, the one shown until
  now, once `display_state`'s `frame` has reached the number (or `pending`
  is clear): before that, the display may still be reading it. A flip
  while one waits returns `-1`, as does one by any other program or with
  one buffer. On a Pi the firmware takes the new buffer at the next blank;
  when a blank passes during its call, or is too near for the display to
  change when it answers (1 ms on a Pi 3, 2 ms on a Pi 4), the flip is sure
  only from the one after, and the number says so. So it does on a Pi whose
  frames the timer paces: the flip is then three frames away, which holds a
  blank.

The kernel's console draws into `buffers[0]`, `fb_info`'s address, and
shows it again when the display comes back to it (`fb_claim(0)` or the
holder's end), whichever buffer the holder left shown. That too is a flip:
a program that claims the display right after waits while `pending` is set
before it draws into the other buffer or flips. The debug console's
`frames` shows the source, the rate, the blanks seen, the buffers and the
longest flip call.

Under the screen manager a program needs none of the three: the manager
holds the display and flips the screens' pictures itself, and libscreen's
`screen_frames` gives the frame signal (`user/libscreen/screen.h`).

### The CPU's speed (80)

The four cores share one clock, which on a Pi the kernel sets through the
firmware (`src/proc/cpu_speed.c`). By default it is **adaptive**: the maximum
while the cores have work, the minimum after a second with little
(`src/proc/cpu_policy.c`).

- **`turbo(1)`** asks for full speed whatever the program does, busy or
  waiting, and has it when it returns: the adaptive policy is suspended, so
  nothing lowers the clock. It is for a game, or anything else that must not
  start slowly or miss a frame after a quiet moment.
- **`turbo(0)`** gives it back, as does the program's end, however it comes
  (a kill or a fault too). It is one wish per program, whichever of its
  threads asks and however often. Full speed lasts until every program that
  asked has given it back; then the adaptive policy starts again, fast until
  a second proves quiet.

It returns `0`, also where the speed is fixed and there is nothing to do:
with `force_turbo=1` in `config.txt`, and under QEMU. A hot or underpowered Pi
is still slowed down by its firmware. The debug console's `clock` shows the
rates, what decides them and which programs hold turbo.

### Sound (73 to 76)

The sound device plays on the Pi's 3.5 mm audio jack, Circle's PWM
sound (`third_party/circle/lib/sound`, both PWM channels fed by a DMA
channel), and on HDMI when the display takes sound, Circle's HDMI sound
(the HDMI block's audio FIFO fed by a DMA channel in IEC958 frames). Both
are started at boot by `src/circle/sound.cpp` over `src/drivers/sound.c`.
QEMU and virt have none (QEMU's DMA would run the sound's circular
control blocks for ever, with no PWM to pace it), and every call answers
`-1` there.

Both outputs play one mix: the frames programs write (`sound_write`) added
to the synthesizer's four voices (`src/drivers/synth.c`), each playing
the notes queued on it (`sound_play`). Each time the DMA has moved a
buffer (1024 frames, 21 ms), its interrupt mixes the next 1024 frames,
which wait in Circle's queue for the buffer after: a note or a frame
written is heard 40 to 85 ms later on the jack. The jack leads the mix;
HDMI follows (`src/drivers/sound_follow.c`), each 1024 frames mixed for
the jack going to HDMI's queue too.

```c
enum { SOUND_OUTPUT_JACK = 1, SOUND_OUTPUT_HDMI = 2 };
struct sound_info {
    unsigned int rate;           /* frames a second: 48000 */
    unsigned int channels;       /* 2 */
    unsigned int queue_frames;   /* the written frames' queue (100 ms) */
    unsigned int queued_frames;  /* written frames waiting to be played */
    unsigned int outputs;        /* SOUND_OUTPUT_ */
    unsigned int voices;         /* the synthesizer's voices: 4 */
    unsigned int notes;          /* the notes a voice's queue holds: 16 */
    unsigned int reserved;
};
enum { SOUND_SQUARE = 0, SOUND_NOISE = 1 };
enum { SOUND_FLUSH = 1 };
#define SOUND_VOLUME_MAX 15
#define SOUND_PITCH_MAX 24000000u   /* millihertz */
#define SOUND_FOREVER 0xFFFFFFFFu
struct sound_note {
    unsigned int voice;        /* 0 to 3 */
    unsigned int wave;         /* SOUND_SQUARE or SOUND_NOISE */
    unsigned int pitch;        /* millihertz, 0 to SOUND_PITCH_MAX */
    unsigned int volume;       /* 0 (a rest) to SOUND_VOLUME_MAX */
    unsigned int ms;           /* its length, or SOUND_FOREVER */
    unsigned int flags;        /* SOUND_FLUSH */
    unsigned int sync;         /* 0, or the other voices (1 to 3) it starts with */
    unsigned int reserved;     /* 0 */
};
```

- **The format is fixed:** 16-bit signed stereo frames, the left sample
  first, at 48000 frames a second. The PWM plays them with 5208 steps
  on a Pi 3 (about 12 bits) and 2604 on a Pi 4 (about 11); HDMI plays
  all 16 bits (as 24-bit IEC958 samples).
- **HDMI is there when the display takes sound** at boot: the firmware
  drives it in HDMI mode, not DVI, with audio packets on (`hdmi_drive=2`
  in `config.txt` forces that). On a Pi 4, HDMI0 only. `sound_info`'s
  `outputs` says which outputs play (`SOUND_OUTPUT_JACK`,
  `SOUND_OUTPUT_HDMI`); the boot log too (`sound: audio jack and HDMI`).
  A display plugged in later gets no sound until the next boot.
- **HDMI follows the jack's clock:** its own runs a little faster or
  slower, so its queue is held near 2048 frames on average, a frame
  repeated or dropped now and then (at most 4 in 1024) when it wanders
  more than 256 from there. Its sound comes about 40 ms after the jack's,
  plus what the display itself takes.
- **`sound_write`** queues `count` frames (at most a minute's), waiting
  while the queue is full: the mix wakes the writer each time it takes
  frames. It returns `count`, or fewer when a break (Ctrl+C) stopped the
  wait: a program that allocated `SIG_BREAK` (MicroPython) gets the
  frames queued so far and the break, any other one is ended.
- **The queue is everyone's:** two programs writing at once interleave
  their frames. When nothing is left the jack plays silence; it keeps
  running from boot, so sound starts without a click.
- **`sound_play`** queues a note on its voice, which plays its notes one
  after the other: a square wave, or white noise (a 15-bit shift
  register, the BBC Micro's, shifted `pitch` times a second), at
  `volume` (15 is a quarter of the full scale, so four voices never
  clip; 2 dB a step down; 0 is a rest, silence for the note's length),
  for `ms` milliseconds or, with `SOUND_FOREVER`, until the voice is
  flushed. A voice holds 16 notes besides the one playing; when it is
  full the call waits for room (a break stops the wait: `1`, the note
  not queued). With `SOUND_FLUSH` the voice's queue is emptied and its
  note stopped first, and the note plays at once: a flushed note of no
  length silences the voice. It returns `0`, or `-1` for a bad note
  (fields out of range, the reserved word not 0).
- **Voices start together with `sync`** (BBC BASIC's `SOUND &S00`): a
  note with a sync of S waits, silent, at the front of its voice until S
  other voices wait with a note of the same sync, and then they all
  start on the same frame. The waiting voices are looked at every
  millisecond (48 frames) of the mix.
- **Notes outlive their program:** what is queued plays on after the
  program ends, as on the BBC Micro. The phase carries over from one
  note to the next, so notes of the same pitch join without a seam.
- **`sound_voice`** is the number of notes on a voice, the one playing
  among them (BBC BASIC's `ADVAL` gives the room left from it).

## Structs and constants

From [`user/libk/koraos.h`](../user/libk/koraos.h) (mirrored kernel-side in
`src/sys/syscall.c`, keep the layouts identical):

```c
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x100
#define O_TRUNC 0x200
#define O_APPEND 0x400
#define O_EXCL 0x800
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

#define DIRENT_NAME_MAX 766   /* UTF-8 bytes incl. NUL (255 UTF-16 units * 3) */

struct dirent {
    unsigned long size;
    int           is_dir;
    char          name[DIRENT_NAME_MAX];
};

struct stat {
    unsigned long size;
    int           is_dir;
};

#define KORA_PATH_MAX 4128  /* qualified path bytes including NUL */
#define VOLUME_BOOT 1u
#define VOLUME_READ_ONLY 2u
#define ASSIGN_IMMUTABLE 1u

struct volume_info {
    char device[8];         /* slot name without colon */
    char label[12];         /* FAT label, or empty */
    unsigned int flags;
};

struct assign_info {
    char name[32];          /* assign name without colon */
    char target[KORA_PATH_MAX];
    unsigned int flags;
};

#define PORT_MESSAGE 1     /* someone's message: handle it, then port_reply() */
#define PORT_REPLY 2       /* one of ours, back from its receiver */
#define PORT_RETURNED 3    /* one of ours, back unhandled */

#define STD_CONSOLE 0      /* <_libc/console.h> */
#define STD_FILE 1         /* value: an open fd */
#define STD_PORT 2         /* value: a console handler's port */

struct std_handle {
    int kind;
    int value;
};

struct spawn_request {     /* spawn_std()'s one argument */
    const char *name;
    int argc;
    int flags;
    char *const *argv;
    struct std_handle std[3];
};

#define CON_WRITE 1
#define CON_READ 2
#define CON_MODE 3         /* length: CON_COOKED (0) or CON_RAW (1) */
#define CON_FONT 4         /* buf, length: a PSF2 font, or NULL for the built-in one */
#define CON_BAR 5          /* buf: a struct con_bar */
#define CON_ESC_BREAK 6    /* length: 1 or 0 */
#define CON_SIZE 7         /* buf: a struct con_size, written back */
#define CON_ROW 8          /* buf: a struct con_row, written back */

struct con_size {          /* CON_SIZE */
    int width, height;     /* the screen's pixels: asked for (0, 0: just ask), answered */
    int cols, rows;        /* the text grid's, answered */
    int screen;            /* the screen's id with the screen manager, answered */
};

struct con_row {           /* CON_ROW */
    int row;               /* asked: 0 for the top row, -1 for the cursor's */
    int wrapped;           /* answered: 1 if the row goes on in the next */
    int cursor_col, cursor_row;  /* answered: the cursor's position */
    char *text;            /* asked: where the row's text goes (UTF-8, no NUL) */
    unsigned long size;    /* asked: room there, in bytes */
    unsigned long length;  /* answered: the text's length */
};

struct con_packet {        /* the libc to a console handler */
    int op;                /* CON_WRITE, CON_READ... (above) */
    long result;           /* the handler's answer: bytes, 0 at end, or -1 */
    void *buf;
    unsigned long length;
};

struct port_message {      /* filled by port_get() and port_wait() */
    void *msg;
    int   kind;            /* PORT_MESSAGE, PORT_REPLY or PORT_RETURNED */
    int   sender;          /* pid of the program that sent it */
};

#define INPUT_EVENT_KEY_DOWN 1
#define INPUT_EVENT_KEY_UP 2
#define INPUT_EVENT_MOUSE 3      /* a mouse's report */
#define INPUT_FLAG_REPEAT 0x01   /* key down: an auto-repeat */
#define INPUT_FLAG_ABSOLUTE 0x02 /* mouse: x, y are a position, 0..INPUT_ABS_MAX */
#define INPUT_ABS_MAX 32767
#define INPUT_BUTTON_LEFT 0x01   /* then RIGHT 0x02, MIDDLE 0x04, SIDE 0x08, EXTRA 0x10 */
#define INPUT_MOD_LEFT_GUI 0x0008  /* and the other INPUT_MOD_* of koraos.h */

struct input_event {       /* filled by input_read() */
    unsigned char  type;   /* INPUT_EVENT_* */
    unsigned char  flags;  /* INPUT_FLAG_* */
    unsigned short modifiers;  /* INPUT_MOD_* after the event (a mouse's: the
                                  keyboard's, as of the last key event) */
    unsigned int   time_ms;    /* uptime when it was queued */
    union {
        unsigned short keycode;    /* a USB HID usage (KEY_*) */
        short          x;          /* mouse: the movement right, or the position */
    };
    unsigned char  source;     /* the device that sent it */
    union {
        unsigned char  reserved;
        unsigned char  buttons;    /* mouse: INPUT_BUTTON_* held after it */
    };
    union {
        unsigned int   codepoint;  /* key down: the Unicode character, or 0 */
        struct {
            short       y;         /* mouse: the movement down, or the position */
            signed char wheel;     /* mouse: the wheel's turn, away from you > 0 */
            unsigned char unused;
        };
    };
};

/* A mouse reports movements, in its own units; a tablet (QEMU's) positions,
   with INPUT_FLAG_ABSOLUTE. The pointer's position on the display is the
   consumer's to keep: the screen manager's. */

struct display_state {           /* filled by display_state() */
    unsigned long frame;         /* frames since boot */
    unsigned long buffers[2];    /* the buffers; buffers[1] is 0 with one */
    unsigned long flip_frame;    /* the frame the last flip shows from */
    unsigned int shown;          /* the buffer shown, 0 or 1 */
    unsigned int pending;        /* the last flip waits for its frame */
    unsigned int source;         /* DISPLAY_FRAMES_NONE, _TIMER or _VSYNC */
    unsigned int hz;             /* frames a second */
    unsigned int width, height, pitch, bpp;
};

struct fb_info {           /* filled by fb_info() */
    unsigned long addr;    /* framebuffer base (physical == virtual) */
    unsigned int  width;
    unsigned int  height;
    unsigned int  pitch;   /* bytes per row */
    unsigned int  bpp;     /* bits per pixel */
};
```

## Adding a syscall

1. Add the number to `include/sys/syscall.h`, `user/libk/abi.h` and
   `user/libc/src/internal/syscall_abi.h` (`tests/check-syscall-abi.py`
   checks that all three agree).
2. Add an assembly stub in `user/libk/syscall.S` (`SYSCALL name, SYS_NAME`).
3. Add the C prototype (and any structs) to `user/libk/koraos.h`.
4. Implement `sys_<name>` and add a `case` in `syscall_handle` in
   `src/sys/syscall.c`. Validate user pointers with `uptr_ok`.
