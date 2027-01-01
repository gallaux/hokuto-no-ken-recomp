// The ranking pages of the PS2 Option screen (SLPM_666.60 0x2bc800, 0x2bcf50) and the Survival
// table, which the arcade does not have. High scores and win records are the arcade's own.
#include "game/menu/ranking.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/session.h"

namespace hnk {

using namespace engine;

namespace {

constexpr std::uint32_t kScores = 0x8c1a834c,
                        kWins = 0x8c1a83c4;  // 12 bytes a row: fighter, name, value
constexpr std::uint32_t kResetScores = 0x8c0850d2, kResetWins = 0x8c0850e0,
                        kSaveBackup = 0x8c084c9a;
constexpr std::array kFirstScores{300, 108, 77, 55, 54, 53, 52, 51, 50, 7};  // PS2 0x2e6af0

std::array<RankRow, kRankRows> survival;
bool loaded = false;
bool drawn = false;

void first_table() {
    for (int i = 0; i < kRankRows; ++i)
        survival[static_cast<std::size_t>(i)] = {i, "HKT",
                                                 kFirstScores[static_cast<std::size_t>(i)]};
}

std::filesystem::path file() {
    return save_folder() / "survival_ranking.txt";
}

void load() {
    if (loaded)
        return;
    loaded = true;
    first_table();
    std::ifstream in(file());
    auto read = survival;
    int last = 1000;
    for (auto& row : read) {
        std::string line;
        if (!std::getline(in, line))
            return;
        std::istringstream words(line);
        std::string name;
        if (!(words >> row.value >> row.fighter >> name) || row.value < 0 || row.value > last ||
            row.fighter < 0 || row.fighter > 9 || name.size() != 3)
            return;  // damaged: keep the first table
        std::replace(name.begin(), name.end(), '_', ' ');
        row.name = name;
        last = row.value;
    }
    survival = read;
}

void save() {
    std::ostringstream out;
    for (const auto& row : survival) {
        auto name = row.name;
        std::replace(name.begin(), name.end(), ' ', '_');
        out << row.value << ' ' << row.fighter << ' ' << name << '\n';
    }
    write_save(file(), out.str());
}

constexpr std::array kIcons{36, 39, 42, 35, 40, 38, 43, 41, 34, 37};
constexpr std::array kNames{11, 14, 17, 10, 15, 13, 18, 16, 9, 12};
constexpr std::array kHeadings{1, 3, 55};

// "1st" to "10th", 16-pixel cells. PS2 0x190120.
void place_label(const Ctx& c, Memory& m, int place, float x, float y, float depth) {
    const auto* digits = find_picture(rank_art(47));
    if (!digits)
        return;
    const auto cell = [&](float u, float v, float w, float at) {
        draw_part(c, m, *digits, {u, v, u + w, v + 16}, {at, y, at + w, y + 16}, depth);
    };
    if (place < 3) {
        cell(32.0f * static_cast<float>(place), 0, 32, x);
        return;
    }
    const int n = place < 8 ? place - 2 : place - 8;
    cell(16.0f * static_cast<float>(n), place < 8 ? 16.0f : 32.0f, 16, x);
    cell(0, 16, 16, x + 16);
}

}  // namespace

RankRow rank_row(Memory& m, Table table, int place) {
    if (table == Table::kSurvival) {
        load();
        return survival[static_cast<std::size_t>(place)];
    }
    const auto at =
        (table == Table::kScore ? kScores : kWins) + 12u * static_cast<std::uint32_t>(place);
    RankRow row{static_cast<int>(std::min(m.read32(at), 9u)), "",
                static_cast<int>(m.read32(at + 8))};
    for (std::uint32_t i = 0; i < 3; ++i) row.name += static_cast<char>(m.read8(at + 4 + i));
    if (row.name == "   ")
        row.name = "HKT";
    return row;
}

int survival_place(int score) {
    load();
    for (int i = 0; i < kRankRows; ++i)
        if (survival[static_cast<std::size_t>(i)].value < score)
            return i;
    return -1;
}

void add_survival(int place, int fighter, const std::string& name, int score) {
    load();
    const auto at = survival.begin() + place;
    std::move_backward(at, survival.end() - 1, survival.end());
    *at = {fighter, name, score};
    save();
}

ScoreTables score_tables(Memory& m) {
    static_assert(kWins == kScores + 120);
    ScoreTables tables{};
    for (std::uint32_t i = 0; i < tables.size(); ++i) tables[i] = m.read32(kScores + 4 * i);
    return tables;
}

void put_score_tables(const Ctx& c, Memory& m, const ScoreTables& tables) {
    if (tables == score_tables(m))
        return;
    for (std::uint32_t i = 0; i < tables.size(); ++i) m.write32(kScores + 4 * i, tables[i]);
    call(c, m, kSaveBackup);
}

void clear_rankings(const Ctx& c, Memory& m) {
    // The arcade's own first-start tables, and its own save.
    call(c, m, kResetScores, kScores);
    call(c, m, kResetWins, kWins);
    call(c, m, kSaveBackup);
    loaded = true;
    first_table();
    save();
}

void rank_text(const Ctx& c, Memory& m, const std::string& s, float x, float y, float depth) {
    const auto* font = find_picture(rank_art(52));
    for (const char ch : s) {
        const int n = ch - ' ';
        if (font && n > 0) {
            const float u = 26.0f * static_cast<float>(n % 16),
                        v = 26.0f * static_cast<float>(n / 16);
            const float top = y - 13 - (n / 16 == 1 ? 2.0f : 0.0f);
            draw_part(c, m, *font, {u, v, u + 26, v + 26}, {x, top, x + 26, top + 26}, depth);
        }
        x += 20;
    }
}

bool take_ranking_drawn() {
    return std::exchange(drawn, false);
}

void draw_ranking(const Ctx& c, Memory& m, int page, float depth) {
    drawn = true;
    const auto table = static_cast<Table>(page / 2);
    const auto at = [&](int picture, float x, float y, float d, std::uint32_t colour = kWhite) {
        draw_picture(c, m, rank_art(picture), x, y, d, colour);
    };
    rectangle(c, m, 0, 0, 640, 480, depth, 0xff000000u);
    at(51, 310 - 174, 271 - 152, depth - 0.1f, 0x99ffffffu);
    for (int i = 0; i < 4; ++i)
        rectangle(c, m, 0, 175 + 65.0f * static_cast<float>(i), 640,
                  176 + 65.0f * static_cast<float>(i), depth - 0.15f, 0x4cffffffu);
    rectangle(c, m, 0, 110, 640, 439, depth - 0.12f, 0x4cffffffu);
    // The frame: black bars, a blue line inside the flat ones and a red one inside the upright
    // ones.
    rectangle(c, m, 0, 0, 640, 22, depth - 0.2f, 0xff000000u);
    rectangle(c, m, 0, 458, 640, 480, depth - 0.2f, 0xff000000u);
    rectangle(c, m, 0, 22, 640, 23, depth - 0.25f, 0xff0000ffu);
    rectangle(c, m, 0, 457, 640, 458, depth - 0.25f, 0xff0000ffu);
    rectangle(c, m, 0, 0, 37, 480, depth - 0.5f, 0xff000000u);  // in front of the rows
    rectangle(c, m, 603, 0, 640, 480, depth - 0.5f, 0xff000000u);
    rectangle(c, m, 37, 0, 39, 480, depth - 0.52f, 0xffff0000u);
    rectangle(c, m, 601, 0, 603, 480, depth - 0.52f, 0xffff0000u);
    at(kHeadings[static_cast<std::size_t>(page / 2)], 283 - 320, 49, depth - 0.28f);

    for (int i = 0; i < 5; ++i) {
        const int place = i + page % 2 * 5;
        const auto row = rank_row(m, table, place);
        const auto who = static_cast<std::size_t>(row.fighter);
        const float y = 142 + 66.0f * static_cast<float>(i);
        for (int s = 0; s < 10; ++s) {  // a slanted red panel, two lines at a time
            const float lean = 20.0f - 2.0f * static_cast<float>(s),
                        top = y - 10 + 2.0f * static_cast<float>(s);
            rectangle(c, m, 64 - 60 + lean, top, 64 + 40 + lean, top + 2, depth - 0.4f,
                      0x7fff4b4bu);
        }
        at(46, 64 - 60, y - 13, depth - 0.42f);
        place_label(c, m, place, 56, y - 8, depth - 0.45f);
        at(kIcons[who], 119, y - 13, depth - 0.44f);
        at(kNames[who], 190, y - 13, depth - 0.44f);
        at(54, 310, y - 19, depth - 0.42f);
        rank_text(c, m, row.name, 338, y + 2, depth - 0.45f);
        char value[24];
        if (table == Table::kScore)
            std::snprintf(value, sizeof value, "%d", row.value);
        else if (table == Table::kWins)
            std::snprintf(value, sizeof value, "%d %s", row.value, row.value == 1 ? "win" : "wins");
        else
            std::snprintf(value, sizeof value, "LV%3d", row.value);
        rank_text(c, m, value, 436, y + 4, depth - 0.45f);
    }
}

}  // namespace hnk
