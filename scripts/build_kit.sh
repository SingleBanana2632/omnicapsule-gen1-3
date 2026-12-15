#!/usr/bin/env bash
# Builds the game kit into <dist>/kit: everything needed to build one Gen 1-2 game on
# the user's PC except the ROM and the compiler. Run after the tool-only build
# (build.sh --tool-only), which applies the submodule patches this relies on.
#
# Usage: scripts/build_kit.sh <dist> [--zig <dir containing zig.exe>]
#   Windows: the libraries are built with Zig, the same version the launcher downloads.
#   Linux:   the system compiler; --zig is not used.
set -euo pipefail

ZIG_VERSION="0.13.0"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GBR="$ROOT/third_party/gb-recompiled"
die() { echo "build_kit: $*" >&2; exit 1; }

[[ $# -ge 1 ]] || { echo "usage: build_kit.sh <dist> [--zig <dir>]" >&2; exit 2; }
DIST="$1"; shift
ZIG_DIR=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --zig) ZIG_DIR="${2:?--zig needs a directory}"; shift 2 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done
WIN=0; [[ "${OS:-}" == "Windows_NT" ]] && WIN=1
if [[ $WIN -eq 1 ]]; then
    DIST="$(cygpath -u "$DIST")"
    [[ -n "$ZIG_DIR" ]] && ZIG_DIR="$(cygpath -u "$ZIG_DIR")"
    # shellcheck disable=SC1091
    [[ -f "$ROOT/toolchain/env.sh" ]] && . "$ROOT/toolchain/env.sh"
fi
mkdir -p "$DIST"; DIST="$(cd "$DIST" && pwd)"
KIT="$DIST/kit"
BUILD="$ROOT/build/cmake-kit"
grep -q "OMNICAPSULE_QOL_PC_RTC" "$GBR/runtime/src/gbrt.c" 2>/dev/null ||
    die "gb-recompiled is not patched; run scripts/build.sh --tool-only first"

# Native path for CMake and the compiler wrappers.
native() { if [[ $WIN -eq 1 ]]; then cygpath -m "$1"; else printf '%s' "$1"; fi; }

rm -rf "$KIT"; mkdir -p "$KIT/lib" "$KIT/include" "$KIT/src"

# --- gbrecomp (runs on the user's PC, so no compiler DLLs) -------------------
link_static=()
[[ $WIN -eq 1 ]] && link_static=(-DCMAKE_EXE_LINKER_FLAGS=-static)
cmake -G Ninja -S "$GBR" -B "$ROOT/build/gbrecomp-kit" -DCMAKE_BUILD_TYPE=Release "${link_static[@]}" >/dev/null
ninja -C "$ROOT/build/gbrecomp-kit" gbrecomp
exe=""; [[ $WIN -eq 1 ]] && exe=".exe"
cp "$ROOT/build/gbrecomp-kit/bin/gbrecomp$exe" "$KIT/gbrecomp$exe"
# gbrecomp copies its runtime source next to what it generates and fails without it.
cp -r "$GBR/runtime" "$KIT/snapshot"
cp "$GBR/LICENSE" "$KIT/snapshot/LICENSE"

# --- Static libraries ---------------------------------------------------------
cc_args=()
if [[ $WIN -eq 1 ]]; then
    [[ -n "$ZIG_DIR" && -f "$ZIG_DIR/zig.exe" ]] || die "--zig <dir with zig.exe> is required on Windows"
    found="$("$ZIG_DIR/zig.exe" version | tr -d '\r')"
    [[ "$found" == "$ZIG_VERSION" ]] || die "kit needs Zig $ZIG_VERSION, found $found"
    ZIG="$(cygpath -w "$ZIG_DIR/zig.exe")"; export ZIG
    ZIG_GLOBAL_CACHE_DIR="$(cygpath -w "$ROOT/build/zig-cache")"; export ZIG_GLOBAL_CACHE_DIR
    export ZIG_LOCAL_CACHE_DIR="$ZIG_GLOBAL_CACHE_DIR"
    w="$(native "$ROOT/scripts/zig")"
    cc_args=(-DCMAKE_C_COMPILER="$w/zig-cc.cmd" -DCMAKE_CXX_COMPILER="$w/zig-cxx.cmd"
             -DCMAKE_AR="$w/zig-ar.cmd" -DCMAKE_RANLIB="$w/zig-ranlib.cmd")
fi
rm -rf "$BUILD"; mkdir -p "$BUILD"
# CMake's C++ stdlib probe makes zig write a file named "-" into the current directory.
cd "$BUILD"
env -u CC -u CXX cmake -G Ninja -S "$(native "$ROOT/src")" -B "$(native "$BUILD")" -DCMAKE_BUILD_TYPE=Release \
    "${cc_args[@]}" -DOMNICAPSULE_GAMES= -DOMNICAPSULE_BUILD_TESTS=OFF -DGBRT_DIR="$(native "$GBR/runtime")" >/dev/null
ninja -C "$(native "$BUILD")" omnicapsule_hooks omnicapsule_runtime gbrt
cd "$ROOT"

# --- Headers, libraries, SDL2, recipes, kit.json ------------------------------
cp "$ROOT/src/runtime/gb_runner_main.cpp" "$KIT/src/"
bash "$ROOT/scripts/gen_recipes.sh" "$KIT/recipes"
if [[ $WIN -eq 1 ]]; then
    sdl="${CMAKE_PREFIX_PATH:?SDL2 prefix missing; run scripts/setup_toolchain.sh}"
    mkdir -p "$KIT/sdl2/include" "$KIT/sdl2/lib"
    cp -r "$sdl/include/SDL2" "$KIT/sdl2/include/"
    cp "$sdl/lib/libSDL2.dll.a" "$sdl/lib/libSDL2main.a" "$KIT/sdl2/lib/"
fi
PY="$(command -v python3 || command -v python)"
"$PY" -c "" 2>/dev/null || PY="$(command -v python)"
"$PY" -I "$(native "$ROOT/scripts/write_kit_json.py")" "$(native "$BUILD/kit-flags.json")" "$(native "$KIT")" "$ZIG_VERSION"
echo "Kit written to $KIT"
