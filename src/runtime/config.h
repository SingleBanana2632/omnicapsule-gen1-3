#pragma once

#include <string>
#include <vector>

namespace omnicapsule {

enum Action {
    ACT_A,
    ACT_B,
    ACT_START,
    ACT_SELECT,
    ACT_UP,
    ACT_DOWN,
    ACT_LEFT,
    ACT_RIGHT,
    ACT_L,
    ACT_R,
    ACT_TURBO_A,
    ACT_TURBO_B,
    ACT_SPEED_UP,
    ACT_SPEED_DOWN,
    ACT_COUNT
};

struct PadBind {
    int button = -1; /* SDL_GameControllerButton */
    int axis = -1;   /* SDL_GameControllerAxis */
};

struct QolConfig {
    bool solo_trade = true;        /* In-place solo trade evolutions at Cable Club */
    bool pc_rtc = true;            /* Host PC wall-clock synced RTC (Gen 2 & Gen 3) */
    bool sound_pace = true;        /* Real-time audio pacing during fast-forward */
    bool field_hm = false;         /* Opt-in: Gen 1 A-button Cut/Surf/Strength */
    bool caught_indicator = false; /* Opt-in: Gen 1-2 wild caught icon */
    bool starters_events = false;  /* Opt-in: extra starters, Mew (Gen 1), Celebi (Gen 2) */
    bool gym_rematches = false;    /* Opt-in: Gen 1-3 gym rematches */
    bool box_switch = false;       /* Opt-in: Gen 1-2 full-box auto-switch prompt */
    bool autosave = false;         /* Opt-in: auto-save on map change */
    bool extended_boxes = false;   /* Opt-in (OFF by default): Gen 1 .boxes sidecar (boxes 13-19) */
    int shiny_rate = 0;            /* 0 = vanilla 1/8192, N > 0 = 1/N wild shiny rate */
};

struct RuntimeConfig {
    std::string game_id;     /* red..leafgreen */
    std::string save_dir;    /* Canonical directory holding <game_id>.sav */
    std::string rom_path;    /* Optional explicit ROM path (primarily for GBA) */
    std::string config_path; /* Optional JSON config path */
    std::string shader;      /* RetroArch .glslp preset relative to shaders/, "" = none */
    std::string shaders_dir; /* Optional explicit shaders directory */
    int volume = 100;        /* 0..100 */
    int scale = 4;           /* 1..8 window scale */
    bool fullscreen = false;
    bool list_games = false;
    bool show_help = false;
    bool show_version = false;
    bool use_recomp_fallback = false; /* Force gba/recomp standalone window instead of embedded SDL player */
    QolConfig qol;
    int key[ACT_COUNT];     /* SDL_Scancode, -1 = unbound */
    PadBind pad[ACT_COUNT];
    std::vector<std::string> passthrough_args; /* Forwarded to gbrt CLI if any */
};

void config_defaults(RuntimeConfig* cfg);

/* Loads JSON config file into cfg (preserving defaults for omitted fields). */
bool config_load_json(const std::string& path, RuntimeConfig* cfg, std::string* error);

/* Parses a comma-separated QoL spec, e.g. "field_hm,caught_indicator,-solo_trade" or "all" / "none". */
bool config_apply_qol_spec(const std::string& spec, QolConfig* qol, std::string* error);

/* Parses CLI arguments (loads --config JSON first if present, then applies CLI overrides). */
bool config_parse_cli(int argc, char** argv, RuntimeConfig* cfg, std::string* error);

/* Propagates RuntimeConfig into environment variables + runtime input configs before launching a game. */
void config_apply_runtime_env(const RuntimeConfig& cfg, bool is_gba);

/* Prints CLI help text to stderr. */
void config_print_help(const char* argv0);

/* Game catalog helpers. */
bool is_valid_game_id(const std::string& id);
bool is_gba_game_id(const std::string& id);
bool is_gb_game_id(const std::string& id);
std::string canonical_game_id(const std::string& id);
const char* game_display_title(const std::string& id);
std::vector<std::string> all_supported_game_ids();

}  // namespace omnicapsule

