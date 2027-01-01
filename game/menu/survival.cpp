// Survival, a PS2 mode: ten opponents in random order, one round each, on one life bar.
//
// Rules from SLPM_666.60: the order 0x1b4270, stages 0x1b4110, one round 0x1b5810, a 77-second
// clock 0x1b5b40, seconds turned into score 0x1b7500 (cases 1), the life carried over 0x203540,
// computer strength 0x13bb50. Result screen: 0x2a9a10, with positions and timings as there.
#include "game/menu/survival.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/menu/key_config.h"
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/ranking.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/native/native.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kClock = 584, kPhase = 460;
constexpr std::uint32_t kStageLine = 0x8c084788, kScoreLine = 0x8c0847c8;  // return addresses
constexpr int kFights = 10, kBestScore = 770;
constexpr std::string_view kLetters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.!-  ";

bool active() {
    return console_edition && session.mode == Mode::kSurvival;
}
int opponent() {
    const auto& s = session.survival;
    return s.order[static_cast<std::size_t>(std::clamp(s.wins, 0, kFights - 1))];
}

}  // namespace

void begin_survival(const Ctx& c, Memory& m) {
    auto& s = session.survival;
    s = {};
    for (int i = 0; i < kFights; ++i) s.order[static_cast<std::size_t>(i)] = i;
    for (int i = kFights - 1; i > 0; --i)
        std::swap(s.order[static_cast<std::size_t>(i)],
                  s.order[(call(c, m, kRandom) & 0xffff) % static_cast<std::uint32_t>(i + 1)]);
}

void survival_frame(Memory& m) {
    auto& s = session.survival;
    const int me = session.human;
    const auto mine = record(m, me), theirs = record(m, session.other());
    // For scripted tests: HNK_WEAK=n leaves the first n opponents one hit from defeat.
    static const char* weak = std::getenv("HNK_WEAK");
    if (weak && s.was_live && s.wins < std::atoi(weak) && half(m, theirs + 152) > 1) {
        m.write16(theirs + 152, 1);
        m.write16(theirs + 158, 1);
    }
    const bool live = round_live(m), decided = m.read32(game(m) + 28) & 0x10;
    if (!s.was_live) {
        if (s.life > 0) {
            m.write16(mine + 152, static_cast<std::uint16_t>(s.life));
            m.write16(mine + 158, static_cast<std::uint16_t>(s.life));
        }
        s.was_live = live && !decided;
        return;
    }
    s.life = std::max(0, half(m, mine + 158));  // the part that would still come back counts
    if (!decided)
        return;
    // After a knockout every second left on the clock is worth one point, one a frame; a button
    // takes them all at once.
    const auto g = game(m), clock = g + kClock;
    const int left = static_cast<std::int32_t>(m.read32(clock));
    if (s.counted || left <= 0 || half(m, mine + 152) <= 0 || half(m, theirs + 152) > 0 ||
        half(m, g + kPhase) != 1)
        return;
    const int points = pressed(m, me) & kAttacks ? left / 60 : 1;
    s.score = std::min(kBestScore, s.score + points);
    const int after = pressed(m, me) & kAttacks ? 0 : std::max(0, left - 60);
    m.write32(clock, static_cast<std::uint32_t>(after));
    m.write8(g + kPhase + 6, 0);  // the win pose waits for the count
    s.counted = after == 0;
}

int after_survival_fight(Memory& m, int next) {
    auto& s = session.survival;
    const bool won = next != kContinue && (m.read8(game(m) + 5) & 1) == session.human;
    if (test_trace)
        std::fprintf(stderr, "survival fight %d %s score %d life %d\n", s.wins + 1,
                     won ? "won" : "lost", s.score, s.life);
    s.was_live = s.counted = 0;
    s.wins += won;
    if (won && s.wins < kFights) {
        const auto who = static_cast<std::uint16_t>(opponent());
        const auto other = side(m, session.other());
        m.write16(other + 2, who);
        m.write16(side(m, session.human) + 6, 0);
        m.write16(other + 6, 0);
        m.write32(game(m) + 528, 0);  // never the last arcade stage, which would play the ending
        static constexpr std::array<std::uint32_t, 10> kStages{0, 6, 5, 3, 1, 2, 4, 7, 0, 2};
        m.write32(m.read32(kStageState) + 204, kStages[who]);
        return kVersus;
    }
    for (int p = 0; p < 2; ++p) m.write32(player(p) + 4, kIdle);
    s.step = 1;
    s.clock = s.idle = 0;
    s.place = s.score > 0 && !session.cheated ? survival_place(s.score) : -1;
    s.naming = s.place >= 0;
    s.letter = 0;
    s.seconds = 30 * 60;
    s.name = {'A', ' ', ' ', 0};
    return kRanking;
}

