#pragma once

#include <array>
#include <string>

#include "game/menu/engine.h"

namespace hnk {

enum class Table { kScore, kWins, kSurvival };
struct RankRow {
    int fighter = 0;
    std::string name;
    int value = 0;
};
constexpr int kRankRows = 10, kRankPages = 6;

RankRow rank_row(engine::Memory& m, Table table, int place);
int survival_place(int score);  // -1 when it does not reach the table
void add_survival(int place, int fighter, const std::string& name, int score);
void clear_rankings(const engine::Ctx& c, engine::Memory& m);

// Set 3 of the menu pack: a picture by its PS2 texture number.
constexpr std::uint32_t rank_art(int number) {
    return 3u << 24 | static_cast<std::uint32_t>(number);
}
constexpr std::array kBigNames{7, 20, 23, 6, 21, 19, 24, 22, 5, 8};
// The PS2 result font. `y` is the middle of the line. PS2 0x2bd5c0.
void rank_text(const engine::Ctx& c, engine::Memory& m, const std::string& s, float x, float y,
               float depth);
// Half of the high scores, win records or Survival scores, as the PS2 Option screen shows them.
// Uses depths from `depth` down to `depth` - 0.6.
void draw_ranking(const engine::Ctx& c, engine::Memory& m, int page, float depth);
// The arcade's two tables as they are in memory. Put back, they are saved as well.
using ScoreTables = std::array<std::uint32_t, 60>;
ScoreTables score_tables(engine::Memory& m);
void put_score_tables(const engine::Ctx& c, engine::Memory& m, const ScoreTables& tables);
bool take_ranking_drawn();  // whether it was drawn since the last call

}  // namespace hnk
