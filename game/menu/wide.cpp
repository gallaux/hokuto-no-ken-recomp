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
#include "game/menu/history.h"
#include "game/menu/options.h"
#include "game/menu/ranking.h"
#include "game/menu/session.h"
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

constexpr std::uint32_t kFilm = 13;           // scenes
constexpr std::uint32_t kPlainScreen = 100;   // not a scene: one with black sides
constexpr std::uint32_t kOptionScreen = 101;  // nor this: Option or VS ONLINE over the title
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

// The signs and sentences of a fighter's introduction, rows of tiles of 64, wait beside the old
// picture and slide in and out. Here they wait beside the wide one, and stop where they did.
void wait_outside(Frame& frame, std::span<const Polygon> pieces) {
    constexpr std::array<float, 3> kRows{30, 85, 200};
    const auto place = [&](const Polygon& p) {
        Run one;
        measure(one, corners(frame, p));
        return one;
    };
    for (std::size_t i = 0; i < pieces.size();) {
        const Run first = place(pieces[i]);
        Run row = first, last = first;
        std::size_t end = i + 1;
        for (; end < pieces.size(); ++end) {
            const Run next = place(pieces[end]);
            if (std::abs(next.y0 - first.y0) > 0.5f ||
                (std::abs(next.x0 - last.x1) > 0.5f && std::abs(next.x1 - last.x0) > 0.5f))
                break;
            row.x0 = std::min(row.x0, next.x0);
            row.x1 = std::max(row.x1, next.x1);
            last = next;
        }
        if (std::abs(first.x1 - first.x0 - 64) < 0.5f &&
            std::abs(first.y1 - first.y0 - 64) < 0.5f &&
            std::ranges::any_of(kRows, [&](float y) { return std::abs(first.y0 - y) < 0.5f; })) {
            float by = 0;
            if (row.x0 > 320)
                by = -kSideLeft * std::min((row.x0 - 320) / 320, 1.0f);
            else if (row.x1 < 320)
                by = kSideLeft * std::min((320 - row.x1) / 320, 1.0f);
            for (std::size_t k = i; k < end; ++k)
                for (auto& c : corners(frame, pieces[k])) c.x += by;
        }
        i = end;
    }
}

// The plate with the winner's name waits beside the old picture, its left end at -213, and slides
// to 403. Here it comes from beside the wide one, to the same place.
void winner_name(Frame& frame, std::span<const Polygon> pieces, const Run& run) {
    const float by = kSideLeft * std::clamp((403 - run.x0) / 616, 0.0f, 1.0f);
    for (const auto& p : pieces)
        for (auto& c : corners(frame, p)) c.x += by;
}

// The black bar at the top with "Fist of North Star" passes from right to left, and starts with its
// end where the old picture does. Its first column goes on from there to the edge.
void lead_bar(Frame& frame, std::span<const Polygon> pieces, const Run& run,
              std::vector<Polygon>& out) {
    if (run.x0 <= kSideLeft)
        return;
    for (const auto& p : pieces) {
        const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                       frame.vertices.begin() + p.first + p.count);
        Run one;
        measure(one, from);
        if (one.x0 > run.x0 + 0.5f)
            continue;
        const auto [low, high] = std::ranges::minmax(from, {}, &Vertex::u);
        const bool turned = std::ranges::min(from, {}, &Vertex::x).u > (low.u + high.u) / 2;
        const float texel = (high.u - low.u) / (one.x1 - one.x0);
        auto end = p;
        end.first = static_cast<std::uint32_t>(frame.vertices.size());
        for (auto c : from) {
            c.x = c.x > one.x0 + 0.5f ? one.x0 : kSideLeft;
            c.u = turned ? high.u - texel / 2 : low.u + texel / 2;
            frame.vertices.push_back(c);
        }
        out.push_back(end);
    }
}

// What closes a fight when a second player joins: a comb of black lines from both sides, the only
// time there are so many. Each is a thin one, a thicker one and one that fades.
bool comb_line(const Polygon& p, std::span<const Vertex> v) {
    constexpr std::uint32_t kPlain = 0x208984ec, kFading = 0x949184ec, kTextured = 8;
    return (p.tsp == kPlain || p.tsp == kFading) && !(p.pcw & kTextured) && v.size() == 4 &&
           !(v[0].base & 0xffffffu) && std::abs(v[3].y - v[0].y) < 20;
}

// They come from the edges of the old picture, so they spread to those of this one.
bool spread_comb(Frame& frame) {
    const auto& plain = frame.lists[0];
    if (std::ranges::count_if(
            plain, [&](const Polygon& p) { return comb_line(p, corners(frame, p)); }) < 60)
        return false;
    for (const auto& list : frame.lists)
        for (const auto& p : list)
            if (const auto v = corners(frame, p); comb_line(p, v))
                for (auto& c : v) c.x = 320 + (c.x - 320) * (kSideRight - kSideLeft + 16) / 640;
    return true;
}

