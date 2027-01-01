// VS CPU, VS 2P and playable Ken-Oh.
//
// Both console modes are the arcade's two-player game with other rules at three points: the
// character select, the way out of a match, and who drives the second side.
#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

#include "boot/online.h"
#include "game/menu/dev_menu.h"
#include "game/menu/engine.h"
#include "game/menu/history.h"
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/session.h"
#include "game/menu/survival.h"
#include "game/menu/testing.h"
#include "game/menu/training.h"
#include "game/native/native.h"
#include "game/online/match.h"
#include "game/online/screen.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kSelectState =
    0x8c14fe5c;                                // +248 character, +272 chosen, one word per side
constexpr std::uint32_t kLadder = 0x8c13bcc4;  // [character][stage 0-7] = opponent, 4 bytes each
constexpr std::uint32_t kLevels = 0x8c13911c;  // [difficulty][stage 0-7] computer strength, percent
constexpr std::uint32_t kChallenger = 0x8c12e968;  // the string "CHALLENGER"
constexpr std::uint32_t kTextBuffer = 0x8c1a829c;
constexpr int kRaoh = 1, kStages = 8;

// SLPM_666.60 0x2caeb0.
constexpr std::array<const char*, kStages + 1> kStageNames{
    "-   LIN'S VILLAGE  -", "-   SOUTHERNCROSS  -", "- MAMIYA'S VILLAGE -",
    "-     HELIPORT     -", "-   JUDA'S CASTLE  -", "-PLACE OF BEGINNING-",
    "- HOKUTO RENKI TOZA-", "-     PYRAMID      -", "-     RANDOM       -"};

bool joined(Memory& m, int p) {
    return player_state(m, p) == kPlaying;
}

// Directions of a held pad, again and again: the cursor of the character select goes by these.
constexpr std::uint32_t kPadRepeats = 56;

void copy_pad(Memory& m, int from, int to) {
    for (std::uint32_t at = 8; at < 36; at += 4) m.write32(pad(to) + at, m.read32(pad(from) + at));
    m.write32(pad(to) + kPadRepeats, m.read32(pad(from) + kPadRepeats));
}

void clear_pad(Memory& m, int p) {
    for (std::uint32_t at = 8; at < 36; at += 4) m.write32(pad(p) + at, 0);
    m.write32(pad(p) + kPadRepeats, 0);
}

// PS2 0x13bc40: strength follows where the opponent stands on the player's arcade ladder.
std::uint16_t versus_level(Memory& m) {
    const auto me = m.read16(side(m, session.human) + 2),
               foe = m.read16(side(m, session.other()) + 2);
    const auto difficulty = std::min<std::uint32_t>(m.read16(game(m) + 40), 4);
    std::uint32_t step = 0;
    for (std::uint32_t i = 0; i < 8; ++i)
        if (m.read16(kLadder + 32u * me + 4 * i) == foe) {
            step = i;
            break;
        }
    return m.read16(kLevels + 16 * difficulty + 2 * step);
}

