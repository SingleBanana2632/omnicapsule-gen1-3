#include "config.h"
#include "version.h"

#ifdef OMNICAPSULE_HAS_SDL2
#include <SDL.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;

namespace omnicapsule {

namespace {

/* Stable SDL2 scancode / gamecontroller values so config parsing & unit tests
 * work identically with or without SDL2 headers linked. */
constexpr int SC_A = 4;
constexpr int SC_C = 6;
constexpr int SC_S = 22;
constexpr int SC_V = 25;
constexpr int SC_X = 27;
constexpr int SC_Z = 29;
constexpr int SC_1 = 30;
constexpr int SC_9 = 38;
constexpr int SC_0 = 39;
constexpr int SC_RETURN = 40;
constexpr int SC_BACKSPACE = 42;
constexpr int SC_TAB = 43;
constexpr int SC_SPACE = 44;
constexpr int SC_MINUS = 45;
constexpr int SC_EQUALS = 46;
constexpr int SC_SEMICOLON = 51;
constexpr int SC_GRAVE = 53;
constexpr int SC_COMMA = 54;
constexpr int SC_PERIOD = 55;
constexpr int SC_SLASH = 56;
constexpr int SC_RIGHT = 79;
constexpr int SC_LEFT = 80;
constexpr int SC_DOWN = 81;
constexpr int SC_UP = 82;
constexpr int SC_LCTRL = 224;
constexpr int SC_LSHIFT = 225;
constexpr int SC_LALT = 226;
constexpr int SC_RCTRL = 228;
constexpr int SC_RSHIFT = 229;

constexpr int BTN_A = 0;
constexpr int BTN_B = 1;
constexpr int BTN_X = 2;
constexpr int BTN_Y = 3;
constexpr int BTN_BACK = 4;
constexpr int BTN_START = 6;
constexpr int BTN_LSTICK = 7;
constexpr int BTN_RSTICK = 8;
constexpr int BTN_LSHOULDER = 9;
constexpr int BTN_RSHOULDER = 10;
constexpr int BTN_DPAD_UP = 11;
constexpr int BTN_DPAD_DOWN = 12;
constexpr int BTN_DPAD_LEFT = 13;
constexpr int BTN_DPAD_RIGHT = 14;

constexpr int AXIS_TRIGGERLEFT = 4;
constexpr int AXIS_TRIGGERRIGHT = 5;

const char* kActionId[ACT_COUNT] = {
    "a", "b", "start", "select", "up", "down", "left", "right",
    "l", "r", "turbo_a", "turbo_b", "speed_up", "speed_down",
};

const char* kGbAction[ACT_COUNT] = {
    "a", "b", "start", "select", "up", "down", "left", "right",
    nullptr, nullptr, "save_state", "load_state", "fast_forward", "toggle_max_speed",
};

const char* kGbaButton[ACT_COUNT] = {
    "a", "b", "start", "select", "up", "down", "left", "right",
    "l", "r", nullptr, nullptr, nullptr, nullptr,
};

struct GameEntry {
    const char* id;
    const char* title;
    int gen;
};

const GameEntry kCatalog[] = {
    {"red", "Pokemon Red", 1},
    {"blue", "Pokemon Blue", 1},
    {"yellow", "Pokemon Yellow", 1},
    {"gold", "Pokemon Gold", 2},
    {"silver", "Pokemon Silver", 2},
    {"crystal", "Pokemon Crystal", 2},
    {"ruby", "Pokemon Ruby", 3},
    {"sapphire", "Pokemon Sapphire", 3},
    {"emerald", "Pokemon Emerald", 3},
    {"firered", "Pokemon FireRed", 3},
    {"leafgreen", "Pokemon LeafGreen", 3},
};

std::string to_lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

void set_env_var(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}

const char* gba_key_name(int sc) {
    static char buf[2];
    if (sc >= SC_A && sc <= SC_Z) {
        buf[0] = (char)('A' + (sc - SC_A));
        buf[1] = 0;
        return buf;
    }
    if (sc >= SC_1 && sc <= SC_9) {
        buf[0] = (char)('1' + (sc - SC_1));
        buf[1] = 0;
        return buf;
    }
    switch (sc) {
        case SC_0: return "0";
        case SC_UP: return "Up";
        case SC_DOWN: return "Down";
        case SC_LEFT: return "Left";
        case SC_RIGHT: return "Right";
        case SC_RETURN: return "Enter";
        case SC_SPACE: return "Space";
        case SC_TAB: return "Tab";
        case SC_BACKSPACE: return "Backspace";
        case SC_LSHIFT: return "LeftShift";
        case SC_RSHIFT: return "RightShift";
        case SC_GRAVE: return "Backquote";
        case SC_LCTRL: return "LeftCtrl";
        case SC_RCTRL: return "RightCtrl";
        case SC_LALT: return "LeftAlt";
        case SC_COMMA: return "Comma";
        case SC_PERIOD: return "Period";
        case SC_SLASH: return "Slash";
        case SC_SEMICOLON: return "Semicolon";
        case SC_MINUS: return "Minus";
        case SC_EQUALS: return "Equal";
        default: return nullptr;
    }
}

const char* gba_pad_name(PadBind p) {
    if (p.axis == AXIS_TRIGGERLEFT) return "LeftTrigger2";
    if (p.axis == AXIS_TRIGGERRIGHT) return "RightTrigger2";
    switch (p.button) {
        case BTN_A: return "South";
        case BTN_B: return "East";
        case BTN_X: return "West";
        case BTN_Y: return "North";
        case BTN_BACK: return "Select";
        case BTN_START: return "Start";
        case BTN_LSHOULDER: return "LeftTrigger";
        case BTN_RSHOULDER: return "RightTrigger";
        case BTN_LSTICK: return "LeftThumb";
        case BTN_RSTICK: return "RightThumb";
        case BTN_DPAD_UP: return "DPadUp";
        case BTN_DPAD_DOWN: return "DPadDown";
        case BTN_DPAD_LEFT: return "DPadLeft";
        case BTN_DPAD_RIGHT: return "DPadRight";
        default: return nullptr;
    }
}

void write_gb_prefs(const RuntimeConfig& cfg) {
#ifdef OMNICAPSULE_HAS_SDL2
    char* pref = SDL_GetPrefPath("gbrecompiled", "runtime");
    if (!pref) return;
    const fs::path path = fs::path(pref) / "runtime_prefs.ini";
    SDL_free(pref);

    std::vector<std::string> ours;
    char line[128];
    for (int a = 0; a < ACT_COUNT; ++a) {
        if (!kGbAction[a]) continue;
        if (cfg.key[a] >= 0) {
            snprintf(line, sizeof(line), "keyboard.%s.0=key:%d", kGbAction[a], cfg.key[a]);
            ours.push_back(line);
        }
        if (cfg.pad[a].axis >= 0) {
            snprintf(line, sizeof(line), "controller.%s.0=axis:%d:+", kGbAction[a], cfg.pad[a].axis);
            ours.push_back(line);
        } else if (cfg.pad[a].button >= 0) {
            snprintf(line, sizeof(line), "controller.%s.0=button:%d", kGbAction[a], cfg.pad[a].button);
            ours.push_back(line);
        }
    }
    snprintf(line, sizeof(line), "audio.volume_percent=%d", cfg.volume);
    ours.push_back(line);

    auto is_ours = [&](const std::string& l) {
        if (l.rfind("audio.volume_percent=", 0) == 0) return true;
        for (int a = 0; a < ACT_COUNT; ++a) {
            if (!kGbAction[a]) continue;
            if (l.rfind(std::string("keyboard.") + kGbAction[a] + ".0=", 0) == 0) return true;
            if (l.rfind(std::string("controller.") + kGbAction[a] + ".0=", 0) == 0) return true;
        }
        return false;
    };

    std::vector<std::string> lines;
    {
        std::ifstream in(path);
        std::string l;
        while (std::getline(in, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (!is_ours(l)) lines.push_back(l);
        }
    }
    std::ofstream out(path, std::ios::trunc);
    for (const auto& l : lines) out << l << "\n";
    for (const auto& l : ours) out << l << "\n";
#else
    (void)cfg;
#endif
}

void write_gba_input(const RuntimeConfig& cfg) {
    const char* appdata = std::getenv("APPDATA");
    fs::path dir;
    if (appdata && appdata[0]) {
        dir = fs::path(appdata) / "gba-recomp";
    } else if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && xdg[0]) {
        dir = fs::path(xdg) / "gba-recomp";
    } else if (const char* home = std::getenv("HOME"); home && home[0]) {
        dir = fs::path(home) / ".config" / "gba-recomp";
    } else {
        return;
    }
    std::error_code ec;
    fs::create_directories(dir, ec);
    RuntimeConfig defaults;
    config_defaults(&defaults);
    std::ofstream out(dir / "input.cfg", std::ios::trunc);
    if (!out) return;
    out << "# Written by omnicapsule-gen1-3\n";
    out << "device = gamepad\n";
    for (int a = 0; a < ACT_COUNT; ++a) {
        const char* key = gba_key_name(cfg.key[a]);
        if (!key) key = gba_key_name(defaults.key[a]);
        const char* pad = gba_pad_name(cfg.pad[a]);
        if (!pad) pad = gba_pad_name(defaults.pad[a]);
        if (kGbaButton[a]) {
            if (key) out << "key." << kGbaButton[a] << " = " << key << "\n";
            if (pad) out << "pad." << kGbaButton[a] << " = " << pad << "\n";
        } else {
            if (key) out << "solo." << kActionId[a] << ".key = " << key << "\n";
            if (pad) out << "solo." << kActionId[a] << ".pad = " << pad << "\n";
        }
    }
}

/* --- Minimal zero-dependency JSON parser for RuntimeConfig --- */

struct JsonVal {
    enum Type { NUL, BOOL, NUM, STR, OBJ, ARR } type = NUL;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::map<std::string, JsonVal> obj;
    std::vector<JsonVal> arr;
};

class JsonParser {
public:
    explicit JsonParser(const std::string& src) : src_(src) {}

