#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "imgui_internal.h"
#include "hle/input.h"
#include "touch/gestures.h"
#include "touch/virtual_pad.h"
#include "touch/layout_editor.h"
#include "touch/pad_preferences.h"
#include "touch/pad_combo.h"
#include "touch/pad_shortcuts.h"
#include "touch/pad_icons.h"

static SDL_TouchFingerEvent finger(SDL_EventType type, SDL_FingerID id, float x, float y, SDL_TouchID device = 1) {
    SDL_TouchFingerEvent e{};
    e.type = type; e.fingerID = id; e.touchID = device; e.x = x; e.y = y;
    return e;
}
static bool pad(SDL_EventType type, SDL_FingerID id, float x, float y, Uint64 now, SDL_TouchID device = 1, bool allow_float = false) {
    auto e = finger(type, id, x, y, device);
    return virtual_pad_event(&e, now, allow_float);
}
static void swipe(SDL_EventType type, SDL_FingerID id, float x, float y, bool item, Uint64 now) {
    auto e = finger(type, id, x, y);
    touch_gestures_event(&e, e.x, e.y, item, now);
}
static void test_buttons() {
    virtual_pad_configure(1600, 900, {0, 0, 1600, 900}, false, true);
    int axes[4]{};
    bool settings = false;
    assert(pad(SDL_EVENT_FINGER_DOWN, 1, .964f, .729f, 10)); // A
    assert(pad(SDL_EVENT_FINGER_DOWN, 1, .090f, .823f, 11, 2)); // Left stick on another device with the same finger ID.
    assert(pad(SDL_EVENT_FINGER_MOTION, 1, .140f, .823f, 12, 2));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 2, .801f, .855f, 13)); // Right stick is hidden on first launch.
    assert(!pad(SDL_EVENT_FINGER_MOTION, 2, .801f, .775f, 14));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 3, .50f, .50f, 15)); // Blank screen belongs to the gesture module.
    assert(virtual_pad_sample(20, axes, &settings) == (1ull << BTN_A));
    assert(axes[0] > 13000 && std::abs(axes[1]) < 100 && axes[2] == 0 && axes[3] == 0);
    // A short A tap still reaches the game, but cancellation clears the stick immediately.
    assert(pad(SDL_EVENT_FINGER_UP, 1, .964f, .729f, 30));
    assert(pad(SDL_EVENT_FINGER_CANCELED, 1, .140f, .823f, 31, 2));
    int released[4]{};
    assert(virtual_pad_sample(40, released, &settings) == (1ull << BTN_A));
    for (int axis : released) assert(axis == 0);
    assert(!virtual_pad_sample(60000011, released, &settings));

    assert(pad(SDL_EVENT_FINGER_DOWN, 4, .076f, .50f, 60000012));
    assert(virtual_pad_sample(60000013, released, &settings) == (1ull << BTN_UP));
    assert(pad(SDL_EVENT_FINGER_MOTION, 4, .12f, .575f, 60000014));
    assert(virtual_pad_sample(60000015, released, &settings) == (1ull << BTN_RIGHT));
    virtual_pad_configure(1600, 900, {60, 0, 1540, 900}, false, true); // Insets change while held.
    assert(!virtual_pad_sample(60000016, released, &settings));

    virtual_pad_configure(1600, 900, {0, 0, 1600, 900}, true, true);
    assert(!pad(SDL_EVENT_FINGER_DOWN, 5, .964f, .729f, 90)); // Real controller hides only the game controls.
    assert(pad(SDL_EVENT_FINGER_DOWN, 6, .955f, .080f, 91)); // Gear still works.
    assert(pad(SDL_EVENT_FINGER_MOTION, 6, .9f, .16f, 92));
    assert(pad(SDL_EVENT_FINGER_UP, 6, .955f, .080f, 93));
    virtual_pad_sample(94, released, &settings);
    assert(!settings);
    assert(pad(SDL_EVENT_FINGER_DOWN, 6, .955f, .080f, 95));
    assert(pad(SDL_EVENT_FINGER_UP, 6, .955f, .080f, 96));
    virtual_pad_sample(97, released, &settings);
    assert(settings);
    virtual_pad_sample(98, released, &settings);
    assert(!settings);
    virtual_pad_reset();
}
static void test_gestures() {
    int steps = 0;
    swipe(SDL_EVENT_FINGER_DOWN, 1, .50f, .50f, false, 1);
    swipe(SDL_EVENT_FINGER_MOTION, 1, .51f, .50f, false, 2);
    assert(!touch_gestures_sample(3, &steps) && steps == 0);
    swipe(SDL_EVENT_FINGER_MOTION, 1, .51f, .38f, false, 4);
    assert(touch_gestures_sample(5, &steps) == (1ull << BTN_UP) && steps == 0);
    swipe(SDL_EVENT_FINGER_MOTION, 1, .51f, .24f, false, 50000000);
    assert(!touch_gestures_sample(90000000, &steps));
    swipe(SDL_EVENT_FINGER_MOTION, 1, .51f, .23f, false, 150000000);
    assert(touch_gestures_sample(150000001, &steps) == (1ull << BTN_UP));
    swipe(SDL_EVENT_FINGER_UP, 1, .51f, .23f, false, 151000000);
    swipe(SDL_EVENT_FINGER_DOWN, 2, .80f, .90f, true, 320000000);
    swipe(SDL_EVENT_FINGER_MOTION, 2, .82f, .80f, false, 330000000); // Vertical on the item strip does not cycle items.
    assert(!touch_gestures_sample(331000000, &steps) && steps == 0);
    swipe(SDL_EVENT_FINGER_UP, 2, .62f, .88f, false, 340000000); // Gesture keeps the item mode selected at down.
    assert(!touch_gestures_sample(341000000, &steps) && steps == 1);
    assert(!touch_gestures_sample(342000000, &steps) && steps == 0);
    swipe(SDL_EVENT_FINGER_DOWN, 3, .50f, .50f, false, 500000000);
    swipe(SDL_EVENT_FINGER_MOTION, 3, .62f, .50f, false, 520000000);
    swipe(SDL_EVENT_FINGER_CANCELED, 3, .62f, .50f, false, 521000000);
    assert(!touch_gestures_sample(522000000, &steps) && steps == 0);
}
static void test_preferences() {
    using namespace touch;
    std::string file = std::string(SDL_GetBasePath()) + "touch-test-" + std::to_string(SDL_GetTicksNS()) + ".cfg";
    auto load = [&] { return load_pad_preferences(file.c_str()); };
    assert(load().flags == HideLook && load().layout[index_of(BTN_A)].scale == 0);
    const char old_default[] = "MHGU-touch-1 0\n";
    assert(SDL_SaveFile(file.c_str(), old_default, sizeof old_default - 1) && load().flags == HideLook);
    const char old[] = "MHGU-touch-1 7\n-6 .9 .3 1.2\n-2 .75 .8 1.4\n-1 .17 .8 1.1\n";
    assert(SDL_SaveFile(file.c_str(), old, sizeof old - 1));
    auto prefs = load();
    assert(prefs.flags == (HideDpad | HideLook) && prefs.layout[index_of(LookToggle)].scale == 1.2f);
    assert(prefs.layout[index_of(Look)].scale == 1.4f && prefs.layout[index_of(Move)].scale == 1.1f);
    prefs.flags = HideDpad | FloatMove; // A new opt-in to right stick visibility and left float survives reload.
    auto &a = prefs.layout[index_of(BTN_A)];
    a = {.52f, .39f, 1.6f};
    prefs.layout[index_of(DpadToggle)] = {.9f, .3f, 1.2f};
    prefs.layout[index_of(Combo10)] = {.5f, .3f, 1.3f};  // Keep the placement of a disabled slot.
    assert(save_pad_preferences(file.c_str(), prefs));
    const auto restored = load();
    const auto copied = restored.layout[index_of(BTN_A)];
    assert(copied.x == a.x && copied.y == a.y && copied.scale == a.scale);
    assert(restored.flags == prefs.flags && restored.layout[index_of(DpadToggle)].scale == 1.2f);
    assert(!available(Combo10) && restored.layout[index_of(Combo10)].scale == 1.3f);
    a.scale = 5;
    assert(!save_pad_preferences(file.c_str(), prefs) && load().layout[index_of(BTN_A)].scale == copied.scale);
    const std::string bad[] = {"MHGU-touch-3 0\n", "MHGU-touch-1 8\n", "MHGU-touch-2 0\n0 nan .4 1\n",
        "MHGU-touch-2 0\n0 .5 .4\n", "MHGU-touch-2 0\n0 .5 .4 1\n0 .2 .2 1\n", std::string(2049, 'x')};
    for (const auto &bytes : bad) {
        assert(SDL_SaveFile(file.c_str(), bytes.data(), bytes.size()));
        auto defaults = load();
        assert(defaults.flags == HideLook && defaults.layout[index_of(BTN_A)].scale == 0);
    }
    assert(SDL_RemovePath(file.c_str()));
}

