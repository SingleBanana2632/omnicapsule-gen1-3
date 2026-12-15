/*
 * omnicapsule-gen1-3 — Unified Headless CLI Dispatcher & Gen 3 GBA Shell.
 *
 * Routes:
 *   - Gen 1-2 (red, blue, yellow, gold, silver, crystal):
 *       Dispatches to standalone per-game binary bin/omnicapsule-<id>[.exe].
 *   - Gen 3 (ruby, sapphire, emerald, firered, leafgreen):
 *       Runs directly via embedded SDL2/OpenGL-shader GBA shell (gba/gbasolo)
 *       with standard 128 KB raw battery <save_dir>/<id>.sav output, or falls
 *       back to gba/recomp[.exe] play with OMNICAPSULE_SAV_PATH.
 */
#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include "gba_player.h"
#include "process.h"
#include "version.h"

namespace fs = std::filesystem;

namespace {

fs::path exe_dir() {
    char* base = SDL_GetBasePath();
    fs::path p = base ? fs::path(base) : fs::current_path();
    if (base) SDL_free(base);
    return p.lexically_normal();
}

std::string exe_ext() {
#if defined(_WIN32)
    return ".exe";
#else
    return "";
#endif
}

std::string dylib_ext() {
#if defined(_WIN32)
    return ".dll";
#elif defined(__APPLE__)
    return ".dylib";
#else
    return ".so";
#endif
}

std::string core_lib_name() {
#if defined(_WIN32)
    return "gbasolo.dll";
#elif defined(__APPLE__)
    return "libgbasolo.dylib";
#else
    return "libgbasolo.so";
#endif
}

std::string sha256_hex(const std::vector<uint8_t>& data) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
    };
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<uint8_t> m(data);
    const uint64_t bits = (uint64_t)data.size() * 8u;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back((uint8_t)(bits >> (i * 8)));
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = ((uint32_t)m[off + i * 4] << 24) | ((uint32_t)m[off + i * 4 + 1] << 16) |
                   ((uint32_t)m[off + i * 4 + 2] << 8) | m[off + i * 4 + 3];
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t t1 = hh + S1 + ((e & f) ^ (~e & g)) + K[i] + w[i];
            const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t t2 = S0 + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    char out[65];
    for (int i = 0; i < 8; ++i) snprintf(out + i * 8, 9, "%08x", h[i]);
    return out;
}

fs::path find_gb_binary(const fs::path& root, const std::string& id) {
    const std::string name = "omnicapsule-" + id + exe_ext();
    std::error_code ec;
    if (fs::exists(root / "bin" / name, ec)) return root / "bin" / name;
    if (fs::exists(root / name, ec)) return root / name;
    return fs::path();
}

fs::path find_gba_rom(const fs::path& root, const omnicapsule::RuntimeConfig& cfg) {
    std::error_code ec;
    if (!cfg.rom_path.empty() && fs::exists(cfg.rom_path, ec)) return fs::path(cfg.rom_path);
    const std::string fname = cfg.game_id + ".gba";
    if (fs::exists(root / "gba" / "roms" / fname, ec)) return root / "gba" / "roms" / fname;
    if (!cfg.save_dir.empty() && fs::exists(fs::path(cfg.save_dir) / fname, ec)) return fs::path(cfg.save_dir) / fname;
    return fs::path();
}

fs::path find_gba_translation(const fs::path& root, const std::vector<uint8_t>& rom) {
    if (rom.empty()) return fs::path();
    const std::string fname = sha256_hex(rom) + dylib_ext();
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(root / "gba" / "cache", ec)) {
        if (!entry.is_directory(ec)) continue;
        const fs::path candidate = entry.path() / fname;
        if (fs::exists(candidate, ec)) return candidate;
    }
    return fs::path();
}

bool read_file_bytes(const fs::path& p, std::vector<uint8_t>* out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamsize sz = in.tellg();
    if (sz <= 0) return false;
    out->resize((size_t)sz);
    in.seekg(0, std::ios::beg);
    return (bool)in.read(reinterpret_cast<char*>(out->data()), sz);
}

void list_available_games(const fs::path& root) {
    std::error_code ec;
    const bool has_gba_runner =
        fs::exists(root / "gba" / core_lib_name(), ec) || fs::exists(root / "gba" / ("recomp" + exe_ext()), ec);
    for (const std::string& id : omnicapsule::all_supported_game_ids()) {
        bool ready = false;
        const char* kind = omnicapsule::is_gba_game_id(id) ? "gba" : "gb";
        if (omnicapsule::is_gb_game_id(id)) {
            ready = !find_gb_binary(root, id).empty();
        } else {
            ready = has_gba_runner && fs::exists(root / "gba" / "roms" / (id + ".gba"), ec);
        }
        printf("%-10s\t%-18s\t%s\t%s\n", id.c_str(), omnicapsule::game_display_title(id), kind,
               ready ? "ready" : "not_built");
    }
}

