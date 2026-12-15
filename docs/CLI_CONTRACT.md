# CLI, Build & Save Contract (`omnicapsule-gen1-3`)

This document is the formal black-box interface contract for external launchers (such as **PokeLauncher**) and save managers (**OpenHome**, **PKHeX.Core**) integrating `omnicapsule-gen1-3`.

- **Version:** `0.1.0`
- **License:** MIT (see `../LICENSE` and `../CREDITS.md`)
- **Supported Titles (11):**
  - **Gen 1 (GB / `gb-recompiled`):** `red`, `blue`, `yellow` (USA/EUR)
  - **Gen 2 (GBC / `gb-recompiled`):** `gold`, `silver`, `crystal` (USA/EUR)
  - **Gen 3 (GBA / `gba-recomp` + HLE BIOS):** `ruby`, `sapphire`, `emerald`, `firered`, `leafgreen` (USA/EUR)

---

## 1. Per-Game / Subset Build Interface

Each Gen 1–2 title compiles into its own standalone binary (`bin/omnicapsule-<game_id>[.exe]`), sharing precompiled static libraries (`libgbrt`, `libomnicapsule_runtime`, `libomnicapsule_hooks`). Each Gen 3 title compiles into its own per-ROM cached translation library (`gba/cache/t5/<sha256>.{dll,so,dylib}`). Adding or rebuilding one ROM never forces a monolithic multi-game relink.

### Windows (`build.ps1`)
```powershell
# Single ROM file
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Rom "<path\to\rom.gb|gbc|gba>" [-NoShaders] [-Dist "<out_dir>"]

# Specific subset staged in Roms/
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Games "red,crystal,emerald" [-NoShaders]

# Dispatcher + gbasolo core only (no ROMs)
powershell -ExecutionPolicy Bypass -File .\build.ps1 -DispatcherOnly -NoShaders
```

### Linux / macOS / Git Bash (`scripts/build.sh`)
```bash
./scripts/build.sh --rom /path/to/rom.gbc [--no-shaders] [--dist <out_dir>]
./scripts/build.sh --games red,crystal,emerald [--no-shaders]
./scripts/build.sh --dispatcher-only --no-shaders
```

### Distribution Layout (`<dist_dir>`, default `dist/omnicapsule-gen1-3/`)
- `omnicapsule-gen1-3[.exe]` — Unified headless CLI dispatcher & Gen 3 SDL2/OpenGL-shader runner
- `SDL2.dll` (Windows)
- `bin/omnicapsule-<game_id>[.exe]` — Independent per-game Gen 1–2 executables
- `gba/gbasolo.{dll,so,dylib}` — Embeddable Gen 3 core (`gba-recomp` + HLE BIOS + hooks)
- `gba/recomp[.exe]` — Gen 3 translator & optional fallback window
- `gba/cache/t5/<sha256>.{dll,so,dylib}` — Per-ROM cached native Gen 3 translations
- `gba/roms/<game_id>.gba` — Staged Gen 3 ROMs (optional when `--rom` is passed at launch)
- `shaders/` — Optional RetroArch GLSL shader pack (omitted with `--no-shaders`)

---

## 2. Headless Launch CLI

```bash
<dist_dir>/omnicapsule-gen1-3[.exe] --game <game_id> --save-dir <dir> [options]
```

| Flag | Values / Default | Description |
| --- | --- | --- |
| `--game <id>` | Required (`red`..`leafgreen`) | Target game ID (`fire-red` / `leaf-green` aliases accepted) |
| `--save-dir <dir>` | Default: `<dist_dir>/saves` | Canonical directory containing `<game_id>.sav` |
| `--rom <path>` | Optional | Explicit ROM path (avoids staging Gen 3 `.gba` ROMs) |
| `--config <file.json>` | Optional | JSON config file (CLI flags always take precedence) |
| `--shader <preset>` | Default: `""` (none) | RetroArch `.glslp` preset relative to `shaders/` |
| `--shaders-dir <dir>` | Optional | Override shaders root directory |
| `--scale <1..8>` | Default: `4` | Integer window scale |
| `--fullscreen` / `--windowed` | Default: windowed | Toggle borderless fullscreen |
| `--volume <0..100>` | Default: `100` | Audio volume percentage |
| `--qol <flags>` | Comma-separated | Toggle QoL hooks (see table below) |
| `--shiny-rate <N>` | Default: `0` (vanilla `1/8192`) | Override wild shiny rate to `1/N` |
| `--no-pc-rtc` / `--pc-rtc` | Default: `--pc-rtc` | Enable/disable host wall-clock RTC sync |
| `--gba-recomp-window` | Default: off | Use upstream `gba-recomp` winit/wgpu window instead of SDL2/shader shell |
| `--list-games` | — | Print tab-separated `id`, `title`, `gb|gba`, `ready|not_built` for all 11 games |
| `--version` / `--help` | — | Print version or help text and exit `0` |

