#pragma once
#include "pad_geometry.h"

namespace touch {
enum : unsigned { HideDpad = 1, HideLook = 2, FloatMove = 4 };
struct PadPreferences {
    Layout layout{};
    unsigned flags = HideLook;
};
PadPreferences load_pad_preferences(const char *path);
bool save_pad_preferences(const char *path, const PadPreferences &prefs);
}