    bool parse(JsonVal* out, std::string* err) {
        skip_ws();
        if (!parse_val(out, err)) return false;
        skip_ws();
        if (pos_ != src_.size()) {
            if (err) *err = "Unexpected trailing characters in JSON config";
            return false;
        }
        return true;
    }

private:
    const std::string src_;
    size_t pos_ = 0;

    void skip_ws() {
        while (pos_ < src_.size() && std::isspace((unsigned char)src_[pos_])) ++pos_;
    }

    bool parse_val(JsonVal* out, std::string* err) {
        skip_ws();
        if (pos_ >= src_.size()) {
            if (err) *err = "Unexpected end of JSON";
            return false;
        }
        const char c = src_[pos_];
        if (c == '{') return parse_obj(out, err);
        if (c == '[') return parse_arr(out, err);
        if (c == '"') {
            out->type = JsonVal::STR;
            return parse_str(&out->s, err);
        }
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out->type = JsonVal::BOOL;
            out->b = true;
            return true;
        }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out->type = JsonVal::BOOL;
            out->b = false;
            return true;
        }
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out->type = JsonVal::NUL;
            return true;
        }
        if (c == '-' || std::isdigit((unsigned char)c)) return parse_num(out, err);
        if (err) *err = std::string("Unexpected JSON token at offset ") + std::to_string(pos_);
        return false;
    }

    bool parse_str(std::string* out, std::string* err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            if (err) *err = "Expected '\"' in JSON";
            return false;
        }
        ++pos_;
        out->clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) break;
                const char e = src_[pos_++];
                switch (e) {
                    case '"': out->push_back('"'); break;
                    case '\\': out->push_back('\\'); break;
                    case '/': out->push_back('/'); break;
                    case 'b': out->push_back('\b'); break;
                    case 'f': out->push_back('\f'); break;
                    case 'n': out->push_back('\n'); break;
                    case 'r': out->push_back('\r'); break;
                    case 't': out->push_back('\t'); break;
                    default: out->push_back(e); break;
                }
            } else {
                out->push_back(c);
            }
        }
        if (err) *err = "Unterminated JSON string";
        return false;
    }

    bool parse_num(JsonVal* out, std::string* err) {
        const char* start = src_.c_str() + pos_;
        char* end = nullptr;
        out->n = std::strtod(start, &end);
        if (end == start) {
            if (err) *err = "Invalid JSON number";
            return false;
        }
        pos_ = (size_t)(end - src_.c_str());
        out->type = JsonVal::NUM;
        return true;
    }

    bool parse_arr(JsonVal* out, std::string* err) {
        ++pos_;
        out->type = JsonVal::ARR;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < src_.size()) {
            JsonVal item;
            if (!parse_val(&item, err)) return false;
            out->arr.push_back(std::move(item));
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return true;
            }
            break;
        }
        if (err) *err = "Expected ',' or ']' in JSON array";
        return false;
    }

    bool parse_obj(JsonVal* out, std::string* err) {
        ++pos_;
        out->type = JsonVal::OBJ;
        skip_ws();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < src_.size()) {
            skip_ws();
            std::string key;
            if (!parse_str(&key, err)) return false;
            skip_ws();
            if (pos_ >= src_.size() || src_[pos_] != ':') {
                if (err) *err = "Expected ':' after JSON key '" + key + "'";
                return false;
            }
            ++pos_;
            JsonVal val;
            if (!parse_val(&val, err)) return false;
            out->obj[key] = std::move(val);
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return true;
            }
            break;
        }
        if (err) *err = "Expected ',' or '}' in JSON object";
        return false;
    }
};

