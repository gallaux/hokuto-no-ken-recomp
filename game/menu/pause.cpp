// The pause menu: a rebuild of SLPM_666.60 0x2b7a50.
//
// Pictures, positions and controls were read from the PS2 code by running it in a small interpreter
// that records every draw. A sheet darkens the fight, lines are 32 pixels apart, the chosen line is
// drawn nearer than the rest, and settings that do not apply are dimmed and skipped.
#include <algorithm>
#include <array>
#include <cstdio>

#include "game/menu/cheats.h"
#include "game/menu/dev_menu.h"
#include "game/menu/engine.h"
#include "game/menu/history.h"
#include "game/menu/key_config.h"
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/session.h"
#include "game/menu/survival.h"
#include "game/menu/testing.h"
#include "game/menu/training.h"
#include "game/native/native.h"
#include "game/online/match.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kEndFight = 0x8c015fde, kFade = 0x8c01339e;
constexpr std::uint32_t kConfirmKey = kAttack | kFifth, kBackKey = kSecond, kHideKey = kThird,
                        kResetKey = kFourth;
// The arcade's fight display sits in front of depth 11, where the PS2 puts this menu.
constexpr float kKeyDepth = 0.5f;  // in front of the score line
constexpr float kSheetDepth = 0.5f, kFar = 0.4f, kNear = 0.3f;
constexpr std::uint32_t kDimmed = 0xa0404040u;

// Line pictures, by their PS2 numbers.
enum Label : int {
    kReturn = 21,
    kKeyConfig,
    kCommandList,
    kExit,
    kTrainingMenu,
    kEnemySetting,
    kCharacterSelect,
    kAura,
    kBoost,
    kStar,
    kDisplay,
    kLifeRegain,
    kDefault,
    kMode,
    kState,
    kGuard,
    kReaction,
    kRecovery,
    kStanding,
    kMemory,
    kLevel,
};

struct Setting {
    std::int32_t TrainingSettings::* value;
    std::array<const char*, 8> choices;
    int count;
};
const std::array kSettings{
    Setting{&TrainingSettings::aura, {"NORMAL", "MAX", "INFINITY"}, 3},
    Setting{&TrainingSettings::boost, {"NORMAL", "MAX", "INFINITY"}, 3},
    Setting{&TrainingSettings::star, {"OFF", "ON"}, 2},
    Setting{&TrainingSettings::display, {"OFF", "INPUT", "DAMAGE", "BOTH", "HITBOXES", "ALL"}, 6},
    Setting{&TrainingSettings::recovery, {"OFF", "ON"}, 2},
    Setting{&TrainingSettings::opponent, {"PLAYER", "CPU", "DUMMY"}, 3},
    Setting{&TrainingSettings::action, {"STAND", "CROUCH", "JUMP", "ATTACK"}, 4},
    Setting{&TrainingSettings::guard, {"OFF", "FIRST", "LIMITED", "ALL"}, 4},
    Setting{&TrainingSettings::reaction, {"NORMAL", "AGILITY", "AURA"}, 3},
    Setting{&TrainingSettings::air, {"OFF", "VERTICAL", "FRONT", "REAR"}, 4},
    Setting{&TrainingSettings::standing, {"NORMAL", "QUICK", "SLOW"}, 3},
    Setting{&TrainingSettings::memory, {"OFF", "ON"}, 2},
    Setting{&TrainingSettings::level, {"1", "2", "3", "4", "5", "6", "7", "DEADLY"}, 8},
};
constexpr int kOwnSettings = 5;  // the rest are about the opponent

struct Page {
    std::array<int, 10> labels;
    int count;
    float x, y, value_x;
};
constexpr Page kFightPage{{kReturn, kKeyConfig, kCommandList, kExit}, 4, 180, 180, 0};
constexpr Page kTrainingFightPage{
    {kReturn, kKeyConfig, kCommandList, kTrainingMenu, kEnemySetting, kCharacterSelect, kExit},
    7,
    156,
    140,
    0};
