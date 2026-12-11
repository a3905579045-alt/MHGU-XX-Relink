#include "touch/controls.h"

#include <array>
#include <cmath>
#include <mutex>

#include <imgui.h>

#include "hle/input.h"

namespace {
float clamp_unit(float value) { return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value; }
enum class Kind { Ignore, Stick, Camera, Button, Item, Settings };
struct Finger {
    SDL_TouchID touch = 0;
    SDL_FingerID id = 0;
    Kind kind = Kind::Ignore;
    int button = -1;
    float x = 0, y = 0, start_x = 0;
    bool used = false, sampled = false;
};
struct Point { float x, y, radius; };
struct Control { int button; const char *label; float x, y, size; };

constexpr std::array<Control, 16> controls{{
    {BTN_L, "L", .12f, .18f, .045f}, {BTN_ZL, "ZL", .27f, .18f, .045f},
    {BTN_MINUS, "-", .44f, .10f, .035f}, {BTN_PLUS, "+", .56f, .10f, .035f},
    {BTN_ZR, "ZR", .73f, .18f, .045f}, {BTN_R, "R", .88f, .18f, .045f},
    {BTN_UP, "U", .36f, .60f, .033f}, {BTN_DOWN, "D", .36f, .73f, .033f},
    {BTN_LEFT, "L", .30f, .665f, .033f}, {BTN_RIGHT, "R", .42f, .665f, .033f},
    {BTN_X, "X", .80f, .675f, .048f}, {BTN_Y, "Y", .73f, .77f, .048f},
    {BTN_A, "A", .87f, .77f, .048f}, {BTN_B, "B", .80f, .865f, .048f},
    {BTN_LSTICK, "L3", .34f, .91f, .035f}, {BTN_RSTICK, "R3", .66f, .91f, .035f},
}};
std::mutex mutex;
std::array<Finger, 12> fingers{};
bool active;
int input_width = 1280, input_height = 720;
float camera_dx, camera_dy;
uint64_t tapped_buttons;
int item_scroll;
bool settings_request;

float short_side(float w, float h) { return w < h ? w : h; }
Point point(const Control &c, float w, float h) { return {c.x * w, c.y * h, c.size * short_side(w, h)}; }
Point stick(float w, float h) { return {.16f * w, .78f * h, .12f * short_side(w, h)}; }
Point gear(float w, float h) { return {.95f * w, .07f * h, .035f * short_side(w, h)}; }
bool inside(float x, float y, Point p, float scale = 1.25f) {
    float dx = x - p.x, dy = y - p.y;
    return dx * dx + dy * dy <= p.radius * p.radius * scale * scale;
}
int finger_index(SDL_TouchID touch, SDL_FingerID id) {
    for (int i = 0; i < (int)fingers.size(); ++i)
        if (fingers[i].used && fingers[i].touch == touch && fingers[i].id == id) return i;
    return -1;
}
void clear_finger(Finger &f) { f = Finger{}; }
void set_active_locked(bool on) {
    if (active == on) return;
    active = on;
    if (!on) {
        fingers = {};
        camera_dx = camera_dy = 0;
        tapped_buttons = 0;
        item_scroll = 0;
        settings_request = false;
    }
}
void window_size(SDL_WindowID id, int *w, int *h) {
    if (!id) return;
    SDL_Window *window = SDL_GetWindowFromID(id);
    if (window && SDL_GetWindowSizeInPixels(window, w, h) && *w > 0 && *h > 0) return;
    if (window && SDL_GetWindowSize(window, w, h) && *w > 0 && *h > 0) return;
    *w = *h = 0;
}
int hit_button(float x, float y, float w, float h) {
    int found = -1;
    float best = 1e30f;
    for (const Control &c : controls) {
        Point p = point(c, w, h);
        float dx = x - p.x, dy = y - p.y, d = dx * dx + dy * dy;
        float r = p.radius * 1.25f;
        if (d <= r * r && d < best) found = c.button, best = d;
    }
    return found;
}
Finger *allocate_finger(SDL_TouchID touch, SDL_FingerID id) {
    int old = finger_index(touch, id);
    if (old >= 0) clear_finger(fingers[old]);
    for (Finger &f : fingers) if (!f.used) {
        f.used = true;
        f.touch = touch;
        f.id = id;
        return &f;
    }
    return nullptr;
}
bool touch_mouse(const SDL_Event *e) {
    return ((e->type == SDL_EVENT_MOUSE_BUTTON_DOWN || e->type == SDL_EVENT_MOUSE_BUTTON_UP) &&
            e->button.which == SDL_TOUCH_MOUSEID) ||
           (e->type == SDL_EVENT_MOUSE_MOTION && e->motion.which == SDL_TOUCH_MOUSEID);
}
void draw_circle(ImDrawList *draw, Point p, const char *label, bool pressed, float font_size) {
    ImU32 fill = pressed ? IM_COL32(70, 150, 245, 205) : IM_COL32(10, 15, 22, 128);
    ImU32 edge = pressed ? IM_COL32(210, 235, 255, 240) : IM_COL32(225, 235, 245, 170);
    draw->AddCircleFilled(ImVec2(p.x, p.y), p.radius, fill, 32);
    draw->AddCircle(ImVec2(p.x, p.y), p.radius, edge, 32, 2.0f);
    ImVec2 size = ImGui::CalcTextSize(label);
    draw->AddText(nullptr, font_size, ImVec2(p.x - size.x * .5f, p.y - size.y * .5f), IM_COL32(255, 255, 255, 235), label);
}
} // namespace

