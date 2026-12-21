#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

usage() {
    cat <<'USAGE'
Usage: ./build.sh [options] [clean]
  --target NAME       Repeatable: hw_raspi3b, hw_raspi4b, qemu_raspi3b,
                      qemu_raspi4b, qemu_virt or all (default: all five;
                      first-seen order)
  --debug | --release Kernel configuration (default: Debug)
  --build-dir DIR     Build root (default: build beside this script)
  --userfs-dir DIR    The prepared userfs, DIR/koraos.img (default:
                      $KORAOS_USERFS_DIR, else kora's build/userfs when this
                      kernel is kora's submodule); kora assembles it
  --install-to DIR    Install selected hardware targets after all builds pass
  --ramdisk SIZE      Embed a read-write ramdisk of SIZE (e.g. 16M, 1G) holding the
                      user programs; without it the kernel boots from the first
                      SD card, USB drive or VirtIO disk volume with /bin/init
  --storage-read-only Never write to SD cards and USB drives (default: they
                      are writable); --storage-writable, the old opt-in, is
                      accepted and changes nothing
  --clean             Clean selected configuration/targets first
  clean               Clean those outputs and exit
  --help              Show this help
Legacy --qemu, --virt, --hw, --variant and --all flags are deprecated aliases.
Python3 is required for path checks.
USAGE
}
fail() { echo "Error: $*" >&2; exit 1; }
warn() { echo "Deprecated: $*" >&2; }
require_value() { [[ $# -ge 2 && -n "$2" && "$2" != --* ]] || fail "$1 requires a value"; }
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
source "$script_dir/scripts/userfs-dir.sh"
build_root="${BUILD_DIR:-$script_dir/build}"
build_type="${BUILD_TYPE:-Debug}"
storage_read_only=OFF
ramdisk_size=""
userfs_override=""
install_dir=""
clean_first=0
clean_only=0
targets=()

add_target() {
    local name="$1" existing
    if [[ "$name" == all ]]; then
        add_target hw_raspi3b; add_target hw_raspi4b
        add_target qemu_raspi3b; add_target qemu_raspi4b; add_target qemu_virt
        return
    fi
    case "$name" in hw_raspi3b|hw_raspi4b|qemu_raspi3b|qemu_raspi4b|qemu_virt) ;; *) fail "Unknown target: $name" ;; esac
    for existing in "${targets[@]:-}"; do [[ "$existing" != "$name" ]] || return 0; done
    targets+=("$name")
}
legacy_target() {
    local alias="$1"
    warn "$alias; use --target with a canonical name"
    case "$alias" in
        qemu) add_target qemu_raspi3b ;;
        virt) add_target qemu_virt ;;
        hw|hardware)
            case "${RPI_VERSION:-4}" in
                3) add_target hw_raspi3b ;; 4) add_target hw_raspi4b ;;
                *) fail "Legacy --hw requires RPI_VERSION=3 or 4" ;;
            esac ;;
        all|both) add_target all ;;
        *) fail "Unknown legacy variant: $alias" ;;
    esac
}
while [[ $# -gt 0 ]]; do
    case "$1" in
        --target) require_value "$@"; add_target "$2"; shift 2 ;;
        --variant|-v) require_value "$@"; legacy_target "$2"; shift 2 ;;
        --qemu) legacy_target qemu; shift ;;
        --virt) legacy_target virt; shift ;;
        --hw|--hardware) legacy_target hw; shift ;;
        --all|--both) legacy_target all; shift ;;
        --debug) build_type=Debug; shift ;;
        --release) build_type=Release; shift ;;
        --build-dir) require_value "$@"; build_root="$2"; shift 2 ;;
        --userfs-dir) require_value "$@"; userfs_override="$2"; shift 2 ;;
        --install-to) require_value "$@"; install_dir="$2"; shift 2 ;;
        --storage-read-only) storage_read_only=ON; shift ;;
        --storage-writable|--sd-writable) shift ;;
        --ramdisk) require_value "$@"; ramdisk_size="$2"; shift 2 ;;
        --userfs-only) fail "--userfs-only is kora's now: $userfs_hint" ;;
        --clean) clean_first=1; shift ;;
        clean) clean_only=1; shift ;;
        --help|-h) usage; exit 0 ;;
        *) fail "Unknown option: $1" ;;
    esac
