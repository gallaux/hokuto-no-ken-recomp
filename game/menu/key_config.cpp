// KEY CONFIG: a rebuild of the PS2's (SLPM_666.60 0x2b5e30 to 0x2b7a50), from Option and from
// pause.
//
// Both players work on it at once, each on their own half, or on the other's: left and right go
// there. A button pressed on a line takes that line, and changes places with the button that had
// it. The PS2 looks every button up in this table before the fight sees it (0x28fdb0); here the
// host does (dream::boot::pad_roles).
//
// Ours also takes keys, and shows the buttons of the device a player really has. TYPE stands where
// the PS2 has ANALOG, which made the left stick give directions: here it always does. START and
// SELECT are ours as well: on a controller they are what they are, on the keyboard they can change.
#include "game/menu/key_config.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <ranges>
#include <sstream>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef DREAM_WITH_RENDERER
#include "dream/render/window.h"
#endif

#include "game/menu/options.h"
#include "game/menu/pad_setup.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/online/match.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;
using dream::boot::PadKind;

namespace {

// J K U I L O, N and M for the recorder. On the number pad for player 2.
constexpr ButtonLayout kPlayer1{.keys = {13, 14, 24, 12, 15, 18, 0, 0, 0, 0, 17, 16}};
constexpr ButtonLayout kPlayer2{.keys = {89, 90, 92, 93, 91, 94, 0, 0, 0, 0, 95, 96}};

}  // namespace

std::array<ButtonLayout, 2> layouts{kPlayer1, kPlayer2};

