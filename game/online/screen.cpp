// VS ONLINE: ours, in the look of the PS2's Option pages. One player hosts and gets a code, the
// other types it. The network belongs to the host program (boot/online.h).
#include "game/online/screen.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "boot/online.h"
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"

namespace hnk {

using namespace engine;
using dream::boot::online;
using dream::boot::OnlineRequest;
using dream::boot::OnlineState;

namespace {

enum Page { kClosed, kStartPage, kRoom, kCode, kName };
enum Picture { kHeading = 215, kHostRow, kCodeRow, kStartRow, kCopyRow, kNameRow, kExitRow = 19 };

constexpr float kText = 35.3f;
constexpr std::uint32_t kQuiet = 0xffb0b0b0u;
constexpr int kMostGames = 3;
constexpr std::size_t kLongest = 21, kLongestName = 10;  // an address with its port
constexpr std::string_view kNameLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789- ";

std::string typed;  // on the way to being a code; no part of the game

void line(const Ctx& c, Memory& m, int picture, float y, bool on, int number) {
    pointer_line(number, 46, y - 6, 420, y + 32);
    draw_picture(c, m, picture_key(kOptionArt, picture, on ? 9 : 10), 56, y, kText);
}
void middle(const Ctx& c, Memory& m, const std::string& s, float y, std::uint32_t colour = kWhite) {
    draw_small(c, m, s.c_str(), (640 - small_width(s.c_str())) / 2, y, kText, colour);
}

// The letters of a code: the large lettering has these.
constexpr std::string_view kLetters = "ABCDEFGHIKLMNOPRSTUVWXY";
// In the middle of x.
void code_letter(const Ctx& c, Memory& m, char ch, float x, float y, float scale) {
    if (const auto p = menu_letter(ch, 9)) {
        const auto w = static_cast<float>(p->w), h = static_cast<float>(p->h);
        draw_part(c, m, *p, {0, 0, w, h}, {x - w * scale / 2, y, x + w * scale / 2, y + h * scale},
                  kText, kWhite, true);
    }
}

// A code on its plate, in groups of four. `slots` shows where letters are still to come.
constexpr std::size_t kGroup = 4;
void code_plate(const Ctx& c, Memory& m, const std::string& code, std::size_t slots, float y,
                bool typing) {
    std::string letters;
    for (const char ch : code)
        if (ch != '-' && ch != ' ')
            letters += ch;
    slots = std::max(slots, letters.size());
    constexpr float kTall = 64, kGap = 20;
    const float pitch = slots > 2 * kGroup ? 38.0f : 46.0f,
                scale = slots > 2 * kGroup ? 1.5f : 1.8f;
    const float width = pitch * static_cast<float>(slots) +
                        kGap * static_cast<float>((slots + kGroup - 1) / kGroup - 1);
    const float left = 320 - width / 2, plate = left - 18;
    rectangle(c, m, plate, y, 640 - plate, y + kTall, kText + 0.03f, 0xb0100404u);
    for (const float edge : {y, y + kTall - 2})
        rectangle(c, m, plate, edge, 640 - plate, edge + 2, kText + 0.02f, 0xffa01810u);
    for (std::size_t i = 0; i < slots; ++i) {
        const float x =
            left + pitch * (static_cast<float>(i) + 0.5f) + kGap * static_cast<float>(i / kGroup);
        if (i < letters.size())
            code_letter(c, m, letters[i], x, y + (kTall - 24 * scale) / 2, scale);
        if (!typing)
            continue;
        const bool now = i + 1 == std::max<std::size_t>(letters.size(), 1);
        if (!now || session.online_clock / 15 % 2 == 0)
            rectangle(c, m, x - pitch * 0.36f, y + kTall - 9, x + pitch * 0.36f, y + kTall - 6,
                      kText,
                      now                  ? kWhite
                      : i < letters.size() ? 0xffa01810u
                                           : 0xff505050u);
    }
}

// Names and addresses, in the slanted font of the PS2's results: 16 characters a row from space on.
constexpr float kCell = 26, kSlantedStep = 15;
float slanted_width(const std::string& s, float scale) {
    return kSlantedStep * scale * static_cast<float>(s.size());
}
void slanted(const Ctx& c, Memory& m, const std::string& s, float y, float scale) {
    const auto* p = find_picture(picture_key(kOptionArt, 201));
    if (!p)
        return;
    float x = (640 - slanted_width(s, scale)) / 2;
    for (const char ch : s) {
        const int n = ch - ' ';
        const float u = kCell * static_cast<float>(n % 16), v = kCell * static_cast<float>(n / 16);
        draw_part(c, m, *p, {u, v, u + kCell, v + kCell},
                  {x, y, x + kCell * scale, y + kCell * scale}, kText, kWhite, true);
        x += kSlantedStep * scale;
    }
}

// The login name, or PLAYER and four digits: nobody's choice, so typing starts from nothing.
bool is_placeholder(const std::string& name) {
    return name == login_name() || (name.size() == 10 && name.starts_with("PLAYER") &&
                                    name.find_first_not_of("0123456789", 6) == name.npos);
}

void turn_page(int page) {
    session.online_page = page;
    session.online_row = 0;
    session.online_clock = 0;
    online.typing = page == kCode || page == kName;
    online.search = page == kStartPage;
    online.take_typed();
}

int move(const Ctx& c, Memory& m, std::uint32_t& keys, int count) {
    auto& row = session.online_row;
    keys |= follow_pointer(c, m, row);
    row = std::min(row, count - 1);
    if (keys & (kUp | kDown)) {
        row = (row + (keys & kDown ? 1 : count - 1)) % count;
        play(c, m, kMove);
    }
    return row;
}

bool start_page(const Ctx& c, Memory& m, std::uint32_t keys, const dream::boot::OnlineView& v) {
    const int games = std::min(kMostGames, static_cast<int>(v.games.size()));
    // EXIT stays chosen when a game comes or goes above it.
    if (session.online_row == 3 + session.online_games)
        session.online_row = 3 + games;
    session.online_games = games;
    const int count = 4 + games, row = move(c, m, keys, count);
    if (keys & kSecond || (keys & (kAttack | kStart) && row == count - 1)) {
        play(c, m, kDenied);
        turn_page(kClosed);
        return false;
    }
    if (keys & (kAttack | kStart)) {
        play(c, m, kConfirm);
        if (row == 2) {
            typed = is_placeholder(online_name()) ? std::string{} : online_name();
            turn_page(kName);
        } else if (row == 1) {
            typed.clear();
            turn_page(kCode);
        } else {
            if (row == 0)
                online.ask(OnlineRequest::kHost, online_name(), {}, online_rules());
            else
                online.ask(OnlineRequest::kJoin, online_name(),
                           v.games[static_cast<std::size_t>(row - 3)].address);
            turn_page(kRoom);
        }
        return true;
    }
    line(c, m, kHostRow, 120, row == 0, 0);
    line(c, m, kCodeRow, 160, row == 1, 1);
    for (int i = 0; i < games; ++i) {
        const float y = 240.0f + 40.0f * static_cast<float>(i);
        const bool on = row == 3 + i;
        pointer_line(3 + i, 56, y, 584, y + 28);
        rectangle(c, m, 56, y + 2, 584, y + 24, kText + 0.03f, on ? 0x90d00000u : 0x50600000u);
        const auto& who = v.games[static_cast<std::size_t>(i)].name;
        const auto name = who.empty() ? std::string("Join the game on this network")
                                      : "Join " + who + " on this network";
        draw_small(c, m, name.c_str(), 68, y + 5, kText, on ? kWhite : kQuiet);
    }
    line(c, m, kNameRow, 200, row == 2, 2);
    draw_small(c, m, online_name().c_str(), 180, 205, kText);
    line(c, m, kExitRow, 240.0f + 40.0f * static_cast<float>(games), row == count - 1, count - 1);
    if (!v.notice.empty())
        middle(c, m, v.notice, 420);
    else if (games == 0)
        middle(c, m, "Games on this network show up here by themselves", 420, kQuiet);
    return true;
}

// The code, or the player's name.
void typing_page(const Ctx& c, Memory& m, std::uint32_t keys) {
    const bool naming = session.online_page == kName;
    const auto letters = naming ? kNameLetters : kLetters;
    const auto longest = naming ? kLongestName : kLongest;
    // Only an address, which has a point early on, is longer than a code. The dash of a code is not
    // kept: the plate has a gap there.
    const auto address = [&] { return typed.find('.') != typed.npos; };
    const auto full = [&] { return !naming && !address() && typed.size() >= 2 * kGroup; };
    auto written = online.take_typed();
    static const char* script = std::getenv("HNK_TYPE");  // for tests: as if it was typed
    if (script)
        written = std::exchange(script, nullptr);
    for (const char ch : written) {
        if (ch == '\x1b') {
            keys |= kSecond;
        } else if (ch == '\r') {
            keys |= kStart;
        } else if (ch == '\b') {
            if (!typed.empty())
                typed.pop_back();
        } else if (typed.size() < longest && !full()) {
            const char up = ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 32) : ch;
            const bool of_address = (up >= '0' && up <= '9') || up == '.' || up == ':';
            if (naming || !address() ? letters.find(up) != letters.npos || (!naming && of_address)
                                     : of_address)
                typed += up;
        }
    }
    if (test_trace && !written.empty())
        std::fprintf(stderr, "typed: %s\n", typed.c_str());
    keys |= pointed().keys;  // what is typed is taken with a click on it
    pointer_line(0, 60, 160, 580, 270, kStart);
    // With a controller: up and down turn the last letter, right goes on, left takes it back.
    if (keys & (kUp | kDown)) {
        if (typed.empty())
            typed = keys & kUp ? letters.back() : letters.front();
        else if (const auto at = letters.find(typed.back()); at != letters.npos)
            typed.back() = letters[(at + (keys & kDown ? 1 : letters.size() - 1)) % letters.size()];
        play(c, m, kMove);
    } else if (keys & kRight && !typed.empty() && typed.size() < longest && !full()) {
        typed += letters.front();
        play(c, m, kMove);
    } else if (keys & kLeft && !typed.empty()) {
        typed.pop_back();
        play(c, m, kMove);
    }
    if (keys & kSecond) {
        play(c, m, kDenied);
        turn_page(kStartPage);
        return;
    }
    if (naming && keys & (kAttack | kStart)) {
        play(c, m, kConfirm);
        const auto last = typed.find_last_not_of(' ');
        if (last != typed.npos)
            set_online_name(typed.substr(0, last + 1));
        turn_page(kStartPage);
        return;
    }
    if (keys & (kAttack | kStart) && !typed.empty()) {
        play(c, m, kConfirm);
        online.ask(OnlineRequest::kJoin, online_name(), typed);
        turn_page(kRoom);
        return;
    }
    middle(c, m, naming ? "Type your name" : "Type the code of the player who hosts", 140);
    if (naming && typed.empty())
        middle(c, m, online_name(), 208, kQuiet);
    if (!naming && typed.find_first_of("0123456789.:") == typed.npos) {
        code_plate(c, m, typed, 2 * kGroup, 182, true);
    } else {
        const float scale = typed.size() > 15 ? 1.5f : 2.0f, width = slanted_width(typed, scale);
        slanted(c, m, typed, 182, scale);
        if (session.online_clock / 15 % 2 == 0)
            rectangle(c, m, 320 + width / 2 + 4, 182 + 22 * scale, 320 + width / 2 + 20,
                      182 + 22 * scale + 3, kText, kWhite);
    }
    middle(
        c, m,
        naming ? "Keyboard  type - then Enter" : "Keyboard  type or paste with Ctrl V - then Enter",
        300, kQuiet);
    middle(c, m, "Controller  up and down change the letter", 332, kQuiet);
    middle(c, m, "right adds one - left takes it back", 354, kQuiet);
}

void room_page(const Ctx& c, Memory& m, std::uint32_t keys, const dream::boot::OnlineView& v) {
    if (v.state == OnlineState::kFailed ||
        (v.state == OnlineState::kOff && session.online_clock > 20)) {
        play(c, m, kDenied);
        turn_page(kStartPage);
        return;
    }
    const bool together = v.state == OnlineState::kTogether, host = v.host;
    std::vector<int> rows;
    if (host && together)
        rows.push_back(kStartRow);
    if (host && !together && !v.code.empty())
        rows.push_back(kCopyRow);
    if (v.state != OnlineState::kStarting)
        rows.push_back(kExitRow);
    const int row = rows.empty() ? 0 : move(c, m, keys, static_cast<int>(rows.size()));
    const int chosen = rows.empty() ? 0 : rows[static_cast<std::size_t>(row)];
    if (keys & kSecond || (keys & (kAttack | kStart) && chosen == kExitRow)) {
        play(c, m, kDenied);
        online.ask(OnlineRequest::kLeave);
        turn_page(kStartPage);
        return;
    }
    if (keys & (kAttack | kStart) && chosen) {
        play(c, m, kConfirm);
        online.ask(chosen == kStartRow ? OnlineRequest::kStart : OnlineRequest::kCopyCode);
        session.online_copied = chosen == kCopyRow ? 60 : 0;
    }
    if (host && !v.code.empty()) {
        middle(c, m, "Give this code to the other player", 124);
        code_plate(c, m, v.code, 0, 150, false);
    }
    if (host && !v.router.empty())
        middle(c, m, v.router, v.code.empty() ? 150.0f : 224.0f, kQuiet);
    const std::string dots(static_cast<std::size_t>(session.online_clock / 20 % 4), '-');
    const auto& other = v.names[host ? 1 : 0];
    std::string now;
    if (v.state == OnlineState::kStarting)
        now = "Starting";
    else if (together)
        now = host ? (other.empty() ? "The other player" : other) + " is here"
                   : "Connected to " + (other.empty() ? "the host" : other) +
                         " - the host starts the match";
    else
        now = host ? "Waiting for the other player" : "Calling the host";
    if (session.online_copied > 0) {
        --session.online_copied;
        now = "Copied";
    }
    middle(c, m, now, 252);
    if (together && v.ping >= 0)
        middle(c, m, std::to_string(v.ping) + " ms", 274, kQuiet);
    else if (!together)
        middle(c, m, dots, 274, kQuiet);
    if (host)
        middle(c, m, "Both play by your game options", 420, kQuiet);
    for (std::size_t i = 0; i < rows.size(); ++i)
        line(c, m, rows[i], 316.0f + 40.0f * static_cast<float>(i), static_cast<int>(i) == row,
             static_cast<int>(i));
}

// HNK_ONLINE="state host code ping": the host program's answers, for pictures without a network.
dream::boot::OnlineView look() {
    static const char* script = std::getenv("HNK_ONLINE");
    auto v = online.view();
    if (script) {
        v.state = static_cast<OnlineState>(script[0] - '0');
        v.host = script[2] == '1';
        v.code = v.host ? "KRMT-BXAV" : "";
        v.ping = 24;
        v.games = {{"", "JOE"}};
        v.names[0] = "JOE";
        v.names[1] = "JACK";
    }
    return v;
}

}  // namespace

bool online_available() {
    return online.available;
}

void open_online() {
    turn_page(kStartPage);
}

bool online_screen(const Ctx& c, Memory& m, std::uint32_t keys) {
    ++session.online_clock;
    const auto v = look();
    draw_option_page(c, m, kHeading);
    switch (session.online_page) {
        case kStartPage:
            return start_page(c, m, keys, v);
        case kCode:
        case kName:
            typing_page(c, m, keys);
            return true;
        default:
            room_page(c, m, keys, v);
            return true;
    }
}

}  // namespace hnk
