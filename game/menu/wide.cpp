// Widescreen fights. The game sends whole stages, 1280 pixels wide, so a wider picture simply shows
// more of them. Only at the ends of a stage would the picture reach past the artwork: there the
// view stops earlier. That is done while the game draws and undone right after. The walls are a
// rule of the fight: fighters stop at the sides of the picture, so they stand further out in a wide
// one (see follow_fighters). Online both games use the host's, or they would come apart.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef DREAM_WITH_RENDERER
#include "dream/render/display_list.h"
#include "dream/render/tsp.h"
#endif

#include "game/menu/engine.h"
#include "game/menu/ranking.h"
#include "game/menu/session.h"
#include "game/menu/survival.h"
#include "game/menu/testing.h"
#include "game/menu/wide.h"
#include "game/native/native.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kCamera = 0x8c13c2dc;
constexpr float kHalfView = 1280.0f / 3, kHalfPicture = 320;

// How far to move the view so that it stays inside the stage.
float correction(Memory& m, std::uint32_t camera) {
    const auto stage = m.read32(camera + 4);  // left, top, right, bottom
    if (!is_ram(stage))
        return 0;
    const float zoom = std::clamp(read_float(m, camera + 120), 0.25f, 4.0f),
                half_view = kHalfView / zoom;
    const float middle = read_float(m, camera + 40) + kHalfPicture;
    const float first = read_float(m, stage) + half_view,
                last = read_float(m, stage + 8) - half_view;
    return first > last ? 0 : std::clamp(middle, first, last) - middle;
}

}  // namespace

namespace {

// Runs one of the game's drawing routines with the view moved.
bool draw_moved(Ctx& c, Memory& m, std::uint32_t routine) {
    static bool inside = false;
    const auto camera = m.read32(kCamera);
    if (inside || !session.wide || !is_ram(camera) || scene(m) != kFight)
        return false;
    const float by = correction(m, camera);
    if (by == 0)
        return false;
    // The view's left side: position, last position, drawing origin and edges, and as a whole
    // number.
    constexpr std::array<std::uint32_t, 5> kPlaces{16, 24, 40, 64, 72};
    constexpr std::uint32_t kWhole = 48, kSwing = 192;
    constexpr float kSwingWidth = 320;
    std::array<std::uint32_t, kPlaces.size()> before{};
    for (std::size_t i = 0; i < kPlaces.size(); ++i) {
        before[i] = m.read32(camera + kPlaces[i]);
        write_float(m, camera + kPlaces[i], read_float(m, camera + kPlaces[i]) + by);
    }
    const auto whole = m.read32(camera + kWhole);
    // Where the view stands in the stage, -1 to 1: the layers at the back follow this at their own
    // speeds.
    const auto swing = m.read32(camera + kSwing);
    write_float(m, camera + kSwing, read_float(m, camera + kSwing) + by / kSwingWidth);
    m.write32(camera + kWhole,
              whole + static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(by))));
    inside = true;
    const bool ran = run_original(c, m, routine);
    inside = false;
    for (std::size_t i = 0; i < kPlaces.size(); ++i) m.write32(camera + kPlaces[i], before[i]);
    m.write32(camera + kWhole, whole);
    m.write32(camera + kSwing, swing);
    return ran;
}

}  // namespace

