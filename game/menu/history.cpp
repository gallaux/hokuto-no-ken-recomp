// History, a PS2 mode: the story as a list of 237 rows, with 19 battles and 77 pictures to earn by
// doing in a battle what the picture shows. From SLPM_666.60: the album is 0x2a4c20-0x2a9860, its
// rows 0x2e71d0, the battles 0x2ed480 and the pictures each battle can give 0x2ed0f0.
#include "game/menu/history.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <ranges>
#include <utility>
#include <vector>

#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/native/native.h"
#include "game/ps2/mapped_file.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;

namespace {

constexpr int kRows = 237, kPictures = 77, kHalf = 39;
enum Kind { kText, kPicture, kBattle, kEnd, kCredits };
enum Step { kClosed, kOpening, kGood, kReward, kPanel, kList, kFadeOut, kView, kFadeIn };

struct Row {
    int kind = kText, number = 0, chapter = 0, face = 0;
};
struct Album {
    std::vector<Row> rows;
    Album() {
        std::ifstream in(pack_dir() / "album.txt");
        Row r;
        while (rows.size() < kRows && in >> r.kind >> r.number >> r.chapter >> r.face)
            rows.push_back(r);
        const auto wrong = [](const Row& row) {
            const int last = row.kind == kPicture  ? kPictures
                             : row.kind == kBattle ? static_cast<int>(kBattles.size())
                                                   : 1000;
            return row.number < 0 || row.number >= last;
        };
        if (rows.size() != kRows || std::ranges::any_of(rows, wrong))
            rows.clear();
    }
};
const Album& album() {
    static const Album instance;
    return instance;
}
const Row& row(int i) {
    return album().rows[static_cast<std::size_t>((i % kRows + kRows) % kRows)];
}

const std::array<std::vector<int>, 19> kGoals{{
    {2},
    {3, 4},
    {5, 7, 8, 10, 11, 70},
    {6, 9, 12, 13},
    {14, 15, 51},
    {16, 17, 18, 19},
    {0, 1, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
    {35, 36},
    {37, 40},
    {38, 39},
    {42, 43, 47},
    {41, 44},
    {45, 46, 48, 49, 50},
    {52, 53, 54},
    {56, 57, 58, 59, 60},
    {34, 61, 62},
    {55, 63, 64, 65, 66, 67, 68, 69},
    {71, 72},
    {73, 74, 75, 76},
}};

// --- what the player has ------------------------------------------------------------------------

struct Saved {
    std::array<std::int32_t, kPictures> have{};
    std::int32_t cursor = 14, half = 0, full = 0;
};
Saved saved;
bool loaded = false;

std::filesystem::path file() {
    return save_folder() / "history.txt";
}

void load() {
    if (loaded)
        return;
    loaded = true;
    std::ifstream in(file());
    Saved read;
    std::string flags;
    if (!(in >> read.cursor >> read.half >> read.full >> flags) || flags.size() != kPictures ||
        read.cursor < 4 || read.cursor > 232)
        return;
    for (std::size_t i = 0; i < flags.size(); ++i) read.have[i] = flags[i] == '1';
    saved = read;
}

void save() {
    auto text = std::to_string(saved.cursor) + ' ' + std::to_string(saved.half) + ' ' +
                std::to_string(saved.full) + ' ';
    for (const int have : saved.have) text += have ? '1' : '0';
    write_save(file(), text + '\n');
}

int earned() {
    return static_cast<int>(std::count(saved.have.begin(), saved.have.end(), 1));
}
int count() {
    return history_open_all ? kPictures : earned();
}
bool has(int picture) {
    return history_open_all || saved.have[static_cast<std::size_t>(picture)];
}
bool has_half() {
    return history_open_all || saved.half;
}
bool has_all() {
    return count() >= kPictures;
}
// Once everything is found, three pictures show their other version.
int version(int picture) {
    return !has_all()      ? picture
           : picture == 13 ? 78
           : picture == 43 ? 79
           : picture == 4  ? 80
                           : picture;
}

// --- drawing ------------------------------------------------------------------------------------

float depth(float ps2) {
    return 31.2f + ps2 * 1.1e-4f;
}

std::uint32_t art(Memory& m, int number) {
    const auto other = picture_key(kAlbumArt, number, 0, 1);
    return english(m) && find_picture(other) ? other : picture_key(kAlbumArt, number);
}
void put(const Ctx& c, Memory& m, int number, float x, float y, float d,
         std::uint32_t colour = kWhite) {
    draw_picture(c, m, art(m, number), x, y, depth(d), colour);
}
int thumbnail(int picture) {
    if (picture == 78 || picture == 79 || picture == 80)
        return picture == 78 ? 74 : picture == 79 ? 105 : 64;
    int t = 59 + picture;
    t += t >= 64;
    t += t >= 74;
    t += t >= 105;
    return t;
}
std::uint32_t alpha(int a, std::uint32_t rgb = 0xffffff) {
    return static_cast<std::uint32_t>(std::clamp(a, 0, 255)) << 24 | rgb;
}

// Line `i` of a list, already drawn as a picture in the PS2's own font. Null when there is none.
// One disc may hold one language only, so the other one stands in.
const Picture* words(Memory& m, int set, int i) {
    const auto in = [&](int language) {
        return find_picture(picture_key(static_cast<PictureSet>(set), i, 0, language));
    };
    const auto* p = in(english(m));
    return p ? p : in(!english(m));
}
void write(const Ctx& c, Memory& m, const Picture* p, float x, float y, float d) {
    if (p)
        draw_part(c, m, *p, {0, 0, static_cast<float>(p->w), static_cast<float>(p->h)},
                  {x, y, x + static_cast<float>(p->w), y + static_cast<float>(p->h)}, depth(d));
}

void two_lines(const Ctx& c, Memory& m, int i, float x, float y, float d) {
    const auto *first = words(m, kAlbumRows, i), *second = words(m, kAlbumRows + 1, i);
    write(c, m, first, x, second ? y : y + 8, d);
    write(c, m, second, x, y + 16, d);
}

bool album_drawn = false;

// A text of the list in its block. The PS2 starts every line at the left, and the English ones are
// often longer than the block. Here they are in its middle, wrapped anew where they do not fit.
struct Word {
    const Picture* line;
    float x0, x1, space;  // the room before it
};
struct Wrapped {
    std::vector<std::vector<Word>> lines;
    float scale = 1;
};
constexpr float kBlockWide = 266, kLineHigh = 16;

void split(const Picture* p, std::vector<Word>& out) {
    if (!p)
        return;
    const auto pixels = picture_pixels(*p);
    const auto inked = [&](int x) {
        for (int y = 0; y < p->h; ++y)
            if (pixels[static_cast<std::size_t>(y * p->w + x)] >> 24 > 40)
                return true;
        return false;
    };
    constexpr int kSpace = 5;  // letters stand closer
    constexpr float kBetweenLines = 8;
    int start = -1, end = -1;
    for (int x = 0; x <= p->w; ++x) {
        const bool ink = x < p->w && inked(x);
        if (start >= 0 && (x == p->w || (ink && x - end >= kSpace))) {
            const bool first = out.empty() || out.back().line != p;
            out.push_back({p, static_cast<float>(start), static_cast<float>(end),
                           first ? kBetweenLines : static_cast<float>(start) - out.back().x1});
            start = -1;
        }
        if (ink) {
            start = start < 0 ? x : start;
            end = x + 1;
        }
    }
}

float width_of(const std::vector<Word>& line) {
    float width = 0;
    for (const auto& w : line) width += (&w == line.data() ? 0 : w.space) + w.x1 - w.x0;
    return width;
}

std::vector<std::vector<Word>> broken(const std::vector<Word>& words, float wide) {
    std::vector<std::vector<Word>> lines(1);
    for (const auto& w : words) {
        lines.back().push_back(w);
        if (lines.back().size() > 1 && width_of(lines.back()) > wide) {
            lines.back().pop_back();
            lines.push_back({w});
        }
    }
    return lines;
}

Wrapped wrap(Memory& m, int i, float room) {
    std::vector<Word> all;
    for (const int set : {int{kAlbumRows}, int{kAlbumRows} + 1}) split(words(m, set, i), all);
    Wrapped out;
    if (all.empty())
        return out;
    if (!english(m)) {  // Japanese has no spaces to break at, and its lines fit as they are
        for (const auto& w : all) {
            if (out.lines.empty() || out.lines.back().back().line != w.line)
                out.lines.emplace_back();
            out.lines.back().push_back(w);
        }
        return out;
    }
    for (;; out.scale -= 0.05f) {
        float wide = kBlockWide / out.scale;
        out.lines = broken(all, wide);
        const auto most = [&] {
            return std::ranges::max(out.lines | std::views::transform(width_of));
        };
        const auto count = out.lines.size();
        if (out.scale > 0.5f &&
            (most() > wide || static_cast<float>(count) * kLineHigh * out.scale > room))
            continue;
        // As narrow as it goes with as many lines: no word is left alone at the end.
        for (;;) {
            const auto narrower = broken(all, most() - 1);
            if (narrower.size() != count ||
                std::ranges::max(narrower | std::views::transform(width_of)) >= most())
                return out;
            out.lines = narrower;
        }
    }
}

// x and y are those of the text on the PS2. The block leans: further right, the lower.
void block_text(const Ctx& c, Memory& m, int i, bool battle, float x, float y) {
    static std::map<int, Wrapped> known;
    const int key = 2 * i + english(m);
    auto at = known.find(key);
    if (at == known.end())
        at = known.emplace(key, wrap(m, i, battle ? 40.0f : 52.0f)).first;
    const auto& text = at->second;
    const float high = kLineHigh * text.scale;
    const auto middle = [&](float line_y) { return x + 141 + 0.377f * (line_y - y + 11); };
    float top = y + (battle ? 23.0f : 17.0f) - high * static_cast<float>(text.lines.size()) / 2;
    for (const auto& line : text.lines) {
        float left = std::round(middle(top + high / 2) - width_of(line) * text.scale / 2);
        for (const auto& w : line) {
            left += &w == line.data() ? 0 : w.space * text.scale;
            const float right = left + (w.x1 - w.x0) * text.scale;
            draw_part(c, m, *w.line, {w.x0, 0, w.x1, static_cast<float>(w.line->h)},
                      {left, top, right, top + high}, depth(5000), kWhite, text.scale < 1);
            left = right;
        }
        top += high;
    }
}

void draw_rows(const Ctx& c, Memory& m, int cursor) {
    for (int s = 0; s < 9; ++s) {
        const int i = ((cursor - 4 + s) % kRows + kRows) % kRows;
        const auto& r = row(i);
        const float x = 28 + 24.0f * static_cast<float>(s), y = 64.0f * static_cast<float>(s) - 32;
        // A line goes to the middle when it is clicked. What is there opens.
        pointer_line(s - 4, x - 8, y - 14, x + 310, y + 50, s == 4 ? kAttack : 0u);
        if (r.kind == kPicture && !has(r.number)) {
            put(c, m, i == cursor ? 162 : 161, x - 8, y - 14, 4000);
            continue;
        }
        if (r.kind == kEnd || (r.kind == kCredits && !has_half()))
            continue;
        if (r.kind == kBattle)
            put(c, m, 1, x + 80, y - 8, 4000);  // in the middle too: the PS2 has it at 8
        block_text(c, m, i, r.kind == kBattle, x, y);
    }
}

void draw_page(const Ctx& c, Memory& m) {
    album_drawn = true;
    auto& h = session.history;
    constexpr std::array<int, 15> kChapters{164, 165, 171, 172, 173, 174, 175, 176,
                                            177, 178, 166, 167, 168, 169, 170};
    constexpr std::array<int, 12> kFaces{20, 21, 24, 25, 26, 27, 28, 29, 30, 31, 22, 23};
    constexpr std::array<float, 10> kDepths{37000, 39500, 39000, 32000, 31000,
                                            34000, 33000, 38000, 31500, 36000};
    const auto& r = row(h.cursor);
    rectangle(c, m, 0, 0, 640, 480, depth(40400), 0xff000000u);
    put(c, m, 2, 0, 0, 40000);
    for (int i = 0; i < 10; ++i)
        if (count() >= 7 * (i + 1))
            put(c, m, 10 + i, 420, 96, kDepths[static_cast<std::size_t>(i)]);
    // Two arrows that bob half a pixel at a time, gone at either end of the list.
    const float bob = static_cast<float>(h.frames % 32) / 2;
    if (h.cursor != 4)
        put(c, m, 5, 35, 15 + 16 - bob, 3000);
    if (h.cursor != 232)
        put(c, m, 7, 448, 399 - 16 + bob, 3000);
    put(c, m, 58, 0, 200, 20000);
    put(c, m, 159, -1, 0, 30000, 0xc0ffffffu);
    put(c, m, 57, 0, 200, 25000);
    put(c, m, 163, 500, 402, 9000);
    const auto number = [&](int n, float x) {
        if (n >= 10)
            put(c, m, 148 + n / 10, x, 432, 8000);
        put(c, m, 148 + n % 10, x + 16, 432, 8000);
    };
    number(count(), 538);
    number(kPictures, 600);
    draw_rows(c, m, h.cursor);

    put(c, m, kFaces[static_cast<std::size_t>(std::clamp(r.face, 0, 11))], -125, 132, 31000);
    put(c, m, kChapters[static_cast<std::size_t>(std::clamp(r.chapter, 0, 14))], -12, 228, 20000);
    const bool shown = r.kind == kPicture ? has(r.number) : r.kind == kCredits && has_half();
    if (r.kind == kPicture || shown) {
        put(c, m, 179, 300, -16, 31000);
        put(c, m,
            r.kind == kCredits ? 0
            : shown            ? thumbnail(version(r.number))
                               : 158,
            444, 40, 10000);
    }
    if (shown)
        put(c, m, 146, 410, 0, 5000);
    if (r.kind == kBattle) {
        const auto& b = kBattles[static_cast<std::size_t>(r.number)];
        put(c, m, 32 + b.first, 356, -28, 10000);
        put(c, m, 42 + b.second, 356, -28, 10000);
        const float wave = 1 + std::cos(static_cast<float>(h.frames) * 3.14159f * 14.4f / 180);
        put(c, m, h.swapped ? 181 : 180, 300, -16, 8000, alpha(63 + static_cast<int>(wave * 96)));
        put(c, m, 145, 410, 0, 5000);
    }
    if (shown || r.kind == kBattle)
        put(c, m, 160, 440, 184, 5000);
    if (r.kind == kPicture && shown && h.fresh[static_cast<std::size_t>(r.number)])
        put(c, m, 147, std::min(0.0f, -64 + 32.0f * static_cast<float>(h.still)), 216, 5000);
}

// PS2 0x2a71f0.
void draw_view(const Ctx& c, Memory& m) {
    album_drawn = true;
    auto& h = session.history;
    const auto& r = row(h.cursor);
    const float s = h.zoom;
    rectangle(c, m, 0, 0, 640, 480, depth(2000), 0xff000000u);
    if (const auto* p = find_picture(picture_key(kAlbumPictures, version(r.number)))) {
        const float x = h.pan_x + 320 * (1 - s), y = h.pan_y + 272 * (1 - s) - 32;
        draw_part(c, m, *p, {0, 0, static_cast<float>(p->w), static_cast<float>(p->h)},
                  {x, y, x + 640 * s, y + 544 * s}, depth(1000));
    }
    if (h.bare)
        return;
    two_lines(c, m, h.cursor, 128, 20, 900);
    write(c, m, words(m, kAlbumCaptions, r.number), 128, 52, 900);
    if (const auto* p = words(m, kAlbumCaptions + 1, r.number))
        write(c, m, p, 320 - static_cast<float>(p->w) / 2, 400, 900);
    // The pad, SELECT, L1, R1 and the round button, as the PS2 shows them.
    constexpr std::array<std::array<float, 3>, 5> kKeys{
        {{4, 44, 102}, {9, 136, 199}, {6, 332, 391}, {8, 428, 487}, {3, 512, 567}}};
    for (int i = 0; i < 5; ++i) {
        const auto& [picture, x, label] = kKeys[static_cast<std::size_t>(i)];
        put(c, m, static_cast<int>(picture), x, 408, 900);
        if (english(m))
            write(c, m, words(m, kAlbumCaptions, 101 + i), label, 432, 900);
    }
    if (!english(m))
        write(c, m, words(m, kAlbumCaptions, 100), 102, 432, 900);
}

// "CONGRATULATIONS!" for new pictures, then the two rewards. PS2 0x2a8a90, 0x2a8930, 0x2a87e0.
void draw_banner(const Ctx& c, Memory& m, int t, bool good) {
    const int shade = t < 20 ? t * 6 : 120;
    rectangle(c, m, 0, 0, 640, 480, depth(2600), alpha(shade, 0));
    const float in = std::clamp(static_cast<float>(t - 20) / 15, 0.0f, 1.0f);
    const int a = static_cast<int>(in * 255);
    if (good) {
        put(c, m, 55, 0, 176, 2000, alpha(a));
        put(c, m, 56, 80 + 560 * (1 - in), 208, 1500, alpha(a));
        return;
    }
    const float grow = 3 - 2 * in;
    put(c, m, 142, 0, 0, 1700, alpha(a / 2));
    put(c, m, 144, 0, 160, 1500, alpha(a));
    if (const auto* p = find_picture(art(m, session.history.reward == 1 ? 140 : 143))) {
        const float w = static_cast<float>(p->w), high = static_cast<float>(p->h);
        draw_part(
            c, m, *p, {0, 0, w, high},
            {320 - w / 2 * grow, 240 - high / 2 * grow, 320 + w / 2 * grow, 240 + high / 2 * grow},
            depth(1200), alpha(a));
    }
}

// --- moving about -------------------------------------------------------------------------------

void turn_to(Step step) {
    session.history.step = step;
    session.history.clock = 0;
}

void next_reward() {
    auto& h = session.history;
    h.reward = !history_open_all && !saved.half && earned() >= kHalf       ? 1
               : !history_open_all && !saved.full && earned() >= kPictures ? 2
                                                                           : 0;
    if (h.reward == 1)
        saved.half = 1;
    if (h.reward == 2)
        saved.full = 1;
    if (h.reward)
        save();
    turn_to(h.reward ? kReward : kList);
}

bool move(int by) {
    auto& h = session.history;
    const int to = h.cursor + by;
    // The list stops before its blank rows, and before the staff roll until that is earned.
    if (to < 4 || row(to).kind == kEnd || (row(to).kind == kCredits && !has_half()))
        return false;
    h.cursor = saved.cursor = to;
    h.still = 0;
    return true;
}

void move_chapter(int by) {
    const int from = row(session.history.cursor).chapter;
    while (move(by) && row(session.history.cursor).chapter == from) {
    }
    const int now = row(session.history.cursor).chapter;
    while (by < 0 && session.history.cursor > 4 && row(session.history.cursor - 1).chapter == now &&
           move(-1)) {
    }
}

}  // namespace

bool history_open_all = false;

bool take_album_drawn() {
    return std::exchange(album_drawn, false);
}

bool history_screen(const Ctx& c, Memory& m, int by, std::uint32_t keys, std::uint32_t held) {
    auto& h = session.history;
    ++h.frames;
    ++h.clock;
    ++h.still;
    const bool select = dream::boot::coin_switches.load() != 0;
    const bool select_pressed = select && !session.select_held;
    session.select_held = select;
    if (h.open == 1) {
        load();
        h.open = 2;
        h.cursor = saved.cursor;
        h.bare = h.frames = h.still = h.swapped = 0;
        bool any = false;
        for (std::size_t i = 0; i < h.found.size(); ++i) {
            const bool fresh = h.found[i] && !saved.have[i];
            if (fresh)
                h.fresh[i] = 1;
            any |= fresh;
            if (fresh)
                saved.have[i] = 1;
            h.found[i] = 0;
        }
        h.battle = -1;
        if (any)
            save();
        turn_to(any ? kGood : kOpening);
    }
    if (album().rows.empty() || !have_pictures()) {
        text(c, m, "PS2 ALBUM DATA IS MISSING", 170, 232, 31);
        if (!(keys & (kAttacks | kStart)))
            return true;
        h = {};
        return false;
    }
    const auto mouse = pointed();
    if (mouse.clicked && h.step != kList)
        keys |= kAttack;  // anywhere
    keys |= mouse.keys;
    const auto& r = row(h.cursor);
    switch (h.step) {
        case kOpening:
            next_reward();
            break;
        case kGood:
            if (h.clock == 25)
                play(c, m, kConfirm);
            draw_page(c, m);
            draw_banner(c, m, h.clock, true);
            if (h.clock > 155 || (h.clock > 40 && (keys & (kAttacks | kStart))))
                next_reward();
            return true;
        case kReward:
            draw_page(c, m);
            draw_banner(c, m, h.clock, false);
            if (h.clock > 300)
                turn_to(kPanel);
            return true;
        case kPanel:
            draw_page(c, m);
            rectangle(c, m, 0, 0, 640, 480, depth(2600), alpha(120, 0));
            put(c, m, h.reward == 1 ? 139 : 141, 32, 16, 1500);
            if (h.clock > 120 && (keys & (kStart | kAttack))) {
                play(c, m, kConfirm);
                next_reward();
            }
            return true;
        case kFadeOut:
        case kFadeIn: {
            const bool out = h.step == kFadeOut;
            if (out == (h.leaving == 0))
                draw_page(c, m);
            else
                draw_view(c, m);
            const int a = h.clock * 255 / 15;
            rectangle(c, m, 0, 0, 640, 480, depth(100), alpha(out ? a : 255 - a, 0));
            if (h.clock >= 15) {
                if (out)
                    turn_to(kFadeIn);
                else
                    turn_to(h.leaving ? kList : kView);
            }
            return true;
        }
        case kView: {
            const float step = 4;
            h.pan_x = std::clamp(h.pan_x + (held & kRight ? step : 0) - (held & kLeft ? step : 0),
                                 -640.0f, 640.0f);
            h.pan_y = std::clamp(h.pan_y + (held & kDown ? step : 0) - (held & kUp ? step : 0),
                                 -480.0f, 480.0f);
            if (held & kFifth)
                h.zoom = std::max(0.2f, h.zoom - 0.1f);
            else if (held & kFourth)
                h.zoom = std::min(2.0f, h.zoom + 0.1f);
            h.zoom = std::clamp(h.zoom + 0.1f * static_cast<float>(mouse.wheel), 0.2f, 2.0f);
            if (select_pressed)
                h.bare ^= 1;
            draw_view(c, m);
            if (keys & (kAttack | kSecond | kStart)) {
                play(c, m, kConfirm);
                h.leaving = 1;
                turn_to(kFadeOut);
            }
            return true;
        }
        default:
            break;
    }

    // The list. Held directions keep going, a row every two frames.
    const auto going = held & (kUp | kDown);
    h.held = going ? h.held + 1 : 0;
    if (const int rows = mouse.clicked && mouse.line ? mouse.line : -mouse.wheel;
        rows && !(keys & kSecond)) {
        bool moved = false;
        for (int i = 0; i < std::abs(rows); ++i) moved |= move(rows > 0 ? 1 : -1);
        if (moved)
            play(c, m, kMove);
    } else if (keys & (kUp | kDown) || (h.held > 12 && h.held % 2 == 0 && going)) {
        const bool down = (keys | going) & kDown;
        if (move(down ? 1 : -1) && (keys & (kUp | kDown)))
            play(c, m, kMove);
    } else if (keys & (kLeft | kRight)) {
        if (r.kind == kBattle)
            h.swapped ^= 1;
        else
            move_chapter(keys & kRight ? 1 : -1);
        play(c, m, kMove);
    } else if (keys & (kFifth | kFourth)) {
        move_chapter(keys & kFourth ? 1 : -1);
        play(c, m, kMove);
    } else if (keys & kSecond) {
        play(c, m, kDenied);
        save();
        h = {};
        return false;
    } else if (keys & (kAttack | kStart)) {
        if (r.kind == kPicture && has(r.number)) {
            play(c, m, kConfirm);
            h.zoom = 0.6f;
            h.pan_x = h.pan_y = 0;
            h.leaving = 0;
            turn_to(kFadeOut);
        } else if (r.kind == kBattle) {
            play(c, m, kConfirm);
            save();
            h.battle = r.number;
            session.mode = Mode::kHistory;
            session.human = by;
            session.stage = -1;
            session.kenoh = {};
            session.pause = {};
            session.join_second = 0;
            session.launch = 1u << by;
        } else if (r.kind == kCredits) {
            play(c, m, kConfirm);
            save();
            h.staff_roll = 1;  // the title leaves for it, said once
        }
    }
    draw_page(c, m);
    return true;
}

// --- battles ------------------------------------------------------------------------------------

// PS2 0x2a9440: only in a History battle, only what this battle can give, and only once.
void history_unlock(const Ctx& c, Memory& m, int picture) {
    auto& h = session.history;
    if (!console_edition || session.mode != Mode::kHistory || h.battle < 0)
        return;
    const auto& goals = kGoals[static_cast<std::size_t>(h.battle)];
    if (std::find(goals.begin(), goals.end(), picture) == goals.end())
        return;
    load();
    auto& found = h.found[static_cast<std::size_t>(picture)];
    if (found || saved.have[static_cast<std::size_t>(picture)])
        return;
    found = 1;
    h.notice = 112;
    play(c, m, static_cast<Sound>(6));
    if (test_trace)
        std::fprintf(stderr, "history picture %d\n", picture);
}

}  // namespace hnk