namespace {

enum Line { kTypeLine = 12, kStartLine, kSelectLine, kSetup, kDefault, kExit, kLines };
// TYPE is at the top of the screen: rows from there down, and the line each one is.
constexpr int row_of(int line) {
    return line == kTypeLine ? 0 : line < kTypeLine ? line + 1 : line;
}
constexpr int line_at(int row) {
    return row == 0 ? static_cast<int>(kTypeLine) : row <= kTypeLine ? row - 1 : row;
}
constexpr int kButtonLines = ButtonLayout::kLines;
// Bottom and right button of the pad, by their number in the table.
constexpr unsigned kBottom = 1u << 2, kRightSide = 1u << 3;

// Bits of dream::boot::pad_roles for each line: P, HP, K, HK, S, PROVOKE, the four pairs, REC and
// PLAY MEMORY.
constexpr std::array<std::uint8_t, kButtonLines> kRoles{1, 2, 8, 16, 4, 32, 3, 24, 9, 18, 64, 128};

ButtonLayout& layout_of(int p) {
    return layouts[static_cast<std::size_t>(p)];
}

// What the player has in hand. HNK_PAD_KIND stands in for it in tests.
PadKind detected(int p) {
    static const char* kind = std::getenv("HNK_PAD_KIND");
    return kind ? static_cast<PadKind>(std::atoi(kind)) : static_cast<PadKind>(pad_kind(p));
}

// Whose buttons to show: a gamepad can be told to pass for another.
PadKind shown(int p) {
    const auto found = detected(p);
    if (session.online)
        return found;
    if (found == PadKind::kKeyboard || layout_of(p).type == kKeyboard)
        return PadKind::kKeyboard;
    return layout_of(p).type == kAuto ? found : static_cast<PadKind>(layout_of(p).type);
}

// HNK_PADS="0sq@10,1l1@40,0k20@90": buttons and keys for tests: player, name or k and scancode,
// frame since the screen opened.
struct Scripted {
    unsigned buttons = 0;
    int key = 0;
};
Scripted scripted(int player) {
    static const char* script = std::getenv("HNK_PADS");
    Scripted now;
    if (!script)
        return now;
    static constexpr std::array kNames{"sq", "tri", "cro", "cir", "r1", "r2", "l1", "l2"};
    std::istringstream all(script);
    std::string one;
    while (std::getline(all, one, ',')) {
        const auto at = one.find('@');
        if (at == std::string::npos || one[0] - '0' != player)
            continue;
        const int start = std::atoi(one.c_str() + at + 1), frame = session.key_frames;
        if (one[1] == 'k' && frame == start)
            now.key = std::atoi(one.c_str() + 2);
        for (unsigned b = 0; b < kNames.size(); ++b)
            if (one.compare(1, at - 1, kNames[b]) == 0 && frame >= start && frame < start + 4)
                now.buttons |= 1u << b;
    }
    return now;
}

unsigned held_buttons(int player) {
    return (dream::boot::pad_buttons.load() >> (8 * player) & 0xff) | scripted(player).buttons;
}

void assign(ButtonLayout& layout, unsigned button, int line) {
    const auto to = static_cast<std::uint8_t>(line);
    for (auto& other : layout.pad)
        if (other == to)
            other = layout.pad[button];
    layout.pad[button] = to;
}

void assign_key(int p, int key, int line) {
    auto& keys = layout_of(p).keys;
    for (auto& other : keys)
        if (other == key)
            other = keys[static_cast<std::size_t>(line)];
    keys[static_cast<std::size_t>(line)] = static_cast<std::uint16_t>(key);
}

// A key somebody just pressed, for the half it is meant for.
int key_for(int p) {
    for (int who = 0; who < 2; ++who)
        if (const int key = scripted(who).key;
            key && session.key_side[static_cast<std::size_t>(who)] == p)
            return key;
    const auto typed = dream::boot::typed_key.load();
    if (typed == session.key_typed || shown(p) != PadKind::kKeyboard)
        return 0;
    const int key = static_cast<int>(typed & 0xffff);
    if (shown(1 - p) == PadKind::kKeyboard) {
        // Two on one keyboard: their own keys, and new ones for the half somebody moved on last.
        const auto has = [&](int who) {
            return std::ranges::count(layout_of(who).keys, static_cast<std::uint16_t>(key)) != 0;
        };
        if (has(1 - p) || (!has(p) && session.key_last != p))
            return 0;
    }
    return key;
}

// Start and Select on the keyboard are the host's, like the directions.
void assign_start(int p, int line, int key) {
    for (auto& layout : layouts)
        std::ranges::replace(layout.keys, static_cast<std::uint16_t>(key), std::uint16_t{0});
    dream::boot::start_asked[static_cast<std::size_t>(p)]
                            [static_cast<std::size_t>(line - kStartLine)] = key;
}

// PS2 0x2b6400, one player. True when that player leaves the screen.
bool control(const Ctx& c, Memory& m, int who, unsigned pressed_now, bool clicked) {
    auto& side = session.key_side[static_cast<std::size_t>(who)];
    auto& row = session.key_line[static_cast<std::size_t>(side)];
    const auto keys = session.raw_keys[static_cast<std::size_t>(who)];
    const auto steps = (keys & kDirections) | repeating(m, who);
    if (steps & (kUp | kDown)) {
        row = (row + (steps & kDown ? 1 : kLines - 1)) % kLines;
        session.key_last = side;
        play(c, m, kMove);
    } else if (keys & (kLeft | kRight)) {
        if (line_at(row) == kTypeLine) {
            auto& type = layout_of(side).type;
            type = (type + (keys & kRight ? 1 : kTypes - 1)) % kTypes;
            play(c, m, kMove);
        } else if (const int to = keys & kRight ? 1 : 0; to != side && !session.online) {
            session.key_line[static_cast<std::size_t>(to)] = row;
            session.key_last = side = to;
            play(c, m, kMove);
            return false;
        }
    }
    const int p = side, line = line_at(row);
    auto& layout = layout_of(p);
    const bool keyboard = shown(who) == PadKind::kKeyboard && keys & kAttack;
    const bool accept = clicked || keyboard || pressed_now & (kBottom | kRightSide);
    if (line == kSetup && accept) {
        // The directions of the keyboard have a page of the host's. A controller, or one waiting to
        // be known, is asked for its buttons.
        if (shown(p) == PadKind::kKeyboard && !dream::boot::controller_setup.unknown)
            dream::boot::request_controls = true;
        else
            open_pad_setup();
        play(c, m, kConfirm);
    } else if (line == kDefault && accept) {
        constexpr int kOne = 30, kFive = 34;  // the keys 1 and 5, or 2 and 6
        layout = p ? kPlayer2 : kPlayer1;
        assign_start(p, kStartLine, kOne + p);
        assign_start(p, kSelectLine, kFive + p);
        play(c, m, kReset);
    } else if (line == kExit && accept) {
        return true;
    } else if (pressed_now) {
        if (line < kButtonLines && shown(p) != PadKind::kKeyboard)
            assign(layout, static_cast<unsigned>(std::countr_zero(pressed_now)), line);
        play(c, m, kMove);
    }
    return (keys & kStart) != 0;
}

// The line chosen on a half takes the key that was pressed.
void take_key(const Ctx& c, Memory& m, int p) {
    const int line = line_at(session.key_line[static_cast<std::size_t>(p)]), key = key_for(p);
    if (!key || (session.key_side[0] != p && session.key_side[1] != p) || line >= kSetup)
        return;
    if (line < kButtonLines)
        assign_key(p, key, line);
    else if (line == kStartLine || line == kSelectLine)
        assign_start(p, line, key);
    play(c, m, kMove);
}

// The album turns chapters and zooms with the shoulder buttons.
std::uint32_t shoulder_keys(unsigned buttons) {
    return (buttons & 1u << 4 ? kFourth : 0u) | (buttons & 1u << 6 ? kFifth : 0u);
}

std::string key_name(int scancode) {
    std::string name;
#ifdef DREAM_WITH_RENDERER
    name = dream::render::Window::key_name(scancode);
#endif
    constexpr std::array<std::pair<const char*, const char*>, 11> kSigns{{{";", "SEMI"},
                                                                          {",", "COMMA"},
                                                                          {".", "PERIOD"},
                                                                          {"/", "SLASH"},
                                                                          {"'", "QUOTE"},
                                                                          {"[", "L BRACK"},
                                                                          {"]", "R BRACK"},
                                                                          {"-", "MINUS"},
                                                                          {"=", "EQUALS"},
                                                                          {"\\", "B SLASH"},
                                                                          {"`", "GRAVE"}}};
    for (const auto& [sign, word] : kSigns)
        if (name == sign)
            return word;
    if (name.starts_with("Keypad "))
        name = "NUM " + name.substr(7);
    else if (name.starts_with("Left ") || name.starts_with("Right "))
        name = name.substr(0, 1) + " " + name.substr(name.find(' ') + 1);
    for (auto& ch : name)
        if (ch >= 'a' && ch <= 'z')
            ch = static_cast<char>(ch - 32);
    return name.substr(0, 8);
}

// "BUTTON 5" or "AXIS 3", for a controller without letters.
std::string numbered(int p, std::size_t button) {
    auto name =
        dream::boot::unpack_text(dream::boot::pad_numbers[static_cast<std::size_t>(p)][button]);
    if (std::getenv("HNK_PAD_KIND"))
        name = std::to_string(button + 1);
    if (name.empty())
        return "NONE";
    return name[0] >= '0' && name[0] <= '9' ? "BUTTON " + name : name;
}

// What Start (0) and Select (1) are on the device a player has.
std::string start_name(int p, std::size_t which) {
    const auto n = static_cast<std::size_t>(p);
    if (shown(p) == PadKind::kKeyboard)
        return key_name(dream::boot::start_keys[n][which]);
    auto name = dream::boot::unpack_text(dream::boot::start_names[n][which]);
    for (auto& ch : name)
        if (ch >= 'a' && ch <= 'z')
            ch = static_cast<char>(ch - 32);
    if (name == "+" || name == "-")
        return name == "+" ? "PLUS" : "MINUS";
    return !name.empty() ? name : which ? "SELECT" : "START";
}

void draw(const Ctx& c, Memory& m, float depth, bool clear_text) {
    const auto at = [&](int picture, int palette, float x, float y, float near) {
        draw_picture(c, m, picture_key(kKeyArt, picture, palette), x, y, depth - near);
    };
    rectangle(c, m, kSideLeft, 0, kSideRight, 480, depth, 0xc0000000u);
    at(0, 0, 0, 5, 0.1f);
    if (const auto* bar = find_picture(picture_key(kKeyArt, 0)); bar && scene(m) == kFight) {
        // On to the sides of a fight in widescreen.
        const auto h = static_cast<float>(bar->h);
        draw_part(c, m, *bar, {107, 0, 0, h}, {-107, 5, 0, 5 + h}, depth - 0.1f);
        draw_part(c, m, *bar, {640, 0, 533, h}, {640, 5, 747, 5 + h}, depth - 0.1f);
    }
    at(1, 1, 10, 15, 0.2f);
    const auto line_y = [](int i) { return 108.0f + 20.0f * static_cast<float>(row_of(i)); };
    for (int p = 0; p < 2; ++p) {
        const auto& layout = layout_of(p);
        const int row = line_at(session.key_line[static_cast<std::size_t>(p)]);
        const float x = p ? 320.0f : 0.0f;
        const bool worked = session.key_side[0] == p || session.key_side[1] == p;
        for (int i = 0; i < kLines; ++i)
            at(i == kTypeLine     ? 60
               : i == kStartLine  ? 65
               : i == kSelectLine ? 66
               : i == kSetup      ? 67
               : i > kSetup       ? 15 + i - kDefault
                                  : 2 + i,
               i == row && worked ? 2
               : clear_text       ? 40
                                  : 3,
               x + 20, line_y(i), 0.1f);
        for (int row_at = 0; row_at < kLines; ++row_at) {
            const float y = 108.0f + 20.0f * static_cast<float>(row_at);
            pointer_line(p * kLines + row_at, x + 8, y, x + 318, y + 20);
        }
        const auto kind = shown(p);
        if (kind == PadKind::kKeyboard) {
            for (int i = 0; i < kButtonLines; ++i)
                draw_small(c, m, key_name(layout.keys[static_cast<std::size_t>(i)]).c_str(),
                           x + 222, line_y(i) + 2, depth - 0.1f);
        } else if (kind == PadKind::kNumbered) {
            for (std::size_t b = 0; b < layout.pad.size(); ++b)
                draw_small(c, m, numbered(p, b).c_str(), x + 222, line_y(layout.pad[b]) + 2,
                           depth - 0.1f);
        } else {
            const int first = kind == PadKind::kXbox ? 40 : kind == PadKind::kSwitch ? 48 : 17;
            for (int b = 0; b < 8; ++b)
                at(first + b, kind == PadKind::kPlayStation ? 4 : 0, x + 220,
                   line_y(layout.pad[static_cast<std::size_t>(b)]), 0.1f);
        }
        for (std::size_t i = 0; i < 2; ++i)
            draw_small(c, m, start_name(p, i).c_str(), x + 222,
                       line_y(kStartLine + static_cast<int>(i)) + 2, depth - 0.1f);
        constexpr std::array kTypeNames{"AUTO", "XBOX", "PS", "SWITCH", "KEYBOARD"};
        constexpr std::array kFound{"KEYBOARD", "XBOX", "PLAYSTATION", "SWITCH", "GENERIC"};
        draw_small(c, m, kTypeNames[static_cast<std::size_t>(layout.type)], x + 222,
                   line_y(kTypeLine) + 2, depth - 0.1f,
                   row == kTypeLine && worked ? kWhite : 0xffb0b0b0u);
        at(27, 6, x + 60, 71, 0.1f);       // midway between the bar and TYPE
        at(28 + p, 7, x + 60, 69, 0.15f);  // 2 higher than the PS2 has it, in the middle
        draw_small(c, m, kFound[static_cast<std::size_t>(kind)], x + 168, 80, depth - 0.1f);
    }
}

}  // namespace

