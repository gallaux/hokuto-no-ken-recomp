#pragma once

#include "dream/runtime/sh4/abi.h"

namespace hnk::native {
#define NATIVE_OVERRIDE(address, name) \
    bool name(dream::sh4::Ctx& c, dream::Memory& m);
#include "game/native/overrides.def"
#undef NATIVE_OVERRIDE
}  // namespace hnk::native
