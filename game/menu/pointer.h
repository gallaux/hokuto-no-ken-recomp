#pragma once

#include <cstdint>

#include "game/menu/engine.h"

namespace hnk {

// The mouse in the game's own menus. A menu says where its lines are as it draws them, and asks at
// the next picture, before it looks at the buttons. Not in an online match, where both computers
// have to see the same.
struct Pointed {
    int line = -1;           // under the mouse, when it moved or clicked
    std::uint32_t keys = 0;  // what the click stands for: those of its place, or kSecond
    bool clicked = false;
    int wheel = 0;  // steps, up counting up. For lists that scroll
    float x = 0, y = 0;
};
Pointed pointed();
// Lies over what was said before.
void pointer_line(int line, float x0, float y0, float x1, float y1,
                  std::uint32_t keys = engine::kAttack);
// The usual way: the line under the mouse is chosen. Returns the keys to add.
std::uint32_t follow_pointer(const engine::Ctx& c, engine::Memory& m, std::int32_t& chosen);
void forget_pointer();   // the lines said so far are gone: another question is on the screen
void pointer_refresh();  // every screen refresh

}  // namespace hnk
