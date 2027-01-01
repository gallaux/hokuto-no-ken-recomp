#pragma once

#include <cstdint>

#include "game/menu/engine.h"

namespace hnk {

// Under EXTRA in the menu of the Tab key, and off again with every start of the program. Each is 0
// off, 1 for player 1, 2 for player 2, 3 for both.
struct Cheats {
    std::int32_t life = 0, aura = 0, boost = 0;  // stay full
    std::int32_t fatal = 0;                      // the other one has no star left
    std::int32_t one_hit = 0;                    // the other one is one hit from defeat
};
const Cheats& cheats();  // as chosen

void fill_boost(const engine::Ctx& c, engine::Memory& m, int p);
void cheat_frame(const engine::Ctx& c, engine::Memory& m);  // every frame of a fight
// On the title: takes the scores of fights with cheats out of the arcade's rankings.
void settle_cheats(const engine::Ctx& c, engine::Memory& m);

}  // namespace hnk