// The camera follows the fighters, then works out what it sees of the stage: left, top, right and
// bottom at +64. Everything that stops at the sides of the screen, or comes in from them, asks
// there.
bool native::follow_fighters(Ctx& c, Memory& m) {
    static bool inside = false;
    if (inside)
        return false;
    const auto camera = c.r[4];
    inside = true;
    const bool ran = run_original(c, m, 0x8c019b88);
    inside = false;
    if (!ran)
        return false;
    if (!session.online)
        session.wide = dream::boot::wide_view;
    const auto stage = is_ram(camera) ? m.read32(camera + 4) : 0;
    if (scene(m) != kFight || !is_ram(stage))
        return true;
    float left = read_float(m, camera + 64), right = read_float(m, camera + 72);
    if (session.wide) {
        const float end = read_float(m, stage + 8) - read_float(m, stage);
        const float width = std::min((right - left) * 4 / 3, end);
        left = std::clamp((left + right - width) / 2, 0.0f, end - width);
        right = left + width;
        write_float(m, camera + 64, left);
        write_float(m, camera + 72, right);
    }
    if (test_trace && ++session.view_clock % 20 == 0)
        std::fprintf(stderr, "walls %.0f %.0f fighters %.0f %.0f view %.0f zoom %.2f\n", left,
                     right, read_float(m, fighter(m, 0) + 44), read_float(m, fighter(m, 1) + 44),
                     read_float(m, camera + 40), read_float(m, camera + 120));
    return true;
}

// The computer picks moves by rules, unpacked at r5, each good for a range of distances. The far
// ones reach across a stage, but five of Jagi's end at the width of the old picture.
bool native::computer_rule(Ctx& c, Memory& m) {
    constexpr std::uint32_t kDistance = 36;
    if (!session.wide || !is_ram(c.r[5]))
        return false;
    if (const auto range = m.read32(c.r[5] + kDistance);
        is_ram(range) && read_float(m, range + 4) == 640.0f)
        write_float(m, range + 4, 1280.0f);
    return false;
}

// One picture of the stage, a fighter or an effect.
bool native::draw_sprite(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c073c8a);
}
// The stage's layers, and the scenery that stands on them, are put in place for the moved view too.
bool native::place_layers(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c0ea60c);
}
bool native::place_on_layer(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c0ea66c);
}
// The camera as a matrix, for turned and rippling shapes: some effects, and the water of Mamiya's
// village.
bool native::place_model(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c07a0aa);
}
// Other effects ask where a place in the stage is on the screen.
bool native::place_effect(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c01c7a4);
}
bool native::place_shape(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c01c7fc);
}
bool native::place_box(Ctx& c, Memory& m) {
    return draw_moved(c, m, 0x8c01c854);
}

#ifdef DREAM_WITH_RENDERER

// --- the other screens ---------------------------------------------------------------------------
//
// They are made for 640 pixels. A run is a row of pieces drawn one after another at one depth: one
// picture, cut up. Three things are done to runs, by where they lie:
// - plain ones that cover the old picture from side to side, fades and bars, are stretched to the
// new sides;
// - pictures that fill it from side to side go on past its edges, mirrored;
// - whatever waits, still, just outside the old picture is not shown.

namespace {

using dream::render::Frame;
using dream::render::Polygon;
using dream::render::Vertex;

constexpr float kSideLeft = -108, kSideRight = 748;  // of the wide picture, with a pixel to spare
constexpr std::uint32_t kFilm = 13;                  // scenes
constexpr std::uint32_t kRankingTable = 100;         // not a scene: rankings on show
constexpr float kLogoFree = 64;  // so much of the title's sky, at either side, has no logo
constexpr float kNear = 3;       // still counts as the old picture's edge

struct Run {
    std::size_t first = 0, count = 0;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, area = 0;
    bool textured = false, upright = true;
};

std::span<Vertex> corners(Frame& frame, const Polygon& p) {
    return std::span(frame.vertices).subspan(p.first, p.count);
}

void measure(Run& run, std::span<const Vertex> v) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const auto& c : v) {
        x0 = std::min(x0, c.x), x1 = std::max(x1, c.x);
        y0 = std::min(y0, c.y), y1 = std::max(y1, c.y);
    }
    for (const auto& c : v)
        run.upright &= (std::abs(c.x - x0) < 0.1f || std::abs(c.x - x1) < 0.1f) &&
                       (std::abs(c.y - y0) < 0.1f || std::abs(c.y - y1) < 0.1f);
    run.x0 = std::min(run.x0, x0), run.x1 = std::max(run.x1, x1);
    run.y0 = std::min(run.y0, y0), run.y1 = std::max(run.y1, y1);
    run.area += (x1 - x0) * (y1 - y0);
}

