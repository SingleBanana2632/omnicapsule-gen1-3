# Upstream Sync Guide (`GB-Solo-Legacy`, `gb-recompiled`, `gba-recomp`)

This document tracks the exact upstream revisions `omnicapsule-gen1-3` is derived from and how to triage/port future upstream updates cleanly without re-introducing stripped launcher/cloud/Android code.

---

## Pinned Upstream Baselines

| Project | Repository | Synced Revision | Notes |
| --- | --- | --- | --- |
| **GB-Solo-Legacy** | `https://github.com/starlyner-boop/GB-Solo-Legacy` | `b20af45` (`v1.0.11`) | Base hooks (`src/hooks/`), shader pipeline (`src/runtime/shader.*`), GBA player (`src/runtime/gba_player.*`), and patch foundations |
| **gb-recompiled** | `https://github.com/arcanite24/gb-recompiled` | `9150f87d82fa98abcb6ea22329170463f9702eb8` | Submodule `third_party/gb-recompiled` + `patches/gb-recompiled.patch` |
| **gba-recomp** | `https://github.com/JRickey/gba-recomp` | `de4edf59b872d887046d6a3b005e2df551b6d44c` (`v0.4`) | Submodule `third_party/gba-recomp` + `patches/gba-recomp.patch` |

---

## 1. Checking `GB-Solo-Legacy` for Relevant Changes

From a local `GB-Solo-Legacy` clone, fetch upstream and inspect only the paths that overlap with `omnicapsule-gen1-3`:

```bash
git fetch origin
git log b20af45..origin/main --oneline -- \
  src/solo/ \
  src/launcher/shader.h src/launcher/shader.cpp \
  src/launcher/gba_player.h src/launcher/gba_player.cpp \
  patches/ third_party/
```

### Triage Rules

- **Always ignore (intentionally stripped):**
  - `android/`, `scripts/build_android.sh`, `scripts/setup_android.sh`
  - `Install.cmd`, `Installer.ps1`, `installer.ini`, `assets/launcher/`
  - `src/launcher/{launcher_main,exchange_room,legacy_home,cloud,http,http_win,confirm,settings,ui}.*`
  - `src/solo/{solo_home,solo_convert,solo_dexsync,solo_store}.*`
- **Port selectively:**
  - **Shader / GBA player fixes** (`src/launcher/shader.*`, `src/launcher/gba_player.*`) → port into `src/runtime/shader.*` and `src/runtime/gba_player.*`, preserving desktop-only OpenGL and `OMNICAPSULE_SHADERS_DIR` lookup.
  - **Gen 1–2 in-game hook fixes or new QoL** (`src/solo/*.cpp`) → port into `src/hooks/`:
    - Keep `solo_npc.cpp` and `solo_npc2.cpp` on **direct in-place solo trade evolution** (`solo_trade_evo.*`, no `exchange.dat`).
    - Gate every new gameplay-modifying hook behind `hooks_config()` (`src/hooks/hook_config.*` + `src/runtime/config.*`) so it remains opt-in.
    - Keep Gen 1 `.boxes` (`solo_boxes1.cpp`) **off by default** (`extended_boxes = false`).
  - **Gen 3 hook updates** (`solo_trade.rs` inside `patches/gba-recomp.patch`) → apply selectively while keeping direct in-place Gen 3 solo trade evolution, `OMNICAPSULE_SAV_PATH`, and `OMNICAPSULE_QOL_*` opt-in gating.

---

## 2. Updating Submodules & Re-Exporting Patches

When bumping `third_party/gb-recompiled` or `third_party/gba-recomp`:

1. Update the submodule checkout to the target commit.
2. Apply the existing patch (`git apply --3way` or manual rebase) inside the submodule:
   - `patches/gb-recompiled.patch`
   - `patches/gba-recomp.patch`
3. Re-export the clean patch using `git diff --binary --output=...` (for `gba-recomp`, stage untracked `crates/recomp/src/solo_trade.rs` with `git add -N` before diffing, then `git reset -- crates/recomp/src/solo_trade.rs`).
4. Reset the submodules back to pristine upstream HEADs and verify clean application:
   ```bash
   git -C third_party/gb-recompiled apply --check --whitespace=nowarn ../../patches/gb-recompiled.patch
   git -C third_party/gba-recomp apply --check --whitespace=nowarn ../../patches/gba-recomp.patch
   ```

---

## 3. Verification & Recording the Sync

Before committing an upstream sync:

1. Run `.\build.ps1 -DispatcherOnly -NoShaders` (or `./scripts/build.sh --dispatcher-only --no-shaders`).
2. Run `build/cmake/omnicapsule_tests[.exe]` and confirm all checks pass.
3. Run `cargo check --manifest-path third_party/gba-recomp/Cargo.toml -p recomp`.
4. Reset the two submodules to pristine HEAD before committing.
5. Update the **Synced Revision** table at the top of this file (and `CREDITS.md` if any new upstream component/license was added).
