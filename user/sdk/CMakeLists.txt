# SPDX-License-Identifier: GPL-3.0-or-later
#
# The SDK's libraries (cmake/koraos-sdk.cmake): the libc, libk, libconsole and
# libscreen as static archives, compiled with the user program flags. The
# per-configuration flags are dropped here, as in the libc's directory, so
# the archives are the same in every build type.
foreach(config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set(CMAKE_C_FLAGS_${config} "")
    set(CMAKE_ASM_FLAGS_${config} "")
endforeach()

if(NOT TARGET koraos_libc)
    add_subdirectory("${KORAOS_USER_DIR}/libc" "${CMAKE_CURRENT_BINARY_DIR}/libc")
endif()

# EXCLUDE_FROM_ALL: built when a program links them.
add_library(koraos_k STATIC EXCLUDE_FROM_ALL
    "${KORAOS_USER_DIR}/libk/syscall.S" "${KORAOS_USER_DIR}/libk/mutex.c"
    "${KORAOS_USER_DIR}/libk/job.c" "${KORAOS_USER_DIR}/libk/heap.c"
    "${KORAOS_USER_DIR}/libk/code.c")
file(GLOB _console_sources CONFIGURE_DEPENDS "${KORAOS_USER_DIR}/libconsole/*.c")
add_library(koraos_console STATIC EXCLUDE_FROM_ALL ${_console_sources})
add_library(koraos_screen STATIC EXCLUDE_FROM_ALL
    "${KORAOS_USER_DIR}/libscreen/screen.c" "${KORAOS_USER_DIR}/libscreen/console.c"
    "${KORAOS_USER_DIR}/libscreen/edid.c" "${KORAOS_USER_DIR}/libscreen/palette.c"
    "${KORAOS_USER_DIR}/libscreen/modes.c")

foreach(lib koraos_k koraos_console koraos_screen)
    target_compile_options(${lib} PRIVATE ${KORAOS_USER_COMPILE_FLAGS} -Wextra -Werror)
    target_include_directories(${lib} INTERFACE "${KORAOS_USER_DIR}")
    target_include_directories(${lib} SYSTEM INTERFACE "${KORAOS_LIBC_INCLUDE_DIR}")
endforeach()
target_link_libraries(koraos_screen INTERFACE koraos_console koraos_k)
target_link_libraries(koraos_console INTERFACE koraos_k)
target_link_libraries(koraos_k INTERFACE koraos_libc)