// True when the players go back to the main menu.
bool select_screen(const Ctx& c, Memory& m) {
    const auto state = m.read32(kSelectState);
    if (!is_ram(state))
        return false;
    const auto chosen = [&](int p) {
        return m.read32(state + 272 + 4 * static_cast<std::uint32_t>(p)) != 0;
    };

    // Only ARCADE has a clock. PS2 0x154760 does not count in the other modes, 0x1552b4 hides it.
    if (console_edition && session.mode != Mode::kArcade) {
        constexpr std::uint32_t kClock = 292, kClockSign = 148, kOpacity = 38, kRoutine = 212;
        m.write32(state + kClock, 600);
        if (const auto sign = m.read32(state + kClockSign); is_ram(sign)) {
            m.write8(sign + kOpacity, 0);
            m.write32(sign + kRoutine, 0);  // it writes the digits
        }
    }

    if (console_edition && session.join_second) {
        const int p = session.other();
        if (joined(m, p))
            session.join_second = 0;
        else
            m.write32(pad(p) + kPadPressed, pressed(m, p) | kStart);
        return false;
    }

    // One pad picks both fighters in VS CPU: its own first.
    if (console_edition && session.picks_both()) {
        if (chosen(session.human))
            copy_pad(m, session.human, session.other());
        else
            clear_pad(m, session.other());
    }

    // On Raoh, Start chooses Ken-Oh, and does not leave as well. Online the other player still can:
    // they are at another computer.
    bool start_taken = false, leaves = false;
    for (int p = 0; p < 2; ++p) {
        const bool raoh =
            joined(m, p) && m.read32(state + 248 + 4 * static_cast<std::uint32_t>(p)) == kRaoh;
        if (!raoh || !kenoh_enabled)
            session.kenoh[p] = 0;
        start_taken |= raoh && kenoh_enabled && !chosen(p);
        if (raoh && kenoh_enabled && !chosen(p) && (pressed(m, p) & kStart)) {
            m.write32(pad(p) + kPadPressed, pressed(m, p) & ~kStart);
            session.kenoh[p] ^= 1;
            play(c, m, kMove);
        }
        if (raoh && kenoh_enabled && !chosen(p))
            text(c, m, session.kenoh[p] ? "KENOH" : "START: KENOH", p ? 488.0f : 8.0f,
                 p ? 312.0f : 161.0f, 31, session.kenoh[p] ? 0xffff4040u : kGrey);
        else
            leaves |= (pressed(m, p) & kStart) != 0;
    }
    if (!console_edition || !session.two_sided() || (chosen(0) && chosen(1)))
        return false;

    if (leaves && (session.online || !start_taken))
        return true;
    // PS2 0x1531c4: Select turns the choice of the stage on and off, left and right work while it
    // is on.
    const auto select = coin_switches();
    const auto fresh = select & ~static_cast<unsigned>(session.select_held);
    session.select_held = static_cast<std::int32_t>(select);
    for (int p = 0; p < 2; ++p) {
        if (session.picks_both() && p != session.human)
            continue;
        const auto keys = pressed(m, p) & (kLeft | kRight);
        if (fresh >> p & 1)
            session.stage = session.stage < 0 ? 0 : -1;
        else if (session.stage >= 0 && keys)
            session.stage = (session.stage + (keys & kRight ? 1 : kStages)) % (kStages + 1);
        else
            continue;
        play(c, m, kMove);
    }
    const bool stage = session.stage >= 0;
    text(c, m, stage ? kStageNames[static_cast<std::size_t>(session.stage)] : "STAGE SELECT",
         stage ? 20.0f : 76.0f, 425, 31);
    if (!stage)
        draw_small(c, m, "SELECT", 5, 426, 31);
    if (!start_taken)
        text(c, m, "START: MENU", 496, 452, 31, kGrey);
    return false;
}

}  // namespace

bool native::character_select(Ctx& c, Memory& m) {
    if (!select_screen(c, m))
        return false;
    play(c, m, kConfirm);
    if (session.online)
        session.online_exit = 1;
    for (int p = 0; p < 2; ++p) m.write32(player(p) + 4, kIdle);
    session.mode = Mode::kArcade;
    set_scene(c, m, kTitle);
    c.r[0] = 1;  // this scene is over
    return true;
}

// The warning says that the game is for use in Japan only: it belongs to the Japanese arcade
// machine. All others start with the makers' names. The opening film and the title follow by
// themselves.
bool native::enter_scene(Ctx& c, Memory& m) {
    if (test_scene >= 0 && static_cast<int>(c.r[4]) == kTitle) {
        c.r[4] = static_cast<std::uint32_t>(test_scene);
        return false;
    }
    if (static_cast<int>(c.r[4]) == kTitle) {  // each time the title comes up, PS2 0x286420
        session.menu_open = test_plain_start || session.dev_menu;
        session.dev_menu = 0;
        session.title_clock = session.quit_prompt = 0;
        session.copyright = 0;
        if (console_edition && !session.online && dream::boot::online.returned.exchange(false)) {
            session.menu_open = 1;  // back from a match with another computer
            open_online();
        }
    }
    if (static_cast<int>(c.r[4]) != kBootWarning || test_plain_start)
        return false;
    apply_options(m);  // the language
    if (console_edition || english(m) || skip_warning)
        c.r[4] = session.online || !dream::boot::online.returned ? kMakers : kTitle;
    return false;
}

