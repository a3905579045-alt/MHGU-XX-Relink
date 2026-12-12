#pragma once
#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif
// Window thread owns touch events; the renderer reads a snapshot through the same module.
void virtual_pad_configure(int width, int height, SDL_Rect safe, bool controller, bool enabled);
void virtual_pad_reset(void);
bool virtual_pad_event(const SDL_TouchFingerEvent *event, Uint64 now, bool allow_float);
Uint64 virtual_pad_sample(Uint64 now, int sticks[4], bool *settings);
bool virtual_pad_visible(void);
void virtual_pad_draw(void);
#ifdef __cplusplus
}

#if MHGU_TOUCH_LAYOUT
#include "pad_geometry.h"
touch::Layout virtual_pad_layout(void);
bool virtual_pad_set_layout(const touch::Layout &layout);
SDL_Rect virtual_pad_area(int &w, int &h);  // Safe area and window size in SDL logical coordinates.
#endif
#if MHGU_TOUCH_FLOATING_STICK
bool virtual_pad_floating(void);
bool virtual_pad_set_floating(bool on);
#endif
#endif