// Curtains that close from both sides before "decide the destiny", and the flash between them: they
// come from the edges of the wide picture, and close as far as they did.
void curtain(Frame& frame, const Polygon& p) {
    constexpr float kClosed = 160;
    for (auto& c : corners(frame, p)) {
        const bool left = c.x < 320;
        const float in = left ? c.x : 640 - c.x;  // from the old edge
        const float out = std::max(0.0f, 1 - std::max(in, 0.0f) / kClosed) * -kSideLeft;
        c.x += left ? -out : out;
    }
}

// The brick walls at both sides of a fighter's introduction, drawn in lines: two bricks more on
// either side.
bool extend_wall(Frame& frame, const Polygon& p, const Run& run, std::vector<Polygon>& out) {
    constexpr std::uint32_t kLine = 0x208984ec;
    constexpr float kBricks = 126.6f, kWall = 160;
    if (p.tsp != kLine || run.y1 - run.y0 > 70 || run.x1 - run.x0 > 70)
        return false;
    const float middle = (run.x0 + run.x1) / 2;
    if (middle > kWall && middle < 640 - kWall)
        return true;
    const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                   frame.vertices.begin() + p.first + p.count);
    auto extra = p;
    extra.first = static_cast<std::uint32_t>(frame.vertices.size());
    for (auto c : from) {
        c.x += middle < 320 ? -kBricks : kBricks;
        frame.vertices.push_back(c);
    }
    out.push_back(extra);
    return true;
}

// The rain of the heliport: lines one pixel wide, anywhere in the old picture. It falls in the same
// pattern on both sides of it.
bool repeat_rain(Frame& frame, const Polygon& p, const Run& run, std::vector<Polygon>& out) {
    constexpr std::uint32_t kRain = 0x849184ec;
    if (p.tsp != kRain || std::abs(run.x1 - run.x0 - 1) > 0.1f || run.y1 - run.y0 < 40)
        return false;
    const float way = run.x0 < kSideRight - 640 ? 640.0f : run.x0 > 640 + kSideLeft ? -640.0f : 0;
    if (way == 0)
        return true;
    const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                   frame.vertices.begin() + p.first + p.count);
    auto extra = p;
    extra.first = static_cast<std::uint32_t>(frame.vertices.size());
    for (auto c : from) {
        c.x += way;
        frame.vertices.push_back(c);
    }
    out.push_back(extra);
    return true;
}

// Ends a piece at `limit` of one direction; its texture ends there as well.
void cut(const std::span<Vertex> v, float Vertex::* at, float Vertex::* texture, float limit,
         bool above) {
    const auto [low, high] = std::ranges::minmax_element(v, {}, at);
    const float a = (*low).*at, b = (*high).*at, ta = (*low).*texture, tb = (*high).*texture;
    if (b <= a || limit <= a || limit >= b)
        return;
    for (auto& c : v)
        if (above ? c.*at > limit : c.*at < limit) {
            c.*at = limit;
            c.*texture = ta + (tb - ta) * (limit - a) / (b - a);
        }
}

// What mirror() adds to a sky shows its trick: everything is there twice, face to face. So other
// parts of the picture come over that, `by` further in and not turned over. They fade in right at
// the old edge. Only what is between `from` and `to` is used: the rest has something in it that is
// there once, like a planet.
struct Graft {
    float from, to, by;
};

void graft(Frame& frame, std::span<const Polygon> pieces, const Graft& part,
           std::vector<Polygon>& out) {
    constexpr float kFade = 26;
    // Blended with its own transparency, which the corners now have a say in.
    constexpr std::uint32_t kBlend = 0xff1800c0, kSeeThrough = 0x941000c0, kIgnoreAlpha = 1u << 19;
    const bool left = part.by < 0;
    for (const auto& piece : pieces) {
        const std::vector<Vertex> from(frame.vertices.begin() + piece.first,
                                       frame.vertices.begin() + piece.first + piece.count);
        Run one;
        measure(one, from);
        const float edge = left ? 0.0f : 640.0f, in = left ? edge - kFade : edge + kFade;
        const float x0 = std::max({one.x0, part.from}), x1 = std::min({one.x1, part.to});
        if (x1 - x0 < 0.5f || x0 + part.by > kSideRight || x1 + part.by < kSideLeft)
            continue;
        for (const bool fading : {false, true}) {
            auto p = piece;
            p.first = static_cast<std::uint32_t>(frame.vertices.size());
            p.tsp = (p.tsp & ~(kBlend & ~(piece.tsp & kIgnoreAlpha))) | kSeeThrough;
            std::vector<Vertex> v = from;
            cut(v, &Vertex::x, &Vertex::u, x0, false);
            cut(v, &Vertex::x, &Vertex::u, x1, true);
            for (auto& c : v) c.x += part.by;
            Run moved;
            measure(moved, v);
            // One part lies beyond the fade, the other one in it.
            const bool low = left != fading;
            if (low ? moved.x0 > in - 0.1f : moved.x1 < in + 0.1f)
                continue;
            cut(v, &Vertex::x, &Vertex::u, in, low);
            if (fading)
                for (auto& c : v) {
                    const float shown = std::clamp(std::abs(c.x - edge) / kFade, 0.0f, 1.0f);
                    c.base = (c.base & 0xffffffu) | static_cast<std::uint32_t>(std::lround(
                                                        static_cast<float>(c.base >> 24) * shown))
                                                        << 24;
                }
            frame.vertices.insert(frame.vertices.end(), v.begin(), v.end());
            out.push_back(p);
        }
    }
}

