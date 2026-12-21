#include "sys/syscall.h"
#include "arch/percpu.h"
#include "arch/systick.h"
#include "arch/trapframe.h"
#include "common.h"
#include "console.h"
#include "fs/fat32.h"
#include "fs/namespace.h"
#include "input/input.h"
#include "input/keylog.h"
#include "ipc/port.h"
#include "lib/string.h"
#include "proc/task.h"
#include "proc/user_mem.h"
#include "tty.h"
#include "mm.h"
#include "mm/frame_alloc.h"
#include "mm/kmalloc.h"
#include "mm/mmu.h"
#include "sys/machine.h"
#include "video/console_fb.h"
#include "video/display.h"
#include "video/frame.h"
#include "drivers/sound.h"

// lseek whence values; must match user/libk/koraos.h.
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

// Kernel-side mirrors of the userland struct dirent / struct stat
// (user/libk/koraos.h). Layouts must match exactly: the syscalls fill these
// through user pointers.
struct kdirent {
    uint64_t size;
    uint32_t is_dir;
    char name[FAT32_NAME_MAX + 1];
};

struct kstat {
    uint64_t size;
    uint32_t is_dir;
};

// Namespace enumeration ABI mirrors user/libk/koraos.h.
struct kvolume_info {
    char device[8];
    char label[12];
    uint32_t flags;
};

struct kassign_info {
    char name[32];
    char target[FS_QUALIFIED_PATH_MAX];
    uint32_t flags;
};

_Static_assert(sizeof(struct kvolume_info) == 24, "volume info ABI");
_Static_assert(sizeof(struct kassign_info) == 4164, "assign info ABI");

_Static_assert(sizeof(struct port_received) == 16, "port message ABI");
_Static_assert(sizeof(struct display_state) == 64, "display state ABI");

// Kernel-side mirror of the userland struct sysinfo (user/libk/koraos.h).
struct ksysinfo {
    uint32_t cpus;
    uint32_t cpus_max;
    uint32_t tick_hz;
    uint32_t page_size;
    uint32_t tasks;
    uint32_t tasks_max;
    uint32_t procs;
    uint32_t procs_max;
    uint64_t pages_total;
    uint64_t pages_free;
    uint64_t ticks;
};

_Static_assert(sizeof(struct ksysinfo) == 56, "sysinfo ABI");

// Kernel-side mirror of the userland struct fb_info (user/libk/koraos.h). The
// layout must match exactly: the syscall fills this through a user pointer.
struct fb_info {
    uint64_t addr;
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
};

// Rough sanity check for a user-supplied pointer + length. The flat identity map
// gives no real isolation, so this only rejects null/wild pointers and ranges
// that overflow or fall outside the low-4GB identity map -- enough to turn a bad
// user pointer into an error return instead of a kernel fault.
static bool uptr_ok(uint64_t addr, uint64_t len) {
    if (addr == 0) {
        return false;
    }
    uint64_t end = addr + len;
    if (end < addr) {
        return false;  // overflow
    }
    if (end > 0x100000000ULL) {
        return false;  // beyond the identity map
    }
    return true;
}

// Copy bounded filesystem paths before resolving them. Each byte is checked
// against the current flat-map ABI, including the terminating NUL.
static char *copy_user_path(const char *path) {
    char *copy = kmalloc(FS_QUALIFIED_PATH_MAX);
    if (copy == NULL) {
        return NULL;
    }
    for (unsigned i = 0; i < FS_QUALIFIED_PATH_MAX; i++) {
        if (!uptr_ok((uint64_t)path + i, 1)) {
            break;
        }
        copy[i] = path[i];
        if (copy[i] == 0) {
            return copy;
        }
    }
    kfree(copy);
    return NULL;
}

// Look up an open file/directory handle by fd (>= FD_BASE) in the current process,
// or NULL if the fd is out of range or not open.
static open_file_t *fd_lookup(int fd) {
    struct process *p = proc_current();
    if (p == NULL || fd < FD_BASE || fd >= FD_BASE + MAX_OPEN_FILES) {
        return NULL;
    }
    open_file_t *of = &p->files[fd - FD_BASE];
    return of->used ? of : NULL;
}