extern "C" void touch_controls_set_active(bool on) {
    std::lock_guard<std::mutex> lock(mutex);
    set_active_locked(on);
}

extern "C" bool touch_controls_event(const SDL_Event *e, bool on) {
    if (!e) return false;
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        touch_controls_reset();
        return false;
    }
    bool down = e->type == SDL_EVENT_FINGER_DOWN;
    bool motion = e->type == SDL_EVENT_FINGER_MOTION;
    bool up = e->type == SDL_EVENT_FINGER_UP || e->type == SDL_EVENT_FINGER_CANCELED;
    bool finger_event = down || motion || up;
    int event_width = 0, event_height = 0;
    if (finger_event) window_size(e->tfinger.windowID, &event_width, &event_height);

    std::lock_guard<std::mutex> lock(mutex);
    if (event_width > 0 && event_height > 0) input_width = event_width, input_height = event_height;
    set_active_locked(on);
    if (!on) return finger_event || touch_mouse(e);
    if (touch_mouse(e)) return true;
    if (!finger_event) return false;

    float x = e->tfinger.x * input_width, y = e->tfinger.y * input_height;
    if (down) {
        Finger *f = allocate_finger(e->tfinger.touchID, e->tfinger.fingerID);
        if (!f) return true;
        f->x = x; f->y = y; f->start_x = x;
        int button = hit_button(x, y, (float)input_width, (float)input_height);
        if (button >= 0) f->kind = Kind::Button, f->button = button;
        else if (inside(x, y, gear((float)input_width, (float)input_height))) f->kind = Kind::Settings;
        else if (x >= .40f * input_width && x <= .60f * input_width && y >= .89f * input_height)
            f->kind = Kind::Item;
        else {
            Point p = stick((float)input_width, (float)input_height);
            bool stick_in_use = false;
            for (const Finger &other : fingers) if (&other != f && other.used && other.kind == Kind::Stick) stick_in_use = true;
            f->kind = !stick_in_use && inside(x, y, p, 1.55f) ? Kind::Stick : Kind::Camera;
        }
        return true;
    }

    int i = finger_index(e->tfinger.touchID, e->tfinger.fingerID);
    if (i < 0) return true;
    Finger &f = fingers[i];
    if (motion) {
        f.x = x; f.y = y;
        if (f.kind == Kind::Camera) {
            camera_dx += e->tfinger.dx * input_width;
            camera_dy += e->tfinger.dy * input_height;
            camera_dx = camera_dx < -4.0f * input_width ? -4.0f * input_width : camera_dx > 4.0f * input_width ? 4.0f * input_width : camera_dx;
            camera_dy = camera_dy < -4.0f * input_height ? -4.0f * input_height : camera_dy > 4.0f * input_height ? 4.0f * input_height : camera_dy;
        }
        return true;
    }
    if (up) {
        if (e->type == SDL_EVENT_FINGER_UP) {
            if (f.kind == Kind::Button && !f.sampled) tapped_buttons |= 1ull << f.button;
            if (f.kind == Kind::Settings && inside(x, y, gear((float)input_width, (float)input_height))) settings_request = true;
            if (f.kind == Kind::Item) {
                float dx = x - f.start_x;
                float threshold = .045f * short_side((float)input_width, (float)input_height);
                if (std::fabs(dx) > threshold) item_scroll += dx < 0 ? -1 : 1, item_scroll = item_scroll < -32 ? -32 : item_scroll > 32 ? 32 : item_scroll;
                else tapped_buttons |= 1ull << BTN_Y;
            }
        }
        clear_finger(f);
    }
    return true;
}