// --- result screen ------------------------------------------------------------------------------

namespace {

constexpr float kTop = 1.9f;  // in front of everything the ranking scene draws

struct Portrait {
    float x, y;
};
// PS2 0x2ed680, roster order.
constexpr std::array<Portrait, 10> kPortraits{{{370, 307},
                                               {442, 265},
                                               {338, 305},
                                               {366, 312},
                                               {380, 315},
                                               {325, 293},
                                               {382, 290},
                                               {377, 327},
                                               {362, 292},
                                               {361, 289}}};

std::uint32_t faded(int alpha, std::uint32_t rgb = 0xffffff) {
    return static_cast<std::uint32_t>(std::clamp(alpha, 0, 255)) << 24 | rgb;
}

// The whole frame shakes once when the portrait lands.
float shake(int t) {
    return t >= 30 && t < 33   ? 4.0f / 3
           : t >= 33 && t < 37 ? -3.5f
           : t >= 37 && t < 45 ? 1.25f
                               : 0.0f;
}
float shaken(int t) {
    float sum = 0;
    for (int i = 30; i <= std::min(t, 45); ++i) sum += shake(i);
    return sum;
}

void scaled(const Ctx& c, Memory& m, int picture, float x, float y, float scale, float depth,
            std::uint32_t colour = kWhite) {
    if (const auto* p = find_picture(rank_art(picture))) {
        const float w = static_cast<float>(p->w), h = static_cast<float>(p->h);
        draw_part(c, m, *p, {0, 0, w, h},
                  {x - w / 2 * scale, y - h / 2 * scale, x + w / 2 * scale, y + h / 2 * scale},
                  depth, colour);
    }
}

// A slanted panel under a value, sixteen thin rows.
void panel(const Ctx& c, Memory& m, float x, float y, bool leans_right, bool best, float depth) {
    for (int i = 0; i < 16; ++i) {
        const float top = -16 + 2.0f * static_cast<float>(i),
                    lean = 10.0f * static_cast<float>(i) / 15;
        const float from = leans_right ? -82 - lean : -92 + lean,
                    to = leans_right ? 82 - lean + 10 : 82 + lean;
        rectangle(c, m, x + from, y + top, x + to, y + top + 2, depth,
                  best ? 0x77ff6456u : 0x7f4b4bffu);
    }
}

void draw_result(const Ctx& c, Memory& m) {
    auto& s = session.survival;
    const int t = s.clock;
    const auto who =
        static_cast<std::size_t>(std::min<std::uint32_t>(m.read16(side(m, session.human) + 2), 9));
    const float off = shaken(t);
    const auto slide = [t](int start, int frames, float from, float step) {
        return from + step * static_cast<float>(std::clamp(t - start + 1, 0, frames));
    };

    rectangle(c, m, 0, 0, 640, 480, kTop, 0xff000000u);
    if (const auto* sky = find_picture(rank_art(4)))
        draw_part(c, m, *sky, {0, 0, static_cast<float>(sky->w), static_cast<float>(sky->h)},
                  {0, 0, 640, 480}, kTop - 0.05f, 0xccffffffu);
    for (int i = 0; i < 48; ++i) {  // stars drifting out from behind the portrait
        const float angle = 2.4f * static_cast<float>(i),
                    speed = 2.0f + static_cast<float>(i * 7 % 5);
        const int age = (s.idle + t + i * 11) % 90;
        const float x = 357 + std::cos(angle) * speed * static_cast<float>(age),
                    y = 281 + std::sin(angle) * speed * static_cast<float>(age);
        if (x > 0 && x < 638 && y > 0 && y < 478)
            rectangle(c, m, x, y, x + 2, y + 2, kTop - 0.1f, faded(age * 8));
    }
    if (t >= 24) {
        const auto [x, y] = kPortraits[who];
        const int n = t - 24;
        scaled(c, m,
               session.kenoh[static_cast<std::size_t>(session.human)] ? 110
                                                                      : 100 + static_cast<int>(who),
               x, y + off, n < 6 ? 1.9f - 0.15f * static_cast<float>(n) : 1.0f, kTop - 0.2f);
    }
    if (t >= 30 && t < 66) {
        const int n = t - 30;
        const int alpha = n < 3 ? 255 - n * 127 : n < 18 ? n * 17 : 255 - (n - 18) * 14;
        draw_picture(c, m, rank_art(45), 359 - 282, off, kTop - 0.25f, faded(alpha / 2));
    }

    rectangle(c, m, 0, 0, 74, 480, kTop - 0.6f, 0xff000000u);  // in front of the plates
    rectangle(c, m, 74, 0, 76, 480, kTop - 0.62f, 0xffff0000u);
    for (int i = 0; i < 5; ++i) {
        const float y =
            std::fmod(150.0f * static_cast<float>(i) + 2.0f * static_cast<float>(s.idle + t),
                      750.0f) -
            150;
        draw_picture(c, m, rank_art(48), 50, y, kTop - 0.64f);
    }
    rectangle(c, m, 0, 0, 640, 22 + shake(t), kTop - 0.36f, 0xff000000u);
    rectangle(c, m, 0, 458 + shake(t), 640, 480, kTop - 0.36f, 0xff000000u);
    rectangle(c, m, 0, 22 + shake(t), 640, 23 + shake(t), kTop - 0.38f, 0xff0000ffu);
    rectangle(c, m, 0, 457 + shake(t), 640, 458 + shake(t), kTop - 0.38f, 0xff0000ffu);

    const float plate = kTop - 0.5f, under = kTop - 0.45f, over = kTop - 0.55f;
    static constexpr std::array<const char*, 10> kPlaces{"1ST", "2ND", "3RD", "4TH", "5TH",
                                                         "6TH", "7TH", "8TH", "9TH", "10TH"};
    if (t >= 0) {
        const float x = slide(0, 8, -10, 20.9f), y = 156 + off;
        panel(c, m, x - 40, y + 10, false, false, under);
        draw_picture(c, m, rank_art(29), x - 81, y - 30, plate);
        if (s.place >= 0)
            rank_text(c, m, kPlaces[static_cast<std::size_t>(s.place)], x - 43, y + 10, over);
    }
    if (t >= 4) {
        const float x = slide(4, 8, 3, 17.9f), y = 228 + off;
        panel(c, m, x - 36, y + 10, false, s.place == 0, under);
        draw_picture(c, m, rank_art(28), x - 70, y - 30, plate);
        if (s.place >= 0)
            rank_text(c, m, s.name.data(), x - 43, y + 10, over);
    }
    if (t >= 8) {
        const float x = slide(8, 7, 720, -22.857f), y = 296 + off;
        panel(c, m, x + 26, y + 8, true, false, under);
        draw_picture(c, m, rank_art(27), x - 79, y - 31, plate);
        const int n = t - 8;
        const float scale = n >= 46 && n < 49   ? 1 + static_cast<float>(n - 45) / 3
                            : n >= 49 && n < 52 ? 2 - static_cast<float>(n - 48) / 3
                                                : 1.0f;
        scaled(c, m, kBigNames[who], slide(8, 7, 692, -17.571f), 305 + off, scale, over);
    }
    if (t >= 12) {
        const float x = slide(12, 7, 749, -28.286f), y = 370 + off;
        panel(c, m, x + 20, y + 8, true, s.place == 0, under);
        draw_picture(c, m, rank_art(30), x - 89, y - 31, plate);
        char value[16];
        std::snprintf(value, sizeof value, "LV%3d", std::clamp(s.score, 1, kBestScore));
        rank_text(c, m, value, x - 43, y + 10, over);
    }
    if (s.naming) {
        char line[32];
        std::snprintf(line, sizeof line, "RANK IN %s %2d", s.name.data(), s.seconds / 60);
        const float left = session.human ? 480.0f : 160.0f,
                    x = left - 6.0f * static_cast<float>(std::strlen(line));
        if (s.seconds / 8 % 2)
            rectangle(c, m, x + 12.0f * static_cast<float>(8 + s.letter), 20,
                      x + 12.0f * static_cast<float>(9 + s.letter), 22, 1.0f, kWhite);
        text(c, m, line, x, 3, 1.1f);
    }
}

void enter_name(const Ctx& c, Memory& m, std::uint32_t keys) {
    auto& s = session.survival;
    auto& now = s.name[static_cast<std::size_t>(s.letter)];
    bool done = --s.seconds <= 0 || (keys & kStart);
    if (keys & (kUp | kDown)) {
        const auto at = kLetters.find(now);
        const auto n = kLetters.size() - 1;  // the last one only ends the list
        now = kLetters[(at + (keys & kUp ? 1 : n - 1)) % n];
        play(c, m, kMove);
    } else if (keys & (kLeft | kSecond)) {
        if (s.letter > 0) {
            now = ' ';
            --s.letter;
            play(c, m, kMove);
        }
    } else if (keys & (kAttacks | kRight)) {
        play(c, m, kConfirm);
        if (s.letter == 2)
            done = true;
        else
            s.name[static_cast<std::size_t>(++s.letter)] = 'A';
    }
    if (!done)
        return;
    s.naming = 0;
    s.idle = 0;
    play(c, m, kConfirm);
    add_survival(s.place, m.read16(side(m, session.human) + 2), s.name.data(), s.score);
}

}  // namespace

