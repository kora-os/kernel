# Shared AArch64 userland/FAT32 producer used by the standalone project and
# legacy direct kernel configurations. Modern kernels only consume its image.
include_guard(GLOBAL)

include("${CMAKE_CURRENT_LIST_DIR}/micropython.cmake")

# koraos_add_user_program(<name> <sources>... [FLAGS <extra compile flags>...]
#                         [TARGETS <targets built first>...])
# links the sources (and archives) with libk and the libc archive into a PIE.
function(koraos_add_user_program NAME)
    cmake_parse_arguments(P "" "" "FLAGS;TARGETS" ${ARGN})
    set(elf "${USER_BUILD_DIR}/${NAME}.elf")
    add_custom_command(
        OUTPUT "${elf}"
        COMMAND ${CMAKE_C_COMPILER} ${USER_COMPILE_FLAGS} ${P_FLAGS} ${USER_LINK_FLAGS}
                ${USER_RUNTIME_SOURCES} ${P_UNPARSED_ARGUMENTS} "$<TARGET_FILE:koraos_libc>"
                -o "${elf}"
        DEPENDS ${USER_RUNTIME_SOURCES} ${P_UNPARSED_ARGUMENTS} koraos_libc ${P_TARGETS} ${USER_HEADERS}
                "${USER_HEADER_MANIFEST}" "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
        COMMENT "Building user program ${NAME}.elf (PIE)"
        VERBATIM)
    set(USER_PROGRAM_ELVES ${USER_PROGRAM_ELVES} "${elf}" PARENT_SCOPE)
endfunction()

