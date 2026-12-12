#include "virtual_pad.h"

#include <cstring>
#include <mutex>
#include <string>
#include "imgui.h"
#include "imgui_internal.h"
#include "pad_preferences.h"
#if MHGU_TOUCH_COMBOS
#include "pad_combo.h"
#endif
#if MHGU_TOUCH_ICONS
#include "pad_icons.h"
#endif
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT
#include "pad_shortcuts.h"
#endif
#if MHGU_TOUCH_FLOATING_STICK
#include "floating_stick.h"
#endif

using namespace touch;
namespace {
constexpr Uint64 tap_ns = 60000000;
struct Finger {
    bool used;
    SDL_TouchID touch;
    SDL_FingerID id;
    size_t control;
    Point origin;
    float x, y;
    int button;
    Uint64 began;
};
std::mutex lock;
int width, height;
SDL_Rect area;
bool controller, enabled, settings;
Finger fingers[10];
constexpr int combo_pulse = BTN_DOWN + 1;
Uint64 taps[combo_pulse + combo_count];

int pulse_slot(int button) { return is_combo(button) ? combo_pulse + Combo1 - button : button; }
Uint64 button_mask(int slot) {
    if (slot < 0) return 0;
    if (slot < combo_pulse) return 1ull << slot;
#if MHGU_TOUCH_COMBOS
    return combo_mask(Combo1 - (slot - combo_pulse));
#else
    return 0;
#endif
}

void clear() {
    for (Finger &f : fingers) f = {};
    for (Uint64 &t : taps) t = 0;
    settings = false;
}
#if MHGU_TOUCH_LAYOUT || MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT || MHGU_TOUCH_FLOATING_STICK
const std::string &preferences_path() {
    static const std::string path = []() -> std::string {
#ifdef __ANDROID__
        if (const char *dir = SDL_GetAndroidInternalStoragePath()) return std::string(dir) + "/virtual-pad.cfg";
#endif
        return {};
    }();
    return path;
}
PadPreferences &preferences() {
    static PadPreferences prefs = preferences_path().empty() ? PadPreferences{} : load_pad_preferences(preferences_path().c_str());
    return prefs;
}
bool save(const PadPreferences &next) {
#ifndef __ANDROID__  // Tests use in-memory settings; file I/O is tested separately.
    if (preferences_path().empty()) return true;
#endif
    return !preferences_path().empty() && save_pad_preferences(preferences_path().c_str(), next);
}
#endif
Point position(size_t i) {
#if MHGU_TOUCH_LAYOUT
    return place(i, area, preferences().layout[i]);
#else
    return place(i, area);
#endif
}
bool visible(int action) {
    if (!available(action) || (controller && action != Gear)) return false;
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT
    if (preferences().flags & shortcut_bit(action)) return false;
#endif
    return true;
}
bool floating(int action) {
#if MHGU_TOUCH_FLOATING_STICK
    return action == Move && (preferences().flags & FloatMove);
#else
    (void)action;
    return false;
#endif
}
const Finger *owner(size_t i) {
    for (const Finger &f : fingers) if (f.used && f.control == i) return &f;
    return nullptr;
}
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT || MHGU_TOUCH_FLOATING_STICK
void release(int action) {
    for (Finger &f : fingers) if (f.used && controls[f.control].action == action) f = {};
    if (action == Dpad) for (int i = BTN_LEFT; i <= BTN_DOWN; ++i) taps[i] = 0;
}
#endif
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT
void toggle(int target) {
    auto &prefs = preferences();
    prefs.flags ^= shortcut_bit(target);
    release(target);
    if (!save(prefs)) SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "Could not save virtual pad shortcut state");
}
#endif
int direction(const Point &p, float x, float y) {
    float dx = x - p.x, dy = y - p.y;
    if (std::max(std::abs(dx), std::abs(dy)) < p.r * .25f) return -1;
    if (std::abs(dx) > std::abs(dy)) return dx > 0 ? BTN_RIGHT : BTN_LEFT;
    return dy > 0 ? BTN_DOWN : BTN_UP;
}
void stick(const Finger &f, const Point &p, int out[2]) {
    float dx = f.x - p.x, dy = p.y - f.y, length = std::hypot(dx, dy);
    float deflection = length / p.r;
    if (deflection <= .12f) return;
    // The game's stick has its own 39.5% dead zone (host_input.c). Preserve slow movement beyond it.
    float tilt = .395f + .605f * (std::min(deflection, 1.f) - .12f) / .88f;
    out[0] = (int)std::lround(dx / length * tilt * 32767);
    out[1] = (int)std::lround(dy / length * tilt * 32767);
}

