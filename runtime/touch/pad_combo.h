#pragma once
#include "pad_geometry.h"
#include <string>

namespace touch {
inline constexpr size_t combo_name_limit = 64;  // UTF-8 bytes
struct Combo { Uint16 mask = 0; std::string name; };
using Combos = std::array<Combo, combo_count>;
inline bool valid_combo(Uint16 mask) { return (mask & (mask - 1)) != 0; }
Combos load_pad_combos(const char *path, const char *legacy = nullptr);
bool save_pad_combos(const char *path, const Combos &combos);
Uint16 combo_mask(int action);
std::string combo_name(int action);
bool set_combo_mask(int action, Uint16 mask);  // Zero disables the slot, not its name or placement.
bool set_combo_name(int action, const std::string &name);  // Empty restores C1–C10.
}
