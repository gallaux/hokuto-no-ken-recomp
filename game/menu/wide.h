#pragma once

#include <cstdint>

#include "dream/runtime/memory.h"

namespace dream::render {
struct Frame;
}

namespace hnk {

std::uint32_t picture_scene(dream::Memory& m);
// Fills the sides of a 16:9 picture. Video thread; only what is drawn changes, never the game.
void widen(dream::render::Frame& frame, std::uint32_t scene);

}  // namespace hnk