std::string layouts_text() {
    std::string text;
    for (int p = 0; p < 2; ++p) {
        const auto name = std::string(p ? "p2_" : "p1_");
        const auto list = [&](const char* what, const auto& values) {
            text += name + what + '=';
            for (const auto v : values) text += std::to_string(v) + ' ';
            text.back() = '\n';
        };
        list("buttons", layout_of(p).pad);
        list("keys", layout_of(p).keys);
        text += name + "type=" + std::to_string(layout_of(p).type) + '\n';
    }
    return text;
}

bool read_layouts(const std::string& key, const std::string& value) {
    if (!key.starts_with("p1_") && !key.starts_with("p2_"))
        return false;
    auto& layout = layout_of(key[1] - '1');
    std::istringstream in(value);
    // Nothing is taken from a list that is short, out of range or names something twice.
    const auto list = [&](auto& to, int count, bool gaps) {
        auto read = to;
        std::vector<int> seen;
        for (auto& v : read) {
            int n = -1;
            if (!(in >> n) || n < 0 || n >= count ||
                ((n || !gaps) && std::find(seen.begin(), seen.end(), n) != seen.end()))
                return;
            seen.push_back(n);
            v = static_cast<std::remove_reference_t<decltype(v)>>(n);
        }
        to = read;
    };
    if (key.ends_with("_buttons"))
        list(layout.pad, kButtonLines, false);
    else if (key.ends_with("_keys"))
        list(layout.keys, 512, true);  // 0 is no key
    else if (int type = -1; key.ends_with("_type") && in >> type && type >= 0 && type < kTypes)
        layout.type = type;
    return true;
}