**Direct Per-Game Gen 1–2 Invocation:**
`<dist_dir>/bin/omnicapsule-<game_id>[.exe] --save-dir <dir> [options]`

**Exit Codes:**
- `0`: Clean exit
- `1`: Missing per-game binary / ROM or runtime initialization failure
- `2`: Invalid CLI flags or malformed JSON config

### QoL Hook Flags (`--qol` and JSON `"qol"`)

| Flag | Default | Scope | Behavior |
| --- | --- | --- | --- |
| `solo_trade` | **ON** | Gen 1–3 | Direct in-place solo trade evolution at the Cable Club receptionist |
| `pc_rtc` | **ON** | Gen 2–3 | Host wall-clock synced RTC (auto-seeds Gen 2 MBC3 RTC on fresh/imported `.sav`) |
| `sound_pace` | **ON** | Gen 1–2 | Keeps music/SFX at real-time pitch during fast-forward |
| `field_hm` | OFF | Gen 1 | Context-sensitive A-button Cut/Surf/Strength in the overworld |
| `caught_indicator` | OFF | Gen 1–2 | Shows a Poké Ball icon on the wild battle HUD if species is owned |
| `starters_events` | OFF | Gen 1–3 | Extra starter gifts, Gen 1 Mew/Marina & side events, Gen 2 Celebi |
| `gym_rematches` | OFF | Gen 1–3 | Repeatable scaled gym leader rematches |
| `box_switch` | OFF | Gen 1–2 | Prompt to switch PC boxes when throwing a Poké Ball with a full box |
| `autosave` | OFF | Gen 1–3 | Automatic save on map transition |
| `extended_boxes` | OFF | Gen 1 | Enables Gen 1 `.boxes` sidecar (boxes 13–19); kept OFF by default for pure 32 KB saves |

Special `--qol` tokens:
- `all` — enables QoL flags **except** `extended_boxes` (so Gen 1 saves remain standard 32 KB `.sav`).
- `none` / `vanilla` — disables all gameplay hooks and resets `shiny_rate` to `0`.
- `-<flag>` or `no_<flag>` — disables a specific flag (e.g. `--qol all,-gym_rematches`).

### JSON Config Schema (`--config <path.json>`)

```json
{
  "game": "crystal",
  "save_dir": "/path/to/saves/crystal",
  "rom": "",
  "shader": "handheld/lcd3x.glslp",
  "shaders_dir": "",
  "scale": 4,
  "fullscreen": false,
  "volume": 100,
  "qol": {
    "solo_trade": true,
    "pc_rtc": true,
    "sound_pace": true,
    "field_hm": false,
    "caught_indicator": false,
    "starters_events": false,
    "gym_rematches": false,
    "box_switch": false,
    "autosave": false,
    "extended_boxes": false,
    "shiny_rate": 0
  }
}
```

---

## 3. Save File Contract (OpenHome & PKHeX.Core Compatible)

- **Gen 1–2:** `<save_dir>/<game_id>.sav` — raw **32 KB** battery SRAM save.
  - Optional `<save_dir>/<game_id>.rtc` for Gen 2 MBC3 RTC persistence (if absent, auto-seeded from host `localtime()` when `pc_rtc` is enabled).
  - `<save_dir>/<game_id>.boxes` is **never created or read** unless `extended_boxes` is explicitly enabled.
- **Gen 3:** `<save_dir>/<game_id>.sav` — raw **128 KB** Flash battery save (atomic temp-file write + rename). GBA ROMs are never copied into `--save-dir`.
- **Zero Proprietary Vault Files:** Never creates `home.dat`, `exchange.dat`, or `settings.ini` inside `--save-dir`.
