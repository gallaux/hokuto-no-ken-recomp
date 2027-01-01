#include "game/menu/tab_theme.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>

#include "game/menu/pictures.h"

namespace hnk {

using dream::render::ui::MenuHeading;
using dream::render::ui::MenuLetter;
using dream::render::ui::MenuPicture;
using dream::render::ui::MenuTheme;

namespace {

struct Colour {
    int r, g, b;
};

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

// What the large lettering lacks, from the small one: larger, and in the colours of the large one.
MenuPicture grown(const Picture& small, Colour from, Colour to) {
    const auto pixels = picture_pixels(small);
    MenuPicture out{small.w * 17 / 10, 22, {}};
    out.pixels.resize(static_cast<std::size_t>(out.w * out.h));
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            const auto c = pixels[static_cast<std::size_t>(y * small.h / out.h * small.w +
                                                           x * small.w / out.w)];
            const int light = static_cast<int>(std::max({c & 255, c >> 8 & 255, c >> 16 & 255}));
            const auto mix = [&](int a, int b) {
                const int full = a + (b - a) * (x + y) / (out.w + out.h);
                return static_cast<std::uint32_t>(light < 110 ? full / 4 : full);
            };
            out.pixels[static_cast<std::size_t>(y * out.w + x)] =
                (c & 0xff000000u) | mix(from.b, to.b) << 16 | mix(from.g, to.g) << 8 |
                mix(from.r, to.r);
        }
    return out;
}

MenuLetter space(float advance) {
    return {' ', {1, 1, {0}}, advance};
}

std::vector<MenuLetter> large(int palette, Colour from, Colour to) {
    std::vector<MenuLetter> out;
    const auto add = [&](char ch) {
        if (const auto p = menu_letter(ch, palette))
            out.push_back({ch, take(*p), static_cast<float>(p->w + 1)});
        else if (const auto* small = find_picture(picture_key(kSmallLetters, ch))) {
            auto picture = grown(*small, from, to);
            const auto advance = static_cast<float>(picture.w + 3);
            out.push_back({ch, std::move(picture), advance});
        }
    };
    for (char ch = 'A'; ch <= 'Z'; ++ch) add(ch);
    for (char ch = '0'; ch <= '9'; ++ch) add(ch);
    add('-');
    add('/');
    out.push_back(space(14));
    return out;
}

}  // namespace

MenuTheme tab_theme() {
    MenuTheme theme;
    if (!have_pictures() || !menu_letter('A', 9) || !menu_letter('A', 10))
        return theme;
    theme.chosen = large(9, {255, 180, 50}, {255, 70, 40});
    theme.rows = large(10, {190, 70, 50}, {160, 16, 56});
    for (const char ch : std::string_view("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789%-/"))
        if (const auto* p = find_picture(picture_key(kSmallLetters, ch)))
            theme.values.push_back({ch, take(*p), static_cast<float>(p->w + 2)});
    theme.values.push_back(space(7));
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
            theme.prose.push_back({static_cast<char>(' ' + n), take(p), 13});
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
    put(MenuHeading::States, take(picture_key(kOptionArt, 56, 8)));
    return theme;
}

}  // namespace hnk
