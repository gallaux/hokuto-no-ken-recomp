#pragma once

#include "game/menu/engine.h"

namespace hnk {

extern bool g_ps2_balance;  // Console edition only
bool run_rebalanced(engine::Ctx& c, engine::Memory& m);

}  // namespace hnk
