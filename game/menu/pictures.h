#pragma once

// PS2 menu artwork (menu.pak), drawn by the arcade engine's own textured-quad call.

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/menu/engine.h"

namespace dream::render {
struct TextureInfo;
}

namespace hnk {

struct Picture {
    std::uint16_t texture = 0, x = 0, y = 0, w = 0, h = 0;
};

// Sets in the pack. Pause and option pictures keep their PS2 numbers.
enum PictureSet : std::uint32_t {
    kPauseArt = 0,
    kOptionArt = 1,
    kMoveLists = 2,
    kRankArt = 3,
    kAlbumArt = 4,
    kAlbumPictures = 5,
    kAlbumRows = 6,
    kAlbumCaptions = 8,  // the next set holds second lines
    kKeyArt = 10,
    kSmallLetters = 11,  // by character
};
constexpr std::uint32_t picture_key(PictureSet set, int number, int palette = 0, int language = 0) {
    return set << 24 | static_cast<std::uint32_t>(language) << 20 |
           static_cast<std::uint32_t>(palette) << 8 | static_cast<std::uint32_t>(number);
}
bool have_pictures();
// The same for everybody whose PS2 files were made from the same disc and translation.
std::uint32_t pictures_mark();
const Picture* find_picture(std::uint32_t key);  // null when the pack does not hold it
// A capital in the large lettering of the Option pages, cut from a line that has it. There is no J,
// Q or Z, and no digit. Palette 9 is the chosen line's, 10 that of the others.
std::optional<Picture> menu_letter(char ch, int palette);
// Its pixels, row by row: red, green, blue, alpha.
std::vector<std::uint32_t> picture_pixels(const Picture& p);

struct Box {
    float x0, y0, x1, y1;
};
// Draws part of a picture's texture. `from` is in texels of the picture; swap x0 and x1 to mirror.
void draw_part(const engine::Ctx& c, engine::Memory& m, const Picture& p, Box from, Box to,
               float depth, std::uint32_t colour = engine::kWhite, bool smooth = false);
void draw_picture(const engine::Ctx& c, engine::Memory& m, std::uint32_t key, float x, float y,
                  float depth, std::uint32_t colour = engine::kWhite);
// The small lettering of the Option values: capitals, digits, % - and /.
float small_width(const char* s);
void draw_small(const engine::Ctx& c, engine::Memory& m, const char* s, float x, float y,
                float depth, std::uint32_t colour = engine::kWhite);
void draw_centred(const engine::Ctx& c, engine::Memory& m, std::uint32_t key, float x, float y,
                  float depth, bool mirrored = false);

bool is_menu_picture(const dream::render::TextureInfo& info);
// Fills a decoded texture when it is one of ours. Video thread.
bool decode_picture(const dream::render::TextureInfo& info, std::span<std::uint32_t> pixels);

}  // namespace hnk