// The continue screen has a planet across nearly all of it. Only the stars beside it go on: those
// of the far side, those of this one, and the far ones again.
void more_stars(Frame& frame, std::span<const Polygon> pieces, bool left,
                std::vector<Polygon>& out) {
    constexpr float kLeft = 46, kRight = 602;
    if (left) {
        graft(frame, pieces, {kRight, 640, -640}, out);
        graft(frame, pieces, {0, kLeft, -(640 - kRight) - kLeft}, out);
        graft(frame, pieces, {kRight, 640, -640 - (640 - kRight) - kLeft}, out);
    } else {
        graft(frame, pieces, {0, kLeft, 640}, out);
        graft(frame, pieces, {kRight, 640, kLeft + 640 - kRight}, out);
        graft(frame, pieces, {0, kLeft, 640 + kLeft + 640 - kRight}, out);
    }
}

// And its two heaps of rubble, one in the top right corner and one in the bottom left, grow from
// their inner ends until they are in the corners again.
void stretch_rubble(Frame& frame, std::span<const Polygon> pieces) {
    constexpr float kTopEnds = 663, kTopBegins = 330, kBottomEnds = -16, kBottomBegins = 400;
    for (const auto& p : pieces) {
        const auto v = corners(frame, p);
        const bool top = v[0].y < 200;
        const float from = top ? kTopBegins : kBottomBegins, to = top ? kTopEnds : kBottomEnds,
                    edge = top ? kSideRight : kSideLeft;
        for (auto& c : v)
            if (top ? c.x > from : c.x < from)
                c.x = from + (c.x - from) * (edge - from) / (to - from);
    }
}

// Behind a winner is one picture. The panel of the one who won cuts it in two, along slanted
// lines, so what goes on at the sides is made from the whole.
bool winner_backdrop(Frame& frame, std::span<const Polygon> pieces, std::vector<Polygon>& out) {
    constexpr std::uint32_t kBackdrop = 0x949024fe;
    constexpr float kAcross = 1024, kDown = 512;
    if (pieces[0].tsp != kBackdrop)
        return false;
    out.insert(out.end(), pieces.begin(), pieces.end());
    auto whole = pieces[0];
    Vertex c = corners(frame, whole)[0];
    whole.first = static_cast<std::uint32_t>(frame.vertices.size());
    whole.count = 4;
    for (const float x : {0.0f, 640.0f})
        for (const float y : {0.0f, 480.0f}) {
            c.x = x, c.y = y, c.u = x / kAcross, c.v = y / kDown;
            frame.vertices.push_back(c);
        }
    const std::vector<Polygon> list{whole};
    Run run;
    run.count = 1;
    measure(run, corners(frame, whole));
    for (const float edge : {0.0f, 640.0f}) mirror(frame, list, run, edge, 0, out);
    for (const float by : {-640.0f, 640.0f}) graft(frame, list, {0, 640, by}, out);
    return true;
}

