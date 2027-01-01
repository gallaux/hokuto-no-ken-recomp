#include "dream/render/ui/navigation.h"

#include <algorithm>
#include <string>
#include <string_view>

#include "dream/render/ui/theme.h"

#include <imgui.h>

namespace dream::render::ui {

void MenuNavigation::select_on_open(std::size_t index) {
    selected_ = 0;
    rows_.clear();
    initial_ = index;
    reveal_ = true;
}

bool MenuNavigation::selected(const char* id) const {
    return selected_ == ImGui::GetID(id);
}

void MenuNavigation::begin(bool blocked, bool changed) {
    blocked_ = blocked;
    pointed_ = 0;
    command_ = Command::None;
    repeating_ = false;
    next_.clear();
    const auto page = std::max<std::size_t>(visible_, 2) - 1;
    visible_ = 0;
    const auto motion = ImGui::GetIO().MouseDelta;
    pointer_moved_ = !changed && (motion.x != 0 || motion.y != 0);
    if (changed || blocked)
        held_key_ = 0;
    if (blocked || ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        return;
    const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
    // A fresh press always wins over repeat. Only list movement and numeric
    // adjustment are repeatable, with the same timing for both input devices.
    ImGuiKey key = ImGuiKey_None;
    for (auto k : {ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Delete, ImGuiKey_Backspace,
                   ImGuiKey_Home, ImGuiKey_End, ImGuiKey_PageUp, ImGuiKey_PageDown,
                   ImGuiKey_UpArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow, ImGuiKey_RightArrow}) {
        if (pressed(k)) {
            key = k;
            break;
        }
    }
    const double now = ImGui::GetTime();
    if (key != ImGuiKey_None) {
        held_key_ = (key == ImGuiKey_UpArrow || key == ImGuiKey_DownArrow ||
                     key == ImGuiKey_LeftArrow || key == ImGuiKey_RightArrow)
                        ? static_cast<int>(key)
                        : 0;
        repeat_at_ = now + 0.32;
    } else if (held_key_) {
        const auto held = static_cast<ImGuiKey>(held_key_);
        if (!ImGui::IsKeyDown(held))
            held_key_ = 0;
        else if (now >= repeat_at_) {
            key = held;
            repeating_ = true;
            repeat_at_ = now + 0.09;
        }
    }
    if (key == ImGuiKey_None)
        return;
    pointer_moved_ = false;
    if (key == ImGuiKey_Enter || key == ImGuiKey_KeypadEnter)
        command_ = Command::Confirm;
    else if (key == ImGuiKey_Delete || key == ImGuiKey_Backspace)
        command_ = Command::Clear;
    else if (key == ImGuiKey_LeftArrow || key == ImGuiKey_RightArrow)
        command_ = key == ImGuiKey_LeftArrow ? Command::Left : Command::Right;
    else if (!rows_.empty()) {
        const auto count = rows_.size();
        auto pos = static_cast<std::size_t>(std::ranges::find(rows_, selected_) - rows_.begin());
        if (key == ImGuiKey_Home)
            pos = 0;
        if (key == ImGuiKey_End)
            pos = count - 1;
        if (key == ImGuiKey_UpArrow)
            pos = pos == 0 ? count - 1 : pos - 1;
        if (key == ImGuiKey_DownArrow)
            pos = (pos + 1) % count;
        if (key == ImGuiKey_PageUp)
            pos = pos > page ? pos - page : 0;
        if (key == ImGuiKey_PageDown)
            pos = std::min(pos + page, count - 1);
        selected_ = rows_[std::min(pos, count - 1)];
        reveal_ = true;
    }
}

namespace {

// A line in the game's lettering: what it is at the left, its value at the right, between two
// arrows when it can be turned.
void draw_dressed(ImDrawList* draw, ImVec2 pos, float width, float height, float scale,
                  const char* label, const char* value, bool chosen, bool bright, bool enabled) {
    using Face = MenuSkin::Face;
    constexpr float kLabel = 0.78f, kValue = 0.95f;
    const float pad = 8 * scale, right = pos.x + width - pad, middle = pos.y + height / 2;
    const auto shade = [&](int light) {
        return IM_COL32(light, light, light, enabled ? 255 : 130);
    };
    if (chosen)
        draw->AddRectFilledMultiColor(pos, ImVec2(pos.x + width, pos.y + height),
                                      IM_COL32(150, 16, 10, 120), IM_COL32(150, 16, 10, 0),
                                      IM_COL32(150, 16, 10, 0), IM_COL32(150, 16, 10, 120));
    float from = right;
    // The signs of a controller's buttons have colours of their own.
    if (value && std::string_view(value).find('\xee') != std::string_view::npos)
        bright = true;
    std::string_view text = value ? value : "";
    if (text.ends_with(">") && !text.starts_with("<")) {
        const float s = 5 * scale;
        draw->AddTriangleFilled(ImVec2(right - s, middle - s), ImVec2(right - s, middle + s),
                                ImVec2(right + s * 0.4f, middle),
                                chosen ? IM_COL32(255, 170, 60, 255) : IM_COL32(150, 30, 30, 255));
        from = right - 2 * s;
        text = text.substr(0, text.find_last_not_of(" >") + 1);
        if (!text.empty()) {
            const std::string shown(text);
            from -= menu_skin.width(shown.c_str(), Face::Value, kValue * scale) + 4 * scale;
            menu_skin.draw(shown.c_str(), Face::Value, kValue * scale, from,
                           middle - MenuSkin::height(Face::Value) * kValue * scale / 2,
                           shade(chosen || bright ? 255 : 175));
        }
    } else if (!text.empty()) {
        const bool turns = text.size() > 4 && text.starts_with("< ") && text.ends_with(" >");
        if (turns)
            text = text.substr(2, text.size() - 4);
        const std::string shown(text);
        const float s = 4 * scale, arrows = turns ? 14 * scale : 0;
        const float wide = menu_skin.width(shown.c_str(), Face::Value, kValue * scale);
        from = right - wide - arrows;
        menu_skin.draw(shown.c_str(), Face::Value, kValue * scale, from,
                       middle - MenuSkin::height(Face::Value) * kValue * scale / 2,
                       shade(chosen || bright ? 255 : 175));
        if (turns) {
            const auto colour = chosen ? IM_COL32_WHITE : IM_COL32(140, 140, 140, 255);
            const float a = from - 8 * scale, b = right - 6 * scale;
            draw->AddTriangle(ImVec2(a, middle - s), ImVec2(a, middle + s), ImVec2(a - s, middle),
                              colour, scale);
            draw->AddTriangle(ImVec2(b, middle - s), ImVec2(b, middle + s), ImVec2(b + s, middle),
                              colour, scale);
            from = a - s;
        }
    }
    const auto face = chosen ? Face::Chosen : Face::Row;
    // A long name makes its letters smaller rather than running into the value.
    const float room = from - pos.x - 2 * pad;
    const float wide = menu_skin.width(label, face, kLabel * scale);
    const float size = wide > room && room > 0 ? std::max(0.5f, room / wide) : 1.0f;
    draw->PushClipRect(pos, ImVec2(std::max(pos.x, from), pos.y + height), true);
    menu_skin.draw(label, face, kLabel * size * scale, pos.x + pad,
                   middle - MenuSkin::height(face) * kLabel * size * scale / 2, shade(255));
    draw->PopClipRect();
}

}  // namespace

RowResult MenuNavigation::row(const char* id, const char* label, float scale, const char* value,
                              bool bright, RowKind kind, bool enabled) {
    const auto uid = ImGui::GetID(id);
    enabled = enabled && kind != RowKind::Disabled;
    if (enabled) {
        if (!selected_ && next_.size() == initial_)
            selected_ = uid;
        next_.push_back(uid);
    }
    const auto pos = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 24.0f * scale;
    ImGui::BeginDisabled(!enabled || blocked_);
    const bool clicked = ImGui::InvisibleButton(id, ImVec2(width, height));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::EndDisabled();
    RowResult result;
    result.selected = enabled && selected_ == uid;
    if (enabled && ImGui::IsItemVisible())
        ++visible_;
    if (enabled && !blocked_) {
        if (clicked || (hovered && pointer_moved_))
            pointed_ = uid;
        const auto cmd = result.selected ? command_ : Command::None;
        result.activate = clicked || cmd == Command::Confirm;
        result.clear = cmd == Command::Clear;
        if (kind == RowKind::Number ||
            (!repeating_ && (kind == RowKind::Choice || kind == RowKind::Bool))) {
            if (cmd == Command::Left)
                result.delta = -1;
            if (cmd == Command::Right)
                result.delta = 1;
        }
        if (kind == RowKind::Bool && result.activate)
            result.delta = 1;
        if (kind == RowKind::Number && clicked)
            result.delta = ImGui::GetMousePos().x < pos.x + width * 0.5f ? -1 : 1;
    }

    auto* draw = ImGui::GetWindowDrawList();
    if (result.selected) {
        if (reveal_ &&
            (pos.y < draw->GetClipRectMin().y || pos.y + height > draw->GetClipRectMax().y)) {
            ImGui::SetScrollHereY(pos.y < draw->GetClipRectMin().y ? 0.0f : 1.0f);
        }
        reveal_ = false;
        if (!menu_skin)
            draw->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height),
                                ImGui::GetColorU32(ImGuiCol_Header));
    }
    if (menu_skin) {
        draw_dressed(draw, pos, width, height, scale, label, value, result.selected, bright,
                     enabled);
        return result;
    }
    const float pad = 10.0f * scale;
    const float y = pos.y + (height - ImGui::GetTextLineHeight()) * 0.5f;
    const auto dim = IM_COL32(130, 130, 130, 255);
    const auto normal = IM_COL32(225, 228, 228, 255);
    const float right = pos.x + width - pad;
    const float value_x = value && *value ? right - ImGui::CalcTextSize(value).x : right;
    // Long USB product names must not cover the selected-device marker.
    const float edge = value_x < right ? value_x - pad : right;
    draw->PushClipRect(pos, ImVec2(std::max(pos.x, edge), pos.y + height), true);
    draw->AddText(ImVec2(pos.x + pad, y),
                  !enabled          ? dim
                  : result.selected ? IM_COL32_WHITE
                                    : normal,
                  label);
    draw->PopClipRect();
    if (value && *value) {
        const auto color = !enabled          ? dim
                           : bright          ? IM_COL32(255, 180, 70, 255)
                           : result.selected ? normal
                                             : IM_COL32(175, 190, 190, 255);
        draw->AddText(ImVec2(value_x, y), color, value);
    }
    return result;
}

void MenuNavigation::end() {
    // Commit pointer motion after drawing so there can never be two chosen rows.
    if (pointed_)
        selected_ = pointed_;
    if (std::ranges::find(next_, selected_) == next_.end()) {
        const auto old =
            static_cast<std::size_t>(std::ranges::find(rows_, selected_) - rows_.begin());
        selected_ = next_.empty() ? 0 : next_[std::min(old, next_.size() - 1)];
        reveal_ = true;
    }
    rows_.swap(next_);
    initial_ = 0;
}

}  // namespace dream::render::ui