// The PS2 has no way back to the character select from its VS modes; ours keeps one.
constexpr Page kVersusPage{
    {kReturn, kKeyConfig, kCommandList, kCharacterSelect, kExit}, 5, 156, 164, 0};
constexpr Page kTrainingPage{
    {kAura, kBoost, kStar, kDisplay, kLifeRegain, kDefault, kExit}, 7, 156, 140, 430};
constexpr Page kEnemyPage{
    {kMode, kState, kGuard, kReaction, kRecovery, kStanding, kMemory, kLevel, kDefault, kExit},
    10,
    110,
    140,
    458};

// The buttons are each player's own business.
constexpr Page kOnlinePage{{kReturn, kCommandList, kCharacterSelect, kExit}, 4, 180, 164, 0};

const Page& page() {
    switch (session.pause.page) {
        case PausePage::kTraining:
            return kTrainingPage;
        case PausePage::kEnemy:
            return kEnemyPage;
        default:
            break;
    }
    return session.online                    ? kOnlinePage
           : session.mode == Mode::kTraining ? kTrainingFightPage
           : session.versus()                ? kVersusPage
                                             : kFightPage;
}

const Setting* setting_at(int row) {
    const auto where = session.pause.page;
    if (where == PausePage::kTraining && row < kOwnSettings)
        return &kSettings[static_cast<std::size_t>(row)];
    if (where == PausePage::kEnemy && row < 8)
        return &kSettings[static_cast<std::size_t>(row + kOwnSettings)];
    return nullptr;
}
// PS2 table 0x2ed710: which opponent settings matter for a player, a computer and a dummy.
bool applies(int row) {
    if (session.pause.page != PausePage::kEnemy || row == 0 || row >= 8)
        return true;
    const auto opponent = session.training.opponent;
    return opponent == 1 ? row == 7 : opponent == 2 && row != 7;
}

void leave_fight(const Ctx& c, Memory& m, int scene_id) {
    session.pause = {};
    release_pads(c, m);
    begin_training();
    if (scene_id == kSelect)
        rejoin_both(m);
    else
        for (int p = 0; p < 2; ++p) m.write32(player(p) + 4, kIdle);
    call(c, m, kFade, 2, 5);
    call(c, m, kEndFight, static_cast<std::uint32_t>(scene_id));
}

void close(const Ctx& c, Memory& m) {
    session.pause = {};
    if (session.mode == Mode::kTraining)
        apply_training(c, m);
}

// --- command list -------------------------------------------------------------------------------

constexpr int kVisibleMoves = 10;
constexpr std::array kMoveCount{18, 15, 24, 22, 18, 18, 14, 28, 19, 24};  // PS2 0x2ed800
constexpr int kRaohId = 1, kKenohMoves = 17;

struct Fighter {
    int id;
    bool kenoh;
    int moves() const { return kenoh ? kKenohMoves : kMoveCount[static_cast<std::size_t>(id)]; }
};
Fighter shown_fighter(Memory& m, int p) {
    const int id = std::min<int>(m.read8(side(m, p) + 2), static_cast<int>(kMoveCount.size()) - 1);
    return {id, id == kRaohId && session.kenoh[static_cast<std::size_t>(p)] != 0};
}

void open_moves() {
    session.pause.moves = 1;
    session.pause.scroll = session.pause.frames = 0;
}