std::vector<Run> find_runs(Frame& frame, const std::vector<Polygon>& list) {
    std::vector<Run> runs;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto v = corners(frame, list[i]);
        const bool textured = list[i].pcw & 8u;
        if (runs.empty() || !textured || runs.back().textured != textured ||
            corners(frame, list[i - 1])[0].z != v[0].z)
            runs.push_back({i});
        auto& run = runs.back();
        run.textured = textured;
        ++run.count;
        measure(run, v);
    }
    return runs;
}

void stretch(Frame& frame, const Polygon& p) {
    for (auto& c : corners(frame, p)) {
        if (c.x <= kNear && c.x > kSideLeft)
            c.x = kSideLeft;
        else if (c.x >= 640 - kNear && c.x < kSideRight)
            c.x = kSideRight;
    }
}

// The lightning behind a super is one strip, a tilted ladder whose rungs go from side to side of
// the old picture, with a texture that repeats. Longer rungs, and more of them, show more of it.
void lengthen(Frame& frame, const Polygon& p, std::vector<Polygon>& out) {
    const auto v = corners(frame, p);
    if (v.size() < 4 || v.size() % 2)
        return;
    for (std::size_t i = 0; i < v.size(); ++i)
        if (std::abs(v[i].x - (i % 2 ? 640.0f : 0.0f)) > 0.5f)
            return;
    const auto on = [](const Vertex& from, const Vertex& to, float way) {  // 0 from, 1 to
        auto c = from;
        for (const auto what : {&Vertex::x, &Vertex::y, &Vertex::u, &Vertex::v})
            c.*what += (to.*what - from.*what) * way;
        if (way > 0.5f) {  // it is brighter behind the one who strikes: each end keeps its colour
            c.base = to.base;
            c.offset = to.offset;
        }
        return c;
    };
    for (std::size_t i = 0; i < v.size(); i += 2) {
        const auto a = v[i], b = v[i + 1];
        v[i] = on(a, b, kSideLeft / 640);
        v[i + 1] = on(a, b, kSideRight / 640);
    }
    constexpr int kMore = 3;
    const auto last = v.size() - 2;
    std::vector<Vertex> more;
    for (const auto& [end, inside] : {std::pair{std::size_t{0}, std::size_t{2}}, {last, last - 2}})
        for (int n = 0; n <= kMore; ++n)
            for (const std::size_t side : {0, 1})
                more.push_back(on(v[end + side], v[inside + side], static_cast<float>(-n)));
    for (std::size_t from = 0; from < more.size(); from += more.size() / 2) {
        auto extra = p;
        extra.first = static_cast<std::uint32_t>(frame.vertices.size());
        extra.count = static_cast<std::uint32_t>(more.size() / 2);
        extra.isp &= ~(3u << 27);  // the upper ones are laid the other way round
        const auto part = std::span(more).subspan(from, extra.count);
        frame.vertices.insert(frame.vertices.end(), part.begin(), part.end());
        out.push_back(extra);
    }
}

// Goes on past the edge at `at` with the colours it ends in.
void smear(Frame& frame, const Polygon& piece, float at, std::vector<Polygon>& out) {
    const std::vector<Vertex> from(frame.vertices.begin() + piece.first,
                                   frame.vertices.begin() + piece.first + piece.count);
    if (from.size() != 4 ||
        std::ranges::none_of(from, [&](const Vertex& c) { return std::abs(c.x - at) < 0.1f; }))
        return;
    auto p = piece;
    p.first = static_cast<std::uint32_t>(frame.vertices.size());
    p.isp &= ~(3u << 27);
    for (auto c : from) {
        if (std::abs(c.x - at) >=
            0.1f) {  // an inner corner takes the look of its neighbour on the edge
            const auto same = std::ranges::find_if(from, [&](const Vertex& o) {
                return std::abs(o.x - at) < 0.1f && std::abs(o.y - c.y) < 0.1f;
            });
            if (same == from.end())
                return;
            c = *same;
            c.x = at < 320 ? kSideLeft : kSideRight;
        }
        frame.vertices.push_back(c);
    }
    out.push_back(p);
}