static void test_layout_hits() {
    using namespace touch;
    SDL_Rect area = {0, 0, 1600, 900};
    virtual_pad_configure(1600, 900, area, false, true);
    auto layout = virtual_pad_layout();
    size_t a = index_of(BTN_A);
    layout[a] = {.5f, .36f, 2.f};
    assert(virtual_pad_set_layout(layout));
    int axes[4]{};
    bool settings;
    assert(!pad(SDL_EVENT_FINGER_DOWN, 31, .964f, .729f, 10)); // The original A location is free for swipes.
    assert(pad(SDL_EVENT_FINGER_DOWN, 32, .55f, .36f, 11)); // Outside the original radius, inside the new radius.
    assert(virtual_pad_sample(12, axes, &settings) == (1ull << BTN_A));
    area = {100, 50, 1500, 800};
    virtual_pad_configure(1600, 900, area, false, true);
    assert(!virtual_pad_sample(13, axes, &settings));
    assert(pad(SDL_EVENT_FINGER_DOWN, 33, 850.f/1600, 338.f/900, 14)); // Same fractions in the new safe area.
    virtual_pad_configure(1600, 900, area, false, false); // Settings (including the editor) has exclusive touch input.
    assert(!virtual_pad_visible() && !pad(SDL_EVENT_FINGER_DOWN, 34, 850.f/1600, 338.f/900, 15));
    assert(!virtual_pad_sample(16, axes, &settings));
    Point edge = place(a, area, {0, 1, 2});
    assert(edge.x == area.x + edge.r && edge.y == area.y + area.h - edge.r);
    assert(virtual_pad_set_layout({}));
}

