#pragma once
#include <SDL3/SDL.h>

// Window-loop adapter only: touch produces ordinary Switch controller bits and axes.
bool android_touch_event(const SDL_Event *event, bool controller);
Uint64 android_touch_sample(bool controller, int sticks[4]);
