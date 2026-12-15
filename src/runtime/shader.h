/*
 * omnicapsule-gen1-3 — RetroArch GLSL shader pipeline (.glslp / .glsl).
 * Derived from GB-Solo-Legacy (MIT, Copyright (c) 2026 starlyner-boop).
 */
#pragma once

#include <string>
#include <vector>

struct SDL_Renderer;
struct SDL_Rect;

namespace solo {
namespace shader {

enum PixelFormat { PIX_ARGB8888, PIX_XBGR1555 };

/* Curated + custom/ presets (relative to shaders/, sorted). */
std::vector<std::string> list_presets();
std::string display_name(const std::string& rel);

/* Selected preset for active/next game ("" = none). */
void select(const std::string& rel);
const std::string& selected();

/* Draw frame into viewport with active GLSL shader. Returns false on fallback. */
bool present(SDL_Renderer* renderer, const void* pixels, int pitch, int w, int h, PixelFormat fmt,
             const SDL_Rect* viewport);

/* Release GL resources before renderer teardown. */
void reset();

std::string last_error();

}  // namespace shader
}  // namespace solo

/* Present hook registered with gb-recompiled SDL platform. */
extern "C" bool solo_shader_present_argb(SDL_Renderer* renderer, const void* pixels, int pitch, int w, int h,
                                         const SDL_Rect* viewport);

