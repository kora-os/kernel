# SPDX-License-Identifier: GPL-3.0-or-later
#
# The probes (tests/user/probes.cmake) as a project of their own, installed
# in bin/ for a userfs assembled elsewhere (kora):
#
#   cmake -S cmake/probes -B build/probes
#   cmake --build build/probes
#   cmake --install build/probes --prefix stage
cmake_minimum_required(VERSION 3.20)
get_filename_component(KORAOS_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(CMAKE_TOOLCHAIN_FILE "${KORAOS_SOURCE_ROOT}/cmake/aarch64-toolchain.cmake"
    CACHE PATH "AArch64 toolchain file")
project(KoraOSProbes C ASM)
include("${KORAOS_SOURCE_ROOT}/cmake/koraos-sdk.cmake")
include("${KORAOS_SOURCE_ROOT}/tests/user/probes.cmake")
set(PROBES)
koraos_add_probes(PROBES)
foreach(elf IN LISTS PROBES)
    get_filename_component(stem "${elf}" NAME_WE)
    install(PROGRAMS "${elf}" DESTINATION bin RENAME "${stem}")
endforeach()
