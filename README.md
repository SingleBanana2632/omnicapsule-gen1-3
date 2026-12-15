# omnicapsule-gen1-3

A clean, stripped-down, MIT-licensed **headless Gen 1–3 static recompilation runtime** derived from [`starlyner-boop/GB-Solo-Legacy`](https://github.com/starlyner-boop/GB-Solo-Legacy) (MIT), [`arcanite24/gb-recompiled`](https://github.com/arcanite24/gb-recompiled) (MIT), and [`JRickey/gba-recomp`](https://github.com/JRickey/gba-recomp) (MIT / Apache-2.0).

Designed as a pure CLI-driven native game runtime for external launchers such as **PokeLauncher** and cross-gen save tools such as **OpenHome** and **PKHeX.Core** — with all built-in launcher GUI, Legacy Home (`home.dat`), WebDAV cloud sync, and Android APK packaging removed.

## Supported Titles (11)

- **Gen 1 (GB / `gb-recompiled`):** `red`, `blue`, `yellow`
- **Gen 2 (GBC / `gb-recompiled`):** `gold`, `silver`, `crystal`
- **Gen 3 (GBA / `gba-recomp` + HLE BIOS):** `ruby`, `sapphire`, `emerald`, `firered`, `leafgreen`

> **No ROMs included.** Supply your own legally dumped USA/Europe ROM files at build time.

## Key Features

- **Per-Game Build Ergonomics (No 11-Game Monolithic Relink):**
  - Gen 1–2 games compile into independent per-game executables (`dist/omnicapsule-gen1-3/bin/omnicapsule-<game>`), sharing precompiled `gbrt`, `omnicapsule_runtime`, and `omnicapsule_hooks` static libraries.
  - Gen 3 games compile into per-ROM cached translation libraries (`dist/omnicapsule-gen1-3/gba/cache/t5/<sha256>.dll|so`) played by `omnicapsule-gen1-3` via `gba/gbasolo`.
  - Build a single ROM, a subset, or a whole `Roms/` directory incrementally.
- **Standard Raw Battery Saves (OpenHome & PKHeX.Core Compatible):**
  - Gen 1–2: standard 32 KB `<save_dir>/<game_id>.sav` (Gen 1 extended `.boxes` sidecar is **off by default** and opt-in via `--qol +extended_boxes`).
  - Gen 3: standard 128 KB `<save_dir>/<game_id>.sav` (GBA ROMs are never copied into `--save-dir`).
  - Zero `home.dat` or `exchange.dat` clutter in `--save-dir`.
- **Direct In-Place Solo Trade Evolutions (Gen 1–3):**
  - Talking to the Cable Club trade receptionist (`CableClubNPC` in Gen 1, `SetBitsForLinkTradeRequest` in Gen 2, trade attendant in Gen 3) evolves trade-evolution Pokémon directly in-place (checking ROM evolution tables, held items, Everstone, recalculating stats, updating Pokédex flags, and saving cleanly to `.sav`).
- **PC-Synced RTC:**
  - Gen 2 MBC3 RTC advances by host wall-clock delta and auto-seeds from host `localtime()` on fresh/imported `.sav` files.
  - Gen 3 Seiko S-3511A RTC syncs natively to host local time (`hostclock::now_local()`).
- **Opt-In QoL Hooks & RetroArch GLSL Shaders:**
  - Every gameplay-modifying hook is configurable via `--qol` or `--config <file.json>`.
  - Full multi-pass RetroArch `.glslp` shader support via desktop OpenGL for both Gen 1–2 and Gen 3.

## Building

### Windows (PowerShell)

```powershell
# Build a single game from a ROM path (auto-fetches portable toolchain on first run)
.\build.ps1 -Rom "C:\Roms\PokemonRed.gb" -NoShaders

# Build a specific subset from Roms/
.\build.ps1 -Games "red,crystal,emerald"

# Build only the unified CLI dispatcher + gbasolo core (no ROMs yet)
.\build.ps1 -DispatcherOnly -NoShaders
```

### Linux / macOS / MSYS2 / Git Bash

```bash
# Single ROM or subset
./scripts/build.sh --rom /path/to/PokemonCrystal.gbc
./scripts/build.sh --games red,gold,emerald --no-shaders

# Batch build all ROMs placed in ./Roms/
./scripts/build.sh
```

## Headless CLI Usage

```bash
omnicapsule-gen1-3 --game <game_id> --save-dir <dir> [options]
```

| Flag | Description |
| --- | --- |
| `--game <id>` | Game ID (`red`, `blue`, `yellow`, `gold`, `silver`, `crystal`, `ruby`, `sapphire`, `emerald`, `firered`, `leafgreen`) |
| `--save-dir <dir>` | Canonical directory containing `<game_id>.sav` |
| `--rom <path>` | Explicit ROM path override (useful for Gen 3 so ROMs stay outside `--save-dir`) |
| `--config <file.json>` | Load runtime/QoL settings from JSON (CLI flags override JSON) |
| `--shader <preset>` | RetroArch GLSL preset relative to `shaders/` (e.g. `handheld/lcd3x.glslp`) |
| `--shaders-dir <dir>` | Override shaders directory path |
| `--scale <1..8>` | Integer window scale (default: `4`) |
| `--fullscreen` / `--windowed` | Toggle borderless fullscreen |
| `--volume <0..100>` | Output volume percentage (default: `100`) |
| `--qol <flags>` | Comma-separated QoL flags (`solo_trade`, `pc_rtc`, `sound_pace`, `field_hm`, `caught_indicator`, `starters_events`, `gym_rematches`, `box_switch`, `autosave`, `extended_boxes`, `all`, `none`, or `-<flag>`) |
| `--shiny-rate <N>` | Wild shiny rate `1/N` (`0` = vanilla 1/8192) |
| `--no-pc-rtc` | Disable host wall-clock RTC sync |
| `--gba-recomp-window` | Use upstream `gba-recomp` winit/wgpu window instead of SDL2/shader shell |
| `--list-games` | Print supported games and build readiness |
| `--version` / `--help` | Print version or CLI usage |

### Example JSON Config (`config.json`)

```json
{
  "shader": "handheld/lcd3x.glslp",
  "scale": 4,
  "fullscreen": false,
  "volume": 100,
  "qol": {
    "solo_trade": true,
    "pc_rtc": true,
    "sound_pace": true,
    "field_hm": true,
    "caught_indicator": true,
    "starters_events": false,
    "gym_rematches": false,
    "box_switch": false,
    "autosave": false,
    "extended_boxes": false,
    "shiny_rate": 0
  }
}
```

## Upstream updates

Dependabot opens a weekly pull request when a submodule (`gb-recompiled`, `gba-recomp`) moves upstream. CI builds it with `patches/*.patch` applied. Green: merge it (that push to `main` publishes a new release build). Red: refresh the failing patch, push to the PR branch, and merge when green.

## Documentation

- [docs/CLI_CONTRACT.md](docs/CLI_CONTRACT.md) — Formal build, headless CLI, JSON config, QoL flag, and canonical `.sav` contract for external launchers (`PokeLauncher`, `OpenHome`, `PKHeX.Core`).
- [docs/UPSTREAM_SYNC.md](docs/UPSTREAM_SYNC.md) — Pinned upstream SHAs (`GB-Solo-Legacy`, `gb-recompiled`, `gba-recomp`) and procedure for triaging/porting upstream updates.

## License & Attribution

Licensed under the **MIT License** — see [LICENSE](LICENSE) and [CREDITS.md](CREDITS.md) for complete upstream attribution (`GB-Solo-Legacy`, `gb-recompiled`, `gba-recomp`, `pret`, `stb_image`, `Dear ImGui`, `SDL2`).

## Release game kit

Each release also carries what is needed to build a game on the user's PC without this
source tree: `omnicapsule-build --rom <rom> --dist <release folder> [--cc-dir <dir with zig>]`,
with `kit/` (recipe files, headers, prebuilt libraries, `gbrecomp`). On Windows it needs
only Zig 0.13.0; on Linux the system `cc`/`c++` and SDL2. CI builds it with
`scripts/build_kit.sh`.