// Preserve terminal writes on fd 1/2; file descriptors use their own access
// mode and shared inode metadata. Lengths are bounded before the FAT API cast.
static long sys_write(int fd, const char *buf, uint64_t len) {
    if (fd == 1 || fd == 2) {
        if (!uptr_ok((uint64_t)buf, len)) return -1;
        tty_write(buf, (size_t)len);
        tty_flush();
        return (long)len;
    }
    open_file_t *of = fd_lookup(fd);
    if (of == NULL || of->file.is_dir || !(of->file.flags & 3u) || len > 0xffffffffu ||
        (len && !uptr_ok((uint64_t)buf, len))) return -1;
    long count = fat32_write(&of->file, buf, (uint32_t)len);
    return count < 0 ? -1 : count;
}

// read(fd, buf, len): fd 0 (stdin) reads raw console bytes (see tty_read);
// fd >= FD_BASE reads from an open file. Returns bytes read, or -1.
static long sys_read(int fd, char *buf, uint64_t len) {
    if (fd == 0) {
        if (len == 0) return 0;
        if (!uptr_ok((uint64_t)buf, len)) return -1;
        return tty_read(buf, (size_t)len);
    }
    open_file_t *of = fd_lookup(fd);
    if (of == NULL || of->file.is_dir || (of->file.flags & 3u) == FAT32_O_WRONLY ||
        len > 0xffffffffu || (len && !uptr_ok((uint64_t)buf, len))) return -1;
    long count = fat32_read(&of->file, buf, (uint32_t)len);
    return count < 0 ? -1 : count;
}

// open(path, flags): resolve against the caller's cwd and reserve an fd
// before any creation/truncation. Directory handles require pure O_RDONLY.
static long sys_open(const char *path, int flags) {
    uint32_t mode = (uint32_t)flags;
    if ((mode & ~(3u | FAT32_O_CREAT | FAT32_O_TRUNC | FAT32_O_APPEND | FAT32_O_EXCL)) ||
        (mode & 3u) == 3u || (!(mode & 3u) && (mode & (FAT32_O_TRUNC | FAT32_O_APPEND))) ||
        ((mode & FAT32_O_EXCL) && !(mode & FAT32_O_CREAT))) return -1;
    if (!uptr_ok((uint64_t)path, 1)) {
        return -1;
    }
    struct process *p = proc_current();
    if (p == NULL) {
        return -1;
    }
    int idx = -1;
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (!p->files[i].used) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return -1;  // fd table full
    }
    char *copy = copy_user_path(path);
    if (copy == NULL) {
        return -1;
    }
    fat32_file_t f;
    int rc = fs_open_flags(&p->cwd, copy, mode, &f);
    if (rc == FS_ERR_ISDIR && mode == FAT32_O_RDONLY) {
        rc = fs_opendir(&p->cwd, copy, &f);  // a directory: open it for readdir
    }
    kfree(copy);
    if (rc != 0) {
        return -1;
    }
    p->files[idx].file = f;
    p->files[idx].used = true;
    return FD_BASE + idx;
}

static long sys_close(int fd) {
    open_file_t *of = fd_lookup(fd);
    if (of == NULL) {
        return -1;
    }
    // A file written to reaches its medium now, so a card can be taken out.
    int rc = fs_close(&of->file);
    of->used = false;
    return rc == 0 ? 0 : -1;
}

// lseek(fd, offset, whence): reposition a file's cursor within [0, size].
static long sys_lseek(int fd, long offset, int whence) {
    open_file_t *of = fd_lookup(fd);
    if (of == NULL || of->file.is_dir) {
        return -1;
    }
    long pos = fat32_seek(&of->file, offset, whence);
    return pos < 0 ? -1 : pos;
}

// readdir(fd, out): fetch the next entry from an open directory. Returns 1 for
// an entry, 0 at end of directory, or -1 on error.
static long sys_readdir(int fd, struct kdirent *out) {
    open_file_t *of = fd_lookup(fd);
    if (of == NULL || !of->file.is_dir) {
        return -1;
    }
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    fat32_dirent_t de;
    int r = fat32_readdir(&of->file, &de);
    if (r != 1) {
        return r < 0 ? -1 : 0;
    }
    out->size = de.size;
    out->is_dir = de.is_dir;
    memcpy(out->name, de.name, sizeof(out->name));
    return 1;
}