bool survival_result_open() {
    return session.survival.step > 0 && session.survival.step < 4;
}

void survival_result(const Ctx& c, Memory& m) {
    auto& s = session.survival;
    const auto keys = menu_keys(m, session.human);
    if (s.step == 3) {
        draw_ranking(c, m, s.page, kTop);
        if (keys & kDirections) {
            s.page = s.page == 4 ? 5 : 4;
            s.idle = 0;
            play(c, m, kMove);
        }
        if (++s.idle > 1200 || (keys & (kAttacks | kStart))) {
            s.step = 4;
            play(c, m, kConfirm);
        }
        return;
    }
    // The plates take 80 frames to settle. After the name, a button or ten seconds end it.
    if (s.step == 1) {
        if (s.clock < 79)
            ++s.clock;
        else
            ++s.idle;
        if (s.naming) {
            if (s.clock >= 20)
                enter_name(c, m, keys);
        } else if (s.clock >= 79 &&
                   (s.idle > 600 || (s.idle > 20 && (keys & (kAttacks | kStart))))) {
            s.step = 2;
            s.clock = 146;
        }
    } else if (++s.clock >= 162) {
        s.step = 3;
        s.page = s.place >= 5 ? 5 : 4;
        s.idle = 0;
    }
    const int t = s.clock;
    draw_result(c, m);
    if (s.step == 2)
        rectangle(c, m, 0, 0, 640, 480, 0.9f,
                  static_cast<std::uint32_t>(std::clamp((t - 146) * 17, 0, 255)) << 24);
}

