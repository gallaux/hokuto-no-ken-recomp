#include "game/menu/cheats.h"

#include <cstdio>

#include "game/menu/ranking.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"

namespace hnk {

using namespace engine;

namespace {
constexpr std::uint32_t kFillBoost = 0x8c100fb8;
constexpr int kFullLife = 192, kFullBoost = 222;
constexpr float kFullAura = 256.0f;
}  // namespace

void fill_boost(const Ctx& c, Memory& m, int p) {
    if (m.read16(record(m, p) + 226) != kFullBoost)
        call(c, m, kFillBoost, static_cast<std::uint32_t>(p));
}

void cheat_frame(const Ctx& c, Memory& m) {
    const auto& on = cheats();
    if (!(on.life | on.aura | on.boost | on.fatal | on.one_hit) || session.online || !round_live(m))
        return;
    if (!session.cheated) {
        session.cheated = 1;
        session.scores = score_tables(m);
    }
    for (int p = 0; p < 2; ++p) {
        const auto mine = record(m, p), theirs = record(m, 1 - p);
        const auto has = [p](std::int32_t cheat) { return (cheat >> p & 1) != 0; };
        if (has(on.life) && half(m, mine + 152) > 0) {
            m.write16(mine + 152, kFullLife);
            m.write16(mine + 158, kFullLife);
        }
        if (has(on.aura))
            write_float(m, mine + 176, kFullAura);
        if (has(on.boost))
            fill_boost(c, m, p);
        if (has(on.fatal) && m.read8(theirs + 240))
            m.write8(theirs + 240, 0);
        if (has(on.one_hit) && half(m, theirs + 152) > 1) {
            m.write16(theirs + 152, 1);
            m.write16(theirs + 158, 1);
        }
    }
    if (static int frame = 0; test_trace && frame++ % 60 == 0)
        std::fprintf(stderr, "cheats: life %d %d aura %.0f %.0f boost %d %d stars %d %d\n",
                     half(m, record(m, 0) + 152), half(m, record(m, 1) + 152),
                     read_float(m, record(m, 0) + 176), read_float(m, record(m, 1) + 176),
                     m.read16(record(m, 0) + 226), m.read16(record(m, 1) + 226),
                     m.read8(record(m, 0) + 240), m.read8(record(m, 1) + 240));
}

void settle_cheats(const Ctx& c, Memory& m) {
    if (!session.cheated)
        return;
    session.cheated = 0;
    if (test_trace)
        std::fprintf(stderr, "cheats: the rankings %s\n",
                     session.scores == score_tables(m) ? "had not changed" : "are put back");
    put_score_tables(c, m, session.scores);
}

}  // namespace hnk
