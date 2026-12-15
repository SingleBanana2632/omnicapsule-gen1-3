#!/usr/bin/env bash
# Checks the game kit inside <dist>/kit (built by scripts/build_kit.sh).
set -euo pipefail
[[ $# -eq 1 ]] || { echo "usage: test_build_kit.sh <dist>" >&2; exit 2; }
dist="$1"; command -v cygpath >/dev/null && dist="$(cygpath -m "$dist")"
PY="$(command -v python3 || command -v python)"
"$PY" -c "" 2>/dev/null || PY="$(command -v python)"
"$PY" - "$dist" <<'PY'
import json, os, sys
dist = sys.argv[1]; kit = os.path.join(dist, 'kit')
def need(p):
    if not os.path.exists(os.path.join(kit, p)): sys.exit('FAIL: missing kit/' + p)
need('kit.json')
k = json.load(open(os.path.join(kit, 'kit.json'), encoding='utf-8'))
win = os.name == 'nt'
want = ('0.13.0', 'x86_64-windows-gnu') if win else (None, None)
if (k.get('zig'), k.get('target')) != want: sys.exit(f"FAIL: zig/target {k.get('zig')} {k.get('target')}")
for d in ('GB_HAS_SDL2', 'GBRT_ENABLE_NATIVE_PATCHES', 'OMNICAPSULE_HAS_SDL2'):
    if d not in k['defines']: sys.exit('FAIL: missing define ' + d)
# Generated game code is huge: optimizing it or emitting debug info takes tens of minutes.
for f in ('-O0', '-g0'):
    if f not in k['game_cflags']: sys.exit('FAIL: game_cflags lacks ' + f)
if not k['libs']: sys.exit('FAIL: no libs')
for lib in k['libs']:
    need(lib)
for f in ('include/gbrt.h', 'runtime/config.h', 'include/hook_config.h', 'include/imgui.h',
          'include/platform_sdl.h', 'src/gb_runner_main.cpp', 'recipes/crystal/args.txt'):
    need(f)
need('gbrecomp.exe' if win else 'gbrecomp')
# gbrecomp refuses to run without these; on a user's PC there is no source tree to find them in.
for f in ('snapshot/include/gbrt.h', 'snapshot/src/gbrt.c', 'snapshot/vendor/imgui/imgui.cpp'):
    need(f)
if win:
    exe = open(os.path.join(kit, 'gbrecomp.exe'), 'rb').read()
    for dll in (b'libc++.dll', b'libunwind.dll'):
        if dll in exe: sys.exit('FAIL: gbrecomp.exe needs ' + dll.decode())
    for f in ('sdl2/include/SDL2/SDL.h', 'sdl2/lib/libSDL2.dll.a', 'sdl2/lib/libSDL2main.a'):
        need(f)
# hook_config.h includes "../runtime/config.h": it must resolve, and to the only copy.
# runtime/process.h would hide the CRT's <process.h> from the C files, so only the runner sees it.
if k.get('runner_includes') != ['runtime'] or 'runtime' in k['includes']:
    sys.exit('FAIL: runtime must be a runner-only include')
if os.path.exists(os.path.join(kit, 'include', 'config.h')): sys.exit('FAIL: second copy of config.h')
print('test_build_kit: PASS')
PY
