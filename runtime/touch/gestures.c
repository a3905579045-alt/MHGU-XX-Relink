#include "gestures.h"
#include <math.h>
#include "hle/input.h"

// One blank-area finger owns a swipe until release. Coordinates are in units of the window's short side.
static struct {
    bool active, items;
    SDL_TouchID touch;
    SDL_FingerID finger;
    float x, y;
    Uint64 next, buttons;
    int steps;
} swipe;

void touch_gestures_reset(void) { SDL_zero(swipe); }

void touch_gestures_event(const SDL_TouchFingerEvent *e, float x, float y, bool item_strip, Uint64 now) {
    bool point = isfinite(x) && isfinite(y);
    if (e->type == SDL_EVENT_FINGER_DOWN) {
        if (!swipe.active && point) {
            swipe.active = true;
            swipe.touch = e->touchID;
            swipe.finger = e->fingerID;
            swipe.x = x; swipe.y = y; swipe.items = item_strip;
        }
        return;
    }
    if (!swipe.active || e->touchID != swipe.touch || e->fingerID != swipe.finger) return;
    if (e->type == SDL_EVENT_FINGER_CANCELED || !point) {
        touch_gestures_reset();
        return;
    }
    const Uint64 step_ns = 130000000;
    float dx = x - swipe.x, dy = y - swipe.y;
    bool across = fabsf(dx) >= fabsf(dy);
    if (now >= swipe.next && (across ? fabsf(dx) : fabsf(dy)) >= .066f && (across || !swipe.items)) {
        swipe.x = x; swipe.y = y;
        swipe.next = now + step_ns;
        if (swipe.items) {
            swipe.buttons = 0;
            // A left drag reveals the next item to the right.
            swipe.steps = SDL_clamp(swipe.steps + (dx < 0 ? 1 : -1), -4, 4);
        } else {
            int button = across ? (dx < 0 ? BTN_LEFT : BTN_RIGHT) : (dy < 0 ? BTN_UP : BTN_DOWN);
            swipe.buttons = 1ull << button;
        }
    }
    if (e->type == SDL_EVENT_FINGER_UP) swipe.active = false;
}

Uint64 touch_gestures_sample(Uint64 now, int *item_steps) {
    *item_steps = swipe.steps;
    swipe.steps = 0;
    // An up interval between repeats gives the game distinct D-pad presses.
    return now + 65000000 < swipe.next ? swipe.buttons : 0;
}
