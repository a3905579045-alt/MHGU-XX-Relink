#pragma once
#include "pad_geometry.h"

namespace touch {
inline bool float_origin(SDL_Rect safe, float x, float y, Point &p) {
    if (x < safe.x || x > safe.x + .28f * safe.w || y < safe.y + .50f * safe.h || y > safe.y + safe.h)
        return false;
    p.x = x;
    p.y = y;
    return true;
}
}