bool native::set_next_scene(Ctx& c, Memory& m) {
    const auto next = static_cast<int>(c.r[4]);
    const int now = scene(m);
    apply_options(m);
    if (session.dev_menu) {
        c.r[4] = now == kTitle ? 0u : static_cast<std::uint32_t>(dev_next_scene(now, next));
        return false;
    }
    if (next == kTitle || (now == kTitle && next != kSelect))
        session.kenoh = {};  // not for the fights of a demo
    if (session.reload_title && now == kTitle) {
        session.reload_title = 0;
        c.r[4] = kTitle;
        return false;
    }
    if (console_edition && session.mode == Mode::kHistory) {
        if (now == kTitle && next == kSelect) {
            start_history_battle(m);
            c.r[4] = kVersus;
        } else if (now == kFight && next != kFight) {  // won or lost, back to the album
            for (int p = 0; p < 2; ++p) m.write32(player(p) + 4, kIdle);
            session.mode = Mode::kArcade;
            session.history.open = 1;
            session.kenoh = {};
            c.r[4] = kTitle;
        }
        return false;
    }
    if (console_edition && session.history.staff_roll) {
        const bool start = now == kTitle;
        c.r[4] = start ? kStaffRoll : kTitle;
        session.history.staff_roll = start ? 3 : 0;
        session.history.open = !start;
        return false;
    }
    if (console_edition && session.mode == Mode::kSurvival) {
        if (now == kFight && next != kFight && next != kTitle)
            c.r[4] = static_cast<std::uint32_t>(after_survival_fight(m, next));
        if (now == kRanking) {
            c.r[4] = kTitle;
            session.mode = Mode::kArcade;
        }
        return false;
    }
    if (next == kTitle)
        session.mode = Mode::kArcade;
    if (now == kSelect && next == kVersus)
        for (int p = 0; p < 2; ++p)
            if (!joined(m, p))
                session.kenoh[p] = 0;
    if (!console_edition || !session.two_sided())
        return false;

    if (now == kSelect && next == kVersus) {
        if (session.stage >= 0) {
            const auto random = call(c, m, kRandom) & 7;
            m.write32(m.read32(kStageState) + 204, session.stage == kStages
                                                       ? random
                                                       : static_cast<std::uint32_t>(session.stage));
        }
        if (session.mode == Mode::kVsCpu)
            m.write8(side(m, session.other()) + 1, 1);
        begin_training();
    } else if (now == kFight && session.mode == Mode::kTraining &&
               (next == kContinue || next == kWinner)) {
        // Training never ends by itself: the match starts over (PS2 0x1b7df8).
        rejoin_both(m);
        session.training.started = session.training.have_spots = 0;
        c.r[4] = kFight;
    } else if (now == kFight && (next == kContinue || next == kWinner)) {
        // Every VS match returns to the character select (PS2 0x1b8074).
        if (session.mode == Mode::kVsCpu) {
            const int winner = m.read8(game(m) + 5) & 1;
            const auto wins = side(m, winner) + 6;
            if (winner == session.human) {
                m.write16(wins, static_cast<std::uint16_t>(m.read16(wins) + 1));
            } else {
                m.write16(side(m, 0) + 6, 0);
                m.write16(side(m, 1) + 6, 0);
            }
        }
        rejoin_both(m);
        c.r[4] = kSelect;
    }
    return false;
}

// The status line says "CHALLENGER" for anyone playing. PS2 names the mode on the computer's side.
bool native::status_text(Ctx& c, Memory& m) {
    constexpr std::uint32_t kOverTheBars = 0x8c084366;  // the caller that has this or "  1WIN"
    if (session.online && c.pr == kOverTheBars && c.r[14] < 2 && session.online_names[c.r[14]][0]) {
        std::string line = session.online_names[c.r[14]].data();
        if (c.r[5] != kChallenger) {
            line += ' ';
            for (std::uint32_t at = c.r[5]; const auto ch = m.read8(at); ++at)
                if (ch != ' ' && line.size() < 24)
                    line += static_cast<char>(ch);
        }
        write_text(m, kTextBuffer, line.c_str());
        c.r[5] = kTextBuffer;
        if (test_trace)
            std::fprintf(stderr, "over the bars: %s\n", line.c_str());
    }
    if (console_edition && session.picks_both() && c.r[5] == kChallenger &&
        static_cast<int>(c.r[14]) == session.other()) {
        write_text(m, kTextBuffer,
                   session.mode == Mode::kTraining ? "TRAINING MODE" : "VS CPU MODE");
        c.r[5] = kTextBuffer;
    }
    return false;
}

