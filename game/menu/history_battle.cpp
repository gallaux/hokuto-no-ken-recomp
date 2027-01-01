// History's battles: who fights where, and what the computer does so that a picture can be earned.
// The album is in history.cpp, what gives each picture in unlocks.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "game/menu/history.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"

namespace hnk {

using namespace engine;

void start_history_battle(Memory& m) {
    auto& h = session.history;
    const auto& b = kBattles[static_cast<std::size_t>(std::clamp(h.battle, 0, 18))];
    const int me = session.human, other = session.other();
    const auto set = [&](int p, bool first) {
        m.write8(side(m, p), first ? b.first_colour : b.second_colour);
        m.write16(side(m, p) + 2, first ? b.first : b.second);
        m.write16(side(m, p) + 6, 0);
        h.stars[static_cast<std::size_t>(p)] = b.stars[first ? 0 : 1];
    };
    set(me, !h.swapped);
    set(other, h.swapped);
    m.write8(side(m, me) + 1, 0);
    m.write8(side(m, other) + 1, 1);
    m.write32(game(m) + 528, 0);
    m.write32(m.read32(kStageState) + 204, b.stage);
    h.started = h.notice = h.traps = 0;
    h.did = {};
    // Raoh is Ken-Oh in the last battle, whoever plays him. PS2 0x238480.
    session.kenoh = {};
    if (h.battle == 18)
        session.kenoh[static_cast<std::size_t>(h.swapped ? me : other)] = 1;
}

namespace {

// In some battles the computer behaves so that a picture can be earned. The PS2 has these in the
// computer's decisions: 0x23a330, 0x2405b0, 0x2546d0 (with records of their own on the disc),
// 0x13e1f0, 0x2403e0, 0x244b80.
struct Coach {
    int seen = -1;        // the player's move we already answered
    bool stance = false;  // Shin took his stance this round
} coach;

void guide_computer(const Ctx& c, Memory& m) {
    if (!round_live(m)) {
        coach = {};
        return;
    }
    const auto& h = session.history;
    const int me = session.other();  // the computer's side
    if (m.read8(side(m, me) + 1) != 1)
        return;
    if (!fighters_ready(m))
        return;
    const auto self = fighter(m, me), target = fighter(m, session.human);
    const auto own = record(m, me), rival = record(m, session.human);
    const int who = half(m, self + 4), move = half(m, target + 18);
    const float aura = read_float(m, own + 176);
    const auto call = [&](std::uint32_t pc, std::uint32_t r4, std::uint32_t r5 = 0,
                          std::uint32_t r6 = 0, std::uint32_t r7 = 0) {
        Call k(c, m);
        k.c.r[4] = r4, k.c.r[5] = r5, k.c.r[6] = r6, k.c.r[7] = r7;
        return k.run(pc);
    };
    const auto side_number = static_cast<std::uint32_t>(me);
    const auto grounded = [&](int p) {
        return call(0x8c102f68, static_cast<std::uint32_t>(p)) != 0;
    };
    const auto act = [&](std::uint32_t kind,
                         std::uint32_t value) {  // value: where its number is kept
        call(0x8c11bc00, side_number);
        if (const auto brain = call(0x8c119044, side_number); is_ram(brain))
            call(0x8c119bc4, brain, kind, 0, value);
        if (test_trace)
            std::fprintf(stderr, "history computer: battle %d kind %u number %u answers move %d\n",
                         h.battle, kind, m.read32(value), move);
    };

    if (h.battle == 3 && who == 0 && move >= 228 && move <= 230) {  // Ken lets Shin's stance finish
        constexpr std::uint32_t kWait = 0x8c1a9018;                 // the arcade's own place for it
        const auto brain = call(0x8c119044, side_number);
        m.write32(kWait, static_cast<std::uint32_t>(
                             std::clamp(100 - static_cast<int>(m.read16(brain + 16)), 0, 60)));
        act(0, kWait);
        return;
    }
    if (h.battle == 3 && who == 4 && !coach.stance && half(m, self + 18) == 0 &&
        m.read8(own + 240) == 0 && aura >= 128) {
        coach.stance = true;  // Shin, out of stars, takes his stance once
        call(kStartAction, self, 228, static_cast<std::uint32_t>(-2));
        if (test_trace)
            std::fprintf(stderr, "history computer: shin takes his stance\n");
        return;
    }

    if (move != coach.seen)
        coach.seen = -1;
    if (coach.seen != -1 || !grounded(me))
        return;
    const auto frames = call(0x8c0e7e58, target);
    const float apart = std::abs(read_float(m, self + 44) - read_float(m, target + 44));
    // Numbers the program holds anyway: the acting routine keeps the address, not the value.
    constexpr std::uint32_t k158 = 0x8c13dcd8, k182 = 0x8c131900, k207 = 0x8c13cb3c;
    std::uint32_t answer = 0;
    if (h.battle == 7 && who == 1 && move == 188 && frames >= 20 && aura >= 128 && apart <= 180 &&
        call(kRandom, 0) % 101 < 80)
        answer = k182;
    else if (h.battle == 1 && who == 4 && (move == 161 || (move == 162 && frames < 5)))
        answer = k158;
    else if (h.battle == 12 && who == 6 &&
             ((move == 207 && frames >= 19 && frames < 40) || move == 208) &&
             m.read8(rival + 240) == 0)
        answer = k207;
    if (answer) {
        coach.seen = move;
        act(6, answer);
    }
}

}  // namespace

void history_frame(const Ctx& c, Memory& m) {
    auto& h = session.history;
    guide_computer(c, m);
    if (!h.started) {
        for (int p = 0; p < 2; ++p)
            m.write8(record(m, p) + 240,
                     static_cast<std::uint8_t>(h.stars[static_cast<std::size_t>(p)]));
        h.started = round_live(m);
    }
    watch_history(c, m);
    if (h.notice > 0) {
        const int t = 112 - h.notice--;
        const float x = std::max(340.0f, 660 - 10.0f * static_cast<float>(t));
        rectangle(c, m, x, 98, 640, 120, 1.2f, 0xb0000000u);
        text(c, m, "NEW HISTORY PICTURE!", x + 16, 101, 1.1f);
    }
}

}  // namespace hnk