SDL_Surface *stock_picture(const char *image) {
    if (!image) return nullptr;
    char name[96];
    SDL_snprintf(name, sizeof name, "touch/amber/%s.png", image);
    SDL_IOStream *asset = SDL_IOFromFile(name, "rb");
#ifdef __ANDROID__
    // SDL searches private files first for relative paths. Only decode our packaged artwork here.
    if (asset && !SDL_GetPointerProperty(SDL_GetIOProperties(asset), SDL_PROP_IOSTREAM_ANDROID_AASSET_POINTER, nullptr)) {
        SDL_CloseIO(asset);
        asset = nullptr;
    }
#endif
    return asset ? SDL_LoadPNG_IO(asset, true) : nullptr;
}
struct Picture { ImTextureData texture; bool tried = false, custom = false; };
Picture &picture(size_t i) {
    // shortcut: existing textures live until app exit, replace only when the render snapshots can retire them safely.
    static Picture pictures[count];
    Picture &art = pictures[i];
    if (art.tried) return art;
    art.tried = true;
    SDL_Surface *src = nullptr;
#if MHGU_TOUCH_ICONS && defined(__ANDROID__)
    src = load_custom_pad_icon(controls[i].action);
    art.custom = src != nullptr;
#endif
    if (!src) src = stock_picture(controls[i].image);
    if (!src) return art;
    SDL_Surface *rgba = SDL_ConvertSurface(src, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(src);
    if (rgba) {
        ImTextureData &img = art.texture;
        img.Create(ImTextureFormat_RGBA32, rgba->w, rgba->h);
        img.UseColors = true;
        for (int y = 0; y < rgba->h; ++y)
            std::memcpy(img.GetPixelsAt(0, y), (Uint8 *)rgba->pixels + y * rgba->pitch, (size_t)rgba->w * 4);
        SDL_DestroySurface(rgba);
        ImGui::RegisterUserTexture(&img);
    }
    return art;
}
} // namespace

bool touch::available(int action) {
    if (is_combo(action)) {
#if MHGU_TOUCH_COMBOS
        return combo_mask(action) != 0;
#else
        return false;
#endif
    }
    switch (action) {
#if !MHGU_TOUCH_DPAD_SHORTCUT
    case DpadToggle: return false;
#endif
#if !MHGU_TOUCH_RIGHT_SHORTCUT
    case LookToggle: return false;
#endif
    default: return true;
    }
}
const char *touch::control_name(size_t i) {
    switch (controls[i].action) {
    case Gear: return "Settings";
    case Dpad: return "D-pad";
    case Move: return "Left stick";
    case Look: return "Right stick";
    case DpadToggle: return "D-pad shortcut";
    case LookToggle: return "Right stick shortcut";
    default: return controls[i].label;
    }
}

