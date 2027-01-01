// Nothing to redraw in a build without the renderer.
#ifdef DREAM_WITH_RENDERER
// PS2 artwork in place of the arcade's vector-quantised, 4-bit-per-channel copies.
//
// art.pak is keyed by the renderer's own content hash of the arcade texture, so the game keeps
// loading, placing and animating its original data and only the final pixels change. Palettes are
// matched by value: a palette the game is fading or flashing no longer matches and is left alone.
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

#include "dream/render/texture.h"

#include "game/ps2/mapped_file.h"
#include "game/ps2/patches.h"

namespace hnk {
namespace {

using dream::boot::Patch;
using dream::boot::PatchOptions;

template <class T>
T load(const std::uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

struct Texture {
    std::uint16_t width, height;
    std::uint32_t kind;  // 0: 256-colour palette then indices, 1: RGBA
    std::uint64_t offset;
};

using Key = std::array<std::uint32_t, 16>;
struct KeyHash {
    std::size_t operator()(const Key& k) const noexcept {
        std::uint64_t h = 14695981039346656037ull;
        for (const auto v : k) h = (h ^ v) * 1099511628211ull;
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

class Pack {
public:
    Pack() : file_(pack_dir() / "art.pak") {
        const auto b = file_.bytes();
        if (b.size() < 16 || std::memcmp(b.data(), "HNKART1", 8) != 0)
            return;
        const auto textures = load<std::uint32_t>(&b[8]), palettes = load<std::uint32_t>(&b[12]);
        const std::uint64_t head = 16 + std::uint64_t{textures} * 24 + std::uint64_t{palettes} * 80;
        if (head > b.size())
            return;
        const auto* p = b.data() + 16;
        for (std::uint32_t i = 0; i < textures; ++i, p += 24) {
            const Texture t{load<std::uint16_t>(p + 8), load<std::uint16_t>(p + 10),
                            load<std::uint32_t>(p + 12), load<std::uint64_t>(p + 16)};
            const std::uint64_t texels = std::uint64_t{t.width} * t.height;
            const auto size = t.kind ? texels * 4 : texels + 1024;
            if (t.kind <= 1 && t.offset <= b.size() && size <= b.size() - t.offset)
                textures_.emplace(load<std::uint64_t>(p), t);
        }
        for (std::uint32_t i = 0; i < palettes; ++i, p += 80) {
            Key from{}, to{};
            for (unsigned j = 0; j < 16; ++j) {
                const std::uint32_t v = load<std::uint16_t>(p + j * 2),
                                    alpha = (v >> 12) * 17u << 24;
                from[j] = alpha | (v & 15u) * 17u << 16 | (v >> 4 & 15u) * 17u << 8 |
                          (v >> 8 & 15u) * 17u;
                const auto* c = p + 32 + j * 3;
                to[j] = alpha | std::uint32_t{c[2]} << 16 | std::uint32_t{c[1]} << 8 | c[0];
            }
            palettes_.emplace(from, to);
        }
        ready = true;
    }
    const Texture* find(std::uint64_t hash) const {
        const auto it = textures_.find(hash);
        return it == textures_.end() ? nullptr : &it->second;
    }
    void draw(const Texture& t, std::span<std::uint32_t> out) const {
        const auto* p = file_.bytes().data() + t.offset;
        if (t.kind) {
            std::memcpy(out.data(), p, out.size_bytes());
            return;
        }
        std::array<std::uint32_t, 256> palette;
        std::memcpy(palette.data(), p, sizeof palette);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = palette[p[1024 + i]];
    }
    const Key* palette(const Key& from) const {
        const auto it = palettes_.find(from);
        return it == palettes_.end() ? nullptr : &it->second;
    }
    bool ready = false;

private:
    MappedFile file_;
    std::unordered_map<std::uint64_t, Texture> textures_;
    std::unordered_map<Key, Key, KeyHash> palettes_;
};

const Pack& pack() {
    static const Pack instance;
    return instance;
}

// See-through parts of the stage pictures are marked in pure blue. The layer at the back is drawn
// solid, and widescreen can open a crack of a pixel or two onto such a part: give each the nearest
// painted colour. It stays see-through wherever that counts.
void fill_marked(std::span<std::uint32_t> pixels, std::size_t width) {
    const auto marked = [](std::uint32_t v) {
        return v >> 24 == 0 && (v >> 16 & 255) > 235 && (v >> 8 & 255) < 20 && (v & 255) < 20;
    };
    std::vector<std::uint32_t> reached;
    std::vector<bool> done(pixels.size());
    for (std::uint32_t i = 0; i < pixels.size(); ++i)
        if (!marked(pixels[i])) {
            done[i] = true;
            reached.push_back(i);
        }
    if (reached.empty() || reached.size() == pixels.size())
        return;
    for (std::size_t next = 0; next < reached.size(); ++next) {
        const auto from = reached[next];
        const auto spread = [&](std::size_t to) {
            if (done[to])
                return;
            done[to] = true;
            pixels[to] = pixels[from] & 0xffffff;
            reached.push_back(static_cast<std::uint32_t>(to));
        };
        if (from % width)
            spread(from - 1);
        if (from % width + 1 < width)
            spread(from + 1);
        if (from >= width)
            spread(from - width);
        if (from + width < pixels.size())
            spread(from + width);
    }
}

constexpr std::array<const char*, 2> kArcadePs2{"Arcade", "PS2"};

class Art final : public Patch {
public:
    Art()
        : Patch({"ps2_art",
                 "Artwork",
                 "The stage backgrounds, portraits and colours: the PS2's are cleaner.",
                 dream::MenuOption::either(kArcadePs2, true),
                 false,
                 {},
                 dream::PatchPage::Display}) {}
    ~Art() override {
        if (enabled_ && (hits_ || misses_))
            std::printf(
                "ps2 art: %u texture uploads replaced, %u VQ uploads kept, %u palette banks\n",
                hits_.load(), misses_.load(), banks_.load());
    }
    bool configure(int value, const PatchOptions&) override {
        enabled_ = value != 0 && pack().ready;
        if (value && !pack().ready)
            std::fprintf(stderr, "ps2 art: %s is missing or damaged\n",
                         (pack_dir() / "art.pak").string().c_str());
        return enabled_;
    }
    void on_texture_decoded(const dream::render::TextureInfo& info, std::uint64_t hash,
                            std::span<std::uint32_t> pixels) const override {
        if (!info.vq)
            return;
        if (enabled_)
            replace(info, hash, pixels);
        fill_marked(pixels, info.width);
    }
    void on_palette(std::span<std::uint32_t, 1024> palette) const override {
        if (!enabled_)
            return;
        Key key;
        for (std::size_t bank = 0; bank < 1024; bank += 16) {
            std::memcpy(key.data(), palette.data() + bank, sizeof key);
            if (const auto* to = pack().palette(key)) {
                std::memcpy(palette.data() + bank, to->data(), sizeof key);
                ++banks_;
            }
        }
    }

private:
    void replace(const dream::render::TextureInfo& info, std::uint64_t hash,
                 std::span<std::uint32_t> pixels) const {
        const auto* t = pack().find(hash);
        if (!t || t->width != info.width || t->height != info.height ||
            pixels.size() != std::size_t{t->width} * t->height) {
            ++misses_;
            return;
        }
        pack().draw(*t, pixels);
        ++hits_;
    }
    bool enabled_ = false;
    mutable std::atomic<unsigned> hits_{0}, misses_{0}, banks_{0};
};

}  // namespace

std::unique_ptr<Patch> make_art_patch() {
    return std::make_unique<Art>();
}

}  // namespace hnk
#endif
