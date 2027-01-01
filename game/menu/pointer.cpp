#include "game/menu/pointer.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;

namespace {
struct Place {
    int line;
    float x0, y0, x1, y1;
    std::uint32_t keys;
};
std::vector<Place> places;
unsigned refresh = 0, said_at = 0, asked_at = 0;  // in screen refreshes
constexpr unsigned kLate = 8;  // a menu asks more often than this, or it was away

void scripted();
}  // namespace

void pointer_refresh() {
    ++refresh;
    scripted();
}

void forget_pointer() {
    places.clear();
}

namespace {

// HNK_MOUSE="200,310@1100 c200,310@1120 r0,0@1200": for tests, where the mouse goes, clicks and
// clicks with its right button, at which screen refresh. "w0,-3@1250" turns the wheel three down.
void scripted() {
    static const char* next = std::getenv("HNK_MOUSE");
    if (!next)
        return;
    for (const auto frame = static_cast<int>(refresh);;) {
        while (*next == ' ') ++next;
        const char kind = *next == 'c' || *next == 'r' || *next == 'w' ? *next : 'm';
        float x = 0, y = 0;
        int at = 0, used = 0;
        if (std::sscanf(next + (kind != 'm'), "%f,%f@%d%n", &x, &y, &at, &used) != 3 || at > frame)
            return;
        next += used + (kind != 'm');
        if (kind == 'w') {
            dream::boot::pointer_wheel += static_cast<int>(y);
            continue;
        }
        dream::boot::pointer_at = std::bit_cast<std::uint64_t>(std::array<float, 2>{x, y});
        ++(kind == 'c'   ? dream::boot::pointer_clicks
           : kind == 'r' ? dream::boot::pointer_backs
                         : dream::boot::pointer_moves);
    }
}
}  // namespace

void pointer_line(int line, float x0, float y0, float x1, float y1, std::uint32_t keys) {
    if (std::exchange(said_at, refresh) != refresh)
        places.clear();  // of an earlier picture
    places.push_back({line, x0, y0, x1, y1, keys});
}

Pointed pointed() {
    static unsigned moves = 0, clicks = 0, backs = 0;
    static int wheel = 0;
    const auto shown = std::exchange(places, {});
    const unsigned now[]{dream::boot::pointer_moves, dream::boot::pointer_clicks,
                         dream::boot::pointer_backs};
    const bool moved = std::exchange(moves, now[0]) != now[0],
               clicked = std::exchange(clicks, now[1]) != now[1],
               back = std::exchange(backs, now[2]) != now[2];
    const int turned = dream::boot::pointer_wheel - wheel;
    wheel += turned;
    // What was clicked while no menu looked is not for the one that opens now.
    const bool away = refresh - std::exchange(asked_at, refresh) > kLate;
    Pointed out;
    if (away || session.online || !(moved || clicked || back || turned))
        return out;
    out.wheel = std::clamp(turned, -8, 8);
    const auto at = std::bit_cast<std::array<float, 2>>(dream::boot::pointer_at.load());
    out.x = at[0], out.y = at[1];
    out.keys = back ? static_cast<std::uint32_t>(kSecond) : 0u;
    for (auto p = shown.rbegin(); p != shown.rend(); ++p)
        if (out.x >= p->x0 && out.x < p->x1 && out.y >= p->y0 && out.y < p->y1) {
            out.line = p->line;
            out.clicked = clicked;
            if (clicked)
                out.keys |= p->keys;
            break;
        }
    if (test_trace)
        std::fprintf(stderr, "mouse: line %d%s%s\n", out.line, clicked ? " clicked" : "",
                     back ? " back" : "");
    return out;
}

std::uint32_t follow_pointer(const Ctx& c, Memory& m, std::int32_t& chosen) {
    const auto p = pointed();
    if (p.line >= 0 && p.line != chosen) {
        chosen = p.line;
        play(c, m, kMove);
    }
    return p.keys;
}

}  // namespace hnk