void touch::draw_control(ImDrawList *dl, size_t i, ImVec2 center, ImVec2 radius, Uint8 alpha, const char *label) {
#if MHGU_TOUCH_COMBOS
    std::string name;
    if (is_combo(controls[i].action)) {
        name = combo_name(controls[i].action);
        label = name.c_str();
    }
#endif
    ImU32 tint = IM_COL32(255, 255, 255, alpha);
    Picture &art = picture(i);
    if (art.texture.Pixels) {
        ImVec2 size = radius;
#if MHGU_TOUCH_ICONS
        if (art.custom) fit_pad_icon(size.x, size.y, art.texture.Width, art.texture.Height);
#endif
        dl->AddImage(art.texture.GetTexRef(), {center.x - size.x, center.y - size.y},
                     {center.x + size.x, center.y + size.y}, {0,0}, {1,1}, tint);
        if (!label) return;
        center.y += radius.y * .65f; // The shortcut's state stays readable over custom artwork.
    } else {
        dl->AddCircleFilled(center, radius.y, IM_COL32(42, 40, 37, 192));
        dl->AddCircle(center, radius.y, IM_COL32(234, 174, 81, alpha));
        if (!label) label = controls[i].label;
    }
    float font = std::min(ImGui::GetFontSize(), radius.y * .85f);
    // shortcut: show only the name prefix that fits; increase the button's size to show more.
    const char *end;
    auto size = ImGui::GetFont()->CalcTextSizeA(font, radius.x * 1.85f, 0, label, nullptr, &end);
    ImVec2 origin{center.x - size.x*.5f, center.y - size.y*.5f};
    if (art.texture.Pixels)
        dl->AddRectFilled({origin.x-2, origin.y}, {origin.x+size.x+2, origin.y+size.y}, IM_COL32(42, 40, 37, 224), 3);
    dl->AddText(ImGui::GetFont(), font, origin, tint, label, end);
}

