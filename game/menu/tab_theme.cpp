#include "game/menu/tab_theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

#include "game/menu/pictures.h"

namespace hnk {

using dream::render::ui::MenuHeading;
using dream::render::ui::MenuLetter;
using dream::render::ui::MenuPicture;
using dream::render::ui::MenuTheme;

namespace {

MenuPicture take(const Picture& p) {
    return {p.w, p.h, picture_pixels(p)};
}
MenuPicture take(std::uint32_t key) {
    const auto* p = find_picture(key);
    return p ? take(*p) : MenuPicture{};
}

// Parts of a heading side by side: picture, first and last column.
struct Part {
    int picture, from, to;
};
MenuPicture heading(std::initializer_list<Part> parts) {
    MenuPicture out;
    for (const auto& part : parts) {
        const auto* whole = find_picture(picture_key(kOptionArt, part.picture, 8));
        if (!whole || part.to > whole->w)
            return {};
        out.w += part.to - part.from;
        out.h = whole->h;
    }
    out.pixels.resize(static_cast<std::size_t>(out.w * out.h));
    int x = 0;
    for (const auto& part : parts) {
        auto p = *find_picture(picture_key(kOptionArt, part.picture, 8));
        p.x = static_cast<std::uint16_t>(p.x + part.from);
        p.w = static_cast<std::uint16_t>(part.to - part.from);
        const auto piece = picture_pixels(p);
        for (int y = 0; y < out.h; ++y)
            std::copy_n(piece.begin() + y * p.w, p.w, out.pixels.begin() + y * out.w + x);
        x += p.w;
    }
    return out;
}

// What the large lettering lacks, drawn to match: the middle of each stroke, in a box 22 high. A
// stroke past the edge ends flat there.
struct Point {
    float x, y;
};
struct Shape {
    char code;
    int wide;
    std::vector<std::vector<Point>> strokes;
};
const std::vector<Shape>& shapes() {
    static const std::vector<Shape> all{
        {'0',
         17,
         {{{6, 2.5f},
           {11, 2.5f},
           {14.5f, 6},
           {14.5f, 16},
           {11, 19.5f},
           {6, 19.5f},
           {2.5f, 16},
           {2.5f, 6},
           {6, 2.5f}}}},
        {'1', 11, {{{8.5f, -3}, {8.5f, 25}}, {{-1, 5.5f}, {4, 5.5f}, {8, 2}}}},
        {'2',
         17,
         {{{2.5f, 7},
           {2.5f, 6},
           {6, 2.5f},
           {11, 2.5f},
           {14.5f, 6},
           {14.5f, 8},
           {2.5f, 17},
           {2.5f, 19.5f}},
          {{2.5f, 19.5f}, {20, 19.5f}}}},
        {'3',
         17,
         {{{2.5f, 5.5f},
           {5.5f, 2.5f},
           {11, 2.5f},
           {14.5f, 5},
           {14.5f, 8},
           {11.5f, 10.7f},
           {7, 10.7f}},
          {{11.5f, 10.7f},
           {14.5f, 13.5f},
           {14.5f, 17},
           {11, 19.5f},
           {5.5f, 19.5f},
           {2.5f, 16.5f}}}},
        {'4', 18, {{{12.5f, -3}, {12.5f, 25}}, {{10.5f, 1}, {2, 13}}, {{-3, 15}, {21, 15}}}},
        {'5',
         17,
         {{{20, 2.5f}, {3, 2.5f}, {3, 10}},
          {{3, 10.2f},
           {11, 9.7f},
           {14.5f, 12.5f},
           {14.5f, 16},
           {11, 19.5f},
           {5.5f, 19.5f},
           {2.5f, 16.5f}}}},
        {'6',
         17,
         {{{14.5f, 5.5f},
           {11.5f, 2.5f},
           {6, 2.5f},
           {2.5f, 6},
           {2.5f, 16},
           {6, 19.5f},
           {11, 19.5f},
           {14.5f, 16},
           {14.5f, 13},
           {11, 10},
           {3, 10.5f}}}},
        {'7', 17, {{{-3, 2.5f}, {14.5f, 2.5f}, {14.5f, 6}, {7, 15}, {7, 25}}}},
        {'8',
         17,
         {{{6, 2.5f},
           {11, 2.5f},
           {14, 5},
           {14, 8},
           {11, 10.5f},
           {6, 10.5f},
           {3, 8},
           {3, 5},
           {6, 2.5f}},
          {{6, 10.5f},
           {2.5f, 13.5f},
           {2.5f, 16.5f},
           {6, 19.5f},
           {11, 19.5f},
           {14.5f, 16.5f},
           {14.5f, 13.5f},
           {11, 10.5f}}}},
        {'9',
         17,
         {{{2.5f, 16.5f},
           {5.5f, 19.5f},
           {11, 19.5f},
           {14.5f, 16},
           {14.5f, 6},
           {11, 2.5f},
           {6, 2.5f},
           {2.5f, 6},
           {2.5f, 9},
           {6, 12},
           {14, 11.5f}}}},
        {'J', 17, {{{14.5f, -3}, {14.5f, 16}, {11, 19.5f}, {6, 19.5f}, {2.5f, 16}, {2.5f, 13.5f}}}},
        {'Q',
         19,
         {{{6.5f, 2.5f},
           {12.5f, 2.5f},
           {16.5f, 6.5f},
           {16.5f, 15.5f},
           {12.5f, 19.5f},
           {6.5f, 19.5f},
           {2.5f, 15.5f},
           {2.5f, 6.5f},
           {6.5f, 2.5f}},
          {{10.5f, 13.5f}, {18, 21}}}},
        {'Z', 18, {{{-3, 2.5f}, {15, 2.5f}, {15, 4.5f}, {3, 17.5f}, {3, 19.5f}, {21, 19.5f}}}},
        {'-', 11, {{{-3, 11}, {15, 11}}}},
        {'/', 13, {{{12, -2}, {1, 24}}}},
        {'(', 8, {{{8, 1.5f}, {2.5f, 7}, {2.5f, 15}, {8, 20.5f}}}},
        {')', 8, {{{0, 1.5f}, {5.5f, 7}, {5.5f, 15}, {0, 20.5f}}}},
    };
    return all;
}

bool inked(const Shape& shape, float x, float y) {
    for (const auto& stroke : shape.strokes)
        for (std::size_t i = 1; i < stroke.size(); ++i) {
            const auto a = stroke[i - 1], b = stroke[i];
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float along =
                std::clamp(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
            if (std::hypot(x - a.x - along * dx, y - a.y - along * dy) < 2.55f)
                return true;
        }
    return false;
}

// In the colours of a letter that the disc has, with the same line around it.
MenuPicture drawn(const Shape& shape, const MenuPicture& like) {
    const auto inside = [&](int x, int y) {
        return x > 0 && x <= shape.wide && y > 0 && y <= 22 &&
               inked(shape, static_cast<float>(x) - 0.5f, static_cast<float>(y) - 0.5f);
    };
    const auto edge = like.pixels.front();
    MenuPicture out{shape.wide + 2, 24, {}};
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            std::uint32_t colour = 0;
            if (inside(x, y)) {
                int nearest = like.w;
                for (int u = 0; u < like.w; ++u) {
                    const auto there = like.pixels[static_cast<std::size_t>(y * like.w + u)];
                    if (there >> 24 && there != edge && std::abs(u - x) < nearest) {
                        nearest = std::abs(u - x);
                        colour = there;
                    }
                }
            } else {
                for (int n = 0; n < 9 && !colour; ++n)
                    if (inside(x + n % 3 - 1, y + n / 3 - 1))
                        colour = edge;
            }
            out.pixels.push_back(colour);
        }
    return out;
}

// The directional pad or a stick, with one direction lit: up, down, left, right.
MenuPicture direction(bool stick, int which) {
    MenuPicture out{24, 24, {}};
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x) {
            const float dx = static_cast<float>(x) - 11.5f, dy = static_cast<float>(y) - 11.5f;
            // As if the direction were up.
            const float across = which < 2 ? dx : dy, along = which % 2 ? -1.0f : 1.0f;
            const float ahead = -(which < 2 ? dy : dx) * along;
            const auto inside = [&](float less) {
                if (stick)
                    return std::hypot(dx, dy) < 11.5f - less;
                const float a = std::abs(dx), b = std::abs(dy);
                return std::max(a, b) < 11.5f - less && std::min(a, b) < 4.5f - less;
            };
            const bool lit =
                stick ? ahead < 8.5f && ahead > 1.5f && std::abs(across) < (8.5f - ahead) * 0.8f
                      : ahead > 3.5f;  // the whole arm
            out.pixels.push_back(!inside(0)   ? 0
                                 : !inside(1) ? 0xff181818u
                                 : lit        ? 0xffffffffu
                                 : inside(2)  ? 0xff484848u
                                              : 0xff909090u);
        }
    return out;
}

MenuLetter space(float advance) {
    return {' ', {1, 1, {0}}, advance};
}

std::vector<MenuLetter> large(int palette) {
    std::vector<MenuLetter> out{space(14)};
    const auto add = [&](char ch, MenuPicture picture) {
        const auto advance = static_cast<float>(picture.w + 1);
        out.push_back({static_cast<char16_t>(ch), std::move(picture), advance});
    };
    for (char ch = 'A'; ch <= 'Z'; ++ch)
        if (const auto p = menu_letter(ch, palette))
            add(ch, take(*p));
    const auto like = take(*menu_letter('B', palette));
    // "P & HP" of KEY CONFIG, 20 high, has the sign between.
    if (const auto* pair = find_picture(picture_key(kKeyArt, 8, palette == 9 ? 2 : 3))) {
        auto p = *pair;
        p.x = static_cast<std::uint16_t>(p.x + 26);
        p.w = 19;
        auto picture = take(p);
        picture.pixels.insert(picture.pixels.begin(), static_cast<std::size_t>(2 * picture.w), 0);
        picture.h += 2;
        add('&', std::move(picture));
    }
    for (const auto& shape : shapes()) add(shape.code, drawn(shape, like));
    return out;
}

}  // namespace

