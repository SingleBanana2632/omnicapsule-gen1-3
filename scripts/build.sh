#!/usr/bin/env bash
# pokerecomp-gen1-3 — Modular Headless Gen 1-3 Build Script
#
# Builds individual ROMs, a chosen subset, or all ROMs in Roms/ without
# forcing a monolithic 11-game relink. Each Gen 1-2 game compiles into its
# own binary `dist/pokerecomp-gen1-3/bin/pokerecomp-<id>[.exe]` and each
# Gen 3 ROM compiles into its own cached translation dylib. The lightweight
# `pokerecomp-gen1-3` CLI dispatches seamlessly across all 11 titles.
#
# Usage:
#   scripts/build.sh [options]
#
# Options:
#   --game <id>         Build only this game (repeatable; e.g. --game red --game emerald)
#   --games <a,b,c>     Build a comma-separated subset of games
#   --rom <path>        Build a specific ROM file directly (repeatable; skips Roms/ scan)
#   --roms-dir <dir>    ROM staging directory to scan (default: ./Roms)
#   --dist <dir>        Output distribution directory (default: ./dist/pokerecomp-gen1-3)
#   --dispatcher-only   Build only pokerecomp-gen1-3 dispatcher + gbasolo core (no ROMs)
#   --tool-only         Build every ROM-free part (translators + dispatcher + core), no ROMs
#   --no-shaders        Skip downloading optional RetroArch GLSL shader pack
#   --keep              Keep build/ and toolchain/ caches for fast incremental rebuilds
#   --clean             Remove build/ before building
#   -h, --help          Show usage
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

DIST="${POKERECOMP_DIST:-$ROOT/dist/pokerecomp-gen1-3}"
ROMS_DIR="$ROOT/Roms"
KEEP=1
CLEAN=0
NO_SHADERS=0
DISPATCHER_ONLY=0
TOOL_ONLY=0
declare -A FILTER_GAMES=()
EXPLICIT_ROMS=()

canonical_id() {
    local s
    s="$(echo "$1" | tr '[:upper:]' '[:lower:]')"
    case "$s" in
        fire-red|fire_red|fr) echo "firered" ;;
        leaf-green|leaf_green|lg) echo "leafgreen" ;;
        *) echo "$s" ;;
    esac
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --game)
            shift
            FILTER_GAMES["$(canonical_id "$1")"]=1
            ;;
        --games)
            shift
            IFS=',' read -ra _list <<< "$1"
            for g in "${_list[@]}"; do
                [[ -n "$g" ]] && FILTER_GAMES["$(canonical_id "$g")"]=1
            done
            ;;
        --rom)
            shift
            r="$1"
            command -v cygpath >/dev/null && r="$(cygpath -u "$r")"
            EXPLICIT_ROMS+=("$r")
            ;;
        --roms-dir)
            shift
            ROMS_DIR="$1"
            command -v cygpath >/dev/null && ROMS_DIR="$(cygpath -u "$ROMS_DIR")"
            ;;
        --dist)
            shift
            DIST="$1"
            command -v cygpath >/dev/null && DIST="$(cygpath -u "$DIST")"
            ;;
        --dispatcher-only) DISPATCHER_ONLY=1 ;;
        --tool-only) DISPATCHER_ONLY=1; TOOL_ONLY=1 ;;
        --no-shaders) NO_SHADERS=1 ;;
        --keep) KEEP=1 ;;
        --no-keep) KEEP=0 ;;
        --clean) CLEAN=1 ;;
        -h|--help)
            sed -n '2,26p' "${BASH_SOURCE[0]}"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 2
            ;;
    esac
    shift
done

[[ $CLEAN -eq 1 ]] && rm -rf "$ROOT/build"
START=$SECONDS
step() { echo ""; echo "[$1] $2"; }

# --- 1. Toolchain ------------------------------------------------------------
step "1/6" "Checking build toolchain"
if [[ ! -f toolchain/env.sh ]] && ! command -v clang++ >/dev/null; then
    echo "   Downloading portable Windows toolchain into toolchain/ (~250 MB)..."
    bash scripts/setup_toolchain.sh
fi
if [[ -f toolchain/env.sh ]]; then
    # shellcheck disable=SC1091
    . toolchain/env.sh
fi
for tool in cmake ninja clang++ git sha1sum sha256sum; do
    command -v "$tool" >/dev/null || { echo "Missing required tool: $tool" >&2; exit 1; }