void move_list(const Ctx& c, Memory& m, std::uint32_t keys, int wheel = 0) {
    auto& menu = session.pause;
    if (keys & kBackKey) {
        menu.moves = 0;
        play(c, m, kDenied);
        return;
    }
    if (keys & (kLeft | kRight)) {
        menu.side ^= 1;
        menu.scroll = 0;
        play(c, m, kMove);
    }
    const auto who = shown_fighter(m, menu.side);
    const int last = who.moves() - kVisibleMoves;
    const int next = std::clamp(menu.scroll - wheel +
                                    (keys & kDown ? 1
                                     : keys & kUp ? -1
                                                  : 0),
                                0, last);
    if (next != menu.scroll)
        play(c, m, kMove);
    menu.scroll = next;

    rectangle(c, m, 0, 0, 640, 480, kSheetDepth, 0xa0000000u);
    draw_picture(c, m, picture_key(kPauseArt, 45 + menu.side),
                 50.0f - 2.0f * static_cast<float>(menu.side), 74, kFar);
    draw_picture(c, m, picture_key(kPauseArt, who.kenoh ? 57 : 47 + who.id), 100, 74, kFar);

    pointer_line(0, 40, 64, 420, 98, kRight);  // the name: the other fighter's
    pointer_line(1, 560, 56, 640, 110, kUp);
    pointer_line(2, 560, 380, 640, 434, kDown);
    // The arrows drift outwards and back, half a second each way.
    menu.frames = (menu.frames + 1) % 50;
    const float drift =
        0.4f * static_cast<float>(menu.frames < 25 ? menu.frames : 50 - menu.frames);
    if (menu.scroll > 0)
        draw_picture(c, m, picture_key(kPauseArt, 44), 590, 74 - drift, kFar);
    if (menu.scroll < last)
        draw_picture(c, m, picture_key(kPauseArt, 43), 590, 392 + drift, kFar);

    const auto* list = find_picture(picture_key(kMoveLists, who.id, 0, english(m) ? 1 : 0));
    if (!list)
        list = find_picture(picture_key(kMoveLists, who.id, 0, english(m) ? 0 : 1));
    for (int i = 0; list && i < kVisibleMoves; ++i) {
        int row = menu.scroll + i;
        if (who.kenoh && row >= 14)  // his own move comes first, PS2 0x2b8f8c
            row = row == 16 ? 14 : row + 1;
        const float from = 32.0f * static_cast<float>(row) + 1,
                    to = 99.0f + 32.0f * static_cast<float>(i);
        draw_part(c, m, *list, {0, from, 591, from + 32}, {49, to, 640, to + 32}, kFar);
    }
}

// --- menu ---------------------------------------------------------------------------------------

void turn_page(PausePage to, int cursor) {
    session.pause.page = to;
    session.pause.cursor = cursor;
}

void go_back(const Ctx& c, Memory& m) {
    const auto from = session.pause.page;
    if (from == PausePage::kMain)
        close(c, m);
    else
        turn_page(PausePage::kMain, from == PausePage::kTraining ? 3 : 4);
}

// False when the menu closed or gave way to another scene.
bool choose(const Ctx& c, Memory& m, int label, int by) {
    play(c, m, kConfirm);
    switch (label) {
        case kReturn:
            close(c, m);
            return false;
        case kKeyConfig:
            open_key_config();
            return true;
        case kCommandList:
            session.pause.side = by;
            open_moves();
            return true;
        case kTrainingMenu:
            turn_page(PausePage::kTraining, 0);
            return true;
        case kEnemySetting:
            turn_page(PausePage::kEnemy, 0);
            return true;
        case kCharacterSelect:
            leave_fight(c, m, kSelect);
            return false;
        case kExit:
            if (session.pause.page != PausePage::kMain) {
                go_back(c, m);
                return true;
            }
            if (session.online) {
                session.online_exit = 1;
                return true;
            }
            leave_fight(c, m, kTitle);
            return false;
        case kDefault: {
            const TrainingSettings fresh;
            const bool own = session.pause.page == PausePage::kTraining;
            for (int i = own ? 0 : kOwnSettings;
                 i < (own ? kOwnSettings : static_cast<int>(kSettings.size())); ++i) {
                const auto field = kSettings[static_cast<std::size_t>(i)].value;
                session.training.*field = fresh.*field;
            }
            return true;
        }
        default:
            return true;
    }
}