void virtual_pad_configure(int w, int h, SDL_Rect safe, bool has_controller, bool on) {
    std::lock_guard<std::mutex> guard(lock);
    on = on && w > 0 && h > 0 && safe.w > 0 && safe.h > 0;
    if (w == width && h == height && has_controller == controller && on == enabled && SDL_RectsEqual(&safe, &area)) return;
    clear();
    width = w; height = h; area = safe; controller = has_controller; enabled = on;
#if MHGU_TOUCH_LAYOUT || MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT || MHGU_TOUCH_FLOATING_STICK
    if (on) (void)preferences();
#endif
}
void virtual_pad_reset(void) {
    std::lock_guard<std::mutex> guard(lock);
    clear();
}
#if MHGU_TOUCH_LAYOUT
Layout virtual_pad_layout() {
    std::lock_guard<std::mutex> guard(lock);
    return preferences().layout;
}
bool virtual_pad_set_layout(const Layout &layout) {
    std::lock_guard<std::mutex> guard(lock);
    PadPreferences next = preferences();
    next.layout = layout;
    if (!save(next)) return false;
    preferences() = next;
    clear();
    return true;
}
SDL_Rect virtual_pad_area(int &w, int &h) {
    std::lock_guard<std::mutex> guard(lock);
    w = width;
    h = height;
    return area;
}
#endif
#if MHGU_TOUCH_FLOATING_STICK
bool virtual_pad_floating() {
    std::lock_guard<std::mutex> guard(lock);
    return floating(Move);
}
bool virtual_pad_set_floating(bool on) {
    std::lock_guard<std::mutex> guard(lock);
    PadPreferences next = preferences();
    if (on == floating(Move)) return true;
    next.flags ^= FloatMove;
    if (!save(next)) return false;
    preferences() = next;
    release(Move);
    return true;
}
#endif
bool virtual_pad_event(const SDL_TouchFingerEvent *e, Uint64 now, bool allow_float) {
    std::lock_guard<std::mutex> guard(lock);
    if (!enabled) return false;
    Finger *f = nullptr;
    for (Finger &candidate : fingers)
        if (candidate.used && candidate.touch == e->touchID && candidate.id == e->fingerID) { f = &candidate; break; }
    if (e->type == SDL_EVENT_FINGER_CANCELED || !std::isfinite(e->x) || !std::isfinite(e->y)) {
        if (f) *f = {};
        return f != nullptr;
    }
    float x = std::clamp(e->x, 0.f, 1.f) * width, y = std::clamp(e->y, 0.f, 1.f) * height;
    if (e->type == SDL_EVENT_FINGER_DOWN) {
        if (f) return true;
        auto capture = [&](size_t i, Point p) {
            int action = controls[i].action;
            if (action < 0 && owner(i)) return true;
            for (Finger &free : fingers) if (!free.used) {
                int button = action == Dpad ? direction(p, x, y) : action;
                free = {true, e->touchID, e->fingerID, i, p, x, y, button, now};
                break;
            }
            return true;
        };
        for (size_t i = 0; i < count; ++i) {
            int action = controls[i].action;
            if (!visible(action) || floating(action)) continue;
            Point p = position(i);
            if (inside(action, p, x, y)) return capture(i, p);
        }
#if MHGU_TOUCH_FLOATING_STICK
        if (allow_float && visible(Move) && floating(Move)) {
            constexpr size_t i = index_of(Move);
            Point p = position(i);
            if (!owner(i) && float_origin(area, x, y, p)) return capture(i, p);
        }
#else
        (void)allow_float;
#endif
        return false;
    }
    if (!f) return false;
    const int action = controls[f->control].action;
    Point p = f->origin;
    if (e->type == SDL_EVENT_FINGER_MOTION) {
        f->x = x; f->y = y;
        if (action == Dpad && f->button != direction(p, x, y)) {
            f->button = direction(p, x, y);
            f->began = now;
        } else if (action <= Gear && !is_combo(action) && !inside(action, p, x, y)) {
            f->button = -1;
        }
    } else if (e->type == SDL_EVENT_FINGER_UP) {
        int slot = pulse_slot(f->button);
        if (slot >= 0 && now < f->began + tap_ns) taps[slot] = f->began + tap_ns;
        if (f->button == action && action <= Gear && !is_combo(action) && inside(action, p, x, y)) {
            if (action == Gear) settings = true;
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT
            else if (int target = shortcut_target(action)) toggle(target);
#endif
        }
        *f = {};
    }
    return true;
}
Uint64 virtual_pad_sample(Uint64 now, int sticks[4], bool *open_settings) {
    std::lock_guard<std::mutex> guard(lock);
    Uint64 buttons = 0;
    *open_settings = settings;
    settings = false;
    std::fill_n(sticks, 4, 0);
    for (size_t i = 0; i < SDL_arraysize(taps); ++i) if (taps[i] > now) buttons |= button_mask((int)i);
    for (const Finger &f : fingers) if (f.used) {
        int action = controls[f.control].action;
        buttons |= button_mask(pulse_slot(f.button));
        if (action == Move || action == Look) stick(f, f.origin, sticks + (action == Look ? 2 : 0));
    }
    return buttons;
}
bool virtual_pad_visible(void) {
    std::lock_guard<std::mutex> guard(lock);
    return enabled;
}
void virtual_pad_draw(void) {
    std::lock_guard<std::mutex> guard(lock);
    if (!enabled) return;
    ImVec2 display = ImGui::GetIO().DisplaySize;
    const float sx = display.x / width, sy = display.y / height;
    ImDrawList *dl = ImGui::GetBackgroundDrawList();
    // Match hit priority if layout editing puts buttons on top of one another.
    for (size_t i = count; i-- > 0;) {
        int action = controls[i].action;
        if (!visible(action)) continue;
        const Finger *held = owner(i);
        if (!held && floating(action)) continue;
        Point p = held ? held->origin : position(i);
        const bool digital = action >= 0 || is_combo(action);
        float r = p.r * (held && digital ? .91f : 1.f);
        const char *label = nullptr;
#if MHGU_TOUCH_DPAD_SHORTCUT || MHGU_TOUCH_RIGHT_SHORTCUT
        label = shortcut_label(action, preferences().flags);
#endif
        draw_control(dl, i, {p.x * sx, p.y * sy}, {r * sx, r * sy}, held || (!digital && action <= Gear) ? 255 : 190, label);
        if (held && (action == Move || action == Look)) {
            float dx = held->x - p.x, dy = held->y - p.y;
            float k = p.r * .60f / std::max(p.r, std::hypot(dx, dy));
            ImVec2 thumb((p.x + dx*k)*sx, (p.y + dy*k)*sy);
            dl->AddCircle(thumb, p.r * .36f * sy, IM_COL32(255, 200, 100, 235), 0, std::max(2.f, p.r*.046f*sy));
        }
    }
}