// The sand behind the introductions. Turned over, its lines would fold back at the edge of the old
// picture. They run down towards it, so the further out, the further down what was turned over
// moves, and the lines go on their way. Not the horizon.
void bend_sand(Frame& frame, std::vector<Polygon>& out, std::size_t before) {
    constexpr float kSteep = 0.9f, kLevel = 250, kFull = 380;
    constexpr int kCells = 8;
    const std::vector<Polygon> flat(out.begin() + static_cast<std::ptrdiff_t>(before), out.end());
    out.resize(before);
    for (const auto& p : flat) {
        const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                       frame.vertices.begin() + p.first + p.count);
        Run one;
        measure(one, from);
        const auto corner = [&](float x, float y) {
            return *std::ranges::min_element(
                from, {}, [&](const Vertex& c) { return std::abs(c.x - x) + std::abs(c.y - y); });
        };
        const Vertex a = corner(one.x0, one.y0), b = corner(one.x1, one.y0),
                     c = corner(one.x0, one.y1);
        for (int i = 0; i < kCells; ++i) {
            auto strip = p;
            strip.first = static_cast<std::uint32_t>(frame.vertices.size());
            strip.count = 2 * (kCells + 1);
            for (int k = 0; k <= kCells; ++k)
                for (const int side : {i, i + 1}) {
                    const float s = static_cast<float>(side) / kCells,
                                t = static_cast<float>(k) / kCells;
                    Vertex v = a;
                    v.x = a.x + (b.x - a.x) * s;
                    v.y = a.y + (c.y - a.y) * t;
                    v.u = a.u + (b.u - a.u) * s + (c.u - a.u) * t;
                    v.v = a.v + (b.v - a.v) * s + (c.v - a.v) * t;
                    const float away = std::max({0.0f, -v.x, v.x - 640});
                    v.y +=
                        kSteep * away * std::clamp((v.y - kLevel) / (kFull - kLevel), 0.0f, 1.0f);
                    frame.vertices.push_back(v);
                }
            out.push_back(strip);
        }
    }
}

// The clouds behind "next stage" are one pattern of 320x240, laid twice side by side. It goes on
// both ways. Its pictures are a little larger than that: where two meet, light was added twice, a
// bright line.
bool repeat_clouds(Frame& frame, const std::vector<Polygon>& list, const Run& run,
                   std::vector<Polygon>& out) {
    constexpr float kStep = 320, kPattern = 384;
    if (run.count != 36 || std::abs(run.x1 - run.x0 - kStep - kPattern) > 1)
        return false;
    constexpr std::size_t kTiles = 6;  // three across, then three below
    for (std::size_t i = 0; i < run.count; i += kTiles) {
        Run first, second;
        measure(first, corners(frame, list[run.first + i]));
        measure(second, corners(frame, list[run.first + i + 1]));
        const bool turned = second.x0 < first.x0;  // the other of the two layers
        for (std::size_t k = 0; k < kTiles; ++k) {
            const auto v = corners(frame, list[run.first + i + k]);
            cut(v, &Vertex::x, &Vertex::u, turned ? first.x1 - kStep : first.x0 + kStep, !turned);
            cut(v, &Vertex::y, &Vertex::v, first.y0 + 240, true);
        }
    }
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
// The middle of each closed box: near its name's. Where its fill steps, and the slanted end of the
// fill: at the top, above and below the step, and at the bottom. What was there ends at `join`, and
// the bars of the turned end fade into the old ones from there to `faded`.
struct Box {
    float x, y, step;
    std::array<float, 4> end;
    float open, join, faded;
};
constexpr Box kRed{115, 118, 119, {269, 251, 236, 219}, -11, 24, 96},
    kBlue{525, 376, 373, {412, 397, 384, 367}, 640, 616, 544};

bool is(float a, float b) {
    return std::abs(a - b) < 1;
}

constexpr std::uint32_t kStripe = 0xffff0000;

std::uint32_t blend(std::uint32_t a, std::uint32_t b, float part) {
    std::uint32_t mixed = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const auto from = static_cast<float>(a >> shift & 255),
                   to = static_cast<float>(b >> shift & 255);
        mixed |= static_cast<std::uint32_t>(from + (to - from) * part + 0.5f) << shift;
    }
    return mixed;
}

// The boxes unfold as they come and flatten as they go: a place of the resting box, at this moment.
struct Stretch {
    float sx, tx, sy, ty;
    void back(Vertex& c) const {
        c.x = (c.x - tx) / sx;
        c.y = (c.y - ty) / sy;
    }
    void on(Vertex& c) const {
        c.x = c.x * sx + tx;
        c.y = c.y * sy + ty;
    }
    bool sound() const { return sx > 0.2f && sx < 5 && std::abs(sy) > 0.01f && std::abs(sy) < 5; }
};

// The slanted end of a fill at a height, below its step or above it.
float end_at(const Box& box, float y, bool below) {
    const float half = below ? box.y + 36 - box.step : box.step - (box.y - 36);
    const float part = below ? (y - box.step) / half : (y - (box.y - 36)) / half;
    const auto a = box.end[below ? 2 : 0], b = box.end[below ? 3 : 1];
    return a + (b - a) * part;
}

