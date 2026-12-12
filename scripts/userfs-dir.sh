# SPDX-License-Identifier: GPL-3.0-or-later
# Sourced by build.sh and create-sd-image.sh: the prepared userfs directory
# (DIR/koraos.img) when the command line names none. The kernel builds no
# userfs of its own: kora assembles it from the kernel's probes, userland and
# KoraCLI (kora's ./build.sh --userfs-only, into kora's build/userfs).
#
# default_userfs_dir SCRIPT_DIR: $KORAOS_USERFS_DIR, else kora's build/userfs
# when this kernel is kora's submodule; prints nothing when neither applies.
default_userfs_dir() {
    if [[ -n "${KORAOS_USERFS_DIR:-}" ]]; then
        echo "$KORAOS_USERFS_DIR"
    elif [[ -f "$1/../components.json" && -f "$1/../.gitmodules" ]]; then
        echo "$(cd "$1/.." && pwd)/build/userfs"
    fi
}
userfs_hint="the kernel builds no userfs: build one with kora (../build.sh --userfs-only
in a kora checkout, https://github.com/kora-os/kora) and pass --userfs-dir DIR
or set KORAOS_USERFS_DIR"
