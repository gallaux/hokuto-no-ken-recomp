// When a History battle gives a picture. The PS2 has two kinds of trigger: a command (0xffdd) in a
// move's script, and calls in its fight code. The arcade has neither, but its scripts and code are
// otherwise the same there, so each trigger is tied to the arcade command or call standing at the
// same place. Notes give the PS2 address of each call.
#include <algorithm>
#include <array>

#include "dream/runtime/sh4/abi.h"

#include "game/menu/balance.h"
#include "game/menu/engine.h"
#include "game/menu/history.h"
#include "game/menu/session.h"
#include "game/native/native.h"

namespace hnk {

using namespace engine;

namespace {

enum Fighter { kKen, kRaoh, kToki, kJagi, kShin, kRei, kJuda, kSouther, kHeart, kMamiya };
constexpr std::uint32_t kWork = 0x8c107dfa;    // (object) -> a fighter's own variables
constexpr std::uint32_t kScript = 0x54524353;  // "SCRT"

bool on() {
    return console_edition && session.mode == Mode::kHistory;
}
// Records, besides what engine.h lists: +162 bits, +366 attack that hit last.
int number(Memory& m, std::uint32_t o) {
    return m.read16(o + 4);
}
bool is_fighter(Memory& m, std::uint32_t o) {
    return m.read16(o + 6) == 1;
}
int side_of(Memory& m, std::uint32_t o) {
    return m.read16(o + 14) == 0 ? 0 : 1;
}
int action(Memory& m, std::uint32_t o) {
    return half(m, o + 18);
}

// What an attack met: 2 a body, 4 a guard, 8 another attack's protection.
enum Met : std::uint32_t { kBody = 2, kGuard = 4, kProtected = 8 };
bool met(Memory& m, std::uint32_t attacker, std::uint32_t what) {
    const auto attack = m.read32(attacker + 204);
    return is_ram(attack) && (m.read32(attack + 4) & what);
}
int attack_number(Memory& m, std::uint32_t attacker) {
    const auto attack = m.read32(attacker + 204);
    return is_ram(attack) ? half(m, attack + 1026) : 0;
}
bool beaten(Memory& m, int p) {
    return m.read8(game(m) + 1) >> p & 1;
}  // PS2 0x1b6210

// Runs the arcade's own function from inside its override.
class Original {
public:
    static bool nested() { return depth_ > 0; }
    static void run(Ctx& c, Memory& m, std::uint32_t address) {
        ++depth_;
        run_original(c, m, address);
        --depth_;
    }

private:
    static inline int depth_ = 0;
};

struct Marker {
    std::uint32_t lists, top;  // two header words that tell the script file
    std::uint32_t at;
    std::uint16_t command;
    int picture;
};
constexpr std::array kMarkers{
    Marker{232, 0x32f8, 0x14258, 0x1c, 1},    Marker{232, 0x32f8, 0x14758, 0x1c, 2},
    Marker{233, 0x3434, 0x17ca8, 0x4e22, 4},  Marker{233, 0x3434, 0xfc9c, 0x1c, 6},
    Marker{240, 0x36d8, 0x16004, 0x1c, 8},    Marker{231, 0x3390, 0x1a69c, 0xa, 9},
    Marker{240, 0x36d8, 0x13e9c, 0x1c, 10},   Marker{233, 0x3434, 0x1652c, 0x1c, 12},
    Marker{233, 0x3434, 0x19804, 0x1c, 13},   Marker{223, 0x325c, 0x1214c, 0x1c, 14},
    Marker{234, 0x3420, 0x1a430, 0x4e21, 17}, Marker{232, 0x32f8, 0x17898, 0x1c, 20},
    Marker{232, 0x32f8, 0x16540, 0x1c, 25},   Marker{232, 0x32f8, 0x163a4, 0x1c, 25},
    Marker{232, 0x32f8, 0x12d68, 0x1c, 31},   Marker{232, 0x32f8, 0x14970, 0x1c, 32},
    Marker{243, 0x370c, 0x1d0a4, 0x4e22, 35}, Marker{65563, 0x590, 0x834, 0x1c, 43},
    Marker{223, 0x325c, 0x1d910, 0x32, 44},   Marker{65564, 0x600, 0x89c, 0x1c, 47},
    Marker{223, 0x325c, 0x1c540, 0x1c, 51},   Marker{222, 0x2f28, 0xf34c, 0x32, 52},
    Marker{222, 0x2f28, 0x14eac, 0x1c, 57},   Marker{231, 0x3390, 0x1a938, 0xa, 61},
    Marker{222, 0x3070, 0x179c4, 0x1c, 65},   Marker{222, 0x3070, 0x141e8, 0x1c, 66},
    Marker{222, 0x3070, 0x17b84, 0x1c, 69},   Marker{243, 0x370c, 0x1eeb0, 0x1c, 74},
    Marker{243, 0x370c, 0x1efd4, 0x1c, 74},   Marker{243, 0x370c, 0x1ed54, 0x1c, 74},
    Marker{243, 0x370c, 0x1a428, 0x1c, 75},
};

bool from(const Ctx& c, std::uint32_t first, std::uint32_t last) {
    return c.pr >= first && c.pr < last;
}

}  // namespace

// Every frame. Four of the PS2's markers sit in empty scripts it added to a move, so the move is
// enough. Pictures 62 and 63 need both fighters to have done their half of a pair, in any order.
void watch_history(const Ctx& c, Memory& m) {
    if (!on())
        return;
    auto& did = session.history.did;
    for (int p = 0; p < 2; ++p) {
        const auto o = fighter(m, p);
        if (!is_ram(o))
            return;
        const int who = number(m, o), what = action(m, o);
        const auto move = [&](int f, int a, int picture) {
            if (who == f && what == a)
                history_unlock(c, m, picture);
        };
        move(kKen, 99, 5);
        move(kRaoh, 89, 40);
        move(kJagi, 102, 23);
        move(kMamiya, 89, 41);
        if (who == kKen && what == 170)
            did[0] = 1;  // 0x224d40
        if (who == kToki && what == 117)
            did[1] = 1;  // 0x2534d0
        if (who == kRaoh && what == 115)
            did[2] = 1;  // 0x23fb40
        if (who == kToki && what == 131)
            did[3] = 1;  // 0x253440
    }
    if (did[0] && did[1])
        history_unlock(c, m, 62);
    if (did[2] && did[3])
        history_unlock(c, m, 63);
}

// Lists with a marker have no branches, so whatever stands in one is going to run.
void look_for_markers(const Ctx& c, Memory& m) {
    auto at = c.r[5];
    for (int n = 0; n < 32 && is_ram(at); ++n) {
        const auto command = m.read16(at), size = m.read16(at + 2);
        for (const auto& k : kMarkers)
            if (k.command == command && is_ram(at - k.at) && m.read32(at - k.at) == kScript &&
                m.read32(at - k.at + 16) == k.lists && m.read32(at - k.at + 12) == k.top)
                history_unlock(c, m, k.picture);
        const bool last =
            command == 6 || command == 7 || command == 9 || command == 0x1b || command == 0x1d;
        if (last || size < 4 || size % 4)
            break;
        at += size;
    }
}

// Runs a list of script commands: r4 the object, r5 the first command.
bool native::script_command(Ctx& c, Memory& m) {
    if (on() && is_ram(c.r[5]))
        look_for_markers(c, m);
    return run_rebalanced(c, m);
}

// A fighter's attack met something: r4 attacker, r5 target. The callers are the fighters' own
// versions.
bool native::attack_met(Ctx& c, Memory& m) {
    if (!on() || Original::nested())
        return false;
    const auto by = c.r[4], target = c.r[5];
    const bool ken = from(c, 0x8c034e80, 0x8c034ff8), raoh = from(c, 0x8c03b170, 0x8c03b310),
               toki = from(c, 0x8c040d9c, 0x8c040ed0), jagi = from(c, 0x8c043880, 0x8c04390c);
    const auto pr = c.pr;
    Original::run(c, m, 0x8c0f7008);
    if (!is_fighter(m, target))
        return true;
    const auto result = c;
    const int move = action(m, by), other = action(m, target), attack = attack_number(m, by);
    const auto give = [&](bool yes, int picture) {
        if (yes)
            history_unlock(c, m, picture);
    };
    const bool body = met(m, by, kBody), guard = met(m, by, kGuard),
               shield = met(m, by, kProtected);
    if (ken) {  // 0x21da40
        give(shield && move == 171 && other == 115, 62);
        give(body && move == 184, 54);
        give(body && attack == 159, 30);
        give(body && attack == 177, 37);
        give(body && attack == 139, 70);
        give(body && attack == 113, 28);
    } else if (raoh) {  // 0x239e50
        give(body && move == 168 && (m.read16(record(m, side_of(m, by)) + 162) & 0x40), 38);
        give(body && attack == 156, 64);
        give(!body && guard && move == 189, 72);
        give(!body && !guard && shield && move == 115 && number(m, target) == kToki && other == 131,
             63);
    } else if (toki) {  // 0x250b10
        give(body && move == 161, 55);
        give(body && attack == 164, 67);
        if (!body && guard && move == 125 && session.history.battle == 9)
            give(call(c, m, 0x8c03bcfc, target) != 0, 39);
    } else if (jagi) {  // 0x2161f0
        give(body && (attack == 215 || attack == 216), 27);
        give(body && attack == 157, 22);
        give(body && attack == 161, 0);
        give(!body && guard && move == 139, 29);
    }
    c = result;
    c.pr = pr;
    return true;
}

// Whether an attack is absorbed: Rei's own version asks here first. 0x232580.
bool native::attack_absorbed(Ctx& c, Memory& m) {
    if (!on() || Original::nested() || !from(c, 0x8c04d172, 0x8c04d210))
        return false;
    const auto by = c.r[4],
               target = m.read32(c.r[15]);  // the caller keeps its second argument there
    Original::run(c, m, 0x8c0f7060);
    if (static_cast<std::int32_t>(c.r[0]) == -1 && action(m, by) == 188 && is_ram(target) &&
        action(m, target) == 182)
        history_unlock(c, m, 36);
    return true;
}

// A projectile met something: r4 the projectile, r5 the target.
bool native::projectile_met(Ctx& c, Memory& m) {
    if (!on() || Original::nested())
        return false;
    const auto by = c.r[4], target = c.r[5];
    const auto pr = c.pr;
    Original::run(c, m, 0x8c10fc30);
    const auto result = c;
    const int what = number(m, by), who = number(m, target);
    const auto thrower = fighter(m, side_of(m, by));
    const int owner = number(m, thrower);
    const bool body = met(m, by, kBody);
    if (owner == kJuda && what == 20604 && body && who == kRei)
        history_unlock(c, m, 46);  // 0x256f10
    if (owner == kSouther && met(m, by, kGuard) &&
        (what == 20702 || what == 20703 || what == 20704 || what == 20712)) {
        auto& traps = session.history.traps;  // one of each. 0x247400, 0x245210
        traps |= what == 20702 ? 1 : what == 20704 ? 4 : 2;
        if (traps == 7)
            history_unlock(c, m, 53);
    }
    if (owner == kKen && pr == 0x8c0390f4 && is_fighter(m, target) && body &&
        m.read32(call(c, m, kWork, thrower)))
        history_unlock(c, m, 58);  // 0x220ec0
    c = result;
    c.pr = pr;
    return true;
}

// Starts another action: r4 object, r5 action.
bool native::start_action(Ctx& c, Memory& m) {
    if (!on())
        return false;
    if (c.pr == 0x8c04468e)
        history_unlock(c, m, 21);  // 0x214e54
    if (c.pr == 0x8c03502c)
        history_unlock(c, m, 11);  // 0x21da1c
    if (c.pr == 0x8c0e6b86)
        history_unlock(c, m, 43);  // 0x25a7b0
    return false;
}

// Every frame of a fighter: r4 the object.
bool native::fighter_frame(Ctx& c, Memory& m) {
    if (!on())
        return false;
    const int p = side_of(m, c.r[4]);
    if (!beaten(m, p))
        return false;
    const int hit_by = half(m, record(m, 1 - p) + 366);
    if (from(c, 0x8c040f68, 0x8c041050) && (hit_by == 173 || hit_by == 174))
        history_unlock(c, m, 68);  // 0x250954
    if (from(c, 0x8c055c08, 0x8c056188) && hit_by == 167)
        history_unlock(c, m, 59);  // 0x246a14
    if (from(c, 0x8c043a94, 0x8c043d74) && (hit_by == 145 || hit_by == 146))
        history_unlock(c, m, 33);  // 0x216034
    if (from(c, 0x8c03b340, 0x8c03baf4))
        history_unlock(c, m, 76);  // 0x23953c
    return false;
}

// The match is decided for a side: called at the end of two of Rei's scenes.
bool native::decide_match(Ctx& c, Memory& m) {
    if (on() && c.pr == 0x8c04ec84)
        history_unlock(c, m, 50);  // 0x237038
    return false;
}
bool native::rei_scene(Ctx& c, Memory& m) {  // 0x236de0
    if (on() && call(c, m, 0x8c082d04, c.r[4]))
        history_unlock(c, m, 15);
    return false;
}

bool native::fighter_line(Ctx& c, Memory& m) {  // 0x21e4a0
    if (on() && c.pr == 0x8c034a02 && c.r[5] == 52)
        history_unlock(c, m, 18);
    return false;
}
bool native::ken_combo(Ctx& c, Memory& m) {  // 0x21e4e4
    if (on() && (action(m, c.r[4]) == 176 || action(m, c.r[4]) == 177))
        history_unlock(c, m, 19);
    return false;
}
bool native::ken_finish(Ctx& c, Memory& m) {  // 0x21e2b0
    if (on()) {
        const int a = action(m, fighter(m, side_of(m, c.r[4])));
        if (a == 164 || a == 165)
            history_unlock(c, m, 71);
    }
    return false;
}
bool native::raoh_finish(Ctx& c, Memory& m) {  // 0x239484
    if (on())
        history_unlock(c, m, 73);
    return false;
}
bool native::toki_state(Ctx& c, Memory& m) {  // 0x250aec
    if (on())
        history_unlock(c, m, 34);
    return false;
}
bool native::jagi_state(Ctx& c, Memory& m) {  // 0x215250
    if (on() && m.read8(call(c, m, kWork, c.r[4]) + 301) != 2)
        history_unlock(c, m, 26);
    return false;
}
bool native::jagi_statue(Ctx& c, Memory& m) {  // 0x2196e0
    if (on() && c.pr == 0x8c0473d8)
        history_unlock(c, m, 24);
    return false;
}
bool native::heart_state(Ctx& c, Memory& m) {  // 0x20dccc
    if (on() && call(c, m, 0x8c05db00, c.r[4]))
        history_unlock(c, m, 7);
    return false;
}
bool native::rei_state(Ctx& c, Memory& m) {  // 0x2320d8
    if (on()) {
        const int a = action(m, fighter(m, side_of(m, c.r[4])));
        if (a >= 207 && a <= 209)
            history_unlock(c, m, 49);
    }
    return false;
}
bool native::rei_cut(Ctx& c, Memory& m) {  // 0x235bd0: r4 the blade, r5 what it met
    if (on() && !met(m, c.r[4], kBody) && met(m, c.r[4], kGuard))
        history_unlock(c, m, 16);
    return false;
}
bool native::rei_shot(Ctx& c, Memory& m) {  // 0x235d00
    if (on() && action(m, c.r[4]) != 7 && met(m, c.r[4], kBody) && number(m, c.r[5]) == kJuda)
        history_unlock(c, m, 45);
    return false;
}
bool native::juda_shot(Ctx& c, Memory& m) {  // 0x257024
    if (on() && action(m, c.r[4]) == 0) {
        const auto work = call(c, m, kWork, fighter(m, side_of(m, c.r[4])));
        const auto attack = m.read32(c.r[5] + 204);
        const bool stopped = is_ram(attack) && (m.read32(attack + 1036) & 0x80);
        if ((m.read32(work + 72) & 8) && !stopped && met(m, c.r[4], kBody))
            history_unlock(c, m, 48);
    }
    return false;
}
bool native::juda_soldier(Ctx& c, Memory& m) {  // 0x25a824
    if (on()) {
        const int a = action(m, c.r[4]);
        if ((a == 20 || a == 21 || a == 23) && number(m, fighter(m, side_of(m, c.r[5]))) == kKen)
            history_unlock(c, m, 42);
    }
    return false;
}
bool native::juda_soldier_met(Ctx& c, Memory& m) {  // 0x25b7ec
    if (on() && is_fighter(m, c.r[5]) && met(m, c.r[4], kBody) && action(m, c.r[4]) == 25)
        history_unlock(c, m, 46);
    return false;
}
bool native::souther_stage(Ctx& c, Memory& m) {  // 0x245c28
    if (on() && c.pr == 0x8c056920)
        history_unlock(c, m, 56);
    return false;
}
bool native::souther_flash(Ctx& c, Memory& m) {  // 0x24f228
    if (on() && c.pr == 0x8c058462)
        history_unlock(c, m, 60);
    return false;
}
bool native::attacks_clash(Ctx& c, Memory& m) {  // 0x2a9360
    if (on())
        for (int p = 0; p < 2; ++p)
            if (number(m, fighter(m, p)) == kKen && action(m, fighter(m, p)) == 162 &&
                action(m, fighter(m, 1 - p)) == 159)
                history_unlock(c, m, 3);
    return false;
}

}  // namespace hnk