static void shortcut(float y, Uint64 now) {
    assert(pad(SDL_EVENT_FINGER_DOWN, 90, .955f, y, now));
    assert(pad(SDL_EVENT_FINGER_UP, 90, .955f, y, now + 1));
}
static void test_shortcuts() {
    using namespace touch;
    assert(shortcut_target(LookToggle) == Look && shortcut_bit(Move) == 0);
    assert(std::string(shortcut_label(LookToggle, 0)) == "RS+");
    assert(std::string(shortcut_label(LookToggle, HideLook)) == "RS-");
    virtual_pad_configure(1600, 900, {0, 0, 1600, 900}, false, true);
    int axes[4]{};
    bool settings;
    assert(pad(SDL_EVENT_FINGER_DOWN, 1, .076f, .50f, 10)); // Short D-pad tap already queued.
    assert(pad(SDL_EVENT_FINGER_UP, 1, .076f, .50f, 11));
    assert(pad(SDL_EVENT_FINGER_DOWN, 2, .12f, .575f, 12)); // D-pad simultaneously held.
    shortcut(.326f, 13); // Show the fixed right stick.
    assert(pad(SDL_EVENT_FINGER_DOWN, 3, .801f, .855f, 15));
    assert(pad(SDL_EVENT_FINGER_MOTION, 3, .801f, .775f, 16));
    assert(pad(SDL_EVENT_FINGER_DOWN, 4, .722f, .905f, 17)); // R3 remains independent.
    assert(pad(SDL_EVENT_FINGER_DOWN, 90, .955f, .203f, 18));
    assert(pad(SDL_EVENT_FINGER_CANCELED, 90, .955f, .203f, 19));
    assert(virtual_pad_sample(20, axes, &settings) & (1ull << BTN_UP));
    shortcut(.203f, 21); // Hiding D-pad leaves the right stick and R3 held.
    assert(virtual_pad_sample(23, axes, &settings) == (1ull << BTN_RSTICK));
    assert(axes[3] > 13000);
    assert(!pad(SDL_EVENT_FINGER_MOTION, 2, .12f, .575f, 24));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 5, .076f, .50f, 25));
    assert(pad(SDL_EVENT_FINGER_DOWN, 6, .090f, .823f, 26));
    assert(pad(SDL_EVENT_FINGER_MOTION, 6, .140f, .823f, 27));
    assert(virtual_pad_sample(28, axes, &settings) == (1ull << BTN_RSTICK) && axes[0] > 13000 && axes[3] > 13000);
    shortcut(.326f, 29); // Hiding the right stick releases only its axis, not movement or R3.
    assert(virtual_pad_sample(31, axes, &settings) == (1ull << BTN_RSTICK) && axes[0] > 13000 && axes[2] == 0 && axes[3] == 0);
    assert(!pad(SDL_EVENT_FINGER_MOTION, 3, .801f, .775f, 32));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 7, .801f, .855f, 33));
    assert(pad(SDL_EVENT_FINGER_UP, 6, .140f, .823f, 34));
    assert(virtual_pad_sample(35, axes, &settings) == (1ull << BTN_RSTICK));
    for (int axis : axes) assert(axis == 0);
    virtual_pad_reset(); // Focus changes don't reset the player's choices.
    shortcut(.203f, 36); // Re-show just D-pad.
    assert(pad(SDL_EVENT_FINGER_DOWN, 5, .076f, .50f, 38));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 3, .801f, .855f, 39));
    assert(pad(SDL_EVENT_FINGER_DOWN, 6, .090f, .823f, 40));
    virtual_pad_reset();
}