extern "C" void touch_controls_input(uint64_t *buttons, int32_t *lx, int32_t *ly) {
    if (!buttons || !lx || !ly) return;
    std::lock_guard<std::mutex> lock(mutex);
    *buttons = 0; *lx = *ly = 0;
    if (!active) { tapped_buttons = 0; return; }
    *buttons = tapped_buttons;
    tapped_buttons = 0;
    for (Finger &f : fingers) {
        if (!f.used) continue;
        if (f.kind == Kind::Button && f.button >= 0 && f.button < 64) {
            *buttons |= 1ull << f.button;
            f.sampled = true;
        } else if (f.kind == Kind::Stick) {
            Point p = stick((float)input_width, (float)input_height);
            float dx = f.x - p.x, dy = p.y - f.y;
            float len = std::sqrt(dx * dx + dy * dy);
            float m = clamp_unit(len / p.radius);
            if (len > 0.0f) *lx = (int32_t)std::lrintf(dx / len * m * 32767.0f),
                              *ly = (int32_t)std::lrintf(dy / len * m * 32767.0f);
            break;
        }
    }
}

extern "C" bool touch_controls_take_camera_delta(float *dx, float *dy) {
    if (!dx || !dy) return false;
    std::lock_guard<std::mutex> lock(mutex);
    *dx = camera_dx; *dy = camera_dy;
    bool moved = camera_dx != 0 || camera_dy != 0;
    camera_dx = camera_dy = 0;
    return moved;
}

extern "C" int touch_controls_take_item_scroll(void) {
    std::lock_guard<std::mutex> lock(mutex);
    int steps = item_scroll;
    item_scroll = 0;
    return steps;
}

extern "C" bool touch_controls_take_settings_request(void) {
    std::lock_guard<std::mutex> lock(mutex);
    bool request = settings_request;
    settings_request = false;
    return request;
}

extern "C" bool touch_controls_visible(void) {
    std::lock_guard<std::mutex> lock(mutex);
    return active;
}

extern "C" void touch_controls_reset(void) {
    std::lock_guard<std::mutex> lock(mutex);
    fingers = {};
    active = false;
    camera_dx = camera_dy = 0;
    tapped_buttons = 0;
    item_scroll = 0;
    settings_request = false;
}

extern "C" void touch_controls_draw(void) {
    ImGuiIO &io = ImGui::GetIO();
    float w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (w <= 0 || h <= 0) return;
    input_width = (int)w;
    input_height = (int)h;
    std::lock_guard<std::mutex> lock(mutex);
    if (!active) return;
    ImDrawList *draw = ImGui::GetBackgroundDrawList();
    float font = std::max(12.0f, short_side(w, h) * .026f);
    for (const Control &c : controls) {
        bool pressed = false;
        for (const Finger &f : fingers) if (f.used && f.kind == Kind::Button && f.button == c.button) pressed = true;
        draw_circle(draw, point(c, w, h), c.label, pressed, font);
    }
    Point p = stick(w, h);
    draw->AddCircleFilled(ImVec2(p.x, p.y), p.radius, IM_COL32(10, 15, 22, 70), 40);
    draw->AddCircle(ImVec2(p.x, p.y), p.radius, IM_COL32(225, 235, 245, 155), 40, 2.0f);
    float kx = p.x, ky = p.y;
    for (const Finger &f : fingers) if (f.used && f.kind == Kind::Stick) { kx = f.x / input_width * w; ky = f.y / input_height * h; break; }
    draw->AddCircleFilled(ImVec2(kx, ky), p.radius * .39f, IM_COL32(225, 235, 245, 170), 32);
    draw->AddCircle(ImVec2(kx, ky), p.radius * .39f, IM_COL32(255, 255, 255, 220), 32, 2.0f);

    Point g = gear(w, h);
    draw_circle(draw, g, "SET", false, font * .72f);
    ImVec2 item_min(.40f * w, .89f * h), item_max(.60f * w, .965f * h);
    bool item_pressed = false;
    for (const Finger &f : fingers) if (f.used && f.kind == Kind::Item) item_pressed = true;
    draw->AddRectFilled(item_min, item_max, item_pressed ? IM_COL32(70, 150, 245, 205) : IM_COL32(10, 15, 22, 128), 12.0f);
    draw->AddRect(item_min, item_max, IM_COL32(225, 235, 245, 170), 12.0f, 0, 2.0f);
    const char *item = "ITEM";
    ImVec2 size = ImGui::CalcTextSize(item);
    draw->AddText(nullptr, font, ImVec2((item_min.x + item_max.x - size.x) * .5f,
                                         (item_min.y + item_max.y - size.y) * .5f),
                  IM_COL32(255, 255, 255, 235), item);
}
