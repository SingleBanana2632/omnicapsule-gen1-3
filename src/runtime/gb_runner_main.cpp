/*
 * pokerecomp-gen1-3 — Per-game Gen 1-2 native executable entrypoint.
 *
 * Each Gen 1-2 game compiles into its own standalone binary (bin/pokerecomp-<id>)
 * linking ONLY that game's statically recompiled objects plus the shared
 * gbrt/runtime/hooks libraries — avoiding a full multi-game relink whenever
 * a single ROM is added or rebuilt.
 *
 * Compile definitions required:
 *   POKERECOMP_GAME_ID_STR   e.g. "red"
 *   POKERECOMP_GAME_ENUM     e.g. solo::GAME_RED
 *   POKERECOMP_GAME_PREFIX   e.g. red
 */
#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "config.h"
#include "hook_config.h"
#include "imgui.h"
#include "platform_sdl.h"
#include "shader.h"
#include "solo_gen1.h"
#include "solo_store.h"
#include "version.h"

#define PC_CAT2(a, b) a##b
#define PC_CAT(a, b) PC_CAT2(a, b)
#define PC_STR2(x) #x
#define PC_STR(x) PC_STR2(x)
#ifndef POKERECOMP_GAME_ID_STR
#define POKERECOMP_GAME_ID_STR PC_STR(POKERECOMP_GAME_PREFIX)
#endif

extern "C" {
#include "gbrt.h"
int PC_CAT(POKERECOMP_GAME_PREFIX, _main)(int argc, char* argv[]);
void PC_CAT(POKERECOMP_GAME_PREFIX, __gb_dispatch)(GBContext* ctx, uint16_t addr);
void PC_CAT(POKERECOMP_GAME_PREFIX, __gb_dispatch_call)(GBContext* ctx, uint16_t addr);
}

namespace fs = std::filesystem;

extern "C" void gb_dispatch(GBContext* ctx, uint16_t addr) {
    PC_CAT(POKERECOMP_GAME_PREFIX, __gb_dispatch)(ctx, addr);
}

extern "C" void gb_dispatch_call(GBContext* ctx, uint16_t addr) {
    PC_CAT(POKERECOMP_GAME_PREFIX, __gb_dispatch_call)(ctx, addr);
}

namespace {

bool present_hook(SDL_Renderer* renderer, const void* pixels, int pitch, int w, int h, const SDL_Rect* viewport) {
    return !solo::shader::selected().empty() && solo_shader_present_argb(renderer, pixels, pitch, w, h, viewport);
}

void autosave_overlay(uint32_t* px, int stride, int w, int h) {
    solo::autosave_draw_icon(px, stride, w, h);
}

void runtime_menu_extra(void) {
    bool on = solo::autosave_enabled();
    if (ImGui::Checkbox("Auto-save on map change", &on)) {
        solo::autosave_set(on);
    }
}

std::string default_save_dir() {
    char* base = SDL_GetBasePath();
    fs::path dir = base ? fs::path(base) : fs::current_path();
    if (base) SDL_free(base);
    /* If running from <dist>/bin/pokerecomp-<game>, default saves live at <dist>/saves */
    if (dir.filename() == "bin" || (dir.filename().empty() && dir.parent_path().filename() == "bin")) {
        dir = dir.filename().empty() ? dir.parent_path().parent_path() : dir.parent_path();
    }
    dir /= "saves";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.lexically_normal().string();
}

}  // namespace

int main(int argc, char* argv[]) {
#if defined(_WIN32)
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif

    pokerecomp::RuntimeConfig cfg;
    std::string err;
    if (!pokerecomp::config_parse_cli(argc, argv, &cfg, &err)) {
        fprintf(stderr, "[pokerecomp] %s\n", err.c_str());
        return 2;
    }
    if (cfg.show_version) {
        printf("%s-%s %s\n", POKERECOMP_NAME, POKERECOMP_GAME_ID_STR, POKERECOMP_VERSION);
        return 0;
    }
    if (cfg.show_help) {
        pokerecomp::config_print_help(argv[0]);
        return 0;
    }
    if (cfg.list_games) {
        printf("%s\t%s\n", POKERECOMP_GAME_ID_STR, pokerecomp::game_display_title(POKERECOMP_GAME_ID_STR));
        return 0;
    }

    if (!cfg.game_id.empty() && cfg.game_id != POKERECOMP_GAME_ID_STR) {
        fprintf(stderr, "[pokerecomp] This binary is built for '%s', not '%s'. Use pokerecomp-gen1-3 --game %s.\n",
                POKERECOMP_GAME_ID_STR, cfg.game_id.c_str(), cfg.game_id.c_str());
        return 2;
    }
    cfg.game_id = POKERECOMP_GAME_ID_STR;

    if (cfg.save_dir.empty()) cfg.save_dir = default_save_dir();
    std::error_code ec;
    fs::create_directories(cfg.save_dir, ec);

    pokerecomp::config_apply_runtime_env(cfg, false);
    solo::set_save_dir(cfg.save_dir);
    solo::hooks_set_config(cfg.qol);
    solo::autosave_init(cfg.qol.autosave);
    solo::shader::select(cfg.shader);

    /* Forward --save-dir plus any gbrt-specific passthrough flags. */
    std::vector<std::string> storage;
    storage.push_back(argv[0]);
    storage.push_back("--save-dir");
    storage.push_back(cfg.save_dir);
    for (const std::string& p : cfg.passthrough_args) storage.push_back(p);

    std::vector<char*> fwd;
    fwd.reserve(storage.size() + 1);
    for (auto& s : storage) fwd.push_back(s.data());
    fwd.push_back(nullptr);

    gb_platform_set_launcher_return_enabled(false);
    gb_platform_set_present_hook(present_hook);
    gb_platform_set_frame_overlay_hook(autosave_overlay);
    gb_platform_set_menu_extra_hook(runtime_menu_extra);

    fprintf(stderr, "[pokerecomp] Launching %s (save-dir: %s, solo_trade=%d, pc_rtc=%d, extended_boxes=%d)\n",
            pokerecomp::game_display_title(cfg.game_id), cfg.save_dir.c_str(), cfg.qol.solo_trade ? 1 : 0,
            cfg.qol.pc_rtc ? 1 : 0, cfg.qol.extended_boxes ? 1 : 0);

    const int rc = PC_CAT(POKERECOMP_GAME_PREFIX, _main)((int)fwd.size() - 1, fwd.data());

    gb_platform_set_present_hook(nullptr);
    gb_platform_set_frame_overlay_hook(nullptr);
    gb_platform_set_menu_extra_hook(nullptr);
    solo::shader::reset();
    return rc;
}