MenuTheme tab_theme() {
    MenuTheme theme;
    if (!have_pictures() || !menu_letter('B', 9) || !menu_letter('B', 10))
        return theme;
    theme.chosen = large(9);
    theme.rows = large(10);
    for (const char ch : std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%-/"))
        if (const auto* p = find_picture(picture_key(kSmallLetters, ch)))
            theme.values.push_back(
                {static_cast<char16_t>(ch), take(*p), static_cast<float>(p->w + 2)});
    theme.values.push_back(space(7));
    // The buttons as KEY CONFIG shows them.
    constexpr std::array<std::pair<int, int>, 3> kPads{{{40, 0}, {17, 4}, {48, 0}}};
    using namespace dream::render::ui;
    const auto add_sign = [&](int code, MenuPicture picture) {
        theme.values.push_back({static_cast<char16_t>(code), std::move(picture), 26});
    };
    for (int kind = 0; kind < 3; ++kind)
        for (int b = 0; b < 8; ++b)
            if (auto picture =
                    take(picture_key(kKeyArt, kPads[static_cast<std::size_t>(kind)].first + b,
                                     kPads[static_cast<std::size_t>(kind)].second));
                !picture.empty())
                add_sign(kButtonSigns + 8 * kind + b, std::move(picture));
    for (int d = 0; d < 4; ++d) {
        add_sign(kPadSigns + d, direction(false, d));
        add_sign(kStickSigns + d, direction(true, d));
    }
    theme.prose.push_back(space(11));
    // The slanted font of the PS2's results: 16 characters a row, from the space on.
    if (const auto* font = find_picture(picture_key(kOptionArt, 201)))
        for (int n = 1; n < 95; ++n) {
            constexpr int kCell = 26, kWide = 20;
            auto p = *font;
            p.x = static_cast<std::uint16_t>(p.x + n % 16 * kCell);
            p.y = static_cast<std::uint16_t>(p.y + n / 16 * kCell);
            p.w = kWide;
            p.h = kCell;
            // Each is as wide as its ink, or narrow ones leave holes in the words.
            const auto cell = take(p);
            int from = kWide, to = 0;
            for (std::size_t i = 0; i < cell.pixels.size(); ++i)
                if (cell.pixels[i] >> 24 > 60) {
                    from = std::min(from, static_cast<int>(i) % kWide);
                    to = std::max(to, static_cast<int>(i) % kWide + 1);
                }
            if (from >= to)
                continue;
            p.x = static_cast<std::uint16_t>(p.x + from);
            p.w = static_cast<std::uint16_t>(to - from);
            theme.prose.push_back(
                {static_cast<char16_t>(' ' + n), take(p), static_cast<float>(p.w - 1)});
        }
    theme.bar = take(picture_key(kOptionArt, 12, 7));
    const auto put = [&](MenuHeading which, MenuPicture picture) {
        theme.headings[static_cast<std::size_t>(which)] = std::move(picture);
    };
    // "MENU", in letters of GAME OPTION and SOUND SETTINGS. The rest is as the PS2 has it.
    put(MenuHeading::Main, heading({{13, 86, 165}, {13, 355, 392}, {86, 88, 128}}));
    put(MenuHeading::Game, take(picture_key(kOptionArt, 13, 8)));
    put(MenuHeading::Controls, take(picture_key(kKeyArt, 1, 1)));
    put(MenuHeading::Display, take(picture_key(kOptionArt, 38, 8)));
    put(MenuHeading::Sound, take(picture_key(kOptionArt, 86, 8)));
    put(MenuHeading::Extra, take(picture_key(kOptionArt, 200, 8)));
    put(MenuHeading::States, take(picture_key(kOptionArt, 56, 8)));
    return theme;
}

}  // namespace hnk
