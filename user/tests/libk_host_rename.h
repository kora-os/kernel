// SPDX-License-Identifier: GPL-3.0-or-later
//
// Force-included (-include) when user programs and libk are built with the
// host compiler for the tests in this directory. libk's syscall stubs are
// renamed, so the code under test reaches libk_host.c (and through it the
// fake kernel) and never a host function of the same name: read(), open()
// and kill(), but also sysinfo() on Linux or task_info() on macOS. The libc
// is renamed the same way by user/libc/tests/host_rename.h.
#ifndef LIBK_HOST_RENAME_H
#define LIBK_HOST_RENAME_H

#define write libk_write
#define read libk_read
#define waitpid libk_waitpid
#define getpid libk_getpid
#define yield libk_yield
#define fb_info libk_fb_info
#define open libk_open
#define close libk_close
#define lseek libk_lseek
#define readdir libk_readdir
#define stat libk_stat
#define alloc_pages libk_alloc_pages
#define free_pages libk_free_pages
#define msleep libk_msleep
#define forbid libk_forbid
#define permit libk_permit
#define task_info libk_task_info
#define thread_new libk_thread_new
#define thread_exit libk_thread_exit
#define thread_join libk_thread_join
#define kill libk_kill
#define sysinfo libk_sysinfo
#define chdir libk_chdir
#define getcwd libk_getcwd
#define volume_info libk_volume_info
#define assign libk_assign
#define assign_info libk_assign_info
#define sync libk_sync
#define unlink libk_unlink
#define mkdir libk_mkdir
#define rmdir libk_rmdir
#define port_create libk_port_create
#define port_delete libk_port_delete
#define port_find libk_port_find
#define port_put libk_port_put
#define port_get libk_port_get
#define port_wait libk_port_wait
#define port_reply libk_port_reply
#define std_handles libk_std_handles
#define sig_alloc libk_sig_alloc
#define sig_free libk_sig_free
#define sig_wait libk_sig_wait
#define sig_set libk_sig_set
#define sig_send libk_sig_send
#define port_signal libk_port_signal
#define sig_on_end libk_sig_on_end
#define input_claim libk_input_claim
#define input_read libk_input_read
#define input_focus libk_input_focus
#define fb_claim libk_fb_claim
#define gettid libk_gettid
#define conlog libk_conlog
#define fault_handler libk_fault_handler
#define machine_info libk_machine_info
#define display_edid libk_display_edid
#define sound_info libk_sound_info
#define sound_write libk_sound_write
#define sound_play libk_sound_play
#define sound_voice libk_sound_voice
#define display_frames libk_display_frames
#define display_state libk_display_state
#define display_flip libk_display_flip
#define turbo libk_turbo
#define wait libk_wait

#endif // LIBK_HOST_RENAME_H