// stat(path, out): report the size and type of an absolute path.
static long sys_stat(const char *path, struct kstat *out) {
    if (!uptr_ok((uint64_t)path, 1) || !uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    struct process *p = proc_current();
    char *copy = copy_user_path(path);
    if (p == NULL || copy == NULL) {
        kfree(copy);
        return -1;
    }
    fat32_stat_t st;
    int rc = fs_stat(&p->cwd, copy, &st);
    kfree(copy);
    if (rc != 0) {
        return -1;
    }
    out->size = st.size;
    out->is_dir = st.is_dir;
    return 0;
}

static long sys_chdir(const char *path) {
    struct process *p = proc_current();
    char *copy = copy_user_path(path);
    if (p == NULL || copy == NULL) {
        kfree(copy);
        return -1;
    }
    int rc = fs_chdir(&p->cwd, copy);
    kfree(copy);
    return rc == 0 ? 0 : -1;
}

static long sys_getcwd(char *buf, uint64_t size) {
    struct process *p = proc_current();
    if (p == NULL || !uptr_ok((uint64_t)buf, size)) {
        return -1;
    }
    return fs_getcwd(&p->cwd, buf, (size_t)size) == 0 ? 0 : -1;
}

static long sys_volume_info(unsigned index, struct kvolume_info *out) {
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    const fs_volume_info_t *info = fs_volume_get(index);
    if (info == NULL) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    memcpy(out->device, info->device, (size_t)strlen(info->device) + 1);
    memcpy(out->label, info->label, (size_t)strlen(info->label) + 1);
    out->flags = (info->boot ? 1u : 0u) | (info->read_only ? 2u : 0u);
    return 1;
}

static long sys_assign_info(unsigned index, struct kassign_info *out) {
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    const fs_assign_info_t *info = fs_assign_get(index);
    if (info == NULL) {
        return 0;
    }
    if (fs_getcwd(&info->target, out->target, sizeof(out->target)) != 0) {
        return -1;
    }
    memset(out->name, 0, sizeof(out->name));
    memcpy(out->name, info->name, (size_t)strlen(info->name) + 1);
    out->flags = info->immutable ? 1u : 0u;
    return 1;
}

static long sys_assign(const char *name, const char *target) {
    struct process *p = proc_current();
    if (p == NULL) {
        return -1;
    }
    char *name_copy = copy_user_path(name);
    char *target_copy = target != NULL ? copy_user_path(target) : NULL;
    if (name_copy == NULL || (target != NULL && target_copy == NULL)) {
        kfree(name_copy);
        kfree(target_copy);
        return -1;
    }
    int rc = fs_assign_set(&p->cwd, name_copy, target_copy);
    kfree(name_copy);
    kfree(target_copy);
    return rc == 0 ? 0 : -1;
}

static long sys_path_mutation(const char *path, int (*operation)(const fs_cwd_t *, const char *)) {
    struct process *p = proc_current();
    if (p == NULL) return -1;
    char *copy = copy_user_path(path);
    if (copy == NULL) return -1;
    int rc = operation(&p->cwd, copy);
    kfree(copy);
    return rc == 0 ? 0 : -1;
}

static long sys_rename(const char *old_path, const char *new_path) {
    struct process *p = proc_current();
    if (p == NULL) return -1;
    char *old_copy = copy_user_path(old_path);
    char *new_copy = copy_user_path(new_path);
    if (old_copy == NULL || new_copy == NULL) {
        kfree(old_copy);
        kfree(new_copy);
        return -1;
    }
    int rc = fs_rename(&p->cwd, old_copy, new_copy);
    kfree(old_copy);
    kfree(new_copy);
    return rc == 0 ? 0 : -1;
}

// alloc_pages(count): give the calling process `count` contiguous zeroed pages,
// tracked so they are reclaimed when the process is reaped. Returns the base
// address, or 0 on failure.
static long sys_alloc_pages(uint64_t count) {
    struct process *p = proc_current();
    if (p == NULL || count > frame_alloc_total_count()) {
        return 0;
    }
    return (long)(uintptr_t)user_pages_alloc(p, (size_t)count);
}

// free_pages(base): return a run from alloc_pages. Returns 0, or -1 if the
// caller owns no run starting at `base`.
static long sys_free_pages(uint64_t base) {
    struct process *p = proc_current();
    if (p == NULL) {
        return -1;
    }
    return user_pages_free(p, (void *)(uintptr_t)base);
}

// spawn(name, argc, argv, flags): load a program and run it as a child; with
// SPAWN_NOWAIT return at once (a background job), otherwise once it exits. The
// child's standard handles are `std`, or for NULL the caller's.
static long sys_spawn(const char *name, int argc, char *const argv[], uint64_t flags,
                      const struct std_handle *std) {
    if (!uptr_ok((uint64_t)name, 1) ||
        (flags & ~(uint64_t)(SPAWN_NOWAIT | SPAWN_CORE_MASK | SPAWN_SIGNAL_MASK)) != 0) {
        return -1;
    }
    if (argc < 0) {
        return -1;
    }
    if (argc > 0 && !uptr_ok((uint64_t)argv, (uint64_t)argc * sizeof(char *))) {
        return -1;
    }
    char *copy = copy_user_path(name);
    if (copy == NULL) {
        return -1;
    }
    int pid = task_spawn(copy, argc, argv, (int)flags, std);
    kfree(copy);
    return pid;
}

// Kernel-side mirror of the userland struct spawn_request (user/libk/koraos.h).
struct kspawn_request {
    uint64_t name;
    int32_t argc;
    int32_t flags;
    uint64_t argv;
    struct std_handle std[3];
};
_Static_assert(sizeof(struct kspawn_request) == 48, "spawn request ABI");
_Static_assert(sizeof(struct std_handle) == 8, "standard handle ABI");

// spawn_std(request): spawn with the standard handles the request names.
static long sys_spawn_std(const struct kspawn_request *request) {
    if (!uptr_ok((uint64_t)request, sizeof(*request))) {
        return -1;
    }
    struct kspawn_request r = *request;
    return sys_spawn((const char *)r.name, r.argc, (char *const *)r.argv, (uint64_t)(uint32_t)r.flags,
                     r.std);
}

// port_signal(port, bit): signal `bit` of the calling thread, which allocated
// it, when a message arrives on one of its program's ports; -1 stops it.
static long sys_port_signal(int port, int bit) {
    if (bit != -1 && !task_sig_allocated(bit)) {
        return -1;
    }
    return port_set_signal(proc_current(), port, task_current()->pid, bit);
}

// input_claim(bit): the calling thread becomes the input queue's consumer,
// signalled on `bit`; -1 gives the queue back to the tty adapter.
static long sys_input_claim(int bit) {
    int tid = task_current()->pid;
    if (bit == -1) {
        input_release(tid);
        return 0;
    }
    if (proc_current() == NULL || !task_sig_allocated(bit)) {
        return -1;
    }
    return input_claim(tid, bit);
}

// display_frames(bit): the calling thread's signal `bit` is set at every
// frame; -1 stops it.
static long sys_display_frames(int bit) {
    int tid = task_current()->pid;
    if (bit == -1) {
        frame_watch_drop(tid, -1);
        return 0;
    }
    if (proc_current() == NULL || bit < 0 || bit > 31 || !task_sig_allocated(bit)) {
        return -1;
    }
    return frame_watch(tid, bit);
}

#define INPUT_READ_MAX 32

// input_read(events, max): the claimer takes up to `max` queued events.
static long sys_input_read(struct input_event *out, long max) {
    if (max <= 0 || max > INPUT_READ_MAX ||
        !uptr_ok((uint64_t)out, (size_t)max * sizeof(*out))) {
        return -1;
    }
    struct input_event events[INPUT_READ_MAX];
    int tid = task_current()->pid;
    int count = input_take(tid, events, (int)max);
    if (count > 0) {
        int focus = input_focus();
        for (int i = 0; i < count; i++) {
            keylog_note(&events[i], KEYLOG_TO_CLAIMER, tid, focus);
            out[i] = events[i];
        }
        keylog_flush();
    }
    return count;
}

// conlog(text, length): with the debug console's conlog on, copy a user
// console's text to the serial line.
static long sys_conlog(const char *text, uint64_t length) {
    if (!console_conlog() || length == 0) {
        return 0;
    }
    if (!uptr_ok((uint64_t)text, length)) {
        return -1;
    }
    tty_serial_copy(text, (size_t)length);
    return (long)length;
}

// fb_claim(on): hand the screen to the calling process, or give it back.
static long sys_fb_claim(long on) {
    struct process *p = proc_current();
    if (p == NULL) {
        return -1;
    }
    if (on) {
        return screen_claim(p->pid);
    }
    screen_release(p->pid);
    return 0;
}

// std_handles(out): the caller's standard handles, out[0..2].
static long sys_std_handles(struct std_handle *out) {
    struct process *p = proc_current();
    if (p == NULL || !uptr_ok((uint64_t)out, 3 * sizeof(*out))) {
        return -1;
    }
    for (int i = 0; i < 3; i++) {
        out[i] = p->std[i];
    }
    return 0;
}

// wait(pid, code, flags): reap an exited child (pid, or any for -1). Returns
// its pid with the exit code in *code (code may be NULL), 0 with WAIT_NOHANG
// when no matching child has exited yet, or -1 if there is no such child.
static long sys_wait(int pid, int *code, uint64_t flags) {
    if ((code != NULL && !uptr_ok((uint64_t)code, sizeof(*code))) ||
        (flags & ~(uint64_t)WAIT_NOHANG) != 0) {
        return -1;
    }
    return task_wait_ex(pid, code, (int)flags);
}

// fb_info(out): report the active screen's framebuffer geometry and address so
// a user program can draw straight into it (flat identity map).
static long sys_fb_info(struct fb_info *out) {
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    const framebuffer_info_t *fb = screen_framebuffer();
    if (fb == NULL || fb->buffer == NULL) {
        return -1;
    }
    out->addr = (uint64_t)fb->buffer;
    out->width = fb->width;
    out->height = fb->height;
    out->pitch = fb->pitch;
    out->bpp = fb->depth;
    return 0;
}

// sysinfo(out): cores online, the tick, memory and task counts.
static long sys_sysinfo(struct ksysinfo *out) {
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    memset(out, 0, sizeof(*out));
    for (unsigned i = 0; i < MAX_CPUS; i++) {
        out->cpus += i == 0 || __atomic_load_n(&cpus[i].online, __ATOMIC_ACQUIRE);
    }
    out->cpus_max = MAX_CPUS;
    out->tick_hz = systick_hz();
    out->page_size = PAGE_SIZE;
    task_counts(&out->tasks, &out->procs);
    out->tasks_max = MAX_TASKS;
    out->procs_max = MAX_PROCS;
    out->pages_total = frame_alloc_total_count();
    out->pages_free = frame_alloc_free_count();
    out->ticks = systick_count();
    return 0;
}

// Message ports (ipc/port.h). A port name is copied in whole, NUL included,
// or not at all: one too long for a port is refused.
static bool copy_port_name(const char *name, char out[PORT_NAME_MAX]) {
    for (unsigned i = 0; i < PORT_NAME_MAX; i++) {
        if (!uptr_ok((uint64_t)name + i, 1)) {
            return false;
        }
        out[i] = name[i];
        if (out[i] == 0) {
            return true;
        }
    }
    return false;
}

static long sys_port_create(const char *name) {
    char copy[PORT_NAME_MAX];
    if (name != NULL && !copy_port_name(name, copy)) {
        return -1;
    }
    return port_create(proc_current(), name != NULL ? copy : NULL);
}

static long sys_port_find(const char *name) {
    char copy[PORT_NAME_MAX];
    return copy_port_name(name, copy) ? port_find(copy) : -1;
}

static long sys_port_put(int port, uint64_t msg, int reply) {
    // The kernel never reads the message: its address must only be one a
    // program could use.
    if (!uptr_ok(msg, 1)) {
        return -1;
    }
    return port_put(proc_current(), port, msg, reply);
}

static long sys_port_get(int port, struct port_received *out, bool wait) {
    if (!uptr_ok((uint64_t)out, sizeof(*out))) {
        return -1;
    }
    struct port_received got;
    int rc = wait ? port_wait(proc_current(), port, &got) : port_get(proc_current(), port, &got);
    if (rc == 1) {
        *out = got;
    }
    return rc;
}

void syscall_handle(struct trapframe *tf) {
    uint64_t num = tf->regs[8];
    uint64_t a0 = tf->regs[0];
    uint64_t a1 = tf->regs[1];
    uint64_t a2 = tf->regs[2];
    uint64_t a3 = tf->regs[3];
    long ret = -1;

    switch (num) {
    case SYS_write:
        ret = sys_write((int)a0, (const char *)a1, a2);
        break;
    case SYS_exit:
        task_exit((int)a0);  // does not return
        break;
    case SYS_read:
        ret = sys_read((int)a0, (char *)a1, a2);
        break;
    case SYS_spawn_flags:
        ret = sys_spawn((const char *)a0, (int)a1, (char *const *)a2, a3, NULL);
        break;
    case SYS_waitpid:
        ret = sys_wait((int)a0, (int *)a1, a2);
        break;
    case SYS_getpid:
        ret = task_getpid();
        break;
    case SYS_yield:
        task_yield();
        ret = 0;
        break;
    case SYS_fb_info:
        ret = sys_fb_info((struct fb_info *)a0);
        break;
    case SYS_open:
        ret = sys_open((const char *)a0, (int)a1);
        break;
    case SYS_close:
        ret = sys_close((int)a0);
        break;
    case SYS_lseek:
        ret = sys_lseek((int)a0, (long)a1, (int)a2);
        break;
    case SYS_readdir:
        ret = sys_readdir((int)a0, (struct kdirent *)a1);
        break;
    case SYS_stat:
        ret = sys_stat((const char *)a0, (struct kstat *)a1);
        break;
    case SYS_chdir:
        ret = sys_chdir((const char *)a0);
        break;
    case SYS_getcwd:
        ret = sys_getcwd((char *)a0, a1);
        break;
    case SYS_alloc_pages:
        ret = sys_alloc_pages(a0);
        break;
    case SYS_free_pages:
        ret = sys_free_pages(a0);
        break;
    case SYS_msleep:
        task_msleep(a0);
        ret = 0;
        break;
    case SYS_forbid:
        ret = task_forbid();
        break;
    case SYS_permit:
        ret = task_permit();
        break;
    case SYS_thread_new:  // the one call with a fifth argument: x4, the stack size
        ret = a0 != 0 ? task_thread_create(a0, a1, a2, (int)a3, tf->regs[4]) : -1;
        break;
    case SYS_thread_exit:
        task_thread_exit((long)a0);  // does not return
        break;
    case SYS_thread_join:
        ret = a1 == 0 || uptr_ok(a1, sizeof(long))
                  ? task_thread_join((int)a0, (long *)a1)
                  : -1;
        break;
    case SYS_kill:
        ret = task_kill((int)a0);
        break;
    case SYS_sysinfo:
        ret = sys_sysinfo((struct ksysinfo *)a0);
        break;
    case SYS_task_info:
        ret = uptr_ok(a1, sizeof(struct ktask_info))
                  ? task_info_get((unsigned)a0, (struct ktask_info *)a1)
                  : -1;
        break;
    case SYS_volume_info:
        ret = sys_volume_info((unsigned)a0, (struct kvolume_info *)a1);
        break;
    case SYS_assign:
        ret = sys_assign((const char *)a0, (const char *)a1);
        break;
    case SYS_assign_info:
        ret = sys_assign_info((unsigned)a0, (struct kassign_info *)a1);
        break;
    case SYS_sync:
        ret = fs_sync_all() == 0 ? 0 : -1;
        break;
    case SYS_unlink:
        ret = sys_path_mutation((const char *)a0, fs_unlink);
        break;
    case SYS_mkdir:
        ret = sys_path_mutation((const char *)a0, fs_mkdir);
        break;
    case SYS_rmdir:
        ret = sys_path_mutation((const char *)a0, fs_rmdir);
        break;
    case SYS_rename:
        ret = sys_rename((const char *)a0, (const char *)a1);
        break;
    case SYS_port_create:
        ret = sys_port_create((const char *)a0);
        break;
    case SYS_port_delete:
        ret = port_delete(proc_current(), (int)a0);
        break;
    case SYS_port_find:
        ret = sys_port_find((const char *)a0);
        break;
    case SYS_port_put:
        ret = sys_port_put((int)a0, a1, (int)a2);
        break;
    case SYS_port_get:
        ret = sys_port_get((int)a0, (struct port_received *)a1, false);
        break;
    case SYS_port_wait:
        ret = sys_port_get((int)a0, (struct port_received *)a1, true);
        break;
    case SYS_port_reply:
        ret = port_reply(proc_current(), a0);
        break;
    case SYS_std_handles:
        ret = sys_std_handles((struct std_handle *)a0);
        break;
    case SYS_spawn_std:
        ret = sys_spawn_std((const struct kspawn_request *)a0);
        break;
    case SYS_sig_alloc:
        ret = task_sig_alloc((int)a0);
        break;
    case SYS_sig_free:
        ret = task_sig_free((int)a0);
        break;
    case SYS_sig_wait:
        ret = task_sig_wait((uint32_t)a0);
        break;
    case SYS_sig_set:
        ret = task_sig_set((uint32_t)a0, (uint32_t)a1);
        break;
    case SYS_sig_send:
        ret = task_send_signal((int)a0, (uint32_t)a1);
        break;
    case SYS_port_signal:
        ret = sys_port_signal((int)a0, (int)a1);
        break;
    case SYS_sig_on_end:
        ret = task_sig_on_end((int)a0, (int)a1);
        break;
    case SYS_input_claim:
        ret = sys_input_claim((int)a0);
        break;
    case SYS_input_read:
        ret = sys_input_read((struct input_event *)a0, (long)a1);
        break;
    case SYS_input_focus:
        ret = input_set_focus(task_current()->pid, (int)a0);
        break;
    case SYS_fb_claim:
        ret = sys_fb_claim((long)a0);
        break;
    case SYS_gettid:
        ret = task_current()->pid;
        break;
    case SYS_conlog:
        ret = sys_conlog((const char *)a0, a1);
        break;
    case SYS_fault_handler:
        task_current()->fault_handler = a0;  // checked when it runs: a bad one faults
        ret = 0;
        break;
    case SYS_machine_info:
        if (uptr_ok(a0, sizeof(struct kmachine_info))) {
            mmu_machine_info((struct kmachine_info *)a0);
            ret = 0;
        } else {
            ret = -1;
        }
        break;
    case SYS_display_edid: {
        // The monitor's EDID, read at boot: up to a1 bytes copied, its length.
        size_t size = a1 < DISPLAY_EDID_MAX ? (size_t)a1 : DISPLAY_EDID_MAX;
        if (size != 0 && !uptr_ok(a0, size)) {
            ret = -1;
        } else {
            ret = (long)display_edid((uint8_t *)a0, size);
        }
        break;
    }
    case SYS_sound_info:
        ret = uptr_ok(a0, sizeof(struct ksound_info)) ? sound_info((struct ksound_info *)a0) : -1;
        break;
    case SYS_sound_write:
        // a1 frames of two 16-bit samples; the bound keeps the length's sum
        // from wrapping (a minute at most a call).
        if (a1 > SOUND_RATE * 60 || (a1 != 0 && !uptr_ok(a0, a1 * SOUND_CHANNELS * 2))) {
            ret = -1;
        } else {
            ret = sound_write((const int16_t *)a0, (size_t)a1);
        }
        break;
    case SYS_sound_play:
        if (uptr_ok(a0, sizeof(struct ksound_note))) {
            struct ksound_note note = *(const struct ksound_note *)a0;
            ret = sound_play(&note);
        } else {
            ret = -1;
        }
        break;
    case SYS_display_frames:
        ret = sys_display_frames((int)a0);
        break;
    case SYS_display_state:
        if (uptr_ok(a0, sizeof(struct display_state))) {
            frame_state((struct display_state *)a0);
            ret = 0;
        } else {
            ret = -1;
        }
        break;
    case SYS_display_flip: {
        struct process *p = proc_current();
        ret = p != NULL ? (long)frame_flip(p->pid) : -1;
        break;
    }
    case SYS_turbo:
        task_turbo(a0 != 0);
        ret = 0;
        break;
    case SYS_sound_voice:
        ret = sound_voice((uint32_t)a0 == a0 ? (uint32_t)a0 : SOUND_VOICES);
        break;
    default:
        ret = -1;
        break;
    }

    tf->regs[0] = (uint64_t)ret;
}