static void test_float() {
    SDL_Rect safe{0, 0, 1600, 900};
    virtual_pad_configure(1600, 900, safe, false, true);
    int axes[4]{};
    bool settings;
    assert(pad(SDL_EVENT_FINGER_DOWN, 1, .090f, .823f, 1));
    assert(pad(SDL_EVENT_FINGER_MOTION, 1, .140f, .823f, 2));
    assert(virtual_pad_set_floating(true));
    assert(!virtual_pad_sample(5, axes, &settings) && axes[0] == 0 && axes[3] == 0);
    assert(!pad(SDL_EVENT_FINGER_DOWN, 7, .80f, .64f, 6, 1, true)); // No floating stick on the right.

    auto route = [](SDL_EventType type, SDL_FingerID id, float x, float y, bool allow_float, bool items, Uint64 now) {
        bool held = pad(type, id, x, y, now, 1, allow_float);
        if (!held) swipe(type, id, x, y, items, now);
        return held;
    };
    // The hidden right stick's old position is blank for swipes.
    assert(!route(SDL_EVENT_FINGER_DOWN, 9, .801f, .855f, true, false, 7));
    assert(!route(SDL_EVENT_FINGER_UP, 9, .801f, .735f, false, false, 8));
    int steps;
    assert(touch_gestures_sample(9, &steps) == (1ull << BTN_UP) && steps == 0);
    touch_gestures_reset();
    // The dispatcher excludes menu and item swipes even when they start in the floating region.
    assert(!route(SDL_EVENT_FINGER_DOWN, 2, .20f, .64f, false, false, 10));
    assert(!route(SDL_EVENT_FINGER_UP, 2, .20f, .52f, false, false, 11));
    assert(touch_gestures_sample(12, &steps) == (1ull << BTN_UP) && steps == 0);
    touch_gestures_reset();
    assert(!route(SDL_EVENT_FINGER_DOWN, 3, .28f, .92f, false, true, 14));
    assert(!route(SDL_EVENT_FINGER_UP, 3, .18f, .92f, false, true, 15));
    assert(!touch_gestures_sample(16, &steps) && steps == 1);
    touch_gestures_reset();

    assert(route(SDL_EVENT_FINGER_DOWN, 4, .20f, .64f, true, false, 20));
    assert(!virtual_pad_sample(21, axes, &settings) && axes[0] == 0 && axes[1] == 0); // New origin is neutral.
    assert(route(SDL_EVENT_FINGER_MOTION, 4, .29f, .55f, false, false, 22));
    assert(!touch_gestures_sample(23, &steps));
    assert(!route(SDL_EVENT_FINGER_DOWN, 5, .19f, .72f, true, false, 24)); // Another finger can't steal movement.
    assert(route(SDL_EVENT_FINGER_DOWN, 6, .181f, .905f, true, false, 25)); // Fixed L3 inside the float region has priority.
    assert(virtual_pad_sample(26, axes, &settings) == (1ull << BTN_LSTICK));
    assert(axes[0] > 28000 && axes[1] > 13000 && axes[2] == 0 && axes[3] == 0);
    shortcut(.326f, 27); // Showing the right stick doesn't release the floating left stick.
    assert(virtual_pad_sample(29, axes, &settings) == (1ull << BTN_LSTICK) && axes[0] > 28000 && axes[1] > 13000);
    assert(route(SDL_EVENT_FINGER_UP, 4, .29f, .55f, false, false, 30));
    assert(virtual_pad_sample(31, axes, &settings) == (1ull << BTN_LSTICK));
    for (int axis : axes) assert(axis == 0);
    shortcut(.326f, 32);
    assert(virtual_pad_floating() && pad(SDL_EVENT_FINGER_DOWN, 7, .20f, .68f, 34, 1, true));
    assert(virtual_pad_set_floating(false));
    assert(!pad(SDL_EVENT_FINGER_DOWN, 8, .20f, .68f, 35, 1, true));
    assert(!pad(SDL_EVENT_FINGER_MOTION, 7, .28f, .68f, 36));
    assert(pad(SDL_EVENT_FINGER_DOWN, 8, .090f, .823f, 37));
    virtual_pad_reset();
    touch_gestures_reset();
}