// Goes on past the edge at `about` with what lies inside it, turned over. With `strip`, only that
// much is used, back and forth. A picture of a few large pieces gives only those that reach the
// edge.
void mirror(Frame& frame, const std::vector<Polygon>& list, const Run& run, float about,
            float strip, std::vector<Polygon>& out) {
    const bool left = about < 320;
    const float way = left ? -1.0f : 1.0f;
    for (std::size_t i = run.first; i < run.first + run.count; ++i) {
        const auto& piece = list[i];
        const std::vector<Vertex> from(frame.vertices.begin() + piece.first,
                                       frame.vertices.begin() + piece.first + piece.count);
        float nearest = 1e9f, farthest = 0;  // from the edge, inwards
        for (const auto& c : from) {
            nearest = std::min(nearest, (about - c.x) * way);
            farthest = std::max(farthest, (about - c.x) * way);
        }
        if (nearest < -0.5f || nearest > kSideRight - 640 || (run.count < 4 && nearest > kNear) ||
            (strip > 0 && farthest > strip + 0.5f))
            continue;
        for (int turn = 0; turn < (strip > 0 ? 2 : 1); ++turn) {
            auto p = piece;
            p.first = static_cast<std::uint32_t>(frame.vertices.size());
            p.isp &= ~(3u << 27);  // turned over, so its front is its back
            for (auto c : from) {
                const float inwards = (about - c.x) * way;
                c.x = about + way * (turn ? 2 * strip - inwards : inwards);
                frame.vertices.push_back(c);
            }
            out.push_back(p);
        }
    }
}

// The title. What mirror() added shows its trick: everything is there twice. So, over the sky at
// either side comes other sky: a column of tiles from the far side, moved down, and over that one
// from this side, moved further. Each fades in on its way out and goes on turned over, up, down and
// outwards, so that no edge shows.
void vary_sky(Frame& frame, const std::vector<Polygon>& list, const Run& run,
              std::vector<Polygon>& out) {
    constexpr float kTile = 64, kTall = 512;
    struct Layer {
        bool far_side;
        float at;  // where it begins, from the edge outwards
        float down;
        bool fades, turned;
    };
    constexpr std::array kLayers{Layer{true, 0, 150, true, false},
                                 Layer{true, kTile, 150, false, true},
                                 Layer{false, kTile, 330, true, false}};
    for (const bool left : {true, false})
        for (const auto& layer : kLayers)
            for (std::size_t i = run.first; i < run.first + run.count; ++i) {
                const std::vector<Vertex> from(
                    frame.vertices.begin() + list[i].first,
                    frame.vertices.begin() + list[i].first + list[i].count);
                float x0 = 1e9f, y0 = 1e9f;
                for (const auto& c : from) x0 = std::min(x0, c.x), y0 = std::min(y0, c.y);
                if (std::abs(x0 - (left == layer.far_side ? 640 - kTile : 0)) > 1)
                    continue;
                const float down = layer.down + (left ? 0 : 85);
                for (const bool upside_down : {false, true})
                    for (const float round : {-2 * kTall, 0.0f}) {
                        const float top = down + round + (upside_down ? -y0 - kTile : y0);
                        if (top > 480 || top < -kTile)
                            continue;
                        auto p = list[i];
                        p.first = static_cast<std::uint32_t>(frame.vertices.size());
                        p.isp &= ~(3u << 27);
                        for (auto c : from) {
                            const float across = c.x - x0, along = c.y - y0;
                            const float step = left != layer.turned ? kTile - across : across;
                            c.x = left ? -layer.at - step : 640 + layer.at + step;
                            c.y = top + (upside_down ? kTile - along : along);
                            if (layer.fades && step < kTile / 2)
                                c.base &= 0xffffff;
                            frame.vertices.push_back(c);
                        }
                        out.push_back(p);
                    }
            }
}

