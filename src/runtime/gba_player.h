/*
 * omnicapsule-gen1-3 — Desktop SDL2 + OpenGL Shader GBA player shell.
 * Drives libgbasolo (gba-recomp + HLE BIOS + Gen 3 solo hooks) frame-by-frame.
 * Derived from GB-Solo-Legacy (MIT, Copyright (c) 2026 starlyner-boop).
 */
#pragma once

#include "config.h"

#include <cstdint>
#include <string>
#include <vector>

namespace omnicapsule {

struct GbaLaunch {
    std::string game_id;
    std::string title;
    std::vector<uint8_t> rom;
    std::string sav_path;    /* <save_dir>/<game_id>.sav (128 KB raw battery save) */
    std::string save_dir;
    std::string core_lib;    /* gbasolo.dll / libgbasolo.so */
    std::string native_lib;  /* cached gba-recomp translation dylib */
};

/* Runs the GBA game until window close or Quit. Returns false + error on failure. */
bool gba_player_run(const GbaLaunch& g, const RuntimeConfig& cfg, std::string* error);

}  // namespace omnicapsule

