#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>

#include "dream/render/ui/overlay.h"
#include "dream/render/ui/theme.h"
#include "dream/runtime/i18n.h"

#include <imgui.h>
#include <imgui_internal.h>

namespace dream::render::ui {

void ImGuiOverlay::create_ui_context() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // MenuNavigation owns keyboard and controller focus on each page.
    apply_colours();
    load_cjk_font();
    load_theme();
    apply_scaled_style(1.0f);
}

namespace {

constexpr float kRowSize = 24, kValueSize = 16, kProseSize = 26;

const char* plain_font() {
    for (const char* path :
         {"C:/Windows/Fonts/msyh.ttc", "C:/Windows/Fonts/msjh.ttc", "C:/Windows/Fonts/msyh.ttf",
          "C:/Windows/Fonts/simhei.ttf", "C:/Windows/Fonts/segoeui.ttf"}) {
        std::error_code ec;
        if (std::filesystem::exists(path, ec))
            return path;
    }
    return nullptr;
}

// What the game has no letter for, like brackets and arrows, comes from the plain font.
ImFont* base_font(float size) {
    auto& fonts = *ImGui::GetIO().Fonts;
    static ImVector<ImWchar> ranges;
    if (ranges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(fonts.GetGlyphRangesDefault());
        builder.AddText("×○□△↑↓←→—…");
        builder.BuildRanges(&ranges);
    }
    if (const char* path = plain_font())
        if (auto* font =
                fonts.AddFontFromFileTTF(path, std::floor(size * 0.85f), nullptr, ranges.Data))
            return font;
    ImFontConfig config;
    config.SizePixels = size * 0.85f;
    return fonts.AddFontDefault(&config);
}

ImFont* font_of(MenuSkin::Face face) {
    switch (face) {
        case MenuSkin::Face::Row:
            return menu_skin.rows;
        case MenuSkin::Face::Chosen:
            return menu_skin.chosen;
        case MenuSkin::Face::Value:
            return menu_skin.values;
        default:
            return menu_skin.prose;
    }
}

// The font to spell a text with, its size, and the text as that font has it.
struct Spelling {
    ImFont* font;
    float size;
    std::string text;
};
Spelling spell(const char* text, MenuSkin::Face face, float scale) {
    Spelling out{font_of(face), 0, text};
    if (face != MenuSkin::Face::Prose)
        for (auto& ch : out.text)
            if (ch >= 'a' && ch <= 'z')
                ch = static_cast<char>(ch - 32);
    for (const char *p = out.text.c_str(), *end = p + out.text.size(); p < end;) {
        unsigned int code = 0;
        p += ImTextCharFromUtf8(&code, p, end);
        if (code != ' ' && !out.font->FindGlyphNoFallback(static_cast<ImWchar>(code))) {
            out.font = ImGui::GetFont();
            out.text = text;
            out.size = MenuSkin::height(face) * scale;
            return out;
        }
    }
    out.size = out.font->FontSize * scale;
    return out;
}

}  // namespace

float MenuSkin::height(Face face) {
    return face == Face::Prose ? kProseSize : face == Face::Value ? kValueSize : kRowSize;
}

float MenuSkin::width(const char* text, Face face, float scale) const {
    const auto s = spell(text, face, scale);
    return s.font->CalcTextSizeA(s.size, 1e9f, 0, s.text.c_str()).x;
}

void MenuSkin::draw(const char* text, Face face, float scale, float x, float y,
                    std::uint32_t colour) const {
    const auto s = spell(text, face, scale);
    ImGui::GetWindowDrawList()->AddText(s.font, s.size, ImVec2(x, y), colour, s.text.c_str());
}

// Puts the game's letters and pictures into the texture of the fonts.
void ImGuiOverlay::load_theme() {
    menu_skin = {};
    const auto theme = theme_ ? theme_() : MenuTheme{};
    if (theme.empty())
        return;
    auto& fonts = *ImGui::GetIO().Fonts;
    fonts.TexDesiredWidth = 4096;
    std::vector<std::pair<int, const MenuPicture*>> placed;
    const auto add_font = [&](const std::vector<MenuLetter>& letters, float size) {
        auto* font = base_font(size);
        for (const auto& l : letters) {
            // A sign is taller than the letters it stands among.
            const float top = l.code < kButtonSigns
                                  ? -1.0f
                                  : std::floor((size - static_cast<float>(l.picture.h)) / 2) - 1;
            const int at =
                fonts.AddCustomRectFontGlyph(font, static_cast<ImWchar>(l.code), l.picture.w + 2,
                                             l.picture.h + 2, l.advance, ImVec2(-1, top));
            placed.emplace_back(at, &l.picture);
        }
        return font;
    };
    menu_skin.rows = add_font(theme.rows, kRowSize);
    menu_skin.chosen = add_font(theme.chosen, kRowSize);
    menu_skin.values = add_font(theme.values, kValueSize);
    menu_skin.prose = add_font(theme.prose, kProseSize);
    std::vector<std::pair<int, MenuSkin::Region*>> regions;
    const auto add_picture = [&](const MenuPicture& p, MenuSkin::Region& region) {
        if (p.empty())
            return;
        const int at = fonts.AddCustomRectRegular(p.w + 2, p.h + 2);
        placed.emplace_back(at, &p);
        regions.emplace_back(at, &region);
        region.w = static_cast<float>(p.w);
        region.h = static_cast<float>(p.h);
    };
    add_picture(theme.bar, menu_skin.bar);
    for (std::size_t i = 0; i < kMenuHeadings; ++i)
        add_picture(theme.headings[i], menu_skin.headings[i]);

    unsigned char* pixels = nullptr;
    int width = 0, height = 0;
    fonts.GetTexDataAsRGBA32(&pixels, &width, &height);
    if (!pixels) {
        menu_skin = {};
        return;
    }
    for (const auto& [at, picture] : placed) {
        const auto* rect = fonts.GetCustomRectByIndex(at);
        if (!rect->IsPacked())
            continue;
        // With nothing around each: a smaller one takes in what lies beside it.
        const auto row = [&](int y) {
            return pixels + 4 * (static_cast<std::ptrdiff_t>(rect->Y + y) * width + rect->X);
        };
        for (int y = 0; y < picture->h + 2; ++y)
            std::memset(row(y), 0, 4 * static_cast<std::size_t>(picture->w + 2));
        for (int y = 0; y < picture->h; ++y)
            std::memcpy(row(y + 1) + 4, &picture->pixels[static_cast<std::size_t>(y * picture->w)],
                        4 * static_cast<std::size_t>(picture->w));
    }
    for (const auto& [at, region] : regions) {
        ImVec2 from, to;
        fonts.CalcCustomRectUV(fonts.GetCustomRectByIndex(at), &from, &to);
        const float u = 1 / static_cast<float>(width), v = 1 / static_cast<float>(height);
        region->u0 = from.x + u, region->v0 = from.y + v;
        region->u1 = to.x - u, region->v1 = to.y - v;
    }
}

