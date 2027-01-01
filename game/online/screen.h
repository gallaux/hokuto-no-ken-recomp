#pragma once

#include <cstdint>

#include "game/menu/engine.h"

namespace hnk {

bool online_available();
void open_online();
// One frame. False once the player leaves it.
bool online_screen(const engine::Ctx& c, engine::Memory& m, std::uint32_t keys);

}  // namespace hnk
