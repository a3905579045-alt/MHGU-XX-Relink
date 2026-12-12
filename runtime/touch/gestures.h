#pragma once
#include <SDL3/SDL.h>

#ifdef __cplusplus
extern "C" {
#endif
void touch_gestures_reset(void);
void touch_gestures_event(const SDL_TouchFingerEvent *event, float x, float y, bool item_strip, Uint64 now);
Uint64 touch_gestures_sample(Uint64 now, int *item_steps);
#ifdef __cplusplus
}
#endif