static void test_combos() {
    using namespace touch;
    constexpr Uint64 tap = 60000000;
    constexpr Uint16 main = (1 << BTN_A) | (1 << BTN_B) | (1 << BTN_UP);
    constexpr Uint16 plus_minus = (1 << BTN_PLUS) | (1 << BTN_MINUS);
    constexpr Uint16 tenth = (1 << BTN_X) | (1 << BTN_R);
    static_assert(combo_count == 10 && Combo1 == -7 && Combo3 == -9 && Combo10 == -16);
    std::string file = std::string(SDL_GetBasePath()) + "combo-test-" + std::to_string(SDL_GetTicksNS());
    std::string legacy = file + "-v1";
    auto load = [&] { return load_pad_combos(file.c_str(), legacy.c_str()); };
    assert(!load()[0].mask);
    const Uint16 v1[] = {SDL_Swap16LE(main), SDL_Swap16LE(plus_minus), SDL_Swap16LE(1)};
    assert(SDL_SaveFile(legacy.c_str(), v1, sizeof v1));
    auto configured = load();
    assert(configured[0].mask == main && configured[1].mask == plus_minus && !configured[2].mask);
    assert(!configured.back().mask && configured.back().name.empty());
    configured[1].name = std::string(combo_name_limit, 'x');
    configured[2].name = "已关闭";
    configured.back() = {tenth, "连击##10"};
    assert(save_pad_combos(file.c_str(), configured));
    auto expect_preserved = [&] {
        const auto restored = load();
        for (size_t i = 0; i < configured.size(); ++i)
            assert(restored[i].mask == configured[i].mask && restored[i].name == configured[i].name);
    };
    expect_preserved();
    auto invalid = configured;
    invalid[0].mask = 1;
    assert(!save_pad_combos(file.c_str(), invalid));
    invalid = configured;
    invalid[1].name = std::string(combo_name_limit + 1, 'x');
    assert(!save_pad_combos(file.c_str(), invalid));
    invalid[1].name = "partial \xE4\xB8";  // Truncated UTF-8.
    assert(!save_pad_combos(file.c_str(), invalid));
    expect_preserved();
    assert(SDL_SaveFile(file.c_str(), "x", 1));
    assert(!load()[0].mask && SDL_RemovePath(file.c_str()));
    assert(load()[0].mask == main && SDL_RemovePath(legacy.c_str()));

    SDL_Rect safe{0, 0, 1600, 900};
    virtual_pad_configure(1600, 900, safe, false, true);
    auto key = [&](int action, SDL_EventType event, SDL_FingerID id, Uint64 now) {
        size_t i = index_of(action);
        Point p = place(i, safe, virtual_pad_layout()[i]);
        return pad(event, id, p.x / 1600, p.y / 900, now);
    };
    auto sample = [&](Uint64 now) {
        int axes[4]{};
        bool settings;
        auto buttons = virtual_pad_sample(now, axes, &settings);
        assert(!settings);
        return buttons;
    };
    assert(!key(Combo1, SDL_EVENT_FINGER_DOWN, 1, 1));
    assert(!set_combo_mask(Combo1, 1) && !set_combo_mask(BTN_A, main));
    assert(set_combo_mask(Combo1, main) && set_combo_mask(Combo2, plus_minus));
    assert(!available(Combo10) && combo_name(Combo10) == "C10");
    assert(set_combo_name(Combo10, "连击") && !available(Combo10));
    assert(!set_combo_name(Combo10, "One\nTwo") && !set_combo_name(BTN_A, "bad"));
    assert(set_combo_mask(Combo10, tenth) && combo_name(Combo10) == "连击");

    auto layout = virtual_pad_layout();
    layout[index_of(Combo1)] = {.55f, .32f, 1.5f};
    layout[index_of(Combo10)] = {.30f, .67f, 1.4f};
    assert(virtual_pad_set_layout(layout) && available(Combo1));
    Point old = place(index_of(Combo1), safe);
    assert(!pad(SDL_EVENT_FINGER_DOWN, 1, old.x / 1600, old.y / 900, 2));
    assert(key(Combo1, SDL_EVENT_FINGER_DOWN, 1, 3) && sample(4) == main);
    assert(key(BTN_A, SDL_EVENT_FINGER_DOWN, 2, 5) && sample(6) == main);
    assert(key(Combo2, SDL_EVENT_FINGER_DOWN, 3, 7) && sample(8) == (main | plus_minus));
    assert(key(Combo2, SDL_EVENT_FINGER_CANCELED, 3, 9) && sample(10) == main);
    assert(key(Combo10, SDL_EVENT_FINGER_DOWN, 10, 11) && sample(12) == (main | tenth));
    assert(key(Combo10, SDL_EVENT_FINGER_UP, 10, 13) && sample(14) == (main | tenth)); // C10 short tap.
    assert(key(Combo1, SDL_EVENT_FINGER_UP, 1, tap + 14) && sample(tap + 15) == (1ull << BTN_A));
    assert(key(BTN_A, SDL_EVENT_FINGER_CANCELED, 2, tap + 16) && sample(tap + 17) == 0);

    assert(key(Combo1, SDL_EVENT_FINGER_DOWN, 4, tap + 18) && key(Combo1, SDL_EVENT_FINGER_UP, 4, tap + 19));
    shortcut(.203f, tap + 20); // Hiding the D-pad must not strip the combo slot's Up bit.
    assert(sample(tap + 22) == main && sample(2 * tap + 18) == 0);
    shortcut(.203f, 2 * tap + 19);
    assert(key(Combo1, SDL_EVENT_FINGER_DOWN, 5, 2 * tap + 22));
    virtual_pad_configure(1600, 900, safe, true, true);
    assert(sample(2 * tap + 23) == 0 && !key(Combo1, SDL_EVENT_FINGER_DOWN, 6, 2 * tap + 24));
    assert(set_combo_mask(Combo1, 0) && set_combo_mask(Combo2, 0) && set_combo_mask(Combo10, 0));
    assert(!available(Combo1) && virtual_pad_layout()[index_of(Combo1)].scale == 1.5f);
    assert(!available(Combo10) && virtual_pad_layout()[index_of(Combo10)].scale == 1.4f && combo_name(Combo10) == "连击");
    assert(set_combo_name(Combo10, "") && combo_name(Combo10) == "C10");
    assert(virtual_pad_set_layout({}));
}

