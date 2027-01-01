// PS2 rebalancing, a switch. Arcade rules are the default.
//
// The two games' move scripts are the same but for the edits below (all ten fighters compared,
// History markers aside). Each edited list belongs to one move only. Commands: 0xa413 and 0xa415
// start being untouchable by hits and by throws, 0xa414 and 0xa416 end it; 0x40c sets properties of
// a hit.
#include "game/menu/balance.h"

#include <array>
#include <cstdio>

#include "game/menu/session.h"
#include "game/menu/testing.h"

namespace hnk {

using namespace engine;

bool g_ps2_balance = false;

namespace {

constexpr std::uint32_t kScript = 0x54524353, kRunList = 0x8c02db6c;
constexpr std::uint32_t kUntilStart = 0x8c032d92;  // tells the interpreter to stop at a 0x1c
constexpr std::uint16_t kNothing = 0x12;           // a command that does nothing, whatever its size

struct ScriptFile {
    std::uint32_t lists, top;
};
constexpr ScriptFile kShin{233, 0x3434}, kRei{234, 0x3420}, kHeart{240, 0x36d8},
    kMamiya{223, 0x325c};

// One value or command replaced where it stands.
struct Change {
    ScriptFile file;
    std::uint32_t list, at, arcade, ps2;
};
constexpr std::array kChanges{
    // Rei's rising attack (moves 161 and 220) has one more property on each hit. Without it the
    // arcade
    // lets him climb for ever.
    Change{kRei, 0x130b0, 0x1314c, 0x208000, 0x608000},
    Change{kRei, 0x13298, 0x132e0, 0x208000, 0x608000},
    Change{kRei, 0x19060, 0x1910c, 0x208000, 0x608000},
    Change{kRei, 0x191d4, 0x1921c, 0x208000, 0x608000},
    // Mr. Heart: 0x56c1 leaves the end of move 164 for the start of move 229.
    Change{kHeart, 0x14e4c, 0x14e68, 0x001056c1, 0x00100000 | kNothing},
};

// Commands the PS2 adds to a list.
struct Addition {
    ScriptFile file;
    std::uint32_t list;
    std::array<std::uint32_t, 6> words;
    int count;
};
constexpr std::array kAdditions{
    // Shin's move 159 starts untouchable. The arcade forgets to end that when he lands early.
    Addition{kShin, 0x13abc, {0x0004a414}, 1},
    // Mr. Heart's move 210 is untouchable while it lasts.
    Addition{kHeart, 0x16e30, {0x0004a413, 0x0004a415}, 2},
    Addition{kHeart, 0x16fcc, {0x0004a414, 0x0004a416}, 2},
    Addition{kHeart, 0x18904, {0x001056c1, 0, 0, 1}, 4},
    // Mamiya's move 187, when it connects.
    Addition{kMamiya, 0x18e84, {0x000856c0, 0, 0x000c2601, 0, 1}, 5},
    Addition{kMamiya, 0x18e98, {0x000856c0, 0, 0x000c2601, 0, 1}, 5},
};

// The start of the script file when `list` is a list of it at this offset, or 0.
std::uint32_t file_of(Memory& m, std::uint32_t list, const ScriptFile& f, std::uint32_t offset) {
    const auto base = list - offset;
    return is_ram(base) && m.read32(base) == kScript && m.read32(base + 16) == f.lists &&
                   m.read32(base + 12) == f.top
               ? base
               : 0;
}

bool ours = false;  // the interpreter was entered by this file

}  // namespace

// Called as the interpreter starts on a list: r4 the object, r5 the list. True when it has run it.
bool run_rebalanced(Ctx& c, Memory& m) {
    if (ours) {
        ours = false;
        return false;
    }
    const auto list = c.r[5];
    if (!is_ram(list))
        return false;
    for (const auto& k : kChanges)
        if (const auto base = file_of(m, list, k.file, k.list)) {
            const auto now = m.read32(base + k.at);
            const auto want =
                g_ps2_balance ? k.ps2 : k.arcade;  // the arcade's again when the switch is off
            if (now != want && (now == k.arcade || now == k.ps2)) {
                m.write32(base + k.at, want);
                if (test_trace)
                    std::fprintf(stderr, "ps2 balance: list %x word %x is %x\n", k.list, k.at,
                                 want);
            }
        }
    if (!g_ps2_balance)
        return false;
    for (const auto& k : kAdditions) {
        if (!file_of(m, list, k.file, k.list))
            continue;
        const auto object = c.r[4];
        ours = true;
        const bool ran = run_original(c, m, kRunList);
        ours = false;
        if (!ran)
            return false;
        Call extra(c, m);
        const auto at = extra.scratch();
        for (int i = 0; i < k.count; ++i)
            m.write32(at + 4u * static_cast<std::uint32_t>(i),
                      k.words[static_cast<std::size_t>(i)]);
        m.write32(at + 4u * static_cast<std::uint32_t>(k.count), 0x0004001c);
        extra.c.r[4] = object;
        extra.c.r[5] = at;
        extra.c.r[6] = kUntilStart;
        extra.c.r[7] = 0;
        ours = true;
        extra.run(kRunList);
        ours = false;
        if (test_trace)
            std::fprintf(stderr, "ps2 balance: fighter %d list %x\n", m.read16(object + 4), k.list);
        return true;
    }
    return false;
}

}  // namespace hnk
