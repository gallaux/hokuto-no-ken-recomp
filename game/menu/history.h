#pragma once

#include <array>
#include <cstdint>

#include "game/menu/engine.h"

namespace hnk {

struct Battle {
    std::uint8_t first, first_colour, second, second_colour, stage;
    std::array<std::uint8_t, 2> stars;
};
inline constexpr std::array<Battle, 19> kBattles{{
    {3, 0, 4, 2, 1, {7, 7}}, {0, 3, 4, 2, 0, {2, 7}}, {0, 0, 8, 0, 0, {5, 3}},
    {0, 0, 4, 0, 1, {7, 3}}, {9, 0, 5, 0, 2, {3, 3}}, {0, 0, 5, 0, 0, {7, 7}},
    {0, 0, 3, 0, 3, {5, 3}}, {5, 0, 1, 0, 0, {1, 7}}, {0, 0, 1, 0, 0, {4, 4}},
    {2, 0, 1, 0, 0, {1, 5}}, {0, 0, 6, 0, 4, {7, 7}}, {9, 0, 6, 0, 0, {7, 7}},
    {5, 0, 6, 0, 0, {1, 3}}, {0, 0, 7, 0, 7, {7, 7}}, {0, 0, 7, 2, 7, {3, 3}},
    {0, 0, 2, 0, 0, {4, 1}}, {2, 0, 1, 0, 5, {1, 2}}, {0, 0, 1, 0, 4, {5, 3}},
    {0, 0, 1, 0, 6, {4, 4}},
}};

// One frame of the album, drawn over the title. False once the player leaves it.
bool take_album_drawn();  // whether it was since the last call
bool history_screen(const engine::Ctx& c, engine::Memory& m, int by, std::uint32_t keys,
                    std::uint32_t held);
void start_history_battle(engine::Memory& m);  // on the way out of the title: fighters and stage
void history_frame(const engine::Ctx& c, engine::Memory& m);  // every frame of a fight
void history_unlock(const engine::Ctx& c, engine::Memory& m, int picture);

void watch_history(const engine::Ctx& c,
                   engine::Memory& m);  // pictures given for a move, every frame

}  // namespace hnk