void use_layouts() {
    std::vector<dream::boot::ButtonChange> asked;
    std::unique_lock lock(dream::boot::button_changes.mutex);  // until the host can see them
    asked.swap(dream::boot::button_changes.asked);
    for (const auto& a : asked) {
        if (a.line < 0 && a.pad)
            reset_buttons(a.player);
        else if (a.line < 0)
            layout_of(a.player).keys = (a.player ? kPlayer2 : kPlayer1).keys;
        else if (a.pad)
            assign(layout_of(a.player), static_cast<unsigned>(a.button), a.line);
        else if (a.button)
            assign_key(a.player, a.button, a.line);
        else
            layout_of(a.player).keys[static_cast<std::size_t>(a.line)] = 0;
        if (a.button && !a.pad)
            std::ranges::replace(layout_of(1 - a.player).keys, static_cast<std::uint16_t>(a.button),
                                 std::uint16_t{0});
    }
    if (!asked.empty())
        save_options();
    unsigned keyboard = 0;
    for (unsigned p = 0; p < 2; ++p) {
        std::uint64_t roles = 0;
        for (unsigned b = 0; b < 8; ++b)
            roles |= std::uint64_t{kRoles[layouts[p].pad[b]]} << (8 * b);
        dream::boot::pad_roles[p] = roles;
        for (unsigned i = 0; i < kRoles.size(); ++i)
            dream::boot::key_roles[p][i] =
                layouts[p].keys[i] | static_cast<std::uint32_t>(kRoles[i]) << 16;
        keyboard |= layouts[p].type == kKeyboard ? 1u << p : 0u;
    }
    if (!session.key_open)  // or a gamepad could turn past KEYBOARD and be cut off
        dream::boot::want_keyboard = keyboard;
    dream::boot::own_buttons = console_edition;
}