void draw_menu(const Ctx& c, Memory& m) {
    const auto& menu = session.pause;
    const auto& p = page();
    rectangle(c, m, 0, 0, 640, 480, kSheetDepth, 0xa0000000u);
    for (int i = 0; i < p.count; ++i) {
        const float y = p.y + 32.0f * static_cast<float>(i);
        const auto colour = applies(i) ? kWhite : kDimmed;
        if (applies(i))
            pointer_line(i, p.x - 12, y - 4, setting_at(i) ? 600.0f : 480.0f, y + 28,
                         setting_at(i) ? kRight : kAttack);
        const bool chosen = i == menu.cursor;
        // Only the chosen line keeps its full colour. On the PS2 the others are behind the sheet.
        draw_picture(c, m, picture_key(kPauseArt, p.labels[static_cast<std::size_t>(i)]), p.x, y,
                     chosen ? kNear : kFar, chosen || colour == kDimmed ? colour : 0xff606060u);
        if (const auto* s = setting_at(i))
            text(c, m, s->choices[static_cast<std::size_t>(session.training.*s->value)], p.value_x,
                 y + 5, 9, colour);
    }
    if (session.mode == Mode::kTraining && menu.page == PausePage::kMain)
        centred(c, m,
                (menu_button_name(session.human, false) + ": HIDE   " +
                 menu_button_name(session.human, true) + ": RESET POSITIONS")
                    .c_str(),
                440, 0.25f, kGrey);
}

void pause_menu(const Ctx& c, Memory& m, std::uint32_t keys, int by) {
    auto& menu = session.pause;
    if (keys & kStart) {
        play(c, m, kConfirm);
        close(c, m);
        return;
    }
    if (menu.moves) {
        const auto mouse = pointed();
        move_list(c, m, keys | mouse.keys, mouse.wheel);
        return;
    }
    if (!menu.hidden)
        keys |= follow_pointer(c, m, menu.cursor);
    if (keys & kHideKey)
        menu.hidden ^= 1;
    if (menu.hidden)
        return;
    if (keys & kResetKey && session.mode == Mode::kTraining) {
        reset_training(c, m);
        close(c, m);
        play(c, m, kConfirm);
        return;
    }
    const auto& p = page();
    if (keys & (kUp | kDown)) {
        do menu.cursor = (menu.cursor + (keys & kUp ? p.count - 1 : 1)) % p.count;
        while (!applies(menu.cursor));
        play(c, m, kMove);
    }
    const auto* s = setting_at(menu.cursor);
    if (s && keys & (kLeft | kRight)) {
        auto& v = session.training.*s->value;
        v = (v + (keys & kLeft ? s->count - 1 : 1)) % s->count;
        play(c, m, kMove);
    }
    if (keys & kBackKey) {
        play(c, m, kDenied);
        go_back(c, m);
        if (!menu.open)
            return;
    } else if (keys & kConfirmKey && !s) {
        if (!choose(c, m, p.labels[static_cast<std::size_t>(menu.cursor)], by))
            return;
        if (menu.moves) {
            move_list(c, m, 0);
            return;
        }
    }
    draw_menu(c, m);
}

// Each controller is kept twice: as read, which menus use, and 316 bytes on as the fighters see it.
// Both: +4 held, +12 newly pressed, +22 position in the four frames of presses at +24.
std::uint32_t fighter_pad(int p) {
    return pad(p) + 316;
}
void hide_start(Memory& m, int p) {
    for (const std::uint32_t at : {4u, 12u, 24u, 28u, 32u, 36u})
        m.write32(fighter_pad(p) + at, m.read32(fighter_pad(p) + at) & ~kStart);
}
void press_start(Memory& m, int p) {
    const auto last = (m.read16(fighter_pad(p) + 22) + 3u) & 3;
    for (const std::uint32_t at : {4u, 12u, 24u + 4 * last})
        m.write32(fighter_pad(p) + at, m.read32(fighter_pad(p) + at) | kStart);
}

}  // namespace

