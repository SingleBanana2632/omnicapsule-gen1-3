#include "hook_config.h"
#include "solo_gen1.h"
#include "solo_store.h"

#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace solo {

namespace {

omnicapsule::QolConfig g_qol;
bool g_initialized = false;
std::string g_save_dir = "saves";

bool env_flag(const char* name, bool def_val) {
    const char* v = std::getenv(name);
    if (!v || !v[0]) return def_val;
    return v[0] == '1' || v[0] == 't' || v[0] == 'T' || v[0] == 'y' || v[0] == 'Y';
}

int env_int(const char* name, int def_val) {
    const char* v = std::getenv(name);
    if (!v || !v[0]) return def_val;
    const int n = std::atoi(v);
    return n < 0 ? 0 : n;
}

void ensure_loaded_from_env() {
    if (g_initialized) return;
    g_initialized = true;
    g_qol.solo_trade = env_flag("OMNICAPSULE_QOL_SOLO_TRADE", true);
    g_qol.pc_rtc = env_flag("OMNICAPSULE_QOL_PC_RTC", true);
    g_qol.sound_pace = env_flag("OMNICAPSULE_QOL_SOUND_PACE", true);
    g_qol.field_hm = env_flag("OMNICAPSULE_QOL_FIELD_HM", false);
    g_qol.caught_indicator = env_flag("OMNICAPSULE_QOL_CAUGHT", false);
    g_qol.starters_events = env_flag("OMNICAPSULE_QOL_STARTERS", false);
    g_qol.gym_rematches = env_flag("OMNICAPSULE_QOL_GYMS", false);
    g_qol.box_switch = env_flag("OMNICAPSULE_QOL_BOX_SWITCH", false);
    g_qol.autosave = env_flag("OMNICAPSULE_QOL_AUTOSAVE", env_flag("GBSOLO_AUTOSAVE", false));
    g_qol.extended_boxes = env_flag("OMNICAPSULE_QOL_EXTENDED_BOXES", false);
    g_qol.shiny_rate = env_int("OMNICAPSULE_SHINY_RATE", env_int("GBSOLO_SHINY_RATE", 0));
}

}  // namespace

void hooks_set_config(const omnicapsule::QolConfig& cfg) {
    g_qol = cfg;
    g_initialized = true;
}

const omnicapsule::QolConfig& hooks_config() {
    ensure_loaded_from_env();
    return g_qol;
}

void set_save_dir(const std::string& dir) { g_save_dir = dir; }
const std::string& save_dir() { return g_save_dir; }
std::string sav_path(int game) {
    return (fs::path(g_save_dir) / (std::string(game_id(game)) + ".sav")).string();
}

}  // namespace solo