std::string menu_button_name(int p, bool top) {
    if (shown(p) == PadKind::kKeyboard)
        return button_name(p, top ? 3 : 2);
    if (shown(p) == PadKind::kNumbered)
        return numbered(p, top);
    constexpr std::array<std::array<const char*, 2>, 3> kNames{
        {{"X", "Y"}, {"SQUARE", "TRIANGLE"}, {"Y", "X"}}};
    return kNames[static_cast<std::size_t>(shown(p)) - 1][top];
}

std::string button_name(int p, int line) {
    const auto& layout = layout_of(p);
    if (shown(p) == PadKind::kKeyboard)
        return key_name(layout.keys[static_cast<std::size_t>(line)]);
    constexpr std::array<std::array<const char*, 8>, 3> kNames{
        {{"X", "Y", "A", "B", "RB", "RT", "LB", "LT"},
         {"SQUARE", "TRIANGLE", "CROSS", "CIRCLE", "R1", "R2", "L1", "L2"},
         {"Y", "X", "B", "A", "R", "ZR", "L", "ZL"}}};
    for (std::size_t b = 0; b < layout.pad.size(); ++b)
        if (layout.pad[b] == line)
            return shown(p) == PadKind::kNumbered
                       ? numbered(p, b)
                       : kNames[static_cast<std::size_t>(shown(p)) - 1][b];
    return {};
}