// And flames that were turned over get wider and lower on their way out.
void vary_flames(Frame& frame, std::span<const Polygon> added) {
    for (const auto& p : added)
        for (auto& c : corners(frame, p)) {
            const float edge = c.x < 320 ? 0.0f : 640.0f, by = std::abs(c.x - edge);
            c.x = edge + (c.x - edge) * 1.4f;
            c.y = 480 - (480 - c.y) * std::max(0.55f, 1 - by / 230);
        }
}

// The clouds behind "next stage" are one pattern, laid twice side by side. It goes on both ways.
bool repeat_clouds(Frame& frame, const std::vector<Polygon>& list, const Run& run,
                   std::vector<Polygon>& out) {
    constexpr float kStep = 320, kPattern = 384;
    if (run.count != 36 || std::abs(run.x1 - run.x0 - kStep - kPattern) > 1)
        return false;
    for (std::size_t i = run.first; i < run.first + run.count; ++i) {
        const std::vector<Vertex> from(frame.vertices.begin() + list[i].first,
                                       frame.vertices.begin() + list[i].first + list[i].count);
        const float way = from[0].x + from[from.size() - 1].x < run.x0 + run.x1 ? -1.0f : 1.0f;
        auto p = list[i];
        p.first = static_cast<std::uint32_t>(frame.vertices.size());
        for (auto c : from) {
            c.x += way * kStep;
            frame.vertices.push_back(c);
        }
        out.push_back(p);
    }
    return true;
}

// The character select. What ends at the sides of the old picture goes on: the bar on top, the red
// stripes and the rail. The two players' boxes, open there, are closed with their own slanted end,
// turned by half: both ends lean the same way.
namespace select {
// The middle of each closed box, and the slanted end of its fill: at the top, above and below the
// step, and at the bottom.
struct Box {
    float x, y;
    std::array<float, 4> end;
};
constexpr Box kRed{100, 118, {269, 251, 236, 219}}, kBlue{539, 376, {412, 397, 384, 367}};

// Fills and stripes, which have no texture.
void shape(Frame& frame, const Polygon& p) {
    const auto v = corners(frame, p);
    if (v.size() != 4)
        return;
    const auto is = [&](float a, float b) { return std::abs(a - b) < 1; };
    const float top = std::min(v[0].y, v[1].y), high = std::abs(v[0].y - v[1].y);
    if (is(top, 32) && is(high, 31)) {
        stretch(frame, p);
        return;
    }
    if (is(high, 227)) {  // a stripe: further along its own way
        for (auto& c : v) {
            const float further = c.y > top + 1 ? 70.0f : -70.0f;
            c.y += further;
            c.x -= further * 392 / 227;
        }
        return;
    }
    for (const auto& [box, open, step] : {std::tuple{kRed, -11.0f, 119.0f}, {kBlue, 640, 373}}) {
        if (std::abs(top + high / 2 - box.y) > 30)
            continue;
        const bool upper = top < step - 1;
        for (auto& c : v)
            if (is(c.x, open)) {
                const bool low = c.y > top + high / 2;
                c.x = 2 * box.x - box.end[upper ? (low ? 2 : 3) : (low ? 0 : 1)];
            }
    }
}

// The boxes' stone frames, from tiles of 64, and the rail, one picture 1024 wide.
void picture(Frame& frame, const Polygon& p, std::vector<Polygon>& out) {
    const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                   frame.vertices.begin() + p.first + p.count);
    Run one;
    measure(one, from);
    const auto is = [](float a, float b) { return std::abs(a - b) < 1; };
    const auto add = [&](const auto& move) {
        auto extra = p;
        extra.first = static_cast<std::uint32_t>(frame.vertices.size());
        extra.isp &= ~(3u << 27);
        for (auto c : from) {
            move(c);
            frame.vertices.push_back(c);
        }
        out.push_back(extra);
    };
    if (is(one.x0, 0) && is(one.x1, 1024) && is(one.y1 - one.y0, 64)) {
        float u0 = 0, u1 = 0;
        for (const auto& c : from) (c.x < 1 ? u0 : u1) = c.u;
        for (const bool left : {true, false})
            add([&](Vertex& c) {
                c.u = left ? u0 : u0 + (u1 - u0) * 638 / 1024;
                c.x = left ? (c.x < 1 ? kSideLeft : 0) : (c.x < 1 ? 639 : kSideRight);
            });
        return;
    }
    if (!is(one.x1 - one.x0, 64) || !is(one.y1 - one.y0, 64))
        return;
    const auto on_grid = [&](float x, float y) {
        const float across = (one.x0 - x) / 64, down = (one.y0 - y) / 64;
        return across > -0.01f && across < 4.01f && down > -0.01f && down < 1.01f &&
               std::abs(across - std::round(across)) < 0.01f &&
               std::abs(down - std::round(down)) < 0.01f;
    };
    for (const auto& [x, y, box] : {std::tuple{-38.0f, 32.0f, kRed}, {358, 334, kBlue}})
        if (on_grid(x, y))
            add([&box](Vertex& c) {
                c.x = 2 * box.x - c.x;
                c.y = 2 * box.y - c.y;
            });
}
}  // namespace select