static void test_custom_icons() {
    using namespace touch;
    const std::string prefix = std::string(SDL_GetBasePath()) + "icon-test-" + std::to_string(SDL_GetTicksNS());
    const std::string source = prefix + "-in.png", target = prefix + "-out.png";
    auto save = [&](int w, int h) {
        SDL_Surface *src = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
        assert(src && SDL_FillSurfaceRect(src, nullptr, SDL_MapSurfaceRGBA(src, 0, 0, 0, 0)));
        assert(SDL_WriteSurfacePixel(src, 1, 1, 225, 30, 10, 192));
        assert(SDL_SavePNG(src, source.c_str()));
        SDL_DestroySurface(src);
    };
    auto verify = [&] {
        SDL_Surface *icon = load_pad_icon(target.c_str());
        assert(icon && icon->w == 12 && icon->h == 6);
        Uint8 red, alpha;
        assert(SDL_ReadSurfacePixel(icon, 0, 0, nullptr, nullptr, nullptr, &alpha) && alpha == 0);
        assert(SDL_ReadSurfacePixel(icon, 1, 1, &red, nullptr, nullptr, &alpha) && red == 225 && alpha == 192);
        float x = 60, y = 60;
        fit_pad_icon(x, y, icon->w, icon->h);
        assert(x == 60 && y == 30);
        SDL_DestroySurface(icon);
    };
    assert(!load_pad_icon(target.c_str())); // No override: use the stock icon.
    save(12, 6);
    assert(import_pad_icon(source.c_str(), target.c_str()));
    verify();
    save(513, 6);
    assert(!import_pad_icon(source.c_str(), target.c_str()));
    assert(SDL_SaveFile(source.c_str(), "broken", 6));
    assert(!load_pad_icon(source.c_str()) && !import_pad_icon(source.c_str(), target.c_str()));
    std::string oversized(2 * 1024 * 1024 + 1, 'x');
    assert(SDL_SaveFile(source.c_str(), oversized.data(), oversized.size()));
    assert(!import_pad_icon(source.c_str(), target.c_str()));
    verify(); // Failures do not overwrite a previous custom icon.
    assert(SDL_RemovePath(target.c_str()) && !load_pad_icon(target.c_str()) && SDL_RemovePath(source.c_str()));
}

