"""Merges the kit headers and writes kit.json from CMake's kit-flags.json.

Usage: write_kit_json.py <kit-flags.json> <kit dir> <zig version>
"""
import filecmp
import json
import os
import shutil
import sys

HEADERS = ('.h', '.hpp', '.inc')
WINDOWS_SYSTEM_LIBS = ['kernel32', 'user32', 'gdi32', 'winspool', 'shell32', 'ole32',
                       'oleaut32', 'uuid', 'comdlg32', 'advapi32']
LINUX_SYSTEM_LIBS = ['SDL2', 'm', 'dl', 'pthread']


def merge_headers(src, dst):
    for root, _, files in os.walk(src):
        for name in files:
            if not name.lower().endswith(HEADERS):
                continue
            a = os.path.join(root, name)
            b = os.path.join(dst, os.path.relpath(a, src))
            if os.path.exists(b) and not filecmp.cmp(a, b, shallow=False):
                sys.exit('build_kit: two different headers named ' + os.path.relpath(a, src))
            os.makedirs(os.path.dirname(b), exist_ok=True)
            shutil.copyfile(a, b)


def main():
    flags_path, kit, zig = sys.argv[1:4]
    with open(flags_path, encoding='utf-8') as f:
        flags = json.load(f)
    windows = os.name == 'nt'

    include_dirs = sorted({d for d in flags['includes'].split(';') if d})
    for d in include_dirs:
        if 'sdl2' in d.lower():
            continue  # SDL2 is copied separately (Windows) or comes from the system (Linux)
        # src/runtime keeps its own folder: hook_config.h includes "../runtime/config.h".
        folder = 'runtime' if d.replace('\\', '/').endswith('src/runtime') else 'include'
        merge_headers(d, os.path.join(kit, folder))

    libs = []
    for path in flags['libs']:
        name = os.path.basename(path)
        shutil.copyfile(path, os.path.join(kit, 'lib', name))
        libs.append('lib/' + name)
    if windows:
        libs.append('sdl2/lib/libSDL2.dll.a')

    no_ubsan = ['-fno-sanitize=undefined'] if windows else []
    data = {
        'kit': 1,
        'zig': zig if windows else None,
        'target': 'x86_64-windows-gnu' if windows else None,
        'defines': sorted({d for d in flags['defines'].split(';') if d}),
        'includes': ['include'] + (['sdl2/include/SDL2', 'sdl2/include'] if windows else []),
        # Only the C++ runner: runtime/process.h would hide <process.h> from the C files.
        'runner_includes': ['runtime'],
        # -O0: the translated ROM is hundreds of MB of C, and Zig runs -O1 as -O2 (minutes per
        # file). -g0: Zig emits debug info by default.
        'game_cflags': ['-O0', '-g0', '-w', '-DNDEBUG'] + no_ubsan,
        'runner_cflags': ['-O3', '-g0', '-DNDEBUG', '-w', '-std=gnu++20'] + no_ubsan,
        'libs': libs,
        'system_libs': WINDOWS_SYSTEM_LIBS if windows else LINUX_SYSTEM_LIBS,
        'ldflags': ['-static', '-s', '-Wl,--gc-sections', '-mwindows'] if windows else ['-Wl,--gc-sections'],
    }
    with open(os.path.join(kit, 'kit.json'), 'w', encoding='utf-8') as f:
        json.dump(data, f, indent=1)


if __name__ == '__main__':
    main()
