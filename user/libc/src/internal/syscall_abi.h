/* KoraOS syscall numbers as the libc sees them. Shared by the assembly entry
 * (src/sys/syscall.S) and the C code, so it must stay assembler-safe: plain
 * #defines only, no C declarations.
 *
 * This is libc's own copy of the table (libk keeps another in user/libk/abi.h
 * until the two merge). Both MUST match the kernel side in
 * include/sys/syscall.h; tests/check-syscall-abi.py enforces that.
 *
 * Calling convention: x8 = syscall number, x0..x3 = arguments, `svc #0`,
 * return value in x0.
 */
#ifndef LIBC_SYSCALL_ABI_H
#define LIBC_SYSCALL_ABI_H

#define SYS_WRITE   0
#define SYS_EXIT    1
#define SYS_READ    2
/* 3 was sbrk (retired; returns -1) */
#define SYS_SPAWN_FLAGS 4
#define SYS_WAITPID 5
#define SYS_GETPID  6
#define SYS_YIELD   7
#define SYS_FB_INFO 8
#define SYS_OPEN    9
#define SYS_CLOSE   10
#define SYS_LSEEK   11
#define SYS_READDIR 12
#define SYS_STAT    13
#define SYS_ALLOC_PAGES 14
#define SYS_FREE_PAGES  15
#define SYS_MSLEEP      16
#define SYS_FORBID      17
#define SYS_PERMIT      18
#define SYS_TASK_INFO   19
#define SYS_THREAD_NEW  20
#define SYS_THREAD_EXIT 21
#define SYS_THREAD_JOIN 22
#define SYS_KILL        23
#define SYS_SYSINFO     24

#define SYS_CHDIR 32
#define SYS_GETCWD 33
#define SYS_VOLUME_INFO 34
#define SYS_ASSIGN      35
#define SYS_ASSIGN_INFO 36
#define SYS_SYNC        37
#define SYS_UNLINK      38
#define SYS_MKDIR       39
#define SYS_RMDIR       40
#define SYS_RENAME      41
#define SYS_PORT_CREATE  48
#define SYS_PORT_DELETE  49
#define SYS_PORT_FIND    50
#define SYS_PORT_PUT     51
#define SYS_PORT_GET     52
#define SYS_PORT_WAIT    53
#define SYS_PORT_REPLY   54
#define SYS_STD_HANDLES  55
#define SYS_SPAWN_STD    56

/* Signals. */
#define SYS_SIG_ALLOC    57
#define SYS_SIG_FREE     58
#define SYS_SIG_WAIT     59
#define SYS_SIG_SET      60
#define SYS_SIG_SEND     61
#define SYS_PORT_SIGNAL  62
#define SYS_SIG_ON_END   63
#define SYS_INPUT_CLAIM  64
#define SYS_INPUT_READ   65
#define SYS_INPUT_FOCUS  66
#define SYS_FB_CLAIM     67
#define SYS_GETTID   68
#define SYS_CONLOG   69
#define SYS_FAULT_HANDLER 70
#define SYS_MACHINE_INFO  71
#define SYS_DISPLAY_EDID  72
#define SYS_SOUND_INFO    73
#define SYS_SOUND_WRITE   74
#define SYS_SOUND_PLAY    75
#define SYS_SOUND_VOICE   76
#define SYS_DISPLAY_FRAMES 77
#define SYS_DISPLAY_STATE  78
#define SYS_DISPLAY_FLIP   79
#define SYS_TURBO          80

/* open() flags, as the FAT32 layer defines them (checked too). */
#define KORA_O_RDONLY 0
#define KORA_O_WRONLY 1
#define KORA_O_RDWR   2
#define KORA_O_CREAT  0x100
#define KORA_O_TRUNC  0x200
#define KORA_O_APPEND 0x400
#define KORA_O_EXCL   0x800

/* Real files start at this fd; 0, 1 and 2 are the console. */
#define KORA_FD_BASE 3

#endif /* LIBC_SYSCALL_ABI_H */