static void test_art_and_editor() {
    using namespace touch;
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {1600, 900};
    SDL_Rect safe = {0, 0, 1600, 900};
    virtual_pad_configure(1600, 900, safe, false, true);
    struct Sprite {
        const ImTextureData *image;
        ImVec2 min, max;
        ImVec2 center() const { return {(min.x + max.x) * .5f, (min.y + max.y) * .5f}; }
    };
    auto artwork = [] {
        std::vector<Sprite> sprites;
        for (const ImDrawList *list : ImGui::GetDrawData()->CmdLists) for (const auto &cmd : list->CmdBuffer)
            if (const auto *image = cmd.TexRef._TexData; cmd.ElemCount && image && image->UseColors) {
                assert(cmd.ElemCount == 6 && image->Width == image->Height && image->Width <= 192);
                sprites.push_back({image, list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset]].pos,
                                          list->VtxBuffer[cmd.VtxOffset + list->IdxBuffer[cmd.IdxOffset + 2]].pos});
            }
        return sprites;
    };
    auto game_art = [&] {
        ImGui::NewFrame();
        virtual_pad_draw();
        ImGui::Render();
        return artwork();
    };
    auto has_center = [](const std::vector<Sprite> &sprites, Point p) {
        return std::any_of(sprites.begin(), sprites.end(), [=](const Sprite &s) {
            return std::abs(s.center().x - p.x) < .1f && std::abs(s.center().y - p.y) < .1f;
        });
    };
    const auto left = place(index_of(Move), safe), right = place(index_of(Look), safe);
    const auto fixed = game_art();
    assert(fixed.size() == 15 && has_center(fixed, left) && !has_center(fixed, right));
    shortcut(.203f, 1);
    assert(game_art().size() == 14);
    assert(virtual_pad_set_floating(true));
    auto floating = game_art();
    assert(floating.size() == 13 && !has_center(floating, left) && !has_center(floating, right));
    assert(pad(SDL_EVENT_FINGER_DOWN, 30, .20f, .64f, 3, 1, true));
    assert(has_center(game_art(), {.20f * 1600, .64f * 900, 0}));
    assert(pad(SDL_EVENT_FINGER_UP, 30, .20f, .64f, 4));
    assert(game_art().size() == 13);
    virtual_pad_configure(1600, 900, safe, true, true);
    assert(game_art().size() == 1); // Only the gear, even with user settings.

    // The editor must use the game's insets and logical-to-pixel mapping, not fit buttons to a preview.
    constexpr int w = 1200, h = 700;
    safe = {64, 16, 1104, 650};
    virtual_pad_configure(w, h, safe, false, true);
    const auto before = game_art();
    const auto a = place(index_of(BTN_A), safe);
    assert(pad(SDL_EVENT_FINGER_DOWN, 31, a.x / w, a.y / h, 5));
    virtual_pad_configure(w, h, safe, false, false); // Host menu disables game touch while editing.
    assert(!pad(SDL_EVENT_FINGER_DOWN, 32, a.x / w, a.y / h, 6));
    int axes[4];
    bool settings;
    assert(!virtual_pad_sample(7, axes, &settings) && !settings);
    for (int axis : axes) assert(axis == 0);

    auto frame = [&] {
        ImGui::NewFrame();
        bool close = layout_editor_draw(0);
        ImGui::Render();
        return close;
    };
    auto pointer = [&](ImVec2 pos, int down) {
        io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
        io.AddMousePosEvent(pos.x, pos.y);
        if (down >= 0) io.AddMouseButtonEvent(ImGuiMouseButton_Left, down != 0);
        return frame();
    };
    auto find_icon = [](const std::vector<Sprite> &sprites, const ImTextureData *image) {
        auto it = std::find_if(sprites.begin(), sprites.end(), [=](const Sprite &s) { return s.image == image; });
        assert(it != sprites.end());
        return *it;
    };
    auto near = [](ImVec2 a, ImVec2 b, float tolerance) {
        return std::abs(a.x - b.x) < tolerance && std::abs(a.y - b.y) < tolerance;
    };
    auto same_bounds = [&](Sprite a, Sprite b) { return near(a.min, b.min, .01f) && near(a.max, b.max, .01f); };
    auto click = [&](ImVec2 pos) {
        assert(!pointer(pos, -1));
        assert(!pointer(pos, 1));
        return pointer(pos, 0) || frame();
    };
    auto tools = [] { return ImGui::FindWindowByName("##TouchLayoutTools"); };
    auto tool_pos = [&](float fraction, int row = 0) {
        const auto &rect = tools()->WorkRect;
        float height = ImGui::GetFrameHeight();
        return ImVec2{rect.Min.x + fraction * rect.GetWidth(),
                      rect.Min.y + height * .5f + row * (height + ImGui::GetStyle().ItemSpacing.y)};
    };
    layout_editor_open();
    assert(!frame() && !frame());
    assert(ImGui::FindWindowByName("##TouchLayout")->Flags & ImGuiWindowFlags_NoBackground);
    assert(tools()->Size.x < io.DisplaySize.x * .5f && tools()->Size.y < io.DisplaySize.y * .25f);
    const auto initial = artwork();
    assert(before.size() == 13 && initial.size() == 16); // Hidden buttons still have editable positions.
    for (const auto &sprite : before) assert(same_bounds(sprite, find_icon(initial, sprite.image)));
    const auto *image = initial.back().image; // The selected A button is drawn last.
    assert(near(initial.back().center(), {a.x * (io.DisplaySize.x / w), a.y * (io.DisplaySize.y / h)}, .01f));
    auto drag_to = [&](ImVec2 to) {
        ImVec2 from = find_icon(artwork(), image).center();
        assert(!pointer(from, -1) && !pointer(from, 1) && !pointer(to, -1) && !pointer(to, 0));
        assert(near(find_icon(artwork(), image).center(), to, 2));
    };
    float toolbar_y = tools()->Pos.y;
    ImVec2 covered{tool_pos(.5f).x, toolbar_y + tools()->Size.y - 12};
    drag_to(covered); // The toolbar must not interrupt a drag or constrain the layout area.
    const float dock = 1 - ImGui::GetFrameHeight() * .5f / tools()->WorkRect.GetWidth();
    assert(!click(tool_pos(dock)));
    assert(tools()->Pos.y > toolbar_y + 250);
    drag_to({covered.x - 175, covered.y + 250}); // The button under the toolbar can be reached again.
    assert(click(tool_pos(.12f))); // Cancel discards the draft.
    assert(!virtual_pad_layout()[index_of(BTN_A)].scale);

    layout_editor_open();
    assert(!frame() && !frame());
    drag_to({1050, 460});
    assert(!click(tool_pos(.9f, 1)));
    const auto resized = find_icon(artwork(), image);
    assert(resized.max.x - resized.min.x > 1.2f * (initial.back().max.x - initial.back().min.x));
    assert(click(tool_pos(.78f)));
    assert(virtual_pad_floating()); // Saving layout didn't touch the other preferences.
    virtual_pad_configure(w, h, safe, false, true);
    assert(same_bounds(resized, find_icon(game_art(), image)));
    const ImVec2 target = resized.center();
    assert(pad(SDL_EVENT_FINGER_DOWN, 33, target.x / io.DisplaySize.x, target.y / io.DisplaySize.y, 8));
    assert(virtual_pad_sample(9, axes, &settings) == (1ull << BTN_A));

    virtual_pad_configure(w, h, safe, false, false);
    layout_editor_open();
    assert(!frame() && !frame());
    assert(!click(tool_pos(.45f))); // Restore defaults still needs Save.
    assert(same_bounds(initial.back(), find_icon(artwork(), image)));
    assert(virtual_pad_layout()[index_of(BTN_A)].scale > 1.2f);
    assert(click(tool_pos(.78f)));
    assert(!virtual_pad_layout()[index_of(BTN_A)].scale);
    safe = {0, 0, 1600, 900};
    virtual_pad_configure(1600, 900, safe, false, true);
    assert(game_art().size() == 13); // D-pad and Look still hidden and Move still floating after reset.
    assert(virtual_pad_set_floating(false));
    shortcut(.203f, 40);
    ImGui::DestroyContext();
}
int main() {
    test_buttons();
    test_gestures();
    test_preferences();
    test_layout_hits();
    test_shortcuts();
    test_float();
    test_combos();
    test_custom_icons();
    test_art_and_editor();
    std::puts("Android touch: layout, shortcuts, floating movement, gestures, 10 named combos and icon import OK");
}
