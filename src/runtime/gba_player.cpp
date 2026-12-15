/*
 * omnicapsule-gen1-3 — Desktop SDL2 + OpenGL Shader GBA player shell.
 * Derived from GB-Solo-Legacy (MIT, Copyright (c) 2026 starlyner-boop).
 */
#include "gba_player.h"
#include "shader.h"

#include <SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "backends/imgui_impl_sdl2.h"
#include "backends/imgui_impl_sdlrenderer2.h"
#include "imgui.h"

namespace omnicapsule {

namespace {

typedef void* (*OpenFn)(const uint8_t*, size_t, const char*, const char*, char*, size_t);
typedef void (*RunFn)(void*, uint16_t);
typedef const uint16_t* (*FbFn)(const void*);
typedef uint32_t (*RateFn)(void);
typedef size_t (*AudioFn)(void*, int16_t*, size_t);
typedef int (*FlushFn)(void*);
typedef void (*CloseFn)(void*);
typedef void (*SetAutosaveFn)(int);
typedef int (*GetAutosaveFn)(void);

/* KEYINPUT register bits (active low in hardware; we invert before passing). */
enum : uint16_t {
    K_A = 1,
    K_B = 2,
    K_SELECT = 4,
    K_START = 8,
    K_RIGHT = 16,
    K_LEFT = 32,
    K_UP = 64,
    K_DOWN = 128,
    K_R = 256,
    K_L = 512,
};

constexpr int kSpeeds[] = {1, 2, 3, 5};
constexpr int kSpeedCount = 4;

}  // namespace

bool gba_player_run(const GbaLaunch& g, const RuntimeConfig& cfg, std::string* error) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        if (error) *error = std::string("SDL_Init: ") + SDL_GetError();
        return false;
    }

    void* core = SDL_LoadObject(g.core_lib.c_str());
    if (!core) {
        if (error) *error = std::string("GBA core (") + g.core_lib + "): " + SDL_GetError();
        SDL_Quit();
        return false;
    }

    auto open = (OpenFn)SDL_LoadFunction(core, "gbasolo_open");
    auto run = (RunFn)SDL_LoadFunction(core, "gbasolo_run_frame");
    auto fb = (FbFn)SDL_LoadFunction(core, "gbasolo_framebuffer");
    auto rate = (RateFn)SDL_LoadFunction(core, "gbasolo_audio_rate");
    auto take_audio = (AudioFn)SDL_LoadFunction(core, "gbasolo_take_audio");
    auto flush = (FlushFn)SDL_LoadFunction(core, "gbasolo_flush_save");
    auto close = (CloseFn)SDL_LoadFunction(core, "gbasolo_close");
    auto set_autosave = (SetAutosaveFn)SDL_LoadFunction(core, "gbasolo_set_autosave");
    auto get_autosave = (GetAutosaveFn)SDL_LoadFunction(core, "gbasolo_autosave");

    if (!open || !run || !fb || !rate || !take_audio || !flush || !close) {
        if (error) *error = "GBA core library is missing required exported symbols";
        SDL_UnloadObject(core);
        SDL_Quit();
        return false;
    }

    char err[512] = {0};
    void* gba = open(g.rom.data(), g.rom.size(), g.sav_path.c_str(), g.native_lib.c_str(), err, sizeof(err));
    if (!gba) {
        if (error) *error = std::string("GBA open failed: ") + err;
        SDL_UnloadObject(core);
        SDL_Quit();
        return false;
    }
    if (set_autosave) set_autosave(cfg.qol.autosave ? 1 : 0);

    bool autosave_on = get_autosave ? (get_autosave() != 0) : cfg.qol.autosave;
    solo::shader::select(cfg.shader);

    enum { M_RESUME, M_SHADER, M_AUTOSAVE, M_QUIT, kMenuItems };
    std::vector<std::string> shaders;
    int shader_idx = 0;

    auto shader_cycle = [&](int dir) {
        if (shaders.empty()) {
            shaders.push_back("");
            for (const std::string& p : solo::shader::list_presets()) shaders.push_back(p);
            shader_idx = 0;
            for (size_t k = 0; k < shaders.size(); ++k) {
                if (shaders[k] == solo::shader::selected()) shader_idx = (int)k;
            }
        }
        const int n = (int)shaders.size();
        shader_idx = ((shader_idx + dir) % n + n) % n;
        solo::shader::select(shaders[shader_idx]);
    };

    auto menu_activate = [&](int i, int dir, bool& paused, bool& running) {
        if (i == M_RESUME) {
            if (dir == 0) paused = false;
        } else if (i == M_SHADER) {
            shader_cycle(dir == 0 ? 1 : dir);
        } else if (i == M_AUTOSAVE) {
            autosave_on = !autosave_on;
            if (set_autosave) set_autosave(autosave_on ? 1 : 0);
        } else if (dir == 0) {
            running = false;
        }
    };

    const int wscale = cfg.scale >= 1 && cfg.scale <= 8 ? cfg.scale : 4;
    const Uint32 wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                          (cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    SDL_Window* window = SDL_CreateWindow(g.title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          240 * wscale, 160 * wscale, wflags);
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl", SDL_HINT_OVERRIDE);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    if (window && !renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    }
    if (!renderer) {
        if (error) *error = std::string("SDL renderer failed: ") + SDL_GetError();
        if (window) SDL_DestroyWindow(window);
        close(gba);
        SDL_UnloadObject(core);
        SDL_Quit();
        return false;
    }

    SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XBGR1555, SDL_TEXTUREACCESS_STREAMING, 240, 160);
    SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest);

    SDL_AudioSpec want{}, have{};
    want.freq = (int)rate();
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 2048;
    SDL_AudioDeviceID audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audio) SDL_PauseAudioDevice(audio, 0);
    const Uint32 bytes_per_frame = (Uint32)(want.freq / 60) * 4u;
    const Uint32 ff_low = bytes_per_frame * 3u;
    const Uint32 ff_high = ff_low + (Uint32)(want.freq * 15 / 100) * 4u;
    bool ff_drop = false;
    bool ff_fade_in = false;

    IMGUI_CHECKVERSION();
    ImGuiContext* ictx = ImGui::CreateContext();
    ImGui::SetCurrentContext(ictx);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);

    SDL_GameController* pad = nullptr;
    for (int i = 0; i < SDL_NumJoysticks() && !pad; ++i) {
        if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
    }

    bool running = true;
    bool paused = false;
    int menu_focus = 0;
    int speed = 0;
    Uint32 speed_toast = 0;
    bool prev_up = false;
    bool prev_down = false;
    unsigned frame = 0;
    std::vector<int16_t> samples(16384);
    const float vol = cfg.volume / 100.0f;
    const Uint64 freq = SDL_GetPerformanceFrequency();
    const double frame_s = 1.0 / 59.7275;
    Uint64 next = SDL_GetPerformanceCounter();

    auto action_down = [&](int a) {
        const Uint8* ks = SDL_GetKeyboardState(nullptr);
        if (cfg.key[a] >= 0 && ks[cfg.key[a]]) return true;
        if (pad) {
            if (cfg.pad[a].button >= 0 &&
                SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)cfg.pad[a].button)) {
                return true;
            }
            if (cfg.pad[a].axis >= 0 &&
                SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)cfg.pad[a].axis) > 16000) {
                return true;
            }
        }
        return false;
    };

    while (running) {
        int ow = 0, oh = 0;
        SDL_GetRendererOutputSize(renderer, &ow, &oh);
        SDL_Rect view;
        {
            const float sc = fminf(ow / 240.0f, oh / 160.0f);
            view.w = (int)(240 * sc);
            view.h = (int)(160 * sc);
            view.x = (ow - view.w) / 2;
            view.y = (oh - view.h) / 2;
        }

        const float menu_bw = fminf(oh * 0.9f, ow * 0.9f);
        const float menu_bh = oh * 0.09f;
        const float menu_cx = ow * 0.5f;
        auto menu_rect = [&](int i, ImVec2& mn, ImVec2& mx) {
            mn = ImVec2(menu_cx - menu_bw * 0.5f, oh * 0.32f + i * menu_bh * 1.3f);
            mx = ImVec2(menu_cx + menu_bw * 0.5f, mn.y + menu_bh);
        };

        bool menu_toggle = false, nav_up = false, nav_down = false, nav_ok = false;
        int nav_dir = 0;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL2_ProcessEvent(&ev);
            switch (ev.type) {
                case SDL_QUIT:
                    running = false;
                    break;
                case SDL_CONTROLLERDEVICEADDED:
                    if (!pad) pad = SDL_GameControllerOpen(ev.cdevice.which);
                    break;
                case SDL_CONTROLLERDEVICEREMOVED:
                    if (pad && ev.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                        SDL_GameControllerClose(pad);
                        pad = nullptr;
                    }
                    break;
                case SDL_KEYDOWN:
                    if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                        menu_toggle = true;
                        break;
                    }
                    if (ev.key.keysym.scancode == SDL_SCANCODE_F11 ||
                        (ev.key.keysym.scancode == SDL_SCANCODE_RETURN && (ev.key.keysym.mod & KMOD_ALT))) {
                        const bool fsn = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
                        SDL_SetWindowFullscreen(window, fsn ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                        break;
                    }
                    if (paused) {
                        if (ev.key.keysym.scancode == SDL_SCANCODE_UP) nav_up = true;
                        if (ev.key.keysym.scancode == SDL_SCANCODE_DOWN) nav_down = true;
                        if (ev.key.keysym.scancode == SDL_SCANCODE_LEFT) nav_dir = -1;
                        if (ev.key.keysym.scancode == SDL_SCANCODE_RIGHT) nav_dir = 1;
                        if (ev.key.keysym.scancode == SDL_SCANCODE_RETURN) nav_ok = true;
                    }
                    break;
                case SDL_CONTROLLERBUTTONDOWN: {
                    const int b = ev.cbutton.button;
                    if (b == SDL_CONTROLLER_BUTTON_GUIDE || b == SDL_CONTROLLER_BUTTON_LEFTSTICK) menu_toggle = true;
                    if (paused) {
                        if (b == SDL_CONTROLLER_BUTTON_DPAD_UP) nav_up = true;
                        if (b == SDL_CONTROLLER_BUTTON_DPAD_DOWN) nav_down = true;
                        if (b == SDL_CONTROLLER_BUTTON_DPAD_LEFT) nav_dir = -1;
                        if (b == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) nav_dir = 1;
                        if (b == SDL_CONTROLLER_BUTTON_B) nav_ok = true;
                        if (b == SDL_CONTROLLER_BUTTON_A) menu_toggle = true;
                    }
                    break;
                }
                default:
                    break;
            }
        }

        if (menu_toggle) {
            paused = !paused;
            menu_focus = 0;
            if (paused) flush(gba);
        }
        if (paused) {
            if (nav_up) menu_focus = (menu_focus + kMenuItems - 1) % kMenuItems;
            if (nav_down) menu_focus = (menu_focus + 1) % kMenuItems;
            if (nav_ok) menu_activate(menu_focus, 0, paused, running);
            else if (nav_dir && (menu_focus == M_SHADER || menu_focus == M_AUTOSAVE)) {
                menu_activate(menu_focus, nav_dir, paused, running);
            }
        }

        uint16_t pressed = 0;
        static const struct {
            int act;
            uint16_t bit;
        } kMap[] = {
            {ACT_A, K_A}, {ACT_B, K_B}, {ACT_START, K_START}, {ACT_SELECT, K_SELECT}, {ACT_UP, K_UP},
            {ACT_DOWN, K_DOWN}, {ACT_LEFT, K_LEFT}, {ACT_RIGHT, K_RIGHT}, {ACT_L, K_L}, {ACT_R, K_R},
        };
        if (!paused) {
            for (const auto& m : kMap) {
                if (action_down(m.act)) pressed |= m.bit;
            }
            if (pad) {
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP) ||
                    SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) < -16000) pressed |= K_UP;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) ||
                    SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) > 16000) pressed |= K_DOWN;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT) ||
                    SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) < -16000) pressed |= K_LEFT;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) ||
                    SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) > 16000) pressed |= K_RIGHT;
            }
            if (((frame >> 1) & 1u) == 0) {
                if (action_down(ACT_TURBO_A)) pressed |= K_A;
                if (action_down(ACT_TURBO_B)) pressed |= K_B;
            }
            const bool su = action_down(ACT_SPEED_UP), sd = action_down(ACT_SPEED_DOWN);
            if (su && !prev_up && speed + 1 < kSpeedCount) {
                speed++;
                speed_toast = SDL_GetTicks() + 1500;
            }
            if (sd && !prev_down && speed > 0) {
                speed--;
                speed_toast = SDL_GetTicks() + 1500;
            }
            prev_up = su;
            prev_down = sd;
        }

        if (!paused) {
            const uint16_t keys = (uint16_t)(~pressed & 0x3FF);
            const int mult = kSpeeds[speed];
            for (int step = 0; step < mult; ++step) {
                run(gba, keys);
                frame++;
                const size_t n = take_audio(gba, samples.data(), samples.size());
                if (audio && n > 0) {
                    const Uint32 queued = SDL_GetQueuedAudioSize(audio);
                    bool keep = true;
                    bool fade_out = false;
                    if (mult > 1) {
                        if (ff_drop) {
                            if (queued > ff_low) keep = false;
                            else {
                                ff_drop = false;
                                ff_fade_in = true;
                            }
                        } else if (queued >= ff_high) {
                            fade_out = true;
                            ff_drop = true;
                        }
                    } else {
                        ff_drop = false;
                        ff_fade_in = false;
                    }
                    if (keep) {
                        const size_t pairs = n / 2;
                        for (size_t i = 0; i < n; ++i) {
                            float g_scale = vol;
                            const size_t p = i / 2;
                            if (ff_fade_in && p < 128) g_scale *= (float)p / 128.0f;
                            if (fade_out && p + 128 >= pairs) g_scale *= (float)(pairs - p) / 128.0f;
                            samples[i] = (int16_t)(samples[i] * g_scale);
                        }
                        ff_fade_in = false;
                        if (queued < bytes_per_frame * 12u) {
                            SDL_QueueAudio(audio, samples.data(), (Uint32)(n * sizeof(int16_t)));
                        }
                    }
                }
            }
            if ((frame % 300) == 0) flush(gba);
        }

        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        const uint16_t* px = fb(gba);
        if (!px || !solo::shader::present(renderer, px, 240 * 2, 240, 160, solo::shader::PIX_XBGR1555, &view)) {
            if (px) SDL_UpdateTexture(tex, nullptr, px, 240 * 2);
            SDL_RenderCopy(renderer, tex, nullptr, &view);
        }

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        ImFont* font = ImGui::GetFont();

        if (!paused) {
            const int mult = kSpeeds[speed];
            const bool toast = speed_toast != 0 && !SDL_TICKS_PASSED(SDL_GetTicks(), speed_toast);
            if (mult > 1 || toast) {
                char sp[16];
                snprintf(sp, sizeof(sp), ">> x%d", mult);
                const float fsz = ImGui::GetFontSize() * (toast ? 2.0f : 1.4f);
                const ImVec2 ts = font->CalcTextSizeA(fsz, 1e9f, 0.0f, sp);
                const float pad = 8.0f;
                const ImVec2 pos((float)ow - ts.x - pad * 3.0f, pad * 2.0f);
                dl->AddRectFilled(ImVec2(pos.x - pad, pos.y - pad * 0.5f),
                                  ImVec2(pos.x + ts.x + pad, pos.y + ts.y + pad * 0.5f),
                                  IM_COL32(0, 0, 0, toast ? 170 : 110), 8.0f);
                dl->AddText(font, fsz, pos, IM_COL32(255, 255, 255, toast ? 255 : 200), sp);
            }
        } else {
            dl->AddRectFilled(ImVec2(0, 0), ImVec2((float)ow, (float)oh), IM_COL32(0, 0, 0, 160));
            const std::string shader_label = "<  Shader: " + solo::shader::display_name(solo::shader::selected()) + "  >";
            const char* items[kMenuItems] = {
                "Resume",
                shader_label.c_str(),
                autosave_on ? "Auto-save: On" : "Auto-save: Off",
                "Quit (Saves)",
            };
            for (int i = 0; i < kMenuItems; ++i) {
                ImVec2 mn, mx;
                menu_rect(i, mn, mx);
                const bool sel = (i == menu_focus);
                dl->AddRectFilled(mn, mx, sel ? IM_COL32(255, 240, 180, 235) : IM_COL32(36, 36, 42, 220), 10.0f);
                float fsz = menu_bh * 0.44f;
                ImVec2 ts = font->CalcTextSizeA(fsz, 1e9f, 0.0f, items[i]);
                if (ts.x > menu_bw * 0.9f && ts.x > 0.0f) {
                    fsz *= (menu_bw * 0.9f) / ts.x;
                    ts = font->CalcTextSizeA(fsz, 1e9f, 0.0f, items[i]);
                }
                dl->AddText(font, fsz, ImVec2((mn.x + mx.x - ts.x) * 0.5f, (mn.y + mx.y - ts.y) * 0.5f),
                            sel ? IM_COL32(24, 24, 24, 255) : IM_COL32(235, 235, 235, 255), items[i]);
                const ImVec2 mp = ImGui::GetIO().MousePos;
                if (mp.x >= mn.x && mp.x <= mx.x && mp.y >= mn.y && mp.y <= mx.y) {
                    menu_focus = i;
                    if (ImGui::IsMouseClicked(0)) {
                        menu_activate(i, (i == M_SHADER && mp.x < menu_cx - menu_bw * 0.2f) ? -1 : 0, paused, running);
                    }
                }
            }
            if (menu_focus == M_SHADER && !solo::shader::last_error().empty()) {
                const std::string emsg = "Shader error: " + solo::shader::last_error();
                const float fsz = menu_bh * 0.34f;
                const ImVec2 ts = font->CalcTextSizeA(fsz, 1e9f, 0.0f, emsg.c_str());
                dl->AddText(font, fsz, ImVec2((ow - ts.x) * 0.5f, oh * 0.85f), IM_COL32(255, 110, 110, 255), emsg.c_str());
            }
        }

        ImGui::Render();
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData());
        SDL_RenderPresent(renderer);

        const Uint64 now = SDL_GetPerformanceCounter();
        next += (Uint64)(frame_s * (double)freq);
        if (next > now) {
            const double ms = (double)(next - now) * 1000.0 / (double)freq;
            if (ms >= 1.0 && ms < 40.0) SDL_Delay((Uint32)ms);
        } else {
            next = now;
        }
    }

    flush(gba);
    if (pad) SDL_GameControllerClose(pad);
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext(ictx);
    solo::shader::reset();
    if (audio) SDL_CloseAudioDevice(audio);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    close(gba);
    SDL_UnloadObject(core);
    SDL_Quit();
    return true;
}

}  // namespace omnicapsule

