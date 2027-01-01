#pragma once

#include "game/menu/engine.h"

namespace hnk {

// The developers' own menu, which the arcade still has (docs/hidden-content.md), from OPTION >
// EXTRA.
void open_dev_menu();
// Where the game may go while it is open.
int dev_next_scene(int now, int next);
// One frame of a fight started from it: Start goes back, the recorder's buttons turn the pages of
// the debug menu.
void dev_fight(const engine::Ctx& c, engine::Memory& m);

}  // namespace hnk
