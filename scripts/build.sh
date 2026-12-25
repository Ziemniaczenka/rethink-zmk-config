#!/usr/bin/env bash
#
# Build and sign inside the build container (docker/Dockerfile). Used by
# build.ps1, the devcontainer and CI, so all three run the same steps.
#
#   scripts/build.sh                 build and sign (sets up the workspace on first run)
#   scripts/build.sh --pristine      same, from a clean build directory
#   scripts/build.sh --update        west update after editing config/west.yml
#   scripts/build.sh --menuconfig    open menuconfig for the last build
#
# Env:
#   SHIELD   default rethink_bare_tester
#   BOARD    default framework_wireless_tp_kb/nrf54lm20a/cpuapp/zmk
#   SNIPPET  optional, e.g. rethink-usb-log or framework-cb-uart-log; several
#            separated by commas
#   ARTIFACT optional output name, default <shield>[-<snippet>...]
#   ZMK_WS   west workspace, default /zmk-ws (a Docker volume)
#   CMAKE_ARGS extra arguments passed to CMake
#   FRAMEWORK_CB_LOCAL set when a local framework-cb is mounted (no west update)
#
# Outputs out/<ARTIFACT>.signed.bin and its out/<ARTIFACT>.elf in the
# repository.

set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WS="${ZMK_WS:-/zmk-ws}"
BOARD="${BOARD:-framework_wireless_tp_kb/nrf54lm20a/cpuapp/zmk}"
SHIELD="${SHIELD:-rethink_bare_tester}"
SNIPPET="${SNIPPET:-}"
ARTIFACT="${ARTIFACT:-${SHIELD}${SNIPPET:+-${SNIPPET//,/-}}}"
BUILD_DIR="$WS/build/$ARTIFACT"

# west projects that get patches, and where the patch series live (in order)
PATCHED=(zmk zephyr modules/msgs/zmk-studio-messages)
PATCH_SOURCES=("$WS/modules/framework-cb/patches" "$REPO/patches")

die() { echo "error: $*" >&2; exit 1; }

reset_checkout() {
    git -C "$1" checkout -q -- . && git -C "$1" clean -fdq
}

patch_project() {
    local dir="$WS/$1" src patches=()
    for src in "${PATCH_SOURCES[@]}"; do
        [ -d "$src/$1" ] || continue
        patches+=("$src/$1"/*.patch)
    done
    [ -e "${patches[0]:-}" ] || return 0
    # Already applied
    series "${patches[@]}" | git -C "$dir" apply --reverse --check 2>/dev/null && return 0
    reset_checkout "$dir"
    series "${patches[@]}" | git -C "$dir" apply ||
        die "patches for $1 do not apply to the $1 revision in config/west.yml"
}

# Patches from a Windows checkout (-FrameworkCb) may have CRLF line endings
series() {
    sed 's/\r$//' "$@"
}

patch_all() {
    local p
    for p in "${PATCHED[@]}"; do patch_project "$p"; done
}

unpatch_all() {
    local p
    for p in "${PATCHED[@]}"; do
        [ -d "$WS/$p/.git" ] || continue
        reset_checkout "$WS/$p"
    done
}

update() {
    # west would reset the mounted checkout to the pinned revision
    [ -z "${FRAMEWORK_CB_LOCAL:-}" ] ||
        die "west update needed, but a local framework-cb is mounted; build once without -FrameworkCb"
    mkdir -p "$WS/config"
    cp "$REPO/config/west.yml" "$WS/config/west.yml"
    [ -d "$WS/.west" ] || (cd "$WS" && west init -l config)
    unpatch_all
    (cd "$WS" && west update --narrow --fetch-opt=--depth=1)
    patch_all
}

# The .elf for addr2line on a reset record (ble log): out/<artifact>.elf, and
# out/elf/<artifact>-<end of code>.elf, the stamp a record carries, so a record
# written by an earlier build still finds its own. The last 10 per artifact.
keep_elf() {
    local elf="$BUILD_DIR/zephyr/zmk.elf" nm stamp
    cp "$elf" "$REPO/out/$ARTIFACT.elf"
    nm=$(ls /opt/zephyr-sdk-*/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-nm 2>/dev/null | head -1)
    [ -n "$nm" ] || return 0
    stamp=$("$nm" "$elf" | awk '$3 == "__text_region_end" { print $1 }')
    [ -n "$stamp" ] || return 0
    mkdir -p "$REPO/out/elf"
    cp "$elf" "$REPO/out/elf/$ARTIFACT-$stamp.elf"
    # Only this artifact's: an 8-digit stamp after its name
    local x='[0-9a-f]'
    # shellcheck disable=SC2012
    ls -t "$REPO/out/elf/$ARTIFACT"-$x$x$x$x$x$x$x$x.elf | tail -n +11 | xargs -r rm -f
}

build() {
    if [ ! -d "$WS/zephyr" ] || ! cmp -s "$REPO/config/west.yml" "$WS/config/west.yml"; then
        echo "Workspace missing or config/west.yml changed: updating $WS"
        update
    fi
    patch_all

    local snippet_args=() s
    for s in ${SNIPPET//,/ }; do
        snippet_args+=(-S "$s")
    done

    # Zephyr_DIR instead of `west zephyr-export`, whose registry in ~/.cmake
    # does not survive a throwaway container
    # shellcheck disable=SC2086
    (cd "$WS" && west build -s zmk/app -d "$BUILD_DIR" -b "$BOARD" "${snippet_args[@]}" -- \
        -DZephyr_DIR="$WS/zephyr/share/zephyr-package/cmake" \
        -DSHIELD="$SHIELD" \
        -DZMK_CONFIG="$REPO/config" \
        -DZMK_EXTRA_MODULES="$REPO" \
        ${CMAKE_ARGS:-})

    local image="$BUILD_DIR/zephyr/zmk.signed.bin"
    [ -f "$image" ] || die "build finished but $image is missing"
    mkdir -p "$REPO/out"
    cp "$image" "$REPO/out/$ARTIFACT.signed.bin"
    keep_elf
    echo
    echo "Signed image: out/$ARTIFACT.signed.bin"
}

case "${1:-}" in
    "")           build ;;
    --pristine)   rm -rf "$BUILD_DIR"; build ;;
    --update)     update ;;
    --menuconfig) (cd "$WS" && west build -d "$BUILD_DIR" -t menuconfig) ;;
    -h|--help)    sed -n '3,/^$/s/^# \{0,1\}//p' "$0" ;;
    *)            die "unknown option: $1" ;;
esac