done

GBR="$ROOT/third_party/gb-recompiled"
GBAR="$ROOT/third_party/gba-recomp"
PRET="$ROOT/third_party/pret"

# --- 2. Patch & build gbrecomp -----------------------------------------------
step "2/6" "Preparing gb-recompiled"
PATCH_GB="$ROOT/patches/gb-recompiled.patch"
if ! grep -q "POKERECOMP_QOL_PC_RTC" "$GBR/runtime/src/gbrt.c" 2>/dev/null; then
    if ! grep -q "prefixed-symbols" "$GBR/recompiler/src/main.cpp" 2>/dev/null; then
        echo "   Applying patches/gb-recompiled.patch"
        (cd "$GBR" && git apply --whitespace=nowarn "$PATCH_GB")
        rm -rf "$GBR/build"
    fi
fi

# --- 3. Discover & classify ROMs ---------------------------------------------
step "3/6" "Discovering ROMs"
declare -A GB_VERIFIED=(
    [ea9bcae617fdf159b045185467ae58b2e4a48b9a]=red
    [d7037c83e1ae5b39bde3c30787637ba1d4c48ce2]=blue
    [cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1]=yellow
    [d8b8a3600a465308c9953dfa04f0081c05bdcb94]=gold
    [49b163f7e57702bc939d642a18f591de55d92dae]=silver
    [f4cd194bdee0d04ca4eac29e09b8e4e9d818c133]=crystal
)
declare -A GBA_VERIFIED=(
    [5b64eacf892920518db4ec664e62a086dd5f5bc8]=ruby
    [3ccbbd45f8553c36463f13b938e833f652b793e4]=sapphire
    [f3ae088181bf583e55daf962a92bb46f4f1d07b7]=emerald
    [41cb23d8dccc8ebd7c649cd8fbb58eeace6e2fdc]=firered
    [574fa542ffebb14be69902d1d36f1ec0a4afd71e]=leafgreen
)
declare -A SYMFILE=(
    [red]=pokered.sym [blue]=pokeblue.sym [yellow]=pokeyellow.sym
    [gold]=pokegold.sym [silver]=pokesilver.sym [crystal]=pokecrystal.sym
)
declare -A GAMEIDX=([red]=0 [blue]=1 [yellow]=2 [gold]=3 [silver]=4 [crystal]=5)
declare -A DESKFN=(
    [red]=CableClubNPC [blue]=CableClubNPC [yellow]=CableClubNPC
    [gold]=SetBitsForLinkTradeRequest [silver]=SetBitsForLinkTradeRequest [crystal]=SetBitsForLinkTradeRequest
)
declare -A INTROFN=(
    [red]=PlayIntro [blue]=PlayIntro [yellow]=PlayIntro
    [gold]=SplashScreen [silver]=SplashScreen [crystal]=SplashScreen
)