// The colours of the game's own menus: black, dark red, steel.
void ImGuiOverlay::apply_colours() {
    ImGui::StyleColorsDark();
    ImVec4* c = ImGui::GetStyle().Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.03f, 0.03f, 0.94f);
    c[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_Border] = ImVec4(0.62f, 0.64f, 0.66f, 0.85f);
    c[ImGuiCol_Separator] = ImVec4(0.72f, 0.10f, 0.07f, 0.55f);
    c[ImGuiCol_Text] = ImVec4(0.90f, 0.93f, 0.93f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.55f, 0.58f, 0.58f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.62f, 0.07f, 0.05f, 0.90f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.72f, 0.12f, 0.08f, 0.26f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.72f, 0.12f, 0.08f, 0.40f);
    c[ImGuiCol_Button] = ImVec4(0.22f, 0.08f, 0.07f, 0.90f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.60f, 0.12f, 0.08f, 0.95f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.80f, 0.22f, 0.12f, 1.00f);
    c[ImGuiCol_NavCursor] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.40f);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(0.60f, 0.12f, 0.08f, 0.70f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.85f, 0.25f, 0.12f, 0.90f);
}

void ImGuiOverlay::apply_scaled_style(float scale) {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 4.0f * scale;
    s.FrameRounding = 3.0f * scale;
    s.PopupRounding = 0.0f;
    s.ScrollbarRounding = 0.0f;
    s.WindowBorderSize = std::max(1.0f, 1.5f * scale);
    s.ChildBorderSize = std::max(1.0f, 1.0f * scale);
    s.FrameBorderSize = std::max(1.0f, 1.0f * scale);
    s.WindowPadding = ImVec2(14.0f * scale, 10.0f * scale);
    s.FramePadding = ImVec2(8.0f * scale, 4.0f * scale);
    s.ItemSpacing = ImVec2(6.0f * scale, (menu_skin ? 2.0f : 4.0f) * scale);
    s.ScrollbarSize = 8.0f * scale;
    current_scale_ = scale;
}

float ImGuiOverlay::update_ui_scale() {
    ImGuiIO& io = ImGui::GetIO();
    const float sx = io.DisplaySize.x / 640.0f;
    const float sy = io.DisplaySize.y / 480.0f;
    const float scale = std::clamp(std::min(sx, sy), menu_skin ? 0.5f : 0.9f, 3.0f);
    io.FontGlobalScale = 0.5f * scale;
    if (std::abs(scale - current_scale_) > 0.01f)
        apply_scaled_style(scale);
    return scale;
}

void ImGuiOverlay::draw_fps_corner(float scale, double fps, double speed) {
    const ImGuiIO& io = ImGui::GetIO();
    const int pct_i = static_cast<int>(std::lround(std::max(0.0, speed * 100.0)));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f/60fps %d%%", std::max(0.0, fps), pct_i);

    const float margin = 8.0f * scale;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - margin, margin), ImGuiCond_Always,
                            ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale, 4.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.65f));

    constexpr ImGuiWindowFlags kHudFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;

    if (ImGui::Begin("##FpsHud", nullptr, kHudFlags))
        ImGui::TextColored(ImVec4(1.00f, 0.95f, 0.62f, 1.00f), "%s", buf);
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void ImGuiOverlay::load_cjk_font() {
    ImGuiIO& io = ImGui::GetIO();
    static ImVector<ImWchar> ranges;
    ranges.clear();
    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesChineseFull());
    const std::string glyph_text = dream::i18n::global().collect_glyph_text();
    builder.AddText(glyph_text.c_str());
    builder.AddText("×○□△↑↓←→");
    builder.BuildRanges(&ranges);

    if (const char* path = plain_font())
        if (io.Fonts->AddFontFromFileTTF(path, 30.0f, nullptr, ranges.Data))
            return;
    io.Fonts->AddFontDefault();
}

}  // namespace dream::render::ui
