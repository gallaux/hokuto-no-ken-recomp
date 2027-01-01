#pragma once

// The arcade engine as the menus use it: guest addresses and the few calls into it.
// Addresses are for the arcade program built Nov 28 2005. "PS2" notes give SLPM_666.60 twins.

#include <cstdint>
#include <cstring>
#include <limits>

#include "dream/runtime/memory.h"
#include "dream/runtime/sh4/abi.h"

namespace hnk::engine {

using dream::Memory;
using dream::sh4::Ctx;

enum Scene : int {
    kFight = 1,
    kSelect = 7,
    kVersus = 8,
    kContinue = 9,
    kMakers = 10,  // SEGA, then Arc System Works
    kWinner = 11,
    kNewRival = 12,  // a second player joins
    kTitle = 14,
    kRanking = 15,
    kStaffRoll = 17,
    kBootWarning = 18
};
enum PlayerState : std::uint32_t { kIdle = 0, kPlaying = 1, kContinuing = 2, kEntering = 5 };
enum Button : std::uint32_t {
    kUp = 1,
    kDown = 2,
    kLeft = 4,
    kRight = 8,
    kDirections = 0xf,
    kAttack = 0x10,
    kSecond = 0x20,
    kFifth = 0x40,
    kThird = 0x80,
    kFourth = 0x100,
    kAttacks = 0x1f0,
    kStart = 0x8000
};
enum Sound : std::uint32_t { kMove = 0, kConfirm = 1, kDenied = 3, kReset = 8 };
constexpr std::uint32_t kWhite = 0xffffffffu, kGrey = 0xff808080u;

constexpr std::uint32_t kPad = 0x8c19bd8c, kPadStride = 0xb98, kPadPressed = 12;
constexpr std::uint32_t kPlayers = 0x8c1a81a8, kPlayerStride = 80;  // +4 state, +12, +48 timers
constexpr std::uint32_t kRecords = 0x8c1a8d2c;     // -> player record, one word per side
constexpr std::uint32_t kObjects = 0x8c1525b4;     // -> table; +64 the fighter of each side
constexpr std::uint32_t kStageState = 0x8c1525b8;  // +204 stage of the next match
constexpr std::uint32_t kSetScene = 0x8c01cb1a, kRandom = 0x8c0342a2, kStartAction = 0x8c0272b0;
constexpr std::uint32_t kLanguage =
    0x8c1a8886;  // 0 Japanese. Read when a screen loads its pictures

inline bool is_ram(std::uint32_t p) {
    return (p >> 24) == 0x8c;
}

inline int scene(Memory& m) {
    const auto p = m.read32(0x8c13c2e0);
    return is_ram(p) ? static_cast<std::int16_t>(m.read16(p + 2)) : -1;
}

inline bool english(Memory& m) {
    return m.read8(kLanguage) != 0;
}

// The match and player record. Per player, 12 bytes from +536: +1 computer plays, +2 character, +6
// wins.
inline std::uint32_t game(Memory& m) {
    return m.read32(0x8c13bcc0);
}
inline std::uint32_t side(Memory& m, int player) {
    return game(m) + 536 + 12u * static_cast<std::uint32_t>(player);
}
inline std::uint32_t player(int p) {
    return kPlayers + kPlayerStride * static_cast<std::uint32_t>(p);
}
inline std::uint32_t player_state(Memory& m, int p) {
    return m.read32(player(p) + 4);
}
// A round is being fought: not an announcement, a win pose or a pause.
inline bool round_live(Memory& m) {
    return (m.read32(game(m) + 28) & 0xa) == 2 && !(m.read32(game(m) + 24) & 8);
}
inline int half(Memory& m, std::uint32_t at) {
    return static_cast<std::int16_t>(m.read16(at));
}
// A player's record: +0 status bits, +152 life, +158 recoverable life, +176 aura (float, 256 full),
// +226 boost (222 full), +240 stars left.
inline std::uint32_t record(Memory& m, int p) {
    return m.read32(kRecords + 4u * static_cast<std::uint32_t>(p));
}
// Objects: +4 fighter or projectile number, +6 kind (1 a fighter), +14 side, +18 action, +44
// position, +204 its attack.
inline std::uint32_t fighter(Memory& m, int p) {
    const auto table = m.read32(kObjects);
    return is_ram(table) ? m.read32(table + 64 + 4u * static_cast<std::uint32_t>(p)) : 0;
}
inline bool fighters_ready(Memory& m) {
    return is_ram(record(m, 0)) && is_ram(record(m, 1)) && is_ram(fighter(m, 0)) &&
           is_ram(fighter(m, 1));
}
// Both sides ready for another match, nobody driven by the computer. PS2: 0x14fff0.
inline void rejoin_both(Memory& m) {
    for (int p = 0; p < 2; ++p) {
        m.write32(player(p) + 4, kPlaying);
        m.write32(player(p) + 12, 0);
        m.write32(player(p) + 48, 0);
        m.write8(side(m, p) + 1, 0);
    }
    m.write32(game(m) + 528, 0);
}
inline std::uint32_t pad(int p) {
    return kPad + kPadStride * static_cast<std::uint32_t>(p);
}
inline std::uint32_t pressed(Memory& m, int p) {
    return m.read32(pad(p) + kPadPressed);
}

// Runs a guest function on a copy of the CPU state, below the caller's stack.
struct Call {
    Ctx c;
    Memory& m;
    Call(const Ctx& from, Memory& memory) : c(from), m(memory) {
        c.next_event = std::numeric_limits<std::uint64_t>::max();
        c.r[15] = (c.r[15] - 256) & ~15u;
    }
    std::uint32_t scratch() const { return c.r[15] + 128; }
    std::uint32_t run(std::uint32_t pc) {
        // Some of the game's routines leave by a jump that unwinds the host stack. run_guest
        // catches that, so the caller always gets control back. The return address is one no real
        // routine has.
        if (const auto entry = dream::sh4::find_function(pc, &m)) {
            c.pr = 0x8cffff02;
            dream::sh4::run_guest(c, m, entry);
        }
        return c.r[0];
    }
};

// From an override: runs the routine it replaces, and comes back whichever way that ends.
inline bool run_original(Ctx& c, Memory& m, std::uint32_t pc) {
    const auto entry = dream::sh4::find_function(pc, &m);
    if (entry)
        dream::sh4::run_guest(c, m, entry);
    return entry != nullptr;
}

inline std::uint32_t call(const Ctx& from, Memory& m, std::uint32_t pc, std::uint32_t r4 = 0,
                          std::uint32_t r5 = 0) {
    Call k(from, m);
    k.c.r[4] = r4;
    k.c.r[5] = r5;
    return k.run(pc);
}

inline void write_float(Memory& m, std::uint32_t at, float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    m.write32(at, bits);
}

inline float read_float(Memory& m, std::uint32_t at) {
    const auto bits = m.read32(at);
    float v;
    std::memcpy(&v, &bits, 4);
    return v;
}

inline void write_text(Memory& m, std::uint32_t at, const char* text) {
    do m.write8(at++, static_cast<std::uint8_t>(*text));
    while (*text++);
}

// Characters are 12 pixels wide. Smaller depth is nearer. PS2: 0x12db10.
inline void text(const Ctx& from, Memory& m, const char* s, float x, float y, float depth,
                 std::uint32_t colour = kWhite) {
    Call k(from, m);
    const auto pos = k.scratch();
    write_float(m, pos, x);
    write_float(m, pos + 4, y);
    write_float(m, pos + 8, depth);
    write_text(m, pos + 16, s);
    k.c.r[4] = pos;
    k.c.r[5] = pos + 16;
    k.c.r[6] = colour;
    k.c.r[7] = 0;
    k.run(0x8c0860ea);
}

inline void centred(const Ctx& from, Memory& m, const char* s, float y, float depth,
                    std::uint32_t colour = kWhite) {
    text(from, m, s, (640.0f - 12.0f * static_cast<float>(std::strlen(s))) / 2, y, depth, colour);
}

// Corners, not a size. PS2: 0x260940.
inline void rectangle(const Ctx& from, Memory& m, float x0, float y0, float x1, float y1,
                      float depth, std::uint32_t colour) {
    call(from, m, 0x8c075d9a, 0);  // plain drawing, as every caller sets first
    Call k(from, m);
    const auto at = k.scratch();
    // A cover for the whole screen reaches the sides of a fight in widescreen.
    if (x0 <= 0 && y0 <= 0 && x1 >= 640 && y1 >= 480 && scene(m) == kFight) {
        x0 = -107;
        x1 = 747;
    }
    const float size[4]{x0, y0, x1, y1};
    for (std::uint32_t i = 0; i < 4; ++i) write_float(m, at + i * 4, size[i]);
    k.c.r[4] = at;
    k.c.r[5] = colour;
    k.c.r[6] = 16;
    k.c.fr[4] = depth;
    k.run(0x8c0754f8);
}

inline void play(const Ctx& from, Memory& m, Sound id) {
    call(from, m, 0x8c06fe22, 0, id);
}
inline void set_scene(const Ctx& from, Memory& m, int id) {
    call(from, m, kSetScene, static_cast<std::uint32_t>(id));
}

}  // namespace hnk::engine