// Start is the taunt button on the arcade, and a taunt fills the other side's gauges. Here Start
// pauses, so PROVOKE of KEY CONFIG taunts instead. Select does too, unless it is
// running the training recorder. This has to happen
// where the controllers are read: the fighters look at them before the fight update runs.
bool native::read_controllers(Ctx& c, Memory& m) {
    constexpr std::uint32_t kReadControllers = 0x8c0121a8;
    static bool inside = false;
    if (inside || !console_edition || scene(m) != kFight || !is_ram(game(m)))
        return false;
    inside = true;
    if (const auto entry = dream::sh4::find_function(kReadControllers, &m))
        entry(c, m);
    inside = false;
    for (int p = 0; p < 2; ++p) {
        const auto n = static_cast<std::size_t>(p);
        const bool coin = coin_switches() >> p & 1;
        const auto extra = extra_buttons() >> (3 * p) & 7;
        const bool taunt = (extra & ~session.extra_held[n] & 1) ||
                           (coin && !session.coin[n] && !recorder_listens());
        session.coin[n] = coin;
        session.extra_held[n] = extra;
        if (player_state(m, p) != kPlaying)
            continue;  // Start still joins the game
        hide_start(m, p);
        if (taunt && !session.pause.open)
            press_start(m, p);
    }
    return true;
}

// Runs before the arcade's own fight update.
bool native::fight_update(Ctx& c, Memory& m) {
    ++fight_updates;
    if (is_ram(game(m)) && fighters_ready(m) && !session.pause.open)
        test_moves(c, m);
    if (!console_edition || !is_ram(game(m)))
        return false;
    if (session.dev_asked && fighters_ready(m)) {  // the title opens it
        if (!session.dev_leaving)
            leave_fight(c, m, kTitle);
        session.dev_leaving = 1;
        return false;
    }
    session.dev_leaving = 0;
    if (session.dev_menu) {
        if (fighters_ready(m))
            dev_fight(c, m);
        return false;
    }
    const bool demo = player_state(m, 0) != kPlaying && player_state(m, 1) != kPlaying;
    if (demo || !fighters_ready(m)) {
        session.pause = {};
        return false;
    }

    // On the PS2 it takes the place of the pause menu.
    if (session.pause.open && session.key_open) {
        session.raw_keys = {pressed(m, 0), pressed(m, 1)};
        if (!key_config(c, m, kKeyDepth, false))
            save_options();
        for (int p = 0; p < 2; ++p) {
            menu_keys(m, p);  // the button that closed it is not also for the menu
            for (std::uint32_t at = 8; at < 36; at += 4) m.write32(pad(p) + at, 0);
        }
        return false;
    }

    std::uint32_t keys = 0;
    int by = session.pause.side;
    for (int p = 0; p < 2; ++p) {
        if (player_state(m, p) != kPlaying || (session.picks_both() && p != session.human))
            continue;
        const auto k = session.pause.open ? menu_keys(m, p) | repeating(m, p) : pressed(m, p);
        if (session.pause.open) {
            keys |= k;
            if (k & kConfirmKey)
                by = p;
            for (std::uint32_t at = 8; at < 36; at += 4) m.write32(pad(p) + at, 0);
        } else if (k & kStart && round_live(m)) {  // announcements ignore the engine's pause
            session.pause = {};
            session.pause.open = 1;
            play(c, m, kConfirm);
        }
    }
    if (session.mode == Mode::kTraining)
        show_hitboxes(c, m);
    else if (!session.pause.open)
        cheat_frame(c, m);
    if (session.pause.open)
        pause_menu(c, m, keys, by);
    else if (session.mode == Mode::kTraining)
        training_frame(c, m);
    else if (session.mode == Mode::kSurvival)
        survival_frame(m);
    else if (session.mode == Mode::kHistory)
        history_frame(c, m);
    return false;
}

// The stage, the score and "PUSH START" are drawn after the pause menu, over its dark sheet. They
// get the sheet's shade here. Our own texts come with a return address of their own.
bool native::draw_text(Ctx& c, Memory&) {
    constexpr std::uint32_t kOurs = 0x8cffff02;
    if (console_edition && session.pause.open && !session.pause.hidden && c.pr != kOurs &&
        c.r[6] == kWhite)
        c.r[6] = session.key_open ? 0xff404040u : 0xff606060u;
    return false;
}

// The fight update clears the engine's pause flag every frame.
bool native::set_pause(Ctx& c, Memory&) {
    if (console_edition && session.pause.open)
        c.r[4] = 1;
    return false;
}

}  // namespace hnk
