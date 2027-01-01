// How a PS2 picture reaches the screen: the engine keeps a table of loaded textures, each entry
// holding the two PowerVR words that describe it. For one draw we borrow the text font's entry and
// describe a 1024x1024 texture at an address that stands for our picture. The renderer decodes it
// like any other texture and decode_picture() then replaces the pixels. No video memory is used.
#include "game/menu/pictures.h"

#include <array>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "game/ps2/mapped_file.h"
#ifdef DREAM_WITH_RENDERER
#include "dream/render/texture.h"
#endif

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kSide = 1024;         // every picture texture is presented at this size
constexpr std::uint32_t kAddress = 0x5fc000;  // + 64 bytes per texture; 2 MB of video memory follow
constexpr std::uint32_t kStep = 64;
constexpr std::uint32_t kEntries =
    0x8c1825f0;  // -> texture table, 68 bytes an entry, four reserved
constexpr std::uint32_t kLastUsed = 0x8c1825f8;
constexpr std::uint32_t kFont = 4000, kFindTexture = 0x8c01797a, kQuad = 0x8c07575e;

struct Sheet {
    std::uint16_t w, h;
    std::uint32_t offset;
    bool indexed = false;  // a palette of 256, then one byte a pixel
};

class Pack {
public:
    Pack() : file_(pack_dir() / "menu.pak") {
        const auto b = file_.bytes();
        if (b.size() < 16 || std::memcmp(b.data(), "HNKMENU2", 8) != 0)
            return;
        std::uint32_t count[2];
        std::memcpy(count, &b[8], 8);
        const auto head = 16 + std::uint64_t{count[0]} * 16 + std::uint64_t{count[1]} * 8;
        if (head > b.size() || count[1] > 200)
            return;
        for (const auto byte : b.first(static_cast<std::size_t>(head)))
            mark_ = (mark_ ^ byte) * 16777619u;
        for (std::uint32_t i = 0; i < count[1]; ++i) {
            Sheet s;
            std::memcpy(static_cast<void*>(&s), &b[16 + std::size_t{count[0]} * 16 + i * 8], 8);
            s.indexed = s.h & 0x8000;
            s.h &= 0x7fff;
            const auto pixels = std::uint64_t{s.w} * s.h,
                       bytes = s.indexed ? 1024 + pixels : pixels * 4;
            if (s.w > kSide || s.h > kSide || s.offset + bytes > b.size())
                return;
            sheets_.push_back(s);
        }
        for (std::uint32_t i = 0; i < count[0]; ++i) {
            std::uint32_t key;
            Picture p;
            std::memcpy(&key, &b[16 + i * 16], 4);
            std::memcpy(&p, &b[20 + i * 16], sizeof p);
            if (p.texture < sheets_.size())
                pictures_.emplace(key, p);
        }
    }
    const Picture* find(std::uint32_t key) const {
        const auto it = pictures_.find(key);
        return it == pictures_.end() ? nullptr : &it->second;
    }
    bool empty() const { return pictures_.empty(); }
    std::uint32_t mark() const { return mark_; }
    std::vector<std::uint32_t> pixels(const Picture& p) const {
        const auto& s = sheets_[p.texture];
        std::vector<std::uint32_t> out(std::size_t{p.w} * p.h);
        if (p.x + p.w > s.w || p.y + p.h > s.h)
            return out;
        const auto* from = file_.bytes().data() + s.offset;
        std::uint32_t palette[256]{};
        if (s.indexed)
            std::memcpy(palette, from, sizeof palette);
        for (std::size_t y = 0; y < p.h; ++y)
            for (std::size_t x = 0; x < p.w; ++x) {
                const auto at = (p.y + y) * s.w + p.x + x;
                auto& to = out[y * p.w + x];
                if (s.indexed)
                    to = palette[from[sizeof palette + at]];
                else
                    std::memcpy(&to, from + 4 * at, 4);
            }
        return out;
    }
    bool copy(std::size_t sheet, std::span<std::uint32_t> out) const {
        if (sheet >= sheets_.size() || out.size() != std::size_t{kSide} * kSide)
            return false;
        std::memset(out.data(), 0, out.size_bytes());
        const auto& s = sheets_[sheet];
        if (s.indexed) {
            std::uint32_t palette[256];
            const auto* from = file_.bytes().data() + s.offset;
            std::memcpy(palette, from, sizeof palette);
            from += sizeof palette;
            for (std::size_t y = 0; y < s.h; ++y)
                for (std::size_t x = 0; x < s.w; ++x)
                    out[y * kSide + x] = palette[from[y * s.w + x]];
            return true;
        }
        for (std::size_t y = 0; y < s.h; ++y)
            std::memcpy(&out[y * kSide], file_.bytes().data() + s.offset + y * s.w * 4,
                        std::size_t{s.w} * 4);
        return true;
    }

private:
    std::uint32_t mark_ = 2166136261u;
    MappedFile file_;
    std::vector<Sheet> sheets_;
    std::unordered_map<std::uint32_t, Picture> pictures_;
};

const Pack& pack() {
    static const Pack instance;
    return instance;
}

}  // namespace

bool have_pictures() {
    return !pack().empty();
}
std::uint32_t pictures_mark() {
    return pack().mark() | 1;
}
const Picture* find_picture(std::uint32_t key) {
    return pack().find(key);
}

