#pragma once

#include "game/menu/engine.h"

namespace hnk {

// Setting up a controller nobody knows, by pressing its buttons as their lines light up. True while
// the screen is there. open_pad_setup() opens it, or the first press on such a controller where
// that is `offered`.
bool pad_setup_screen(const engine::Ctx& c, engine::Memory& m, float depth, bool offered);
void open_pad_setup();

}  // namespace hnk