done
[[ ${#targets[@]} -gt 0 ]] || add_target all
case "$build_type" in Debug|debug) build_type=Debug; configuration=debug ;; Release|release) build_type=Release; configuration=release ;; *) fail "BUILD_TYPE must be Debug or Release" ;; esac
[[ $clean_only -eq 0 || -z "$install_dir" ]] || fail "clean cannot install kernels"
hardware_selected=0
for target in "${targets[@]}"; do
    case "$target" in hw_*) hardware_selected=1 ;; esac
done
[[ -z "$install_dir" || $hardware_selected -eq 1 ]] || fail "--install-to requires a selected hardware target"
command -v python3 >/dev/null || fail "Python3 is required"
normalize_path() { python3 -c 'import os,sys; print(os.path.realpath(os.path.abspath(sys.argv[1])))' "$1"; }
build_root=$(normalize_path "$build_root")
# Reject broad roots and ancestors of the checkout before any generated deletion.
python3 - "$build_root" "$script_dir" <<'PY'
import os, sys
root, checkout = sys.argv[1:]
broad = {os.path.realpath(path) for path in ("/", "/tmp", "/var/tmp", os.path.expanduser("~"))}
if root in broad or root == checkout or checkout.startswith(root + os.sep):
    sys.exit("Unsafe build root: " + root)
PY
[[ -n "$userfs_override" ]] || userfs_override=$(default_userfs_dir "$script_dir")
if [[ $clean_only -eq 0 ]]; then
    [[ -n "$userfs_override" ]] || fail "No userfs: $userfs_hint"
    userfs_dir=$(normalize_path "$userfs_override")
    [[ -s "$userfs_dir/koraos.img" && -f "$userfs_dir/koraos.img" ]] || fail "Prepared userfs image missing or empty: $userfs_dir/koraos.img; $userfs_hint"
elif [[ -n "$userfs_override" ]]; then
    userfs_dir=$(normalize_path "$userfs_override")
else
    userfs_dir=""
fi
if [[ -n "$install_dir" ]]; then install_dir=$(normalize_path "$install_dir"); fi
# Validate every prospective clean path first, protecting prepared userfs even
# when a caller places it inside a selected target directory.
if [[ $clean_only -eq 1 || $clean_first -eq 1 ]]; then
    for target in "${targets[@]}"; do
        path="$build_root/$configuration/$target"
        if [[ -n "$userfs_dir" && ( "$userfs_dir" == "$path" || "$userfs_dir" == "$path/"* ) ]]; then
            fail "Clean target contains prepared userfs: $path"
        fi
        [[ ! -L "$path" && "$(normalize_path "$path")" == "$path" ]] || fail "Refusing to clean a symlink path: $path"
    done
fi
mkdir -p "$build_root"
if [[ $clean_only -eq 1 || $clean_first -eq 1 ]]; then
    for target in "${targets[@]}"; do rm -rf -- "$build_root/$configuration/$target"; done
    rm -f -- "$build_root/compile_commands.json"
    echo "Cleaned selected outputs under $build_root"
    [[ $clean_only -eq 0 ]] || exit 0
fi
jobs=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
copied_commands=0
for target in "${targets[@]}"; do
    target_dir="$build_root/$configuration/$target"
    configure_args=(-S "$script_dir" -B "$target_dir" -G "Unix Makefiles"
        "-DCMAKE_BUILD_TYPE=$build_type" "-DKORAOS_TARGET=$target" "-DKORAOS_USERFS_DIR=$userfs_dir"
        "-DKORAOS_STORAGE_READ_ONLY=$storage_read_only" "-DKORAOS_RAMDISK_SIZE=$ramdisk_size")
    if [[ -n "$install_dir" && "$target" == hw_* ]]; then configure_args+=("-DBOOTMNT=$install_dir"); fi
    cmake "${configure_args[@]}"
    cmake --build "$target_dir" --parallel "$jobs"
    if [[ $copied_commands -eq 0 && -f "$target_dir/compile_commands.json" ]]; then
        cp "$target_dir/compile_commands.json" "$build_root/compile_commands.json"
        copied_commands=1
    fi
    echo "Built $target: $target_dir/kernel.img"
done
# Nothing is installed until every selected kernel has built successfully.
if [[ -n "$install_dir" ]]; then
    for target in "${targets[@]}"; do
        if [[ "$target" == hw_* ]]; then
            cmake --build "$build_root/$configuration/$target" --target install_hw
        fi
    done
    echo "Hardware boot files installed in $install_dir"
fi