function(koraos_add_userfs SOURCE_ROOT IMAGE_PATH)
    set(USER_DIR "${SOURCE_ROOT}/user")
    set(USER_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/user")
    file(MAKE_DIRECTORY "${USER_BUILD_DIR}")
    # The libc (user/libc) provides the entry point, the C library and malloc;
    # libk adds the KoraOS API on top. Programs link both.
    if(NOT TARGET koraos_libc)
        add_subdirectory("${USER_DIR}/libc" "${CMAKE_BINARY_DIR}/libc")
    endif()
    set(USER_RUNTIME_SOURCES "${USER_DIR}/libk/syscall.S" "${USER_DIR}/libk/mutex.c"
        "${USER_DIR}/libk/job.c" "${USER_DIR}/libk/heap.c" "${USER_DIR}/libk/code.c")
    file(GLOB_RECURSE USER_HEADERS CONFIGURE_DEPENDS "${USER_DIR}/*.h")
    # Manifest content changes on removals too, ensuring generated outputs are
    # rebuilt even when the remaining dependencies are older than those outputs.
    set(USER_HEADER_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-headers.txt")
    string(JOIN "\n" _headers ${USER_HEADERS})
    file(GENERATE OUTPUT "${USER_HEADER_MANIFEST}" CONTENT "${_headers}\n")
    # A program's main thread has one 4 KB page of stack, and nothing below it
    # is protected: a larger frame writes over kernel memory. No function may
    # take more than half of it (large buffers go in static storage).
    set(USER_COMPILE_FLAGS
        --target=aarch64-none-elf -mcpu=cortex-a72 -ffreestanding -nostdlib
        -fno-builtin -fno-stack-protector -fPIE -O2 -Wall
        -Wframe-larger-than=2048 -Werror=frame-larger-than
        "-I${USER_DIR}" -isystem "${USER_DIR}/libc/includes")
    # Preserve ET_DYN, classic DT_RELA relocations and 4 KiB segment alignment.
    set(USER_LINK_FLAGS
        -nostdlib -fuse-ld=lld -Wl,-pie -Wl,-e,_start -Wl,--pack-dyn-relocs=none
        -Wl,-z,norelro -Wl,-z,noexecstack -Wl,-z,max-page-size=4096)
    set(USER_PROGRAM_ELVES "")
    foreach(name hello init echo termdemo ls cat)
        koraos_add_user_program(${name} "${USER_DIR}/${name}.c")
    endforeach()
    foreach(name cp rm mkdir rmdir mv ps pindemo font)
        koraos_add_user_program(${name} "${USER_DIR}/${name}.c")
    endforeach()
    # The console library (user/libconsole) is linked into the programs that
    # use it, from source; the kernel builds the same files.
    file(GLOB LIBCONSOLE_SOURCES CONFIGURE_DEPENDS "${USER_DIR}/libconsole/*.c")
    # The screen manager (screens) and the client side of its protocol
    # (user/libscreen), linked by the programs that open screens.
    set(LIBSCREEN_SOURCES "${USER_DIR}/libscreen/screen.c")
    # A console on a screen: libscreen's console, the terminal and the line
    # editor of libconsole.
    set(CONSOLE_SOURCES "${USER_DIR}/libscreen/console.c" ${LIBSCREEN_SOURCES}
        ${LIBCONSOLE_SOURCES})
    koraos_add_user_program(screens "${USER_DIR}/screens.c" FLAGS -Wextra -Werror)
    koraos_add_user_program(newcon "${USER_DIR}/newcon.c" ${CONSOLE_SOURCES}
        FLAGS -Wextra -Werror)
    # KoraCLI's console task: MicroPython with sys:koracli on a console of its own.
    koraos_add_user_program(koracli "${USER_DIR}/koracli.c" ${CONSOLE_SOURCES}
        FLAGS -Wextra -Werror)
    koraos_add_user_program(gfxdemo "${USER_DIR}/gfxdemo.c" ${LIBSCREEN_SOURCES})
    koraos_add_user_program(display "${USER_DIR}/display.c" "${USER_DIR}/libscreen/edid.c"
        FLAGS -Wextra -Werror)
    koraos_add_user_program(tone "${USER_DIR}/tone.c" FLAGS -Wextra -Werror)
    koraos_add_user_program(jobdemo "${USER_DIR}/jobdemo.c" ${LIBSCREEN_SOURCES})
    koraos_add_user_program(condemo "${USER_DIR}/condemo.c" ${LIBCONSOLE_SOURCES}
        ${LIBSCREEN_SOURCES} FLAGS -Wextra -Werror)
    koraos_add_user_program(allocprobe "${SOURCE_ROOT}/tests/user/allocprobe.c")
    # fpprobe checks FP/SIMD registers it filled by hand, so its own C code
    # must not use them in between.
    koraos_add_user_program(fpprobe "${SOURCE_ROOT}/tests/user/fpprobe.c"
        "${SOURCE_ROOT}/tests/user/fpregs.S" FLAGS -mgeneral-regs-only)
    koraos_add_user_program(schedprobe "${SOURCE_ROOT}/tests/user/schedprobe.c")
    koraos_add_user_program(forbidprobe "${SOURCE_ROOT}/tests/user/forbidprobe.c")
    koraos_add_user_program(threadprobe "${SOURCE_ROOT}/tests/user/threadprobe.c")
    koraos_add_user_program(sumprobe "${SOURCE_ROOT}/tests/user/sumprobe.c")
    koraos_add_user_program(portprobe "${SOURCE_ROOT}/tests/user/portprobe.c")
    koraos_add_user_program(sigprobe "${SOURCE_ROOT}/tests/user/sigprobe.c")
    koraos_add_user_program(wakeprobe "${SOURCE_ROOT}/tests/user/wakeprobe.c")
    koraos_add_user_program(faultprobe "${SOURCE_ROOT}/tests/user/faultprobe.c")
    koraos_add_user_program(inputprobe "${SOURCE_ROOT}/tests/user/inputprobe.c"
        ${LIBSCREEN_SOURCES})
    koraos_add_user_program(screenprobe "${SOURCE_ROOT}/tests/user/screenprobe.c"
        ${LIBSCREEN_SOURCES})
    koraos_add_user_program(conprobe "${SOURCE_ROOT}/tests/user/conprobe.c")
    koraos_add_user_program(nsprobe "${SOURCE_ROOT}/tests/user/nsprobe.c")
    koraos_add_user_program(writeprobe "${SOURCE_ROOT}/tests/user/writeprobe.c")
    koraos_add_user_program(libcprobe "${SOURCE_ROOT}/tests/user/libcprobe.c"
        "${USER_DIR}/libc/tests/setjmp_registers.S")
    # A program declares its main thread's stack when it is linked (PT_GNU_STACK):
    # 64 KB here, and for stackbig more than the kernel allows (1 MB).
    koraos_add_user_program(stackprobe "${SOURCE_ROOT}/tests/user/stackprobe.c"
        FLAGS -Wl,-z,stack-size=65536)
    koraos_add_user_program(stackbig "${SOURCE_ROOT}/tests/user/stackprobe.c"
        FLAGS -Wl,-z,stack-size=2097152)
    koraos_add_user_program(breakprobe "${SOURCE_ROOT}/tests/user/breakprobe.c")
    koraos_add_user_program(keyprobe "${SOURCE_ROOT}/tests/user/keyprobe.c")

    # MicroPython (cmake/micropython.cmake): the core and the port in a static
    # library, linked with the stack its stack check is set up for.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    koraos_add_micropython("${SOURCE_ROOT}")
    koraos_add_user_program(micropython "$<TARGET_FILE:koraos_micropython>"
        FLAGS -Wl,-z,stack-size=${MICROPY_KORA_STACK_SIZE} TARGETS koraos_micropython)

    # Retain the previous --bindir glob installation order in /bin.
    list(SORT USER_PROGRAM_ELVES)
    set(USER_PROGRAM_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-programs.txt")
    string(JOIN "\n" _programs ${USER_PROGRAM_ELVES})
    file(GENERATE OUTPUT "${USER_PROGRAM_MANIFEST}" CONTENT "${_programs}\n")

    # The console fonts (sys:fonts): Spleen's BDFs (third_party/spleen),
    # converted to PSF2.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(FONT_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/fonts")
    file(MAKE_DIRECTORY "${FONT_BUILD_DIR}")
    set(FONT_FILES "")
    foreach(size 5x8 6x12 8x16 12x24 16x32)
        set(bdf "${SOURCE_ROOT}/third_party/spleen/spleen-${size}.bdf")
        set(psf "${FONT_BUILD_DIR}/spleen-${size}.psf")
        add_custom_command(
            OUTPUT "${psf}"
            COMMAND "${Python3_EXECUTABLE}" -I "${SOURCE_ROOT}/scripts/bdf2psf.py" "${bdf}" "${psf}"
            DEPENDS "${bdf}" "${SOURCE_ROOT}/scripts/bdf2psf.py"
            COMMENT "Converting font spleen-${size} to PSF2"
            VERBATIM)
        list(APPEND FONT_FILES "${psf}")
    endforeach()
    set(FONT_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-fonts.txt")
    string(JOIN "\n" _fonts ${FONT_FILES})
    file(GENERATE OUTPUT "${FONT_MANIFEST}" CONTENT "${_fonts}\n")

    # Test files the smoke test runs on the target (sys:tests): the Python
    # probes of tests/user, which programs cannot be.
    file(GLOB TEST_FILES CONFIGURE_DEPENDS "${SOURCE_ROOT}/tests/user/*.py")
    list(SORT TEST_FILES)
    set(TEST_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-tests.txt")
    string(JOIN "\n" _tests ${TEST_FILES})
    file(GENERATE OUTPUT "${TEST_MANIFEST}" CONTENT "${_tests}\n")

    # KoraCLI's Python side (sys:koracli), which the koracli program runs,
    # and its help (help.txt).
    file(GLOB KORACLI_FILES CONFIGURE_DEPENDS "${USER_DIR}/koracli/*.py" "${USER_DIR}/koracli/*.txt")
    list(SORT KORACLI_FILES)
    set(KORACLI_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-koracli.txt")
    string(JOIN "\n" _koracli ${KORACLI_FILES})
    file(GENERATE OUTPUT "${KORACLI_MANIFEST}" CONTENT "${_koracli}\n")

    # The Python library every MicroPython program finds (sys:python): kora.py.
    file(GLOB PYTHON_FILES CONFIGURE_DEPENDS "${USER_DIR}/python/*.py")
    list(SORT PYTHON_FILES)
    set(PYTHON_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-python.txt")
    string(JOIN "\n" _python ${PYTHON_FILES})
    file(GENERATE OUTPUT "${PYTHON_MANIFEST}" CONTENT "${_python}\n")

    set(FS_ROOT_DIR "${SOURCE_ROOT}/fsroot")
    set(FS_IMAGE_SCRIPT "${SOURCE_ROOT}/create-fs-image.sh")
    file(GLOB_RECURSE FS_ROOT_FILES LIST_DIRECTORIES true CONFIGURE_DEPENDS "${FS_ROOT_DIR}/*")
    set(FS_INPUT_MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/userfs-root-files.txt")
    string(JOIN "\n" _root_files ${FS_ROOT_FILES})
    file(GENERATE OUTPUT "${FS_INPUT_MANIFEST}" CONTENT "${_root_files}\n")
    add_custom_command(
        OUTPUT "${IMAGE_PATH}"
        COMMAND "${FS_IMAGE_SCRIPT}" --fsroot "${FS_ROOT_DIR}" --output "${IMAGE_PATH}"
                --programs-file "${USER_PROGRAM_MANIFEST}" --fonts-file "${FONT_MANIFEST}"
                --tests-file "${TEST_MANIFEST}" --koracli-file "${KORACLI_MANIFEST}"
                --python-file "${PYTHON_MANIFEST}"
        DEPENDS ${FS_ROOT_FILES} ${USER_PROGRAM_ELVES} "${FS_IMAGE_SCRIPT}" "${FS_INPUT_MANIFEST}"
                "${USER_PROGRAM_MANIFEST}" ${FONT_FILES} "${FONT_MANIFEST}"
                ${TEST_FILES} "${TEST_MANIFEST}" ${KORACLI_FILES} "${KORACLI_MANIFEST}"
                ${PYTHON_FILES} "${PYTHON_MANIFEST}"
                "${CMAKE_CURRENT_FUNCTION_LIST_FILE}"
        COMMENT "Building FAT32 ramdisk image koraos.img"
        VERBATIM)
    # Single dependency target prevents parallel kernel variants from racing to
    # rebuild the same image in compatibility configurations.
    add_custom_target(filesystem_image DEPENDS "${IMAGE_PATH}")
    add_custom_target(userfs ALL DEPENDS filesystem_image)
endfunction()