// Where pieces were in the last picture, to tell what waits from what moves.
class Still {
public:
    void next() {
        before_.swap(now_);
        now_.clear();
    }
    bool operator()(const Polygon& p, const Vertex& c) {
        const std::uint64_t key = std::uint64_t{p.tcw} << 32 ^
                                  static_cast<std::uint32_t>(std::lround(c.u * 1024)) << 16 ^
                                  static_cast<std::uint32_t>(std::lround(c.v * 1024));
        const auto it = before_.find(key);
        const int frames =
            it != before_.end() && std::abs(it->second.x - c.x) < 0.5f ? it->second.frames + 1 : 0;
        now_[key] = {c.x, frames};
        return frames > 2;
    }

private:
    struct Seen {
        float x;
        int frames;
    };
    std::unordered_map<std::uint64_t, Seen> before_, now_;
} still;

}  // namespace

std::uint32_t picture_scene(Memory& m) {
    const auto now = static_cast<std::uint32_t>(scene(m));
    // Rankings show up on the option screen, after Survival and in the demo loop. The result of
    // Survival uses the same scene as the last.
    if (take_ranking_drawn() || (now == kRanking && !survival_result_open()))
        return kRankingTable;
    return now;
}

// The opening film is 640x356 between black bars, so it fills a 16:9 screen when enlarged. The coin
// and credit texts lie in front of everything and stay as they are.
void enlarge_film(Frame& frame) {
    constexpr float kFilmHeight = 356, kTextDepth = 0.9f, kScale = 480 / kFilmHeight;
    for (auto& list : frame.lists)
        for (const auto& p : list)
            for (auto& c : corners(frame, p))
                if (c.z < kTextDepth) {
                    c.x = 320 + (c.x - 320) * kScale;
                    c.y = 240 + (c.y - 240) * kScale;
                }
}

