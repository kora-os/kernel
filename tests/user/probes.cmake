# SPDX-License-Identifier: GPL-3.0-or-later
#
# The probes: test programs the QEMU smoke test runs on the target, each
# exercising part of the kernel through its syscalls. Built with the SDK
# (cmake/koraos-sdk.cmake) by the standalone project cmake/probes, which
# installs them in bin/ for kora's userfs.
include_guard(GLOBAL)

# koraos_add_probes(<list variable> [OUTPUT_DIRECTORY <dir>]) registers every
# probe and appends its ELF to the list.
function(koraos_add_probes LIST)
    cmake_parse_arguments(P "" "OUTPUT_DIRECTORY" "" ${ARGN})
    set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(out)
    if(P_OUTPUT_DIRECTORY)
        set(out OUTPUT_DIRECTORY "${P_OUTPUT_DIRECTORY}")
    endif()
    set(elves ${${LIST}})
    macro(probe name)
        koraos_add_program(${name} ${out} ${ARGN})
        list(APPEND elves "${${name}_ELF}")
    endmacro()
    foreach(name allocprobe schedprobe forbidprobe threadprobe sumprobe portprobe sigprobe
            wakeprobe clockprobe faultprobe conprobe nsprobe writeprobe breakprobe keyprobe)
        probe(${name} SOURCES "${dir}/${name}.c")
    endforeach()
    # fpprobe checks FP/SIMD registers it filled by hand, so its own C code
    # must not use them in between.
    probe(fpprobe SOURCES "${dir}/fpprobe.c" "${dir}/fpregs.S" FLAGS -mgeneral-regs-only)
    probe(inputprobe SOURCES "${dir}/inputprobe.c" LIBS koraos_screen)
    probe(frameprobe SOURCES "${dir}/frameprobe.c" LIBS koraos_screen)
    probe(screenprobe SOURCES "${dir}/screenprobe.c" LIBS koraos_screen)
    probe(libcprobe SOURCES "${dir}/libcprobe.c" "${KORAOS_USER_DIR}/libc/tests/setjmp_registers.S")
    # A program declares its main thread's stack when it is linked (PT_GNU_STACK):
    # 64 KB here, and for stackbig more than the kernel allows (1 MB).
    probe(stackprobe SOURCES "${dir}/stackprobe.c" FLAGS -Wl,-z,stack-size=65536)
    probe(stackbig SOURCES "${dir}/stackprobe.c" FLAGS -Wl,-z,stack-size=2097152)
    set(${LIST} ${elves} PARENT_SCOPE)
endfunction()
