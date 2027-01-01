// Hooks for scripted tests. None of them does anything unless its environment variable is set.
#include "game/menu/testing.h"

#include <cstdio>
#include <cstdlib>
#include <utility>

#include "game/menu/session.h"

namespace hnk {

using namespace engine;

bool test_trace = std::getenv("HNK_SCENE_TRACE") != nullptr;
bool test_plain_start = [] {
    const char* v = std::getenv("HNK_PLAIN_START");
    return v && *v == '1';
}();
int test_scene = [] {
    const char* v = std::getenv("HNK_SCENE");
    return v ? std::atoi(v) : -1;
}();
std::uint32_t fight_updates = 0;

namespace {

// HNK_ROUND_FRAMES caps the round clock so that matches end quickly.
void cap_round(Memory& m) {
    static const char* cap = std::getenv("HNK_ROUND_FRAMES");
    if (!cap || !is_ram(game(m)) || scene(m) != kFight)
        return;
    const auto clock = game(m) + 584, most = static_cast<std::uint32_t>(std::atoi(cap));
    if (m.read32(clock) > most && m.read32(clock) < 100000)
        m.write32(clock, most);
}

// HNK_SCENE_TRACE: scene changes, and how many screen refreshes the fight kept up with.
void trace_scenes(Memory& m) {
    static std::uint32_t frame = 0, shown = 0, seen = 0, before = 0;
    static int last = -1;
    ++frame;
    if (!test_trace)
        return;
    if (last == kFight) {
        ++seen;
        shown += std::exchange(before, fight_updates) != fight_updates;
        if (seen % 600 == 0)
            std::fprintf(stderr, "fight updates %u of %u\n", shown, seen);
    }
    if (const int now = scene(m); std::exchange(last, now) != now)
        std::fprintf(stderr, "scene %d at frame %u\n", now, frame);
}

// HNK_SCENE="6": that scene in place of the title, see docs/hidden-content.md: 0 the developers'
// menu, 6 an effect viewer. Entered by enter_scene. HNK_STAGE: the stage of a fight started from
// that menu.
void leftovers(Memory& m) {
    static const char* stage = std::getenv("HNK_STAGE");
    if (stage && scene(m) == 0 && is_ram(m.read32(kStageState)))
        m.write32(m.read32(kStageState) + 204, static_cast<std::uint32_t>(std::atoi(stage)));
}

// HNK_DEV_AT: opens the developers' menu at that screen refresh, as the menu of the Tab key does.
void dev_menu_at() {
    static const char* at = std::getenv("HNK_DEV_AT");
    static int left = at ? std::atoi(at) : 0;
    if (left && --left == 0)
        session.dev_asked = 1;
}

}  // namespace

void test_frame(Memory& m) {
    dev_menu_at();
    leftovers(m);
    trace_scenes(m);
    cap_round(m);
}

// For scripted tests: HNK_ACTS="0:155,1:99" makes a side's fighter start a move, one every 90
// frames, and lists every move made. HNK_ACTS=x only lists them. HNK_STARS=n holds both sides at n
// stars. Works in both editions.
void test_moves(const Ctx& c, Memory& m) {
    // HNK_DEBUG="1:9": a page of the debug menu nothing calls any more, 0 system, 1 other, 2
    // players.
    static const char* debug = std::getenv("HNK_DEBUG");
    if (debug) {
        constexpr std::uint32_t kPages[]{0x8c1131be, 0x8c1138e4, 0x8c114088};
        int page = 0, item = 0;
        std::sscanf(debug, "%d:%d", &page, &item);
        call(c, m, kPages[page % 3], 1, static_cast<std::uint32_t>(item));
    }
    static const char* acts = std::getenv("HNK_ACTS");
    static int frame = 0;
    if (!acts || !round_live(m))
        return;
    for (int q = 0; q < 2; ++q) {  // full gauges, so that supers come out, and nobody dies
        const auto r = record(m, q);
        write_float(m, r + 176, 256.0f);
        m.write16(r + 226, 222);
        m.write16(r + 152, 192);
        static const char* stars = std::getenv("HNK_STARS");
        if (stars)
            m.write8(r + 240, static_cast<std::uint8_t>(std::atoi(stars)));
    }
    static int before[2] = {-1, -1};
    for (int q = 0; q < 2; ++q) {  // what each fighter really does
        const auto f = fighter(m, q);
        const int move = half(m, f + 18);
        if (std::exchange(before[q], move) != move)
            std::fprintf(stderr, "side %d move %d at %d fighter %d flags %x\n", q, move, frame,
                         half(m, f + 4), m.read32(m.read32(f + 204) + 4));
    }
    if (++frame % 90 != 0)
        return;
    int p = 0, act = 0, used = 0;
    if (std::sscanf(acts, "%d:%d%n", &p, &act, &used) < 2)
        return;
    acts += used + (acts[used] == ',');
    const auto o = fighter(m, p & 1);
    std::fprintf(stderr, "history test: fighter %d move %d\n", m.read16(o + 4), act);
    for (int s = 0; s < 2; ++s) m.write16(record(m, s) + 152, 192);
    Call k(c, m);
    k.c.r[4] = o;
    k.c.r[5] = static_cast<std::uint32_t>(act);
    k.c.r[6] = static_cast<std::uint32_t>(-2);
    k.run(kStartAction);
}

}  // namespace hnk
