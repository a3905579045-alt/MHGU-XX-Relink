#include "layout_editor.h"
#include "virtual_pad.h"
#include "imgui_internal.h"
#include <string>
#if MHGU_TOUCH_COMBOS
#include "pad_combo.h"
#endif
#include "settings_locale.h"

using namespace touch;
namespace {
struct Editor {
    Layout draft;
    size_t selected = index_of(BTN_A);
    ImVec2 offset{};
    bool dragging = false, save_failed = false, tools_at_bottom = false;
} edit;

constexpr ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse;

void canvas(SDL_Rect area, float sx, float sy) {
    const ImVec2 size{area.w * sx, area.h * sy};
    ImGui::SetNextWindowPos({area.x * sx, area.y * sy});
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    // Keep a drag captured even when it crosses the tools, without bringing the canvas above them.
    ImGui::Begin("##TouchLayout", nullptr, window_flags | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav |
                ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::InvisibleButton("##layout-canvas", size);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    float x = mouse.x / sx, y = mouse.y / sy;
    if (ImGui::IsItemActivated()) {
        auto select = [&](size_t i) {
            Point p = place(i, area, edit.draft[i]);
            if (!available(controls[i].action) || !inside(controls[i].action, p, x, y)) return false;
            edit.selected = i;
            edit.offset = {p.x - x, p.y - y};
            return true;
        };
        edit.dragging = select(edit.selected);
        for (size_t i = 0; i < count && !edit.dragging; ++i) edit.dragging = select(i);
    }
    if (!ImGui::IsItemActive()) edit.dragging = false;
    if (edit.dragging && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        auto &p = edit.draft[edit.selected];
        p = placement_at(area, x + edit.offset.x, y + edit.offset.y, p.scale ? p.scale : 1.f);
    }
    ImDrawList *dl = ImGui::GetWindowDrawList();
    auto draw = [&](size_t i, bool selected) {
        Point p = place(i, area, edit.draft[i]);
        const ImVec2 center{p.x * sx, p.y * sy}, radius{p.r * sx, p.r * sy};
        draw_control(dl, i, center, radius, selected ? 255 : 200);
        if (selected) dl->AddEllipse(center, radius, IM_COL32(255, 195, 97, 255), 0, 0, 2.f);
    };
    for (size_t i = count; i-- > 0;) if (i != edit.selected && available(controls[i].action)) draw(i, false);
    draw(edit.selected, true);
    ImGui::End();
    ImGui::PopStyleVar();
}
}

void layout_editor_open() {
    edit = {};
    edit.draft = virtual_pad_layout();
}

bool layout_editor_draw(int language) {
    auto tr = [=](const char *s) { return settings_text(language, s); };
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    int w, h;
    const SDL_Rect area = virtual_pad_area(w, h);
    if (w <= 0 || h <= 0 || area.w <= 0 || area.h <= 0 || display.x <= 0 || display.y <= 0) {
        edit.dragging = false;
        return false;
    }
    const float sx = display.x / w, sy = display.y / h;
    canvas(area, sx, sy);

    ImGui::SetNextWindowPos({(area.x + area.w * .5f) * sx, (area.y + (edit.tools_at_bottom ? area.h : 0)) * sy},
                            ImGuiCond_Always, {.5f, edit.tools_at_bottom ? 1.f : 0.f});
    ImGui::SetNextWindowSize({std::min(area.w * sx, ImGui::GetFontSize() * 38), 0});
    ImGui::SetNextWindowBgAlpha(.90f);
    ImGui::Begin("##TouchLayoutTools", nullptr, window_flags | ImGuiWindowFlags_AlwaysAutoResize);
    float width = ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x, height = ImGui::GetFrameHeight();
    ImVec2 button{(width - 3 * gap - height) / 3.f, height};
    bool close = ImGui::Button(tr("Cancel"), button);
    ImGui::SameLine();
    if (ImGui::Button(tr("Restore default layout"), button)) edit.draft = {};
    ImGui::SameLine();
    if (ImGui::Button(tr("Save"), button)) {
        edit.save_failed = !virtual_pad_set_layout(edit.draft);
        close = !edit.save_failed;
    }
    ImGui::SameLine();
    if (ImGui::ArrowButton("##layout-dock", edit.tools_at_bottom ? ImGuiDir_Up : ImGuiDir_Down))
        edit.tools_at_bottom = !edit.tools_at_bottom;
    ImGui::SetItemTooltip("%s", tr("Move toolbar"));
    auto label = [&](size_t i) -> std::string {
#if MHGU_TOUCH_COMBOS
        if (is_combo(controls[i].action)) return combo_name(controls[i].action);
#endif
        return tr(control_name(i));
    };
    ImGui::SetNextItemWidth((width - gap) * .5f);
    if (ImGui::BeginCombo("##layout-control", nullptr, ImGuiComboFlags_CustomPreview)) {
        for (size_t i = 0; i < count; ++i) if (available(controls[i].action)) {
            ImGui::PushID((int)i);
            ImVec2 pos = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##layout-choice", i == edit.selected, 0, {0, ImGui::GetTextLineHeight()})) edit.selected = i;
            ImGui::RenderText(pos, label(i).c_str(), nullptr, false);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginComboPreview()) {
        ImGui::TextUnformatted(label(edit.selected).c_str());
        ImGui::EndComboPreview();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth((width - gap) * .5f);
    auto &p = edit.draft[edit.selected];
    float percent = p.scale ? 100 * p.scale : 100;
    if (ImGui::SliderFloat("##layout-size", &percent, 100 * min_scale, 100 * max_scale, "%.0f%%", ImGuiSliderFlags_NoInput)) {
        if (p.scale) p.scale = percent / 100;
        else {
            Point def = place(edit.selected, area);
            p = placement_at(area, def.x, def.y, percent / 100);
        }
    }
    ImGui::TextWrapped("%s", tr("Drag a button to move it. Select it to change its size."));
    if (edit.save_failed) ImGui::TextWrapped("%s", tr("Could not save touch settings."));
    ImGui::End();
    return close;
}