// Half of a box's fill: up to `join`, and then to the turned end, whose step is at another height.
void fill(Frame& frame, const Polygon& p, const Box& box, std::vector<Polygon>& out) {
    const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                   frame.vertices.begin() + p.first + p.count);
    const auto [upper, lower] = std::ranges::minmax_element(from, {}, &Vertex::y);
    const float y0 = upper->y, y1 = lower->y, turned = 2 * box.y - box.step;
    for (auto& c : corners(frame, p))
        if (is(c.x, box.open))
            c.x = box.join;
    const float middle = std::clamp(turned, y0, y1);
    for (const auto& [a, b] : {std::pair{y0, middle}, {middle, y1}}) {
        if (b - a < 0.5f)
            continue;
        const bool above = (a + b) / 2 < turned;
        auto extra = p;
        extra.first = static_cast<std::uint32_t>(frame.vertices.size());
        extra.isp &= ~(3u << 27);
        for (const float y : {a, b}) {
            const float other = 2 * box.y - y;  // what this height is at the other end
            Vertex c = *upper;
            c.y = y;
            c.base = blend(upper->base, lower->base, (y - y0) / (y1 - y0));
            c.x = box.join;
            frame.vertices.push_back(c);
            c.x = 2 * box.x - end_at(box, other, above);
            frame.vertices.push_back(c);
        }
        out.push_back(extra);
    }
}

// Fills and stripes, which have no texture.
void shape(Frame& frame, const Polygon& p, std::vector<Polygon>& out) {
    const auto v = corners(frame, p);
    if (v.size() != 4)
        return;
    const float top = std::min(v[0].y, v[1].y), high = std::abs(v[0].y - v[1].y);
    if (is(top, 32) && is(high, 31)) {
        stretch(frame, p);
        return;
    }
    if (v[0].base == kStripe && (is(v[1].x, v[3].x) || is(v[0].x, v[2].x)) && !is(v[0].x, v[1].x)) {
        // A stripe on its way out, wiped from the side it came from.
        const bool from_left = is(v[1].x, v[3].x);
        const int a = from_left ? 1 : 0, b = from_left ? 3 : 2;
        const float at = v[static_cast<std::size_t>(a)].x;
        const float by = from_left ? kSideLeft * (1 - std::clamp(at / 376, 0.0f, 1.0f))
                                   : -kSideLeft * std::clamp((at - 312) / 328, 0.0f, 1.0f);
        for (const int k : {a, b}) {
            auto& c = v[static_cast<std::size_t>(k)];
            c.x += by;
            c.y -= by * 227 / 392;
        }
        return;
    }
    if (v[0].base == kStripe && is(v[2].x - v[0].x, 70)) {
        // A stripe, along its own way. It grows out of the corner where the old picture ended: one
        // from the left, up to 225, the other from the right, down from 294.
        constexpr float kLong = 227, kFurther = 70, kSlope = 392.0f / 227;
        const bool first = is(top + high, 225);
        if (!first && !is(top, 294))
            return;
        const float grown = high / kLong * (kLong + 2 * kFurther);
        for (auto& c : v) {
            const bool start = is(c.y, first ? 225.0f : 294.0f);
            const float to =
                first ? 225 + kFurther - (start ? 0 : grown) : 294 - kFurther + (start ? 0 : grown);
            c.x -= (to - c.y) * kSlope;
            c.y = to;
        }
        return;
    }
    for (const auto& box : {kRed, kBlue}) {
        const bool red = box.join < 320;
        const int shut = red ? 2 : 0, open = red ? 0 : 2;  // the first corner of either side
        const auto colour = v[0].base;
        const bool upper = colour == (red ? 0xffff0000u : 0xff0000ffu);
        if ((!upper && colour != (red ? 0xc0800000u : 0xc0000080u)) ||
            std::abs(v[open].x - v[open + 1].x) > 0.5f || std::abs(v[0].y - v[1].y) < 0.1f)
            continue;
        const float y0 = upper ? box.y - 36 : box.step, y1 = upper ? box.step : box.y + 36;
        Stretch now{(v[shut].x - v[open].x) / (box.end[upper ? 0 : 2] - box.open), 0,
                    (v[1].y - v[0].y) / (y1 - y0), 0};
        now.tx = v[open].x - now.sx * box.open;
        now.ty = v[0].y - now.sy * y0;
        if (!now.sound())
            return;
        for (auto& c : v) now.back(c);
        const auto before = frame.vertices.size();
        fill(frame, p, box, out);
        for (auto& c : corners(frame, p)) now.on(c);
        for (auto at = before; at < frame.vertices.size(); ++at) now.on(frame.vertices[at]);
        return;
    }
}

