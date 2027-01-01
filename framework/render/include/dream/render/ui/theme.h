#pragma once

// How a game dresses the menu of the Tab key: its own lettering and headings in place of the plain
// ones. The pictures come from the player's files, so there may be none.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

struct ImFont;
struct ImVec2;

namespace dream::render::ui {

enum class MenuHeading { Main, Game, Controls, Display, Sound, Extra, States };
constexpr std::size_t kMenuHeadings = 7;

struct MenuPicture {
    int w = 0, h = 0;
    std::vector<std::uint32_t> pixels;  // bytes R, G, B, A
    bool empty() const { return pixels.empty(); }
};
// Signs for the buttons of a controller, as letters of the small font: by kind (Xbox, PlayStation,
// Switch) the left, top, bottom and right button, right shoulder and trigger, left shoulder and
// trigger. Then the directional pad and the sticks with each direction: up, down, left, right.
constexpr char16_t kButtonSigns = 0xe000, kPadSigns = 0xe018, kStickSigns = 0xe01c;

struct MenuLetter {
    char16_t code = 0;
    MenuPicture picture;
    float advance = 0;
};
struct MenuTheme {
    std::vector<MenuLetter> rows, chosen;  // capitals: a line, and the one that is chosen
    std::vector<MenuLetter> values;        // capitals, small, and the signs
    std::vector<MenuLetter> prose;         // both cases, for sentences
    MenuPicture bar;                       // behind the heading, from side to side
    std::array<MenuPicture, kMenuHeadings> headings;
    bool empty() const { return rows.empty(); }
};

// The theme once its pictures are in the menu's texture. Sizes are for a screen 480 high.
struct MenuSkin {
    struct Region {
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0, w = 0, h = 0;
    };
    ImFont *rows = nullptr, *chosen = nullptr, *values = nullptr, *prose = nullptr;
    Region bar;
    std::array<Region, kMenuHeadings> headings;
    explicit operator bool() const { return rows != nullptr; }

    enum class Face { Row, Chosen, Value, Prose };
    // Falls back to the plain font for what the game's letters cannot spell.
    float width(const char* text, Face face, float scale) const;
    void draw(const char* text, Face face, float scale, float x, float y,
              std::uint32_t colour) const;
    static float height(Face face);
};
// One menu at a time.
inline MenuSkin menu_skin;

}  // namespace dream::render::ui
