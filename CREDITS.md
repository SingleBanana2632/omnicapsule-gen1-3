# Credits & Upstream Attribution

`omnicapsule-gen1-3` is a stripped-down, headless CLI-first static recompilation
runtime for Generation 1–3 Pokémon titles, derived from permissively licensed
upstream open-source projects. No copyrighted ROMs, BIOS dumps, or game assets
are included in this repository.

## Core Upstream Projects

### GB-Solo-Legacy
- **Repository:** https://github.com/starlyner-boop/GB-Solo-Legacy
- **Copyright:** Copyright (c) 2026 starlyner-boop
- **License:** MIT License
- **Used for:** Base Gen 1–3 native hook architecture (`src/hooks/`), RetroArch
  GLSL multi-pass shader pipeline (`src/runtime/shader.*`), embedded SDL2 GBA
  player shell (`src/runtime/gba_player.*` + `src/gba_core/`), `gb-recompiled`
  and `gba-recomp` integration patches, and portable build scripts.
- **Modifications:** Stripped the built-in desktop launcher GUI, Legacy Home
  (`home.dat`), WebDAV cloud client, and Android APK packaging; modularized
  per-game builds; added unified headless CLI + JSON config; converted solo
  trade hooks to direct in-place trade evolution with opt-in QoL flags and
  standard raw `.sav` output.

### gb-recompiled
- **Repository:** https://github.com/arcanite24/gb-recompiled
- **Copyright:** Copyright (c) 2026 arcanite24
- **License:** MIT License
- **Used for:** Game Boy / Game Boy Color (LR35902) static recompiler
  (`gbrecomp`) and C/SDL2 native runtime (`gbrt`).

### gba-recomp
- **Repository:** https://github.com/JRickey/gba-recomp
- **Copyright:** Copyright (c) 2026 JRickey
- **License:** Dual-licensed under MIT License and Apache License, Version 2.0
  (used under the MIT License option; both upstream license files are preserved
  in `third_party/gba-recomp/`).
- **Used for:** Game Boy Advance (ARM7TDMI / Thumb) static recompiler, HLE BIOS,
  audio/video core (`gba-core`), and host wall-clock RTC (`hostclock.rs`).

## Supporting Libraries & Data

### pret Disassembly Symbol Maps
- **Repositories:** https://github.com/pret (`pokered`, `pokeyellow`,
  `pokegold`, `pokesilver`, `pokecrystal`, `pokeruby`, `pokeemerald`,
  `pokefirered`)
- **Used for:** Function and WRAM/SRAM address symbol maps (`third_party/pret/*.sym`,
  `src/hooks/solo_symbols*.inc`) enabling version-accurate native hooks.

### stb_image
- **Author:** Sean Barrett
- **License:** Dual-licensed under MIT License and Public Domain (Unlicense)
- **Used for:** Loading PNG LUT textures for RetroArch GLSL shader presets.

### Dear ImGui (via `gb-recompiled`)
- **Author:** Omar Cornut
- **License:** MIT License
- **Used for:** Minimal in-game pause/runtime overlay menu.

### SDL2
- **Repository:** https://github.com/libsdl-org/SDL
- **License:** zlib License
- **Used for:** Cross-platform windowing, OpenGL context, audio output, and
  keyboard/gamepad input.

### RetroArch GLSL Shaders (Optional Build Download)
- **Repository:** https://github.com/libretro/glsl-shaders
- **License:** Various open-source licenses (GPL / MIT / BSD / CC0 — each
  downloaded `.glsl` / `.glslp` file retains its original license header).
- **Used for:** Optional CRT/LCD/upscaling shaders downloaded at build time into
  `dist/shaders/` (skippable with `--no-shaders`).