void apply_qol_bool(const std::string& key, bool val, QolConfig* qol) {
    if (key == "solo_trade") qol->solo_trade = val;
    else if (key == "pc_rtc") qol->pc_rtc = val;
    else if (key == "sound_pace") qol->sound_pace = val;
    else if (key == "field_hm" || key == "hm") qol->field_hm = val;
    else if (key == "caught_indicator" || key == "caught") qol->caught_indicator = val;
    else if (key == "starters_events" || key == "starters" || key == "events") qol->starters_events = val;
    else if (key == "gym_rematches" || key == "gyms") qol->gym_rematches = val;
    else if (key == "box_switch" || key == "auto_box") qol->box_switch = val;
    else if (key == "autosave") qol->autosave = val;
    else if (key == "extended_boxes" || key == "boxes") qol->extended_boxes = val;
}

bool is_known_qol_flag(const std::string& key) {
    return key == "solo_trade" || key == "pc_rtc" || key == "sound_pace" || key == "field_hm" || key == "hm" ||
           key == "caught_indicator" || key == "caught" || key == "starters_events" || key == "starters" ||
           key == "events" || key == "gym_rematches" || key == "gyms" || key == "box_switch" ||
           key == "auto_box" || key == "autosave" || key == "extended_boxes" || key == "boxes";
}

}  // namespace

