#include <cassert>
#include <cstdint>

#include <SDL3/SDL.h>

#include "hle/input.h"
#include "touch/controls.h"

static SDL_Event finger(Uint32 type, SDL_FingerID id, float x, float y, float dx = 0, float dy = 0) {
    SDL_Event e{};
    e.type = type;
    e.tfinger.type = (SDL_EventType)type;
    e.tfinger.touchID = 1;
    e.tfinger.fingerID = id;
    e.tfinger.x = x;
    e.tfinger.y = y;
    e.tfinger.dx = dx;
    e.tfinger.dy = dy;
    return e;
}

int main() {
    touch_controls_reset();
    touch_controls_set_active(true);
    uint64_t buttons;
    int32_t lx, ly;

    SDL_Event e = finger(SDL_EVENT_FINGER_DOWN, 1, .87f, .77f);
    assert(touch_controls_event(&e, true));
    touch_controls_input(&buttons, &lx, &ly);
    assert(buttons & (1ull << BTN_A));
    e = finger(SDL_EVENT_FINGER_UP, 1, .87f, .77f);
    assert(touch_controls_event(&e, true));
    touch_controls_input(&buttons, &lx, &ly);
    assert(!(buttons & (1ull << BTN_A)));

    e = finger(SDL_EVENT_FINGER_DOWN, 2, .16f, .78f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_MOTION, 2, .20f, .78f, .04f, 0);
    assert(touch_controls_event(&e, true));
    touch_controls_input(&buttons, &lx, &ly);
    assert(lx > 0 && ly == 0);
    e = finger(SDL_EVENT_FINGER_UP, 2, .20f, .78f);
    assert(touch_controls_event(&e, true));

    e = finger(SDL_EVENT_FINGER_DOWN, 3, .52f, .50f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_MOTION, 3, .57f, .48f, .05f, -.02f);
    assert(touch_controls_event(&e, true));
    float dx, dy;
    assert(touch_controls_take_camera_delta(&dx, &dy));
    assert(dx > 0 && dy < 0);
    e = finger(SDL_EVENT_FINGER_UP, 3, .57f, .48f);
    assert(touch_controls_event(&e, true));

    e = finger(SDL_EVENT_FINGER_DOWN, 4, .95f, .07f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_UP, 4, .95f, .07f);
    assert(touch_controls_event(&e, true));
    assert(touch_controls_take_settings_request());
    assert(!touch_controls_take_settings_request());

    e = finger(SDL_EVENT_FINGER_DOWN, 5, .50f, .93f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_UP, 5, .50f, .93f);
    assert(touch_controls_event(&e, true));
    touch_controls_input(&buttons, &lx, &ly);
    assert(buttons & (1ull << BTN_Y));
    assert(touch_controls_take_item_scroll() == 0);

    e = finger(SDL_EVENT_FINGER_DOWN, 6, .50f, .93f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_MOTION, 6, .58f, .93f, .08f, 0);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_UP, 6, .58f, .93f);
    assert(touch_controls_event(&e, true));
    assert(touch_controls_take_item_scroll() == 1);

    e = finger(SDL_EVENT_FINGER_DOWN, 7, .80f, .865f);
    assert(touch_controls_event(&e, true));
    e = finger(SDL_EVENT_FINGER_CANCELED, 7, .80f, .865f);
    assert(touch_controls_event(&e, true));
    touch_controls_input(&buttons, &lx, &ly);
    assert(!(buttons & (1ull << BTN_B)));

    touch_controls_reset();
    return 0;
}