bool native::computer_level(Ctx& c, Memory& m) {
    if (!console_edition || (session.mode != Mode::kVsCpu && session.mode != Mode::kSurvival &&
                             session.mode != Mode::kHistory))
        return false;
    // Survival grows with the score. PS2 0x13bb50.
    const int score = session.survival.score;
    const std::uint16_t level = session.mode == Mode::kVsCpu     ? versus_level(m)
                                : session.mode == Mode::kHistory ? 80
                                : score < 100                    ? 50
                                : score < 200                    ? 65
                                : score < 250                    ? 75
                                : score < 300                    ? 85
                                                                 : 95;
    m.write16(c.r[4] + 16, std::clamp<std::uint16_t>(level, 1, 200));
    return true;
}

// Ken-Oh. The arcade keeps him for its last fight: name, face, and five damage helpers that only
// ask "is this side the computer?". Those callers get "yes" for a Ken-Oh chosen by a player.
bool native::is_computer(Ctx& c, Memory&) {
    const int p = c.r[4] == 1 ? 1 : 0;
    if (!session.kenoh[p])
        return false;
    if (test_trace && c.pr == 0x8c031148)
        std::fprintf(stderr, "kenoh fatal move allowed\n");
    switch (c.pr) {
        case 0x8c01cf9e:  // name
        case 0x8c01d81e:  // face
        case 0x8c0e3632:  // name plate
        case 0x8c03d4d4:  // the glow while he gathers the ground version of that move, PS2 0x23f6f0
        case 0x8c031148:  // his two fatal Hokuto Gosho Ha. PS2 0x23d080 asks for Ken-Oh, the arcade
                          // for a computer
        case 0x8c11ba30:  // dealt damage helpers, PS2 0x13b7f0-0x13b920
        case 0x8c11ba60:
        case 0x8c11ba98:
        case 0x8c11bace:
        case 0x8c11bb00:
            c.r[0] = 1;
            return true;
        default:
            return false;
    }
}

bool native::is_last_fight(Ctx& c, Memory& m) {
    // The callers have just checked that their side is Raoh and "the computer".
    int p = -1;
    if (c.pr == 0x8c01cfa8 || c.pr == 0x8c0e3640)
        p = static_cast<int>(c.r[14]);
    if (c.pr == 0x8c01d828)
        p = static_cast<int>(m.read32(m.read32(c.r[14]) + 16));
    if (p < 0 || p > 1 || !session.kenoh[p])
        return false;
    c.r[0] = 1;
    return true;
}

// PS2 0x13b9b0 returns 0.5 for a player's Ken-Oh in place of the computer's strength.
bool native::strength_bonus(Ctx& c, Memory&) {
    if (!session.kenoh[c.r[4] == 1 ? 1 : 0])
        return false;
    c.fr[0] = 0.5f;
    if (test_trace)
        std::fprintf(stderr, "kenoh strength asked from %08x\n", c.pr);
    return true;
}

// PS2 0x136840 and 0x136a80 raise his two main damage values by 1.3 before that bonus.
bool native::hit_damage(Ctx& c, Memory& m) {
    if (session.kenoh[c.r[4] == 1 ? 1 : 0])
        m.write32(c.r[5],
                  static_cast<std::uint32_t>(
                      static_cast<float>(static_cast<std::int32_t>(m.read32(c.r[5]))) * 1.3f));
    return false;
}

bool native::guard_damage(Ctx& c, Memory& m) {
    if (session.kenoh[c.r[4] == 1 ? 1 : 0])
        write_float(m, c.r[5], read_float(m, c.r[5]) * 1.3f);
    return false;
}

// The arcade sold outside Japan had no "say my name" for Jagi: in English his script commands 0x28f
// and 0x297 refuse that super (192) and his special one against Shin (155), and cut 150 short. The
// PS2 game has the move, so both editions keep it in both languages.
bool native::is_english(Ctx& c, Memory&) {
    if (c.pr != 0x8c031082 && c.pr != 0x8c031212)
        return false;
    c.r[0] = 0;
    return true;
}

}  // namespace hnk