std::string canonical_game_id(const std::string& raw) {
    const std::string s = to_lower(trim(raw));
    if (s == "fire-red" || s == "fire_red" || s == "fr") return "firered";
    if (s == "leaf-green" || s == "leaf_green" || s == "lg") return "leafgreen";
    return s;
}

bool is_valid_game_id(const std::string& id) {
    const std::string c = canonical_game_id(id);
    for (const auto& e : kCatalog) {
        if (c == e.id) return true;
    }
    return false;
}

bool is_gba_game_id(const std::string& id) {
    const std::string c = canonical_game_id(id);
    for (const auto& e : kCatalog) {
        if (c == e.id) return e.gen == 3;
    }
    return false;
}

bool is_gb_game_id(const std::string& id) {
    const std::string c = canonical_game_id(id);
    for (const auto& e : kCatalog) {
        if (c == e.id) return e.gen == 1 || e.gen == 2;
    }
    return false;
}

const char* game_display_title(const std::string& id) {
    const std::string c = canonical_game_id(id);
    for (const auto& e : kCatalog) {
        if (c == e.id) return e.title;
    }
    return "Pokemon";
}

std::vector<std::string> all_supported_game_ids() {
    std::vector<std::string> out;
    for (const auto& e : kCatalog) out.emplace_back(e.id);
    return out;
}

void config_defaults(RuntimeConfig* cfg) {
    *cfg = RuntimeConfig();
    const int keys[ACT_COUNT] = {
        SC_Z, SC_X, SC_RETURN, SC_BACKSPACE,
        SC_UP, SC_DOWN, SC_LEFT, SC_RIGHT,
        SC_A, SC_S, SC_C, SC_V,
        SC_TAB, SC_GRAVE,
    };
    const int buttons[ACT_COUNT] = {
        BTN_B, BTN_A, BTN_START, BTN_BACK,
        BTN_DPAD_UP, BTN_DPAD_DOWN, BTN_DPAD_LEFT, BTN_DPAD_RIGHT,
        BTN_LSHOULDER, BTN_RSHOULDER, BTN_Y, BTN_X,
        -1, -1,
    };
    for (int a = 0; a < ACT_COUNT; ++a) {
        cfg->key[a] = keys[a];
        cfg->pad[a].button = buttons[a];
        cfg->pad[a].axis = -1;
    }
    cfg->pad[ACT_SPEED_UP].axis = AXIS_TRIGGERRIGHT;
    cfg->pad[ACT_SPEED_DOWN].axis = AXIS_TRIGGERLEFT;
}

