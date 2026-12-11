#pragma once
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
void touch_controls_set_active(bool active);
bool touch_controls_event(const SDL_Event *event, bool active);
void touch_controls_input(uint64_t *buttons, int32_t *lx, int32_t *ly);
bool touch_controls_take_camera_delta(float *dx, float *dy);
int touch_controls_take_item_scroll(void);
bool touch_controls_take_settings_request(void);
bool touch_controls_visible(void);
void touch_controls_reset(void);
void touch_controls_draw(void);
#ifdef __cplusplus
}
#endif