// The boxes' stone frames, from tiles of 64, and the rail, one picture 1024 wide.
void picture(Frame& frame, const Polygon& p, std::vector<Polygon>& out) {
    const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                   frame.vertices.begin() + p.first + p.count);
    Run one;
    measure(one, from);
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
    const float wide = one.x1 - one.x0, high = one.y1 - one.y0;
    if (one.y0 > 387 && one.y1 < 463 && high > 63 && high < 72 &&
        (wide > 600 || (one.x0 < 2 && one.x1 > 2))) {
        // The rail, which slides in from the right and out to the left. It is level at both ends.
        float u0 = 0, u1 = 0;
        for (const auto& c : from) (is(c.x, one.x0) ? u0 : u1) = c.u;
        const auto end = [&](float at, float x0, float x1) {
            add([&](Vertex& c) {
                c.x = is(c.x, one.x0) ? x0 : x1;
                c.u = u0 + (u1 - u0) * (at - one.x0) / wide;
            });
        };
        if (one.x0 < 638 && one.x1 > 639)
            end(638, 639, kSideRight);
        if (one.x0 < 2)
            end(one.x0, kSideLeft, one.x0);
        return;
    }
    if (one.x1 > 2000 && one.y0 > 230 && one.y1 < 345) {
        // The lines behind "select your character" unroll from the middle to the left.
        constexpr float kStart = 252, kEnd = -7;
        for (auto& c : corners(frame, p))
            if (is(c.x, one.x0))
                c.x += (kSideLeft - kEnd) * (kStart - one.x0) / (kStart - kEnd);
        return;
    }
}

// The stone frame of a box: ten tiles of 64. The red one is the blue one turned by half.
void border(Frame& frame, std::span<const Polygon> tiles, std::vector<Polygon>& out) {
    const auto v = corners(frame, tiles[0]);
    if (v.size() != 4)
        return;
    const bool left = v[0].x > v[3].x;
    const auto& box = left ? kRed : kBlue;
    Stretch now{std::abs(v[3].x - v[0].x) / 64, 0, (v[3].y - v[0].y) / (left ? -64.0f : 64.0f), 0};
    now.tx = v[0].x - now.sx * (left ? 282 : 358);
    now.ty = v[0].y - now.sy * (left ? 160 : 334);
    if (!now.sound())
        return;
    const auto before = frame.vertices.size();
    for (const auto& p : tiles) {
        for (auto& c : corners(frame, p)) now.back(c);
        const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                       frame.vertices.begin() + p.first + p.count);
        Run one;
        measure(one, from);
        cut(corners(frame, p), &Vertex::x, &Vertex::u, box.join, !left);
        if (left ? one.x1 <= box.join : one.x0 >= box.join)
            for (auto& c : corners(frame, p)) c.x = box.join;
        // the turned end: whole up to `join`, and a part that fades
        const float from_x = 2 * box.x - one.x1, to_x = 2 * box.x - one.x0;
        const float near = left ? -1000.0f : 1000.0f;
        for (const auto& [a, b] : {std::pair{near, box.join}, {box.join, box.faded}}) {
            const float low = std::max(from_x, std::min(a, b)),
                        high = std::min(to_x, std::max(a, b));
            if (high <= low)
                continue;
            auto extra = p;
            extra.first = static_cast<std::uint32_t>(frame.vertices.size());
            extra.isp &= ~(3u << 27);
            for (auto c : from) {
                c.x = 2 * box.x - c.x;
                c.y = 2 * box.y - c.y;
                frame.vertices.push_back(c);
            }
            out.push_back(extra);
            const auto w = corners(frame, extra);
            cut(w, &Vertex::x, &Vertex::u, low, false);
            cut(w, &Vertex::x, &Vertex::u, high, true);
            for (auto& c : w) {
                const float part = (c.x - box.join) / (box.faded - box.join);
                c.base = blend(c.base, c.base & 0xffffffu, std::clamp(part, 0.0f, 1.0f));
            }
        }
    }
    for (const auto& p : tiles)
        for (auto& c : corners(frame, p)) now.on(c);
    for (auto at = before; at < frame.vertices.size(); ++at) now.on(frame.vertices[at]);
}

// Three portraits are cut off where the old picture ends, and stand a little inside of it when a
// player is alone. They move out until the cut is at the edge of the wide picture: with two
// players that is Raoh alone, by a few pixels. The other seven go past the edge, or end before it.
void to_the_edge(Frame& frame, std::span<const Polygon> pieces, const Run& run, long layer) {
    struct Cut {
        std::size_t count;        // of pieces, and how wide: which portrait or shadow this is
        float wide, left, right;  // where it stands, for a player alone on either side
        float alone, together;    // how far it moves out
    };
    constexpr std::array<Cut, 3> kPortraits{{{46, 512, -110, 238, 31, 4},    // Raoh
                                             {40, 512, -96, 224, 23, 0},     // Shin
                                             {38, 576, -148, 212, 25, 0}}},  // Juda
        kShadows{
            {{34, 512, -116, 244, 31, 4}, {40, 512, -100, 228, 23, 0}, {33, 512, -86, 214, 25, 0}}};
    static std::array<float, 2> moved{};  // for the white shape that leaves a chosen portrait
    const bool portrait = layer == 66693 || layer == 66684,
               shadow = layer == 66697 || layer == 66698 || layer == 66688 || layer == 66689;
    float by = 0;
    bool on_left = run.x0 + run.x1 < 640;
    if (portrait || shadow) {
        on_left = layer > 66690;
        if (portrait)
            moved[on_left ? 0 : 1] = 0;
        for (const auto& c : portrait ? kPortraits : kShadows) {
            if (run.count != c.count || std::abs(run.x1 - run.x0 - c.wide) > 1)
                continue;
            // It slides by 40 a picture, to a place 27 further in when the player is alone.
            const float steps = on_left ? run.x0 - c.left : c.right - run.x0;
            const float rest = steps - 40 * std::floor((steps + 0.5f) / 40);
            by = std::abs(rest) < 1 || std::abs(rest - 28) < 1 ? c.alone : c.together;
            if (portrait)
                moved[on_left ? 0 : 1] = by;
        }
    } else if (layer > 66700 && layer < 66711 && run.count > 30) {
        by = moved[on_left ? 0 : 1];
    }
    if (by != 0)
        for (const auto& p : pieces)
            for (auto& c : corners(frame, p)) c.x += on_left ? -by : by;
}