bool config_apply_qol_spec(const std::string& spec, QolConfig* qol, std::string* error) {
    std::stringstream ss(spec);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        tok = to_lower(trim(tok));
        if (tok.empty()) continue;
        if (tok == "none" || tok == "vanilla") {
            qol->solo_trade = false;
            qol->field_hm = false;
            qol->caught_indicator = false;
            qol->starters_events = false;
            qol->gym_rematches = false;
            qol->box_switch = false;
            qol->autosave = false;
            qol->extended_boxes = false;
            qol->shiny_rate = 0;
            continue;
        }
        if (tok == "all") {
            qol->solo_trade = true;
            qol->pc_rtc = true;
            qol->sound_pace = true;
            qol->field_hm = true;
            qol->caught_indicator = true;
            qol->starters_events = true;
            qol->gym_rematches = true;
            qol->box_switch = true;
            /* extended_boxes remains opt-in so Gen 1 saves stay standard 32 KB .sav */
            continue;
        }
        bool enable = true;
        if (tok[0] == '+') {
            tok = tok.substr(1);
        } else if (tok[0] == '-') {
            enable = false;
            tok = tok.substr(1);
        } else if (tok.rfind("no_", 0) == 0) {
            enable = false;
            tok = tok.substr(3);
        }
        if (!is_known_qol_flag(tok)) {
            if (error) *error = "Unknown QoL flag: '" + tok + "'";
            return false;
        }
        apply_qol_bool(tok, enable, qol);
    }
    return true;
}

bool config_load_json(const std::string& path, RuntimeConfig* cfg, std::string* error) {
    std::ifstream in(path);
    if (!in) {
        if (error) *error = "Could not open config file: " + path;
        return false;
    }
    std::stringstream buf;
    buf << in.rdbuf();
    std::string text = buf.str();
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF) {
        text.erase(0, 3);
    }
    JsonVal root;
    JsonParser parser(text);
    if (!parser.parse(&root, error)) return false;
    if (root.type != JsonVal::OBJ) {
        if (error) *error = "Config root must be a JSON object";
        return false;
    }

    auto str_field = [&](const char* k, std::string* dst) {
        auto it = root.obj.find(k);
        if (it != root.obj.end() && it->second.type == JsonVal::STR) *dst = it->second.s;
    };
    auto int_field = [&](const char* k, int* dst, int lo, int hi) {
        auto it = root.obj.find(k);
        if (it != root.obj.end() && it->second.type == JsonVal::NUM) {
            int v = (int)it->second.n;
            if (v < lo) v = lo;
            if (v > hi) v = hi;
            *dst = v;
        }
    };
    auto bool_field = [&](const char* k, bool* dst) {
        auto it = root.obj.find(k);
        if (it != root.obj.end() && it->second.type == JsonVal::BOOL) *dst = it->second.b;
    };

    std::string gid;
    str_field("game", &gid);
    if (!gid.empty()) cfg->game_id = canonical_game_id(gid);
    str_field("save_dir", &cfg->save_dir);
    str_field("rom", &cfg->rom_path);
    str_field("shader", &cfg->shader);
    str_field("shaders_dir", &cfg->shaders_dir);
    int_field("volume", &cfg->volume, 0, 100);
    int_field("scale", &cfg->scale, 1, 8);
    bool_field("fullscreen", &cfg->fullscreen);
    bool_field("pc_rtc", &cfg->qol.pc_rtc);
    int_field("shiny_rate", &cfg->qol.shiny_rate, 0, 65535);

    auto qit = root.obj.find("qol");
    if (qit != root.obj.end()) {
        if (qit->second.type == JsonVal::STR) {
            if (!config_apply_qol_spec(qit->second.s, &cfg->qol, error)) return false;
        } else if (qit->second.type == JsonVal::OBJ) {
            for (const auto& kv : qit->second.obj) {
                if (kv.first == "shiny_rate" && kv.second.type == JsonVal::NUM) {
                    int v = (int)kv.second.n;
                    cfg->qol.shiny_rate = v < 0 ? 0 : (v > 65535 ? 65535 : v);
                } else if (kv.second.type == JsonVal::BOOL) {
                    if (!is_known_qol_flag(kv.first)) {
                        if (error) *error = "Unknown QoL key in JSON: '" + kv.first + "'";
                        return false;
                    }
                    apply_qol_bool(kv.first, kv.second.b, &cfg->qol);
                }
            }
        }
    }
    return true;
}

