#include "widgets.h"

#include <algorithm>
#include <string>

namespace dream::render::ui {

void draw_centered_text(const char* text, ImVec4 color) {
    if (menu_skin) {
        // The size of the plain font, which is half its pixels at the menu's scale.
        draw_sentence(text, color, ImGui::GetIO().FontGlobalScale * 2);
        return;
    }
    const float avail = ImGui::GetContentRegionAvail().x;
    const float text_w = ImGui::CalcTextSize(text).x;
    if (text_w < avail)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - text_w) * 0.5f);
    ImGui::TextColored(color, "%s", text);
}

void draw_sentence(const char* text, ImVec4 color, float scale) {
    const float avail = ImGui::GetContentRegionAvail().x;
    const auto face = MenuSkin::Face::Prose;
    constexpr float kSize = 0.66f;
    const auto wide = [&](const std::string& s) {
        return menu_skin ? menu_skin.width(s.c_str(), face, kSize * scale)
                         : ImGui::CalcTextSize(s.c_str()).x;
    };
    const auto put = [&](const std::string& s) {
        const float left = std::max(0.0f, (avail - wide(s)) / 2);
        if (!menu_skin) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left);
            ImGui::TextColored(color, "%s", s.c_str());
            return;
        }
        const auto at = ImGui::GetCursorScreenPos();
        menu_skin.draw(s.c_str(), face, kSize * scale, at.x + left, at.y,
                       ImGui::GetColorU32(color));
        ImGui::Dummy(ImVec2(avail, MenuSkin::height(face) * kSize * scale));
    };
    std::string line;
    for (const char* p = text; *p;) {
        const char* end = p;
        while (*end == ' ') ++end;
        while (*end && *end != ' ') ++end;
        const std::string word(p, end);
        if (!line.empty() && wide(line + word) > avail) {
            put(line);
            line = word.substr(word.find_first_not_of(' '));
        } else {
            line += word;
        }
        p = end;
    }
    if (!line.empty())
        put(line);
}

void draw_rule(float scale, float room) {
    // The space between items comes on top of each.
    const ImVec2 gap(1, menu_skin ? room * scale - ImGui::GetStyle().ItemSpacing.y : 0);
    if (menu_skin)
        ImGui::Dummy(gap);
    ImGui::Separator();
    if (menu_skin)
        ImGui::Dummy(gap);
}

void draw_title(const char* text, float scale, bool part) {
    if (!menu_skin) {
        draw_centered_text(text, kTitleCol);
        ImGui::Separator();
        ImGui::Spacing();
        return;
    }
    if (!part)
        return;
    const auto at = ImGui::GetCursorScreenPos();
    menu_skin.draw(text, MenuSkin::Face::Value, scale, at.x + 8 * scale, at.y,
                   ImGui::GetColorU32(kTitleCol));
    ImGui::Dummy(ImVec2(1, 20 * scale));
}

}  // namespace dream::render::ui
