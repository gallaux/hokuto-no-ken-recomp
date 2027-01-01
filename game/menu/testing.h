#pragma once

#include "game/menu/engine.h"

namespace hnk {

extern bool test_plain_start;
extern int test_scene;  // entered in place of the title, or -1  // HNK_PLAIN_START=1: warning, then
                        // menu; tests count frames from it
extern bool test_trace;              // HNK_SCENE_TRACE: report what the menus and modes do
extern std::uint32_t fight_updates;  // counted by the fight, compared with screen refreshes

void test_frame(engine::Memory& m);  // every screen refresh
void test_moves(const engine::Ctx& c,
                engine::Memory& m);  // every frame of a fight, in both editions

}  // namespace hnk
