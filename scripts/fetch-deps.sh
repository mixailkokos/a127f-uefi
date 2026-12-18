#!/usr/bin/env bash
# Fetch the external trees that this platform needs.
#
# The snapshot in this repository is not a git checkout with submodules:
# every external tree is cloned at a pinned revision instead.  CI calls this
# script before build.sh; a local build can do the same.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"

EDK2_REPO="https://github.com/tianocore/edk2.git"
EDK2_COMMIT="5801910013757bd626f67ed77eea6c16a176eebf"

EDK2_PLATFORMS_REPO="https://github.com/tianocore/edk2-platforms.git"
EDK2_PLATFORMS_COMMIT="d8232e8816fafb875a3656dda788b6681bc25149"

EFI_BINARIES_REPO="https://github.com/edk2-porting/edk2-msm-binary.git"
EFI_BINARIES_BRANCH="main"

SIMPLE_INIT_REPO="https://github.com/BigfootACA/simple-init.git"
SIMPLE_INIT_BRANCH="master"

clone_at() {
    local dir="$1" repo="$2" ref="$3"
    if [ ! -d "$dir/.git" ]; then
        rm -rf "$dir"
        mkdir -p "$dir"
        git -C "$dir" init -q
        git -C "$dir" remote add origin "$repo"
    fi
    echo "Fetching $repo @ $ref -> $dir"
    git -C "$dir" fetch --depth 1 origin "$ref"
    git -C "$dir" checkout -q -f FETCH_HEAD
}

clone_at "$ROOT/Common/edk2" "$EDK2_REPO" "$EDK2_COMMIT"
git -C "$ROOT/Common/edk2" submodule update --init --recursive --depth 1

# BaseTools host tools in this edk2 revision are built with -Werror, which
# fails on warnings from newer host GCC (e.g. -Wvla-parameter in Brotli).
sed -i 's/-Werror/-Wno-error/g' \
    "$ROOT/Common/edk2/BaseTools/Source/C/Makefiles/header.makefile"

clone_at "$ROOT/Common/edk2-platforms" "$EDK2_PLATFORMS_REPO" "$EDK2_PLATFORMS_COMMIT"

clone_at "$ROOT/Platform/EFI_Binaries" "$EFI_BINARIES_REPO" "$EFI_BINARIES_BRANCH"

clone_at "$ROOT/GPLDrivers/Library/SimpleInit" "$SIMPLE_INIT_REPO" "$SIMPLE_INIT_BRANCH"
git -C "$ROOT/GPLDrivers/Library/SimpleInit" submodule update --init --recursive --depth 1

echo "Dependencies ready."
