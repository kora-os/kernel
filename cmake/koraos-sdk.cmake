# SPDX-License-Identifier: GPL-3.0-or-later
#
# The KoraOS SDK: what a user program builds against, from this checkout.
# Userland, KoraCLI and the emulators (their own repositories) include it
# from the kernel checkout they are given, after project(... C ASM), with a
# cross toolchain for aarch64-none-elf (this directory's
# aarch64-toolchain.cmake, or their own):
#
#   include("${KORAOS_KERNEL}/cmake/koraos-sdk.cmake")
#   koraos_add_program(hello SOURCES hello.c)
#   koraos_add_program(newcon SOURCES newcon.c LIBS koraos_screen FLAGS -Werror)
#
# It defines these static libraries, built with the user program flags:
#
#   koraos_libc     the C library (user/libc): entry point, stdio, malloc...
#   koraos_k        libk (user/libk): the KoraOS API the libc does not cover
#   koraos_console  libconsole (user/libconsole): terminal, line editor, fonts
#   koraos_screen   libscreen (user/libscreen): screens, consoles on screens,
#                   EDID, the palette; it links koraos_console
#
# and these variables:
#
#   KORAOS_KERNEL               this checkout
#   KORAOS_USER_DIR             its user/ (headers: "libk/koraos.h",
#                               "libscreen/screen.h", "libconsole/term.h")
#   KORAOS_LIBC_INCLUDE_DIR     the libc's headers (an -isystem directory)
#   KORAOS_USER_COMPILE_FLAGS   the flags every user program is compiled with
#   KORAOS_USER_LINK_FLAGS      and linked with
#
# The libraries carry their include directories, so a target that links them
# with target_link_libraries (an emulator's add_executable, say) finds the
# headers; it still sets the user compile and link flags itself.
include_guard(GLOBAL)

get_filename_component(KORAOS_KERNEL "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(KORAOS_USER_DIR "${KORAOS_KERNEL}/user")
set(KORAOS_LIBC_INCLUDE_DIR "${KORAOS_USER_DIR}/libc/includes")

# A program's main thread has one 4 KB page of stack, and nothing below it
# is protected: a larger frame writes over kernel memory. No function may
# take more than half of it (large buffers go in static storage).
set(KORAOS_USER_COMPILE_FLAGS
    --target=aarch64-none-elf -mcpu=cortex-a72 -ffreestanding -nostdlib
    -fno-builtin -fno-stack-protector -fPIE -O2 -Wall
    -Wframe-larger-than=2048 -Werror=frame-larger-than
    "-I${KORAOS_USER_DIR}" -isystem "${KORAOS_LIBC_INCLUDE_DIR}")
# Preserve ET_DYN, classic DT_RELA relocations and 4 KiB segment alignment.
set(KORAOS_USER_LINK_FLAGS
    -nostdlib -fuse-ld=lld -Wl,-pie -Wl,-e,_start -Wl,--pack-dyn-relocs=none
    -Wl,-z,norelro -Wl,-z,noexecstack -Wl,-z,max-page-size=4096)

# The libraries, from their own directory (user/sdk), where the
# per-configuration compiler flags are dropped: a program is then the same in
# every build type.
if(NOT TARGET koraos_k)
    add_subdirectory("${KORAOS_USER_DIR}/sdk" "${CMAKE_BINARY_DIR}/koraos-sdk")
endif()

# Every SDK header, listed in a file whose content changes on removals too, so
# programs are rebuilt when a header they may include changes or goes.
file(GLOB_RECURSE KORAOS_SDK_HEADERS CONFIGURE_DEPENDS
    "${KORAOS_USER_DIR}/libk/*.h" "${KORAOS_USER_DIR}/libconsole/*.h"
    "${KORAOS_USER_DIR}/libscreen/*.h" "${KORAOS_LIBC_INCLUDE_DIR}/*.h")
set(KORAOS_SDK_HEADER_MANIFEST "${CMAKE_BINARY_DIR}/koraos-sdk-headers.txt")
string(JOIN "\n" _koraos_sdk_header_list ${KORAOS_SDK_HEADERS})
file(GENERATE OUTPUT "${KORAOS_SDK_HEADER_MANIFEST}" CONTENT "${_koraos_sdk_header_list}\n")

# koraos_add_program(<name> SOURCES <sources or archives>...
#                    [LIBS <SDK or other library targets, or archives>...]
#                    [FLAGS <extra compile and link flags>...]
#                    [DEPENDS <targets or files built first>...]
#                    [OUTPUT_DIRECTORY <dir>])
# compiles and links <name>.elf, a PIE, with the libraries given, libk,
# libconsole and the libc. The link is the compiler driver's own (not the
# toolchain's link rule, which the kernel's toolchain file sets to bare
# ld.lld), so it works with any cross toolchain. The ELF's path is left in
# <name>_ELF in the caller's scope; the target is <name>_program.
function(koraos_add_program NAME)
    cmake_parse_arguments(P "" "OUTPUT_DIRECTORY" "SOURCES;LIBS;FLAGS;DEPENDS" ${ARGN})
    list(APPEND P_SOURCES ${P_UNPARSED_ARGUMENTS})
    # Relative to the calling directory, as add_executable takes them (the
    # command runs in the build directory). Generator expressions stay.
    set(sources)
    foreach(src IN LISTS P_SOURCES)
        if(NOT src MATCHES "^\\$<")
            get_filename_component(src "${src}" ABSOLUTE)
        endif()
        list(APPEND sources "${src}")
    endforeach()
    set(P_SOURCES ${sources})
    if(NOT P_OUTPUT_DIRECTORY)
        set(P_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    file(MAKE_DIRECTORY "${P_OUTPUT_DIRECTORY}")
    set(elf "${P_OUTPUT_DIRECTORY}/${NAME}.elf")
    # The libraries in a group: libscreen uses libconsole and libk, libk uses
    # the libc, and an archive is otherwise only searched where it stands.
    set(archives)
    foreach(lib IN LISTS P_LIBS ITEMS koraos_k koraos_console koraos_libc)
        if(TARGET ${lib})
            list(APPEND archives "$<TARGET_FILE:${lib}>")
        else()
            list(APPEND archives "${lib}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES archives)
    add_custom_command(
        OUTPUT "${elf}"
        COMMAND ${CMAKE_C_COMPILER} ${KORAOS_USER_COMPILE_FLAGS} ${P_FLAGS}
                ${KORAOS_USER_LINK_FLAGS} ${P_SOURCES}
                -Wl,--start-group ${archives} -Wl,--end-group -o "${elf}"
        DEPENDS ${P_SOURCES} ${P_LIBS} koraos_k koraos_console koraos_libc ${P_DEPENDS}
                ${KORAOS_SDK_HEADERS} "${KORAOS_SDK_HEADER_MANIFEST}"
                "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
        COMMENT "Building user program ${NAME}.elf (PIE)"
        VERBATIM)
    add_custom_target(${NAME}_program ALL DEPENDS "${elf}")
    set(${NAME}_ELF "${elf}" PARENT_SCOPE)
endfunction()
