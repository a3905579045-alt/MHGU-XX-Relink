#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include "hle/input.h"

struct ImDrawList;
struct ImVec2;

namespace touch {
enum { Move = -1, Look = -2, Dpad = -3, Gear = -4, DpadToggle = -5, LookToggle = -6,
       Combo1 = -7, Combo2 = -8, Combo3 = -9, Combo4 = -10, Combo5 = -11, Combo6 = -12,
       Combo7 = -13, Combo8 = -14, Combo9 = -15, Combo10 = -16 };
inline constexpr int combo_count = Combo1 - Combo10 + 1;
inline constexpr bool is_combo(int action) { return action <= Combo1 && action >= Combo10; }
struct Control { const char *image, *label; int action; float x, y, radius; };
// Negative anchors measure from the right or bottom edge, in units of the safe area's short side.
inline constexpr Control controls[] = {
    {"settings_button", "SET", Gear, -.080f, .080f, .047f},
    {nullptr, "D", DpadToggle, -.080f, .203f, .046f},
    {nullptr, "RS", LookToggle, -.080f, .326f, .046f},
    {"l1_button", "L",   BTN_L,     .080f, .083f, .049f},
    {"l2_button", "ZL",  BTN_ZL,    .205f, .083f, .049f},
    {"r1_button", "R",   BTN_R,    -.205f, .083f, .049f},
    {"r2_button", "ZR",  BTN_ZR,   -.330f, .083f, .049f},
    {"minus_button", "-", BTN_MINUS, .340f, .080f, .039f},
    {"plus_button", "+", BTN_PLUS, -.448f, .080f, .039f},
    {"dpad", "+", Dpad, .135f, -.425f, .103f},
    {"joystick_left", "L", Move, .160f, -.177f, .120f},
    {"l3_button", "L3", BTN_LSTICK, .321f, -.095f, .041f},
    {"joystick_right", "R", Look, -.354f, -.145f, .095f},
    {"r3_button", "R3", BTN_RSTICK, -.494f, -.095f, .040f},
    {"x_button", "X", BTN_X, -.162f, -.388f, .052f},
    {"y_button", "Y", BTN_Y, -.267f, -.271f, .052f},
    {"a_button", "A", BTN_A, -.064f, -.271f, .051f},
    {"b_button", "B", BTN_B, -.162f, -.153f, .053f},
    // Keep the slots in the layout table even when combinations are disabled.
    {nullptr, "C1", Combo1, -.280f, .348f, .045f},
    {nullptr, "C2", Combo2, -.280f, .458f, .045f},
    {nullptr, "C3", Combo3, -.280f, .568f, .045f},
    {nullptr, "C4", Combo4, -.385f, .348f, .045f},
    {nullptr, "C5", Combo5, -.385f, .458f, .045f},
    {nullptr, "C6", Combo6, -.385f, .568f, .045f},
    {nullptr, "C7", Combo7,  .300f, .348f, .045f},
    {nullptr, "C8", Combo8,  .300f, .458f, .045f},
    {nullptr, "C9", Combo9,  .300f, .568f, .045f},
    {nullptr, "C10", Combo10, .300f, .678f, .045f},
};
inline constexpr size_t count = SDL_arraysize(controls);
inline constexpr size_t index_of(int action) {
    for (size_t i = 0; i < count; ++i) if (controls[i].action == action) return i;
    return count;
}
bool available(int action);
const char *control_name(size_t i);
struct Point { float x, y, r; };
inline constexpr float min_scale = .50f, max_scale = 2.f;
struct Placement { float x, y, scale; };  // safe-area fractions, scale 0 = default anchor and size
using Layout = std::array<Placement, count>;

inline Point place(size_t i, SDL_Rect area, Placement custom = {}) {
    const Control &c = controls[i];
    float s = (float)std::min(area.w, area.h);
    Point p = {area.x + (c.x < 0 ? area.w : 0) + c.x * s,
               area.y + (c.y < 0 ? area.h : 0) + c.y * s, c.radius * s};
    if (custom.scale) {
        p.r *= custom.scale;
        p.x = std::clamp(area.x + custom.x * area.w, area.x + p.r, area.x + area.w - p.r);
        p.y = std::clamp(area.y + custom.y * area.h, area.y + p.r, area.y + area.h - p.r);
    }
    return p;
}
inline Placement placement_at(SDL_Rect area, float x, float y, float scale) {
    return {std::clamp((x - area.x) / area.w, 0.f, 1.f), std::clamp((y - area.y) / area.h, 0.f, 1.f), scale};
}
inline bool inside(int action, Point p, float x, float y) {
    float dx = std::abs(x - p.x), dy = std::abs(y - p.y);
    if (action == Dpad) return std::max(dx, dy) <= p.r && std::min(dx, dy) <= .36f * p.r;
    return dx * dx + dy * dy <= p.r * p.r;
}
void draw_control(ImDrawList *dl, size_t i, ImVec2 center, ImVec2 radius, Uint8 alpha, const char *label = nullptr);
}