int dispatch_gba(const fs::path& root, const omnicapsule::RuntimeConfig& cfg) {
    const fs::path rom_path = find_gba_rom(root, cfg);
    if (rom_path.empty()) {
        fprintf(stderr,
                "[omnicapsule] GBA ROM for '%s' not found.\n"
                "  Place it in gba/roms/%s.gba (via build script) or pass --rom <path>.\n",
                cfg.game_id.c_str(), cfg.game_id.c_str());
        return 1;
    }

    std::vector<uint8_t> rom;
    if (!read_file_bytes(rom_path, &rom)) {
        fprintf(stderr, "[omnicapsule] Could not read GBA ROM: %s\n", rom_path.string().c_str());
        return 1;
    }

    const fs::path sav_path = fs::path(cfg.save_dir) / (cfg.game_id + ".sav");
    omnicapsule::config_apply_runtime_env(cfg, true);

    std::error_code ec;
    const fs::path core_lib = root / "gba" / core_lib_name();
    const fs::path trans_lib = find_gba_translation(root, rom);

    if (!cfg.use_recomp_fallback && fs::exists(core_lib, ec) && !trans_lib.empty()) {
        omnicapsule::GbaLaunch g;
        g.game_id = cfg.game_id;
        g.title = omnicapsule::game_display_title(cfg.game_id);
        g.rom = std::move(rom);
        g.sav_path = sav_path.string();
        g.save_dir = cfg.save_dir;
        g.core_lib = core_lib.string();
        g.native_lib = trans_lib.string();

        fprintf(stderr, "[omnicapsule] Launching %s (embedded SDL2/shader GBA shell, sav=%s)\n", g.title.c_str(),
                g.sav_path.c_str());
        std::string err;
        if (!omnicapsule::gba_player_run(g, cfg, &err)) {
            fprintf(stderr, "[omnicapsule] %s\n", err.c_str());
            return 1;
        }
        return 0;
    }

    /* Fallback: launch gba/recomp[.exe] play directly, overriding save path so
     * standard 128 KB <save_dir>/<game_id>.sav is used without copying the ROM. */
    const fs::path recomp_exe = root / "gba" / ("recomp" + exe_ext());
    if (!fs::exists(recomp_exe, ec)) {
        fprintf(stderr, "[omnicapsule] Neither %s nor %s is present. Build Gen 3 first.\n", core_lib.string().c_str(),
                recomp_exe.string().c_str());
        return 1;
    }
    const fs::path cache_dir = root / "gba" / "cache";
    std::vector<omnicapsule::EnvVar> env = {
        {"GBA_RECOMP_CACHE", cache_dir.string()},
        {"OMNICAPSULE_SAV_PATH", sav_path.string()},
    };
    int exit_code = 0;
    std::string err;
    fprintf(stderr, "[omnicapsule] Launching %s via gba-recomp (sav=%s)\n",
            omnicapsule::game_display_title(cfg.game_id), sav_path.string().c_str());
    if (!omnicapsule::run_process_and_wait(recomp_exe.string(), {"play", rom_path.string()}, env, &exit_code, &err)) {
        fprintf(stderr, "[omnicapsule] %s\n", err.c_str());
        return 1;
    }
    return exit_code;
}

}  // namespace

int main(int argc, char* argv[]) {
#if defined(_WIN32)
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
#endif

    omnicapsule::RuntimeConfig cfg;
    std::string err;
    if (!omnicapsule::config_parse_cli(argc, argv, &cfg, &err)) {
        fprintf(stderr, "[omnicapsule] %s\n", err.c_str());
        return 2;
    }
    if (cfg.show_version) {
        printf("%s %s\n", OMNICAPSULE_NAME, OMNICAPSULE_VERSION);
        return 0;
    }
    if (cfg.show_help) {
        omnicapsule::config_print_help(argv[0]);
        return 0;
    }

    const fs::path root = exe_dir();
    if (cfg.list_games) {
        list_available_games(root);
        return 0;
    }
    if (cfg.game_id.empty()) {
        fprintf(stderr, "[omnicapsule] Missing required --game <game_id>. Run with --help or --list-games.\n");
        return 2;
    }

    if (cfg.save_dir.empty()) {
        cfg.save_dir = (root / "saves").lexically_normal().string();
    }
    std::error_code ec;
    fs::create_directories(cfg.save_dir, ec);

    if (omnicapsule::is_gba_game_id(cfg.game_id)) {
        return dispatch_gba(root, cfg);
    }

    const fs::path gb_bin = find_gb_binary(root, cfg.game_id);
    if (gb_bin.empty()) {
        fprintf(stderr,
                "[omnicapsule] Per-game binary for '%s' not built yet (expected %s).\n"
                "  Build it with: ./scripts/build.sh --game %s\n",
                cfg.game_id.c_str(), (root / "bin" / ("omnicapsule-" + cfg.game_id + exe_ext())).string().c_str(),
                cfg.game_id.c_str());
        return 1;
    }

    std::vector<std::string> fwd;
    for (int i = 1; i < argc; ++i) fwd.emplace_back(argv[i]);

    int exit_code = 0;
    if (!omnicapsule::run_process_and_wait(gb_bin.string(), fwd, {}, &exit_code, &err)) {
        fprintf(stderr, "[omnicapsule] %s\n", err.c_str());
        return 1;
    }
    return exit_code;
}

