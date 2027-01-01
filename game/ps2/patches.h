#pragma once

#include <array>
#include <memory>

#include "game/menu/home.h"
#include "patches/patch.h"

namespace hnk {

std::unique_ptr<dream::boot::Patch> make_art_patch();
std::unique_ptr<dream::boot::Patch> make_music_patch();
std::unique_ptr<dream::boot::Patch> make_alternate_mixes_patch();

inline constexpr std::array kFactories{dream::boot::PatchFactory{make_edition_patch},
                                       dream::boot::PatchFactory{make_kenoh_patch},
                                       dream::boot::PatchFactory{make_warning_patch},
#ifdef DREAM_WITH_RENDERER
                                       dream::boot::PatchFactory{make_art_patch},
#endif
                                       dream::boot::PatchFactory{make_music_patch},
                                       dream::boot::PatchFactory{make_alternate_mixes_patch}};

// Without a PS2 disc the last ones have nothing to offer.
inline constexpr std::size_t kArcadeFactories = 3;

}  // namespace hnk