want_game() {
    local id="$1"
    [[ ${#FILTER_GAMES[@]} -eq 0 ]] && return 0
    [[ -n "${FILTER_GAMES[$id]:-}" ]]
}

CANDIDATES=()
if [[ $DISPATCHER_ONLY -eq 0 ]]; then
    if [[ ${#EXPLICIT_ROMS[@]} -gt 0 ]]; then
        CANDIDATES=("${EXPLICIT_ROMS[@]}")
    elif [[ -d "$ROMS_DIR" ]]; then
        shopt -s nullglob nocaseglob
        for f in "$ROMS_DIR"/*.gb "$ROMS_DIR"/*.gbc "$ROMS_DIR"/*.gba; do
            CANDIDATES+=("$f")
        done
        shopt -u nullglob nocaseglob
    fi
fi

STAGE="$ROOT/build/roms"
mkdir -p "$STAGE"
declare -A GB_FOUND=() GB_ISVERIFIED=() GBA_FOUND=()

for rom in "${CANDIDATES[@]}"; do
    [[ -f "$rom" ]] || { echo "   Warning: ROM not found: $rom" >&2; continue; }
    ext_lc="$(echo "${rom##*.}" | tr '[:upper:]' '[:lower:]')"
    sha="$(sha1sum "$rom" | cut -d' ' -f1)"
    if [[ "$ext_lc" == "gb" || "$ext_lc" == "gbc" ]]; then
        id="${GB_VERIFIED[$sha]:-}"
        verified=1
        if [[ -z "$id" ]]; then
            verified=0
            title="$(dd if="$rom" bs=1 skip=$((0x134)) count=15 2>/dev/null | tr -d '\0' | tr -cd 'A-Z ')"
            case "$title" in
                "POKEMON RED"*)    id=red ;;
                "POKEMON BLUE"*)   id=blue ;;
                "POKEMON YELLOW"*) id=yellow ;;
                "POKEMONGLD"*)     id=gold ;;
                "POKEMONSLV"*)     id=silver ;;
                "PMCRYSTAL"*)      id=crystal ;;
                *) echo "   Skipped unsupported GB/GBC ROM: $(basename "$rom") [$title]"; continue ;;
            esac
            echo "   Warning: $(basename "$rom") = '$id' (unverified revision; native hooks disabled)"
        fi
        want_game "$id" || continue
        [[ -n "${GB_FOUND[$id]:-}" ]] && continue
        out_ext=gbc; [[ "$id" == red || "$id" == blue ]] && out_ext=gb
        GB_FOUND[$id]="$id.$out_ext"
        GB_ISVERIFIED[$id]=$verified
        cmp -s "$rom" "$STAGE/$id.$out_ext" 2>/dev/null || cp "$rom" "$STAGE/$id.$out_ext"
        echo "   [GB ] $id <- $(basename "$rom")"
    elif [[ "$ext_lc" == "gba" ]]; then
        id="${GBA_VERIFIED[$sha]:-}"
        if [[ -z "$id" ]]; then
            code="$(dd if="$rom" bs=1 skip=$((0xAC)) count=4 2>/dev/null | tr -cd 'A-Z')"
            case "$code" in
                AXV?) id=ruby ;; AXP?) id=sapphire ;; BPE?) id=emerald ;;
                BPR?) id=firered ;; BPG?) id=leafgreen ;;
                *) echo "   Skipped unsupported GBA ROM: $(basename "$rom") [$code]"; continue ;;
            esac
        fi
        want_game "$id" || continue
        [[ -n "${GBA_FOUND[$id]:-}" ]] && continue
        GBA_FOUND[$id]="$rom"
        echo "   [GBA] $id <- $(basename "$rom")"
    fi
done

# --- 4. Recompile & link Gen 1-2 per-game binaries + unified dispatcher ------
step "4/6" "Building Gen 1-2 runtime and per-game binaries"
GEN="$ROOT/build/gen"
mkdir -p "$GEN"
GB_GAMES=()

if [[ ${#GB_FOUND[@]} -gt 0 || $TOOL_ONLY -eq 1 ]]; then
    build_gbrecomp() {
        [[ -f "$GBR/build/build.ninja" ]] || cmake -G Ninja -S "$GBR" -B "$GBR/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
        ninja -C "$GBR/build" gbrecomp >/dev/null
    }
    if ! build_gbrecomp 2>/dev/null; then
        rm -rf "$GBR/build"
        build_gbrecomp
    fi
    GBRECOMP="$GBR/build/bin/gbrecomp"
    [[ -x "$GBRECOMP.exe" ]] && GBRECOMP="$GBRECOMP.exe"

    for id in red blue yellow gold silver crystal; do
        [[ -n "${GB_FOUND[$id]:-}" ]] || continue
        GB_GAMES+=("$id")
        rom="$STAGE/${GB_FOUND[$id]}"
        args=(--output-prefix "$id" --prefixed-symbols --no-comments -j 0)
        stamp_src="$(sha1sum "$rom" "$GBRECOMP" | cut -d' ' -f1) ${args[*]}"

        if [[ "${GB_ISVERIFIED[$id]}" == 1 ]]; then
            sym="$PRET/${SYMFILE[$id]}"
            pkg="$ROOT/build/patches/$id"
            mkdir -p "$pkg"
            sed -e "s/@ID@/$id/g" -e "s/@GAME@/${GAMEIDX[$id]}/g" \
                "$ROOT/src/hooks/native/patch_template.c" > "$pkg/${id}_patch.c"
            fid() {
                local v
                v="$(grep -E "^[0-9a-f]{2}:[0-9a-f]{4} $1\$" "$sym" | head -1 | cut -d' ' -f1)"
                printf 'gbfn:v1:00%s:%s' "${v%%:*}" "${v##*:}"
            }
            music_bindings() {
                local f
                for f in Audio1_UpdateMusic Audio2_UpdateMusic Audio3_UpdateMusic; do
                    grep -qE " $f\$" "$sym" &&
                        printf ', { "function": "%s", "replace": "solo_%s_sound_engine", "entry_contract": "return-stack" }' "$(fid "$f")" "$id"
                done
                return 0
            }
            extra=""
            if [[ "$id" == gold || "$id" == silver || "$id" == crystal ]]; then
                extra=", { \"function\": \"$(fid LoadEnemyMon)\", \"post\": \"solo_${id}_enemy_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadObjectEvents)\", \"post\": \"solo_${id}_objects_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid RefreshMapSprites)\", \"post\": \"solo_${id}_objects_kept\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckSpecialPhoneCall)\", \"post\": \"solo_${id}_phone_check\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DrawEnemyHUD)\", \"post\": \"solo_${id}_enemy_hud\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PokeBallEffect)\", \"replace\": \"solo_${id}_ball\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DelayFrame)\", \"post\": \"solo_${id}_frame\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadTrainerParty)\", \"post\": \"solo_${id}_trainer_read\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PlayVictoryMusic)\", \"replace\": \"solo_${id}_victory\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid _UpdateSound)\", \"replace\": \"solo_${id}_sound_engine\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PrintWinLossText)\", \"replace\": \"solo_${id}_win_text\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid SaveBox)\", \"post\": \"solo_${id}_box_saved\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadBox)\", \"post\": \"solo_${id}_box_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckMenuOW)\", \"replace\": \"solo_${id}_menu_ow\", \"entry_contract\": \"return-stack\" }"
            else
                extra=", { \"function\": \"$(fid LoadMapHeader)\", \"post\": \"solo_${id}_map_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid JoypadOverworld)\", \"replace\": \"solo_${id}_overworld\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ChangeBox)\", \"replace\": \"solo_${id}_change_box\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid DrawEnemyHUDAndHPBar)\", \"post\": \"solo_${id}_enemy_hud\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ItemUseBall)\", \"replace\": \"solo_${id}_ball\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid IsSpriteOrSignInFrontOfPlayer)\", \"post\": \"solo_${id}_front\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReadTrainer)\", \"post\": \"solo_${id}_trainer_read\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid PrintEndBattleText)\", \"replace\": \"solo_${id}_victory\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid FadeOutAudio)\", \"replace\": \"solo_${id}_sound_fade\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid RunPaletteCommand)\", \"replace\": \"solo_${id}_palette_cmd\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid IsItemInBag)\", \"replace\": \"solo_${id}_item_in_bag\", \"entry_contract\": \"return-stack\" }$(music_bindings), { \"function\": \"$(fid DelayFrame)\", \"post\": \"solo_${id}_frame\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CopyVideoData)\", \"pre\": \"solo_${id}_video_pre\", \"post\": \"solo_${id}_video_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadCurrentMapView)\", \"post\": \"solo_${id}_map_view\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReloadMapData)\", \"post\": \"solo_${id}_tileset_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid ReloadTilesetTilePatterns)\", \"post\": \"solo_${id}_tileset_loaded\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid LoadTileBlockMap)\", \"post\": \"solo_${id}_block_map\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckForTilePairCollisions2)\", \"pre\": \"solo_${id}_pair_pre\", \"post\": \"solo_${id}_pair_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid CheckForJumpingAndTilePairCollisions)\", \"pre\": \"solo_${id}_pair_pre\", \"post\": \"solo_${id}_pair_post\", \"entry_contract\": \"return-stack\" }, { \"function\": \"$(fid GetTileAndCoordsInFrontOfPlayer)\", \"post\": \"solo_${id}_front_tile\", \"entry_contract\": \"return-stack\" }"
            fi

            cat > "$pkg/manifest.json" <<EOF
{
  "schema": "gbrecomp.native-patch",
  "version": 1,
  "patch_id": "pokerecomp.$id",
  "rom": { "sha256": "$(sha256sum "$rom" | cut -d' ' -f1)", "size": $(stat -c %s "$rom") },
  "sources": ["${id}_patch.c"],
  "bindings": [
    { "function": "$(fid "${DESKFN[$id]}")", "replace": "solo_${id}_cable_club", "entry_contract": "return-stack" },
    { "function": "$(fid "${INTROFN[$id]}")", "replace": "solo_${id}_play_intro", "entry_contract": "return-stack" }$extra
  ]
}
EOF
            entries=(PokeBallEffect)
            [[ "$id" == red || "$id" == blue || "$id" == yellow ]] && entries=(ChangeBox ItemUseBall)
            for e in "${entries[@]}"; do
                v="$(grep -E "^[0-9a-f]{2}:[0-9a-f]{4} $e\$" "$sym" | head -1 | cut -d' ' -f1)"
                args+=(--add-entry-point "0x${v%%:*}:${v##*:}")
            done
            args+=(--native-patch "$pkg/manifest.json" --symbols "$sym")
            stamp_src+=" $(sha1sum "$pkg/manifest.json" "$pkg/${id}_patch.c" "$sym" | cut -d' ' -f1) entries:${entries[*]}"
        fi

        if [[ "$(cat "$GEN/$id/.stamp" 2>/dev/null || true)" != "$stamp_src" ]]; then
            printf "   [gbrecomp] %-8s ... " "$id"
            t0=$SECONDS
            rm -rf "$GEN/$id"
            if ! "$GBRECOMP" "$rom" -o "$GEN/$id" "${args[@]}" > "$ROOT/build/gen-$id.log" 2>&1; then
                tail -25 "$ROOT/build/gen-$id.log"
                echo "Recompilation failed for $id (see build/gen-$id.log)" >&2
                exit 1
            fi
            rm -rf "$GEN/$id/runtime" "$GEN/$id/CMakeLists.txt"
            echo "$stamp_src" > "$GEN/$id/.stamp"
            echo "ok ($((SECONDS - t0))s)"
        else
            echo "   [gbrecomp] $id ... cached"
        fi
    done
fi

BUILD="$ROOT/build/cmake"
GAMES_LIST="$(IFS=';'; echo "${GB_GAMES[*]}")"
configure_cmake() {
    cmake -G Ninja -S "$ROOT/src" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
        -DPOKERECOMP_GEN_DIR="$GEN" -DPOKERECOMP_GAMES="$GAMES_LIST" -DGBRT_DIR="$GBR/runtime" >/dev/null
}
if ! configure_cmake 2>/dev/null; then
    rm -rf "$BUILD"
    configure_cmake
fi

TARGETS=(pokerecomp-gen1-3 pokerecomp_hooks pokerecomp_tests)
for g in "${GB_GAMES[@]}"; do TARGETS+=("pokerecomp-$g"); done
ninja -C "$BUILD" "${TARGETS[@]}"

mkdir -p "$DIST/bin" "$DIST/saves"
for ext in "" ".exe"; do
    [[ -f "$BUILD/pokerecomp-gen1-3$ext" ]] && cp "$BUILD/pokerecomp-gen1-3$ext" "$DIST/"
    for g in "${GB_GAMES[@]}"; do
        [[ -f "$BUILD/bin/pokerecomp-$g$ext" ]] && cp "$BUILD/bin/pokerecomp-$g$ext" "$DIST/bin/"
    done
done
if [[ -n "${CMAKE_PREFIX_PATH:-}" && -f "$CMAKE_PREFIX_PATH/bin/SDL2.dll" ]]; then
    cp "$CMAKE_PREFIX_PATH/bin/SDL2.dll" "$DIST/"
fi

# --- 5. Gen 3 (GBA): gba-recomp + gbasolo core -------------------------------
step "5/6" "Building Gen 3 (GBA) core and requested GBA ROM translations"
if [[ ${#GBA_FOUND[@]} -gt 0 || $DISPATCHER_ONLY -eq 1 ]]; then
    if ! command -v cargo >/dev/null; then
        echo "   Rust (cargo) not found; skipping Gen 3 build."
    else
        if ! grep -q "POKERECOMP_SAV_PATH" "$GBAR/crates/recomp/src/play.rs" 2>/dev/null; then
            if ! grep -q "GBA_RECOMP_CACHE" "$GBAR/crates/recomp/src/main.rs" 2>/dev/null; then
                echo "   Applying patches/gba-recomp.patch"
                (cd "$GBAR" && git apply --whitespace=nowarn "$ROOT/patches/gba-recomp.patch")
            fi
        fi
        GBA_DIST="$DIST/gba"
        mkdir -p "$GBA_DIST/roms" "$GBA_DIST/cache"
        export CARGO_TARGET_DIR="$ROOT/build/cargo"
        if [[ -d "$ROOT/toolchain/gcc-compat" ]]; then
            export CARGO_ENCODED_RUSTFLAGS="$(printf -- '-L\x1fnative=%s' "$(cygpath -w "$ROOT/toolchain/gcc-compat" 2>/dev/null || echo "$ROOT/toolchain/gcc-compat")")"
        fi
        echo "   Building gbasolo embeddable core..."
        (cd "$ROOT/src/gba_core" && CARGO_TARGET_DIR="$ROOT/build/cargo-gbasolo" cargo build --release --quiet)
        for lib in gbasolo.dll libgbasolo.so libgbasolo.dylib; do
            [[ -f "$ROOT/build/cargo-gbasolo/release/$lib" ]] && cp "$ROOT/build/cargo-gbasolo/release/$lib" "$GBA_DIST/"
        done
        if [[ ${#GBA_FOUND[@]} -gt 0 || $TOOL_ONLY -eq 1 ]]; then
            echo "   Building gba-recomp translator..."
            # env.sh exports CC=clang (llvm-mingw), which cannot find headers for an MSVC Rust host.
            (cd "$GBAR" && { if rustc -vV | grep -q 'host:.*msvc'; then unset CC CXX; fi; cargo build --release -p recomp --quiet; })
            for bin in recomp.exe recomp; do
                [[ -f "$CARGO_TARGET_DIR/release/$bin" ]] && cp "$CARGO_TARGET_DIR/release/$bin" "$GBA_DIST/"
            done
            export GBA_RECOMP_CACHE="$GBA_DIST/cache"
            RECOMP_BIN="$GBA_DIST/recomp"
            [[ -x "$GBA_DIST/recomp.exe" ]] && RECOMP_BIN="$GBA_DIST/recomp.exe"
            for id in ruby sapphire emerald firered leafgreen; do
                [[ -n "${GBA_FOUND[$id]:-}" ]] || continue
                rom="${GBA_FOUND[$id]}"
                dst="$GBA_DIST/roms/$id.gba"
                cmp -s "$rom" "$dst" 2>/dev/null || cp "$rom" "$dst"
                printf "   [gba-recomp] %-9s ... " "$id"
                t0=$SECONDS
                if "$RECOMP_BIN" prepare "$dst" > "$ROOT/build/gba-$id.log" 2>&1; then
                    echo "ok ($((SECONDS - t0))s)"
                else
                    tail -25 "$ROOT/build/gba-$id.log"
                    echo "GBA translation failed for $id (see build/gba-$id.log)" >&2
                    exit 1
                fi
            done
        fi
    fi
else
    echo "   No Gen 3 ROMs selected."
fi

# --- 6. Optional RetroArch GLSL Shaders --------------------------------------
step "6/6" "RetroArch GLSL Shaders"
GLSL_REV=a35069864b4bf30f8c8e740d57206543fb7e745e
if [[ $NO_SHADERS -eq 1 ]]; then
    echo "   Skipped (--no-shaders)"
elif [[ "$(cat "$DIST/shaders/.revision" 2>/dev/null || true)" != "$GLSL_REV" ]]; then
    echo "   Downloading libretro/glsl-shaders (~27 MB)..."
    mkdir -p "$ROOT/build/_dl"
    zip="$ROOT/build/_dl/glsl-shaders-$GLSL_REV.zip"
    [[ -f "$zip" ]] || curl -fsSL --retry 3 -o "$zip" "https://github.com/libretro/glsl-shaders/archive/$GLSL_REV.zip"
    rm -rf "$ROOT/build/_dl/glsl" && mkdir -p "$ROOT/build/_dl/glsl"
    unzip -q "$zip" -d "$ROOT/build/_dl/glsl"
    mkdir -p "$DIST/shaders"
    cp -r "$ROOT/build/_dl/glsl/glsl-shaders-$GLSL_REV/." "$DIST/shaders/"
    rm -rf "$DIST/shaders/.github" "$DIST/shaders/Makefile" "$DIST/shaders/configure" "$ROOT/build/_dl/glsl"
    echo "$GLSL_REV" > "$DIST/shaders/.revision"
    echo "   Installed $(find "$DIST/shaders" -name '*.glslp' | wc -l) presets"
else
    echo "   Already installed"
fi

if [[ $KEEP -eq 0 ]]; then
    echo "Cleaning intermediate build artifacts..."
    rm -rf "$ROOT/build" "$ROOT/toolchain" "$GBR/build"
fi

echo ""
echo "Done in $(( (SECONDS - START) / 60 ))m $(( (SECONDS - START) % 60 ))s."
echo "Runtime ready at: $DIST"