bool config_parse_cli(int argc, char** argv, RuntimeConfig* cfg, std::string* error) {
    config_defaults(cfg);

    /* First pass: locate --config so CLI flags always override JSON values. */
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            cfg->config_path = argv[++i];
            if (!config_load_json(cfg->config_path, cfg, error)) return false;
        }
    }

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need_val = [&](const char* flag) -> const char* {
            if (i + 1 >= argc) {
                if (error) *error = std::string("Missing value for ") + flag;
                return nullptr;
            }
            return argv[++i];
        };

        if (a == "-h" || a == "--help") {
            cfg->show_help = true;
            continue;
        }
        if (a == "--version") {
            cfg->show_version = true;
            continue;
        }
        if (a == "--list-games") {
            cfg->list_games = true;
            continue;
        }
        if (a == "--config") {
            if (!need_val("--config")) return false;
            continue;
        }
        if (a == "--game") {
            const char* v = need_val("--game");
            if (!v) return false;
            cfg->game_id = canonical_game_id(v);
            if (!is_valid_game_id(cfg->game_id)) {
                if (error) *error = std::string("Unknown game id: '") + v + "'";
                return false;
            }
            continue;
        }
        if (a == "--save-dir") {
            const char* v = need_val("--save-dir");
            if (!v) return false;
            cfg->save_dir = v;
            continue;
        }
        if (a == "--rom") {
            const char* v = need_val("--rom");
            if (!v) return false;
            cfg->rom_path = v;
            continue;
        }
        if (a == "--shader") {
            const char* v = need_val("--shader");
            if (!v) return false;
            cfg->shader = v;
            continue;
        }
        if (a == "--shaders-dir") {
            const char* v = need_val("--shaders-dir");
            if (!v) return false;
            cfg->shaders_dir = v;
            continue;
        }
        if (a == "--scale") {
            const char* v = need_val("--scale");
            if (!v) return false;
            int sc = std::atoi(v);
            if (sc < 1 || sc > 8) {
                if (error) *error = "--scale must be between 1 and 8";
                return false;
            }
            cfg->scale = sc;
            continue;
        }
        if (a == "--volume") {
            const char* v = need_val("--volume");
            if (!v) return false;
            int vol = std::atoi(v);
            if (vol < 0 || vol > 100) {
                if (error) *error = "--volume must be between 0 and 100";
                return false;
            }
            cfg->volume = vol;
            continue;
        }
        if (a == "--fullscreen") {
            cfg->fullscreen = true;
            continue;
        }
        if (a == "--windowed") {
            cfg->fullscreen = false;
            continue;
        }
        if (a == "--no-pc-rtc") {
            cfg->qol.pc_rtc = false;
            continue;
        }
        if (a == "--pc-rtc") {
            cfg->qol.pc_rtc = true;
            continue;
        }
        if (a == "--shiny-rate") {
            const char* v = need_val("--shiny-rate");
            if (!v) return false;
            int r = std::atoi(v);
            if (r < 0 || r > 65535) {
                if (error) *error = "--shiny-rate must be between 0 and 65535";
                return false;
            }
            cfg->qol.shiny_rate = r;
            continue;
        }
        if (a == "--qol") {
            const char* v = need_val("--qol");
            if (!v) return false;
            if (!config_apply_qol_spec(v, &cfg->qol, error)) return false;
            continue;
        }
        if (a == "--gba-recomp-window") {
            cfg->use_recomp_fallback = true;
            continue;
        }
        cfg->passthrough_args.push_back(a);
    }
    return true;
}