void widen(Frame& frame, std::uint32_t scene) {
    if (scene == kFilm) {
        enlarge_film(frame);
        return;
    }
    if (scene == kStaffRoll || scene == kRankingTable) {
        frame.black_sides = true;
        return;
    }
    const bool fight = scene == kFight;
    still.next();
    for (auto& list : frame.lists) {
        std::vector<Polygon> out;
        out.reserve(list.size());
        for (const auto& run : find_runs(frame, list)) {
            const auto pieces = std::span(list).subspan(run.first, run.count);
            const bool across = run.x0 <= kNear && run.x1 >= 640 - kNear;
            if (scene == kSelect && !run.textured) {
                select::shape(frame, pieces[0]);
                out.push_back(pieces[0]);
                continue;
            }
            if (!run.textured) {
                if (across || run.y1 - run.y0 >= 400)
                    stretch(frame, pieces[0]);
                out.push_back(pieces[0]);
                continue;
            }
            if (!fight && (run.x1 < 8 || run.x0 > 632) &&
                still(pieces[0], corners(frame, pieces[0])[0]))
                continue;
            // Some portraits are cut off where the old picture ends: the two faces of the versus
            // screen, and who starts a super. Heart's goes on far enough by itself.
            const float depth = corners(frame, pieces[0])[0].z;
            const bool face =
                scene == kVersus && run.y1 - run.y0 > 200 && std::lround(depth * 1e9f) == 15261;
            const bool striker = fight && run.upright && std::lround(depth * 1e8f) == 1676 &&
                                 std::abs(run.y0) < 1 && std::abs(run.y1 - 512) < 1 &&
                                 run.x1 - run.x0 > 400 && run.x1 - run.x0 < 600;
            if (face || striker)
                for (const auto& p : pieces)
                    for (auto& c : corners(frame, p))
                        c.x += run.x0 + run.x1 < 640 ? -107.0f : 107.0f;
            if (scene == kVersus && repeat_clouds(frame, list, run, out)) {
                out.insert(out.end(), pieces.begin(), pieces.end());
                continue;
            }
            if (scene == kSelect && depth > 0.0000665f && depth < 0.0000670f)
                for (std::size_t i = run.first; i < run.first + run.count; ++i)
                    select::picture(frame, list[i], out);
            out.insert(out.end(), pieces.begin(), pieces.end());
            if (fight && across)
                for (std::size_t i = run.first; i < run.first + run.count; ++i)
                    lengthen(frame, list[i], out);
            const float high = run.y1 - run.y0, size = (run.x1 - run.x0) * high;
            if (!run.upright)
                continue;
            if (fight) {
                // Stages have real art out there. What is made for the old picture rushes at the
                // player from its middle: clouds before a fight. They start larger.
                if (across && std::abs(run.x0 + run.x1 - 640) < kNear && run.x0 > -200 &&
                    run.y0 <= kNear && run.y1 >= 480 - kNear && run.area > 0.7f * size)
                    for (const auto& p : pieces)
                        for (auto& c : corners(frame, p)) {
                            c.x = 320 + (c.x - 320) * (kSideRight - kSideLeft) / 640;
                            c.y = 240 + (c.y - 240) * (kSideRight - kSideLeft) / 640;
                        }
                continue;
            }
            // The warning and the SEGA screen are lettering on one plain colour: that goes on. So
            // do bars, except on the character select.
            const bool plain = scene == kBootWarning || scene == kMakers;
            const bool bar = plain || (high < 150 && scene != kTitle && scene != kSelect && across);
            // The title's logo is one picture as wide as the screen, and hangs above its top.
            const bool logo = scene == kTitle && run.count == 1 && run.y0 < -1;
            const bool background = across && !logo &&
                                    (run.count >= 4 || high > 300 || scene == kTitle) &&
                                    run.area > 0.7f * size && run.area < 1.5f * size;
            // The city behind the character select is cut from a wider sheet that is empty from
            // here on.
            const float right_edge = scene == kSelect && background && run.x1 > 1000 ? 640 : run.x1;
            const bool sky = scene == kTitle && run.count > 40;
            for (const bool left : {true, false}) {
                const float edge = left ? run.x0 : right_edge;
                if (left ? edge > kNear || edge < kSideLeft
                         : edge < 640 - kNear || edge > kSideRight)
                    continue;
                if (background && !bar) {
                    const auto before = out.size();
                    mirror(frame, list, run, edge, sky ? kLogoFree : 0, out);
                    if (scene == kTitle && !sky)
                        vary_flames(frame, std::span(out).subspan(before));
                } else if (bar && std::abs(edge - (left ? 0 : 640)) <= kNear)
                    for (const auto& p : pieces) smear(frame, p, edge, out);
            }
            if (sky && background && run.x0 > -1 && run.x1 < 641)
                vary_sky(frame, list, run, out);
        }
        list = std::move(out);
    }
}

#endif

}  // namespace hnk
