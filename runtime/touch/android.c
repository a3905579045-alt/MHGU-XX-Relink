#include "android.h"
#include "rt.h"
#include "overlay.h"
#include "textinput.h"
#include "hle/chat.h"
#if MHGU_TOUCH_PAD
#include "virtual_pad.h"
#endif
#if MHGU_TOUCH_GESTURES
#include "gestures.h"
#include "hle/itembar.h"
#endif
#if MHGU_TOUCH_GESTURES || MHGU_TOUCH_FLOATING_STICK
#include "hle/input_view.h"
#include "hle/menuptr.h"
static bool menu_open(void) { return input_view_hunt_menu_open() || menuptr_open(); }
static bool item_strip(const SDL_TouchFingerEvent *e) { return e->x >= .28f && e->x <= .72f && e->y >= .77f; }
#endif

static bool suspended;
static bool modal(void) {
    return overlay_menu_open() || textinput_active() || chat_active() || host_input_mouse_free();
}
static void reset(void) {
#if MHGU_TOUCH_PAD
    virtual_pad_reset();
#endif
#if MHGU_TOUCH_GESTURES
    touch_gestures_reset();
#endif
}
static bool prepare(SDL_Window *w, bool controller, int *width, int *height) {
    *width = *height = 0;
    const SDL_WindowFlags mask = SDL_WINDOW_INPUT_FOCUS | SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED;
    bool sized = w && SDL_GetWindowSize(w, width, height) && *width > 0 && *height > 0;
    bool on = sized && !suspended && !ui_window_away() && !modal() &&
              (SDL_GetWindowFlags(w) & mask) == SDL_WINDOW_INPUT_FOCUS;
#if MHGU_TOUCH_PAD
    SDL_Rect safe = {0, 0, *width, *height};
    if (sized) {
        SDL_Rect rect;
        if (SDL_GetWindowSafeArea(w, &rect) && rect.w > 0 && rect.h > 0) safe = rect;
    }
    virtual_pad_configure(sized ? *width : 0, sized ? *height : 0, safe, controller, on);
#else
    (void)controller;
#endif
#if MHGU_TOUCH_GESTURES
    if (!on) touch_gestures_reset();
#endif
    return on;
}
#if MHGU_TOUCH_GESTURES
static bool items_available(void) {
    return itembar_active() && !menu_open();
}
#endif

bool android_touch_event(const SDL_Event *e, bool controller) {
    switch (e->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        suspended = true;
        reset();
        return false;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        suspended = false;
        return false;
    case SDL_EVENT_WINDOW_FOCUS_LOST: case SDL_EVENT_WINDOW_HIDDEN: case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_RESIZED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        if (SDL_GetWindowFromEvent(e) == ui_window()) reset();
        return false;
    // Leave SDL's synthetic pointer to the settings, chat, and mods that explicitly ask for it.
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
        return e->button.which == SDL_TOUCH_MOUSEID && !modal();
    case SDL_EVENT_MOUSE_MOTION:
        return e->motion.which == SDL_TOUCH_MOUSEID && !modal();
    case SDL_EVENT_FINGER_DOWN: case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP: case SDL_EVENT_FINGER_CANCELED:
        break;
    default:
        return false;
    }
    SDL_Window *w = ui_window();
    if (!w || e->tfinger.touchID == SDL_MOUSE_TOUCHID || (e->tfinger.windowID && e->tfinger.windowID != SDL_GetWindowID(w)))
        return false;
    int width, height;
    if (!prepare(w, controller, &width, &height)) return false;
    Uint64 now = SDL_GetTicksNS();
#if MHGU_TOUCH_PAD
    bool allow_float = false;
#if MHGU_TOUCH_FLOATING_STICK
    allow_float = e->type == SDL_EVENT_FINGER_DOWN && !item_strip(&e->tfinger) && !menu_open();
#endif
    if (virtual_pad_event(&e->tfinger, now, allow_float)) return true;
#endif
#if MHGU_TOUCH_GESTURES
    float x = e->tfinger.x, y = e->tfinger.y, short_edge = (float)SDL_min(width, height);
    bool items = e->type == SDL_EVENT_FINGER_DOWN && item_strip(&e->tfinger) && items_available();
    touch_gestures_event(&e->tfinger, x * width / short_edge, y * height / short_edge, items, now);
#endif
    return true;
}

Uint64 android_touch_sample(bool controller, int sticks[4]) {
    int width, height;
    if (!prepare(ui_window(), controller, &width, &height)) return 0;
    Uint64 now = SDL_GetTicksNS(), buttons = 0;
#if MHGU_TOUCH_PAD
    bool settings;
    buttons = virtual_pad_sample(now, sticks, &settings);
    if (settings) {
        overlay_toggle_settings();
        reset();
        SDL_memset(sticks, 0, 4 * sizeof *sticks);
        return 0;
    }
#else
    (void)sticks;
#endif
#if MHGU_TOUCH_GESTURES
    int steps;
    buttons |= touch_gestures_sample(now, &steps);
    if (steps && items_available()) itembar_scroll(steps);
#endif
    return buttons;
}