// --- the arcade's questions ---------------------------------------------------------------------

// Who comes next on the ladder, r4 the player's fighter, r5 the stage number.
bool native::ladder_opponent(Ctx& c, Memory&) {
    if (!active())
        return false;
    c.r[0] = static_cast<std::uint32_t>(opponent());
    return true;
}

bool native::rounds_needed(Ctx& c, Memory&) {
    if (!active() && !(console_edition && session.mode == Mode::kHistory))
        return false;
    c.r[0] = 1;
    return true;
}

// "BATTLE n" counts opponents, and the tenth is the final battle.
bool native::round_number(Ctx& c, Memory&) {
    if (!active())
        return false;
    c.r[0] = static_cast<std::uint32_t>(session.survival.wins);
    return true;
}

bool native::final_round(Ctx& c, Memory&) {
    if (!active())
        return false;
    c.r[0] = session.survival.wins == kFights - 1;
    return true;
}

// The arcade formats "STAGE n" and the score beside it into r4. PS2 0x141690 writes one line
// instead.
bool native::format_text(Ctx& c, Memory& m) {
    if (!active() || (c.pr != kStageLine && c.pr != kScoreLine))
        return false;
    const auto& s = session.survival;
    char line[32] = "";
    if (c.pr == kStageLine && scene(m) != kSelect)
        std::snprintf(line, sizeof line, "%2d/10          LV %3d", std::min(s.wins + 1, kFights),
                      std::clamp(s.score, 1, kBestScore));
    write_text(m, c.r[4], line);
    return true;
}

}  // namespace hnk
