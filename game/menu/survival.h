#pragma once

#include "game/menu/engine.h"

namespace hnk {

void begin_survival(const engine::Ctx& c, engine::Memory& m);
void survival_frame(engine::Memory& m);  // every frame of a fight
// Where a finished fight leads: the next opponent, or the ranking scene, which shows the result.
int after_survival_fight(engine::Memory& m, int next);
void survival_result(const engine::Ctx& c, engine::Memory& m);  // drawn over the ranking scene
bool survival_result_open();

}  // namespace hnk
