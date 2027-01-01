#pragma once

#include "dream/render/ui/theme.h"

#include <imgui.h>

namespace dream::render::ui {

inline constexpr ImVec4 kTitleCol(1.00f, 0.66f, 0.24f, 1.00f);
inline constexpr ImVec4 kHintCol(0.66f, 0.69f, 0.69f, 0.95f);

void draw_centered_text(const char* text, ImVec4 color);
// Centred too, over as many lines as it takes.
void draw_sentence(const char* text, ImVec4 color, float scale);
// The line between two groups of a page, with room around it in a dressed menu.
constexpr float kRoom = 10;
void draw_rule(float scale, float room = kRoom);
// The name of a page. A dressed menu has its heading above the page, so only what is not the whole
// of it, like one list of the controls, is named here.
void draw_title(const char* text, float scale, bool part = false);

}  // namespace dream::render::ui
