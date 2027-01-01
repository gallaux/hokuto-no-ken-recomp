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

enum class MenuHeading { Main, Game, Controls, Display, Sound, States };
constexpr std::size_t kMenuHeadings = 6;

struct MenuPicture {
    int w = 0, h = 0;
    std::vector<std::uint32_t> pixels;  // bytes R, G, B, A
    bool empty() const { return pixels.empty(); }
};
struct MenuLetter {
    char code = 0;
    MenuPicture picture;
    float advance = 0;
};
struct MenuTheme {
    std::vector<MenuLetter> rows, chosen;  // capitals: a line, and the one that is chosen
    std::vector<MenuLetter> values;        // capitals, small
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