void reset_buttons(int p) {
    layout_of(p).pad = ButtonLayout{}.pad;
    layout_of(p).type = kAuto;
}

void open_key_config() {
    session.key_open = 1;
    session.key_frames = 0;
    session.key_line = {};
    session.key_typed = dream::boot::typed_key.load();
    session.key_last = 0;
    session.key_side = {0, 1};
    for (int p = 0; p < 2; ++p) session.key_held[static_cast<std::size_t>(p)] = held_buttons(p);
}

bool key_config(const Ctx& c, Memory& m, float depth, bool clear_text) {
    ++session.key_frames;
    if (pad_setup_screen(c, m, depth, false))
        return true;
    // Lines are numbered on through both halves. Player 1 has the mouse.
    const auto mouse = pointed();
    bool leave = (mouse.keys & kSecond) != 0;
    if (mouse.line >= 0) {
        const int side = mouse.line / kLines, row = mouse.line % kLines;
        auto& now = session.key_line[static_cast<std::size_t>(side)];
        if (std::exchange(session.key_side[0], side) != side || now != row)
            play(c, m, kMove);
        now = row;
        session.key_last = side;
        if (mouse.clicked && line_at(row) == kTypeLine)
            session.raw_keys[0] |= kRight;
    }
    for (int p = 0; p < 2; ++p) {
        const auto held = held_buttons(p);
        const auto before = std::exchange(session.key_held[static_cast<std::size_t>(p)], held);
        leave |= control(c, m, p, held & ~before, mouse.clicked && p == 0);
    }
    for (int p = 0; p < 2; ++p) take_key(c, m, p);
    session.key_typed = dream::boot::typed_key.load();
    if (leave) {
        session.key_open = 0;
        play(c, m, kConfirm);
        if (test_trace)
            std::fprintf(stderr, "key config\n%s", layouts_text().c_str());
        return false;
    }
    draw(c, m, depth, clear_text);
    return true;
}

std::uint32_t menu_keys(Memory& m, int p, bool shoulders) {
    auto keys = pressed(m, p);
    if (!console_edition || detected(p) == PadKind::kKeyboard)
        return keys;
    const auto held = pad_buttons() >> (8 * p) & 0xff;
    const auto fresh = held & ~std::exchange(session.menu_held[static_cast<std::size_t>(p)], held);
    // The left and top buttons keep the meaning they have on the PS2's menus.
    constexpr std::array<std::uint32_t, 4> kMeaning{kThird, kFourth, kAttack, kSecond};
    if (held || fresh)
        keys &= ~kAttacks;
    for (unsigned b = 0; b < kMeaning.size(); ++b)
        if (fresh >> b & 1)
            keys |= kMeaning[b];
    if (shoulders)
        keys |= shoulder_keys(fresh);
    return keys;
}

std::uint32_t menu_held(Memory& m, int p) {
    const auto keys = m.read32(pad(p) + 4);
    if (!console_edition || detected(p) == PadKind::kKeyboard)
        return keys;
    const auto held = pad_buttons() >> (8 * p) & 0xff;
    return held ? (keys & ~kAttacks) | shoulder_keys(held) : keys;
}

}  // namespace hnk