// His art ends 33 short of his picture's outer side. It goes on from there in one colour.
void raoh_flash(Frame& frame, std::span<const Polygon> pieces, std::vector<Polygon>& out) {
    Run run;
    for (const auto& p : pieces) measure(run, corners(frame, p));
    const float scale = (run.x1 - run.x0) / 512;
    const bool left = run.x0 + run.x1 < 640;
    const float end = left ? run.x0 + 34 * scale : run.x1 - 34 * scale;
    const float side = left ? kSideLeft : kSideRight;
    if (left ? end <= side : end >= side)
        return;
    for (const auto& p : pieces) {
        const std::vector<Vertex> from(frame.vertices.begin() + p.first,
                                       frame.vertices.begin() + p.first + p.count);
        Run one;
        measure(one, from);
        if (one.x0 >= end || one.x1 <= end)
            continue;
        float u0 = 0, u1 = 0;
        for (const auto& c : from) (std::abs(c.x - one.x0) < 1 ? u0 : u1) = c.u;
        const float u =
            u0 + (u1 - u0) * (end + (left ? 2 : -2) * scale - one.x0) / (one.x1 - one.x0);
        auto extra = p;
        extra.first = static_cast<std::uint32_t>(frame.vertices.size());
        extra.isp &= ~(3u << 27);
        for (auto c : from) {
            c.x = (std::abs(c.x - one.x0) < 1) == left ? side : end;
            c.u = u;
            frame.vertices.push_back(c);
        }
        out.push_back(extra);
    }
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
    // As on the PS2, with black sides: the rankings, which show up in Option, after Survival and in
    // the demo loop, the result of Survival, and the album of History.
    const bool ranking = take_ranking_drawn(), album = take_album_drawn();
    if (ranking || album || now == kRanking)
        return kPlainScreen;
    return take_option_drawn() ? kOptionScreen : now;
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
    if (scene == kStaffRoll || scene == kPlainScreen) {
        frame.black_sides = true;
        return;
    }
    // Option has its own sides. Only the steel lines of its headings go on.
    const bool option = scene == kOptionScreen;
    if (option)
        scene = kTitle;
    const bool fight = scene == kFight;
    still.next();
    const bool comb = fight && spread_comb(frame);
    for (auto& list : frame.lists) {
        std::vector<Polygon> out;
        out.reserve(list.size());
        for (const auto& run : find_runs(frame, list)) {
            const auto pieces = std::span(list).subspan(run.first, run.count);
            const bool across = run.x0 <= kNear && run.x1 >= 640 - kNear;
            if (comb && !run.textured && comb_line(pieces[0], corners(frame, pieces[0]))) {
                out.insert(out.end(), pieces.begin(), pieces.end());
                continue;
            }
            if (scene == kContinue && run.count == 30 && std::abs(run.x0 + 16) < 1 &&
                std::abs(run.x1 - 714) < 1)
                stretch_rubble(frame, pieces);
            if (scene == kSelect && !run.textured && !across) {
                select::shape(frame, pieces[0], out);
                out.push_back(pieces[0]);
                continue;
            }
            if (!run.textured && ((fight && repeat_rain(frame, pieces[0], run, out)) ||
                                  (scene == kVersus && extend_wall(frame, pieces[0], run, out)))) {
                out.push_back(pieces[0]);
                continue;
            }
            if (scene == kWinner && run.textured && winner_backdrop(frame, pieces, out))
                continue;
            if (scene == kWinner && run.textured && run.count == 4 && std::abs(run.y0 - 126) < 1)
                winner_name(frame, pieces, run);
            if (scene == kWinner && run.textured && run.count > 10 && std::abs(run.y0 - 70) < 1)
                lead_bar(frame, pieces, run, out);
            if (!run.textured) {
                if (scene == kWinner && !run.upright) {
                    // The panel of the winner leans, and ends where it does.
                } else if (fight && !across && run.y1 - run.y0 >= 470 && run.x0 >= -1 &&
                           run.x1 <= 641)
                    curtain(frame, pieces[0]);
                else if (across || run.y1 - run.y0 >= 400 || scene == kContinue)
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
            const long layer = std::lround(depth * 1e9f);
            if (scene == kSelect)
                select::to_the_edge(frame, pieces, run, layer);
            if (scene == kVersus && std::abs(depth - 0.0000285f) < 0.0000001f)
                wait_outside(frame, pieces);
            if (scene == kVersus && repeat_clouds(frame, list, run, out)) {
                out.insert(out.end(), pieces.begin(), pieces.end());
                continue;
            }
            out.insert(out.end(), pieces.begin(), pieces.end());
            // The white shape of a portrait that was just chosen. Raoh's stops short of the edge.
            if (scene == kSelect && layer > 66700 && layer < 66711 && run.count == 46)
                select::raoh_flash(frame, pieces, out);
            constexpr long kBorder = 66729;
            if (scene == kSelect && layer == kBorder && run.count % 10 == 0)
                for (std::size_t i = 0; i < run.count; i += 10)
                    select::border(frame, pieces.subspan(i, 10), out);
            else if (scene == kSelect && run.count == 1 && depth > 0.0000665f && depth < 0.0000670f)
                select::picture(frame, pieces[0], out);
            if (fight && across)
                for (std::size_t i = run.first; i < run.first + run.count; ++i)
                    lengthen(frame, list[i], out);
            const float high = run.y1 - run.y0, size = (run.x1 - run.x0) * high;
            if (!run.upright)
                continue;
            if (scene == kNewRival) {
                // The explosion, one picture of 17 tiles, and three times the rays over it, of 64,
                // each of its own size. At their smallest they still have to reach the edges.
                constexpr float kLarger = 1.3f;
                const bool explosion = run.count == 17 && std::lround(depth * 1000) == 50,
                           rays = run.count == 64;
                if (explosion || rays)
                    for (const auto& p : pieces)
                        for (auto& c : corners(frame, p)) {
                            c.x += (c.x - (run.x0 + run.x1) / 2) * (kLarger - 1);
                            if (explosion)
                                c.y += (c.y - (run.y0 + run.y1) / 2) * (kLarger - 1);
                        }
                continue;
            }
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
            // A row of the sand behind the introductions is as low as a bar, but a picture.
            const bool sand = scene == kVersus && run.count >= 4;
            const bool bar =
                plain || (high < 150 && scene != kTitle && scene != kSelect && !sand && across);
            // The title's logo is one picture as wide as the screen, and hangs above its top.
            const bool logo = scene == kTitle && run.count == 1 && run.y0 < -1;
            const bool background = across && !logo &&
                                    (run.count >= 4 || high > 300 || scene == kTitle) &&
                                    run.area > 0.7f * size && run.area < 1.5f * size;
            // The city behind the character select is cut from a wider sheet that is empty from
            // here on.
            const float right_edge = scene == kSelect && background && run.x1 > 1000 ? 640 : run.x1;
            const bool sky = scene == kTitle && run.count > 40 && run.x1 < 641;
            // The title's glow is its own picture, growing over and over: nothing to add to that.
            if (scene == kTitle && run.count > 40 && !sky)
                continue;
            for (const bool left : {true, false}) {
                const float edge = left ? run.x0 : right_edge;
                if (left ? edge > kNear || edge < kSideLeft
                         : edge < 640 - kNear || edge > kSideRight)
                    continue;
                if (background && scene == kContinue) {
                    // The planet is 16 tiles. What ends the game is one tall picture of 160. The
                    // tyrant and the lettering reach the edges as well, but go on by themselves.
                    const bool planet = run.count == 16, ending = run.count >= 100;
                    if (planet || ending)
                        mirror(frame, list, run, edge, 0, out);
                    if (planet)
                        more_stars(frame, pieces, left, out);
                    else if (ending)
                        graft(frame, pieces, {0, 640, left ? -640.0f : 640.0f}, out);
                } else if (background && !bar && !(option && high > 150)) {
                    const auto before = out.size();
                    mirror(frame, list, run, edge, sky ? kLogoFree : 0, out);
                    if (sand && run.y0 > 190 && run.x0 > -1 && run.x1 < 641)
                        bend_sand(frame, out, before);
                } else if (bar && std::abs(edge - (left ? 0 : 640)) <= kNear)
                    for (const auto& p : pieces) smear(frame, p, edge, out);
            }
            if (sky && background && !option && run.x0 > -1 && run.x1 < 641)
                for (const float by : {-640.0f, 640.0f}) graft(frame, pieces, {0, 640, by}, out);
        }
        list = std::move(out);
    }
}

#endif

}  // namespace hnk