namespace {
struct Line {
    int picture;
    std::string_view words;
};
constexpr std::array kLines{Line{203, "FILTER"},     Line{204, "SCREEN MODE"},
                            Line{206, "GAME SPEED"}, Line{205, "WIDESCREEN"},
                            Line{207, "LANGUAGE"},   Line{208, "KENOH"},
                            Line{209, "SONG MIXES"}, Line{211, "HISTORY"},
                            Line{212, "BALANCE"},    Line{221, "DEV MENU"}};
float letter_width(char ch) {
    switch (ch) {
        case ' ':
            return 13;
        case 'I':
            return 8;
        case 'F':
            return 20;
        case 'E':
        case 'L':
            return 21;
        case 'A':
        case 'M':
            return 23;
        case 'W':
        case 'X':
            return 24;
        default:
            return 22;
    }
}
}  // namespace

std::optional<Picture> menu_letter(char ch, int palette) {
    for (const auto& [picture, words] : kLines) {
        const auto at = words.find(ch);
        if (ch == ' ' || at == words.npos)
            continue;
        float from = 1;
        for (const char before : words.substr(0, at)) from += letter_width(before);
        const auto* line = find_picture(picture_key(kOptionArt, picture, palette));
        if (!line)
            return {};
        auto p = *line;
        p.x = static_cast<std::uint16_t>(p.x + from);
        p.w = static_cast<std::uint16_t>(letter_width(ch) - 1);
        return p;
    }
    return {};
}

std::vector<std::uint32_t> picture_pixels(const Picture& p) {
    return pack().pixels(p);
}

void draw_part(const Ctx& c, Memory& m, const Picture& p, Box from, Box to, float depth,
               std::uint32_t colour, bool smooth) {
    call(c, m, 0x8c075d9a, 0);
    Call find(c, m);
    find.c.r[4] = kFont;
    find.c.r[5] = find.c.r[6] = find.c.r[7] = 0;
    const auto font = find.run(kFindTexture) & 0xffff;
    const auto entry = m.read32(kEntries) + 68 * (font + 4);
    if (!is_ram(entry))
        return;
    const auto size = m.read32(entry + 8), where = m.read32(entry + 12);
    constexpr std::uint32_t kFilter = 3u << 13, kBilinear = 1u << 13;
    m.write32(entry + 8,
              (size & ~(63u | kFilter)) | (smooth ? kBilinear : size & kFilter) | 7u << 3 | 7u);
    m.write32(entry + 12, 1u << 26 | (kAddress + kStep * p.texture) >> 3);  // scan order, ARGB1555
    m.write32(kLastUsed, ~0u);

    Call k(c, m);
    const auto at = k.scratch();
    constexpr float n = 1.0f / static_cast<float>(kSide);
    const auto px = static_cast<float>(p.x), py = static_cast<float>(p.y);
    const float v[8]{to.x0,
                     to.y0,
                     to.x1,
                     to.y1,
                     (px + from.x0) * n,
                     (py + from.y0) * n,
                     (px + from.x1) * n,
                     (py + from.y1) * n};
    for (std::uint32_t i = 0; i < 8; ++i) write_float(m, at + i * 4, v[i]);
    k.c.r[4] = font;
    k.c.r[5] = at;
    k.c.r[6] = at + 16;
    k.c.r[7] = colour;
    k.c.fr[4] = depth;
    m.write32(k.c.r[15], 16);
    k.run(kQuad);

    m.write32(entry + 8, size);
    m.write32(entry + 12, where);
    m.write32(kLastUsed, ~0u);
}

void draw_picture(const Ctx& c, Memory& m, std::uint32_t key, float x, float y, float depth,
                  std::uint32_t colour) {
    if (const auto* p = find_picture(key)) {
        const auto w = static_cast<float>(p->w), h = static_cast<float>(p->h);
        draw_part(c, m, *p, {0, 0, w, h}, {x, y, x + w, y + h}, depth, colour);
    }
}

namespace {
const Picture* small_letter(char ch) {
    if (ch >= 'a' && ch <= 'z')
        ch = static_cast<char>(ch - 32);
    return find_picture(picture_key(kSmallLetters, ch));
}
constexpr float kSmallSpace = 7, kSmallGap = 2;
}  // namespace

float small_width(const char* s) {
    float width = 0;
    for (; *s; ++s) {
        const auto* p = small_letter(*s);
        width += p ? static_cast<float>(p->w) + kSmallGap : kSmallSpace;
    }
    return width;
}

void draw_small(const Ctx& c, Memory& m, const char* s, float x, float y, float depth,
                std::uint32_t colour) {
    for (; *s; ++s) {
        const auto* p = small_letter(*s);
        if (!p) {
            x += kSmallSpace;
            continue;
        }
        const auto w = static_cast<float>(p->w), h = static_cast<float>(p->h);
        draw_part(c, m, *p, {0, 0, w, h}, {x, y, x + w, y + h}, depth, colour);
        x += w + kSmallGap;
    }
}

void draw_centred(const Ctx& c, Memory& m, std::uint32_t key, float x, float y, float depth,
                  bool mirrored) {
    if (const auto* p = find_picture(key)) {
        const auto w = static_cast<float>(p->w), h = static_cast<float>(p->h);
        const float left = x - w / 2, top = y - h / 2;
        draw_part(c, m, *p, mirrored ? Box{w, 0, 0, h} : Box{0, 0, w, h},
                  {left, top, left + w, top + h}, depth);
    }
}

bool decode_picture([[maybe_unused]] const dream::render::TextureInfo& info,
                    [[maybe_unused]] std::span<std::uint32_t> pixels) {
#ifdef DREAM_WITH_RENDERER
    return is_menu_picture(info) && pack().copy((info.address - kAddress) / kStep, pixels);
#else
    return false;
#endif
}

#ifdef DREAM_WITH_RENDERER
bool is_menu_picture(const dream::render::TextureInfo& info) {
    return info.width == kSide && info.height == kSide && !info.twiddled && !info.stride &&
           info.address >= kAddress && info.address < kAddress + kStep * 200 &&
           (info.address - kAddress) % kStep == 0;
}
#endif

}  // namespace hnk
