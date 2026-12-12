#pragma once
#include "pad_preferences.h"

namespace touch {
inline unsigned shortcut_bit(int action) {
    switch (action) {
#if MHGU_TOUCH_DPAD_SHORTCUT
    case Dpad: return HideDpad;
#endif
#if MHGU_TOUCH_RIGHT_SHORTCUT
    case Look: return HideLook;
#endif
    default: return 0;
    }
}
inline int shortcut_target(int action) {
    return action == DpadToggle ? Dpad : action == LookToggle ? Look : 0;
}
inline const char *shortcut_label(int action, unsigned flags) {
    if (action == DpadToggle) return flags & HideDpad ? "D-" : "D+";
    if (action == LookToggle) return flags & HideLook ? "RS-" : "RS+";
    return nullptr;
}
}