void config_apply_runtime_env(const RuntimeConfig& cfg, bool is_gba) {
    if (!is_gba) write_gb_prefs(cfg);
    else write_gba_input(cfg);

    set_env_var("OMNICAPSULE_GAME_ID", cfg.game_id);
    set_env_var("OMNICAPSULE_SAVE_DIR", cfg.save_dir);
    set_env_var("OMNICAPSULE_VOLUME", std::to_string(cfg.volume));
    set_env_var("OMNICAPSULE_WINDOW_SCALE", std::to_string(cfg.scale));
    set_env_var("OMNICAPSULE_FULLSCREEN", cfg.fullscreen ? "1" : "0");
    set_env_var("OMNICAPSULE_SHADER", cfg.shader);
    if (!cfg.shaders_dir.empty()) set_env_var("OMNICAPSULE_SHADERS_DIR", cfg.shaders_dir);

    /* QoL hook toggles (consumed by both Gen 1-2 C++ hooks and Gen 3 Rust hooks) */
    set_env_var("OMNICAPSULE_QOL_SOLO_TRADE", cfg.qol.solo_trade ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_PC_RTC", cfg.qol.pc_rtc ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_SOUND_PACE", cfg.qol.sound_pace ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_FIELD_HM", cfg.qol.field_hm ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_CAUGHT", cfg.qol.caught_indicator ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_STARTERS", cfg.qol.starters_events ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_GYMS", cfg.qol.gym_rematches ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_BOX_SWITCH", cfg.qol.box_switch ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_AUTOSAVE", cfg.qol.autosave ? "1" : "0");
    set_env_var("OMNICAPSULE_QOL_EXTENDED_BOXES", cfg.qol.extended_boxes ? "1" : "0");
    set_env_var("OMNICAPSULE_SHINY_RATE", std::to_string(cfg.qol.shiny_rate));

    /* Compatibility aliases read by gbrt / gba-recomp patches */
    set_env_var("GBSOLO_GAME_ID", cfg.game_id);
    set_env_var("GBSOLO_SAVE_DIR", cfg.save_dir);
    set_env_var("GBSOLO_VOLUME", std::to_string(cfg.volume));
    set_env_var("GBSOLO_WINDOW_SCALE", std::to_string(cfg.scale));
    set_env_var("GBSOLO_FULLSCREEN", cfg.fullscreen ? "1" : "0");
    set_env_var("GBSOLO_SHINY_RATE", std::to_string(cfg.qol.shiny_rate));
    set_env_var("GBSOLO_AUTOSAVE", cfg.qol.autosave ? "1" : "0");
    set_env_var("SDL_RENDER_DRIVER", cfg.shader.empty() ? "" : "opengl");
}

void config_print_help(const char* argv0) {
    fprintf(stderr,
            "%s v%s — Headless Gen 1-3 Static Recompilation Runtime\n"
            "\n"
            "Usage:\n"
            "  %s --game <game_id> --save-dir <dir> [options]\n"
            "\n"
            "Options:\n"
            "  --game <id>           Game to launch (red, blue, yellow, gold, silver, crystal,\n"
            "                        ruby, sapphire, emerald, firered, leafgreen)\n"
            "  --save-dir <dir>      Directory for standard raw battery .sav files\n"
            "                        (32 KB Gen 1-2, 128 KB Gen 3; defaults to <exe>/saves)\n"
            "  --rom <path>          Explicit ROM path (optional; avoids copying GBA ROMs)\n"
            "  --config <file.json>  Load options from JSON config (CLI flags override JSON)\n"
            "  --shader <preset>     RetroArch GLSL preset relative to shaders/ (e.g. handheld/lcd3x.glslp)\n"
            "  --shaders-dir <dir>   Override shaders root directory\n"
            "  --scale <1..8>        Integer window scale (default: 4)\n"
            "  --fullscreen          Launch in borderless fullscreen\n"
            "  --windowed            Launch windowed (overrides config)\n"
            "  --volume <0..100>     Audio volume percentage (default: 100)\n"
            "  --qol <flags>         Comma-separated QoL toggles:\n"
            "                          solo_trade (default ON), pc_rtc (default ON),\n"
            "                          sound_pace (default ON), field_hm, caught_indicator,\n"
            "                          starters_events, gym_rematches, box_switch, autosave,\n"
            "                          extended_boxes (Gen 1 .boxes; default OFF),\n"
            "                          all, none, or -<flag> to disable\n"
            "  --shiny-rate <N>      Wild shiny rate 1/N (0 = vanilla 1/8192)\n"
            "  --no-pc-rtc           Disable host wall-clock RTC synchronization\n"
            "  --gba-recomp-window   Use gba-recomp's winit/wgpu window instead of SDL2/shader shell\n"
            "  --list-games          List installed/available games and exit\n"
            "  --version             Print runtime version and exit\n"
            "  -h, --help            Show this help message\n",
            OMNICAPSULE_NAME, OMNICAPSULE_VERSION, argv0 ? argv0 : OMNICAPSULE_NAME);
}

}  // namespace omnicapsule
