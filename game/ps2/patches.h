#pragma once

#include <array>
#include <memory>

#include "game/menu/home.h"
#include "game/menu/options.h"
#include "patches/patch.h"

namespace hnk {

std::unique_ptr<dream::boot::Patch> make_art_patch();
std::unique_ptr<dream::boot::Patch> make_music_patch();
std::unique_ptr<dream::boot::Patch> make_alternate_mixes_patch();

template <std::size_t N>
std::unique_ptr<dream::boot::Patch> make_option_patch() {
    return option_patch(N + 1);
}
inline std::unique_ptr<dream::boot::Patch> make_language_patch() {
    return option_patch(0);  // the one the Arcade edition has too
}

inline constexpr std::array kFactories{dream::boot::PatchFactory{make_edition_patch},
                                       dream::boot::PatchFactory{make_language_patch},
                                       dream::boot::PatchFactory{make_warning_patch},
#ifdef DREAM_WITH_RENDERER
                                       dream::boot::PatchFactory{make_art_patch},
#endif
                                       dream::boot::PatchFactory{make_alternate_mixes_patch},
                                       dream::boot::PatchFactory{make_option_patch<0>},
                                       dream::boot::PatchFactory{make_option_patch<1>},
                                       dream::boot::PatchFactory{make_option_patch<2>},
                                       dream::boot::PatchFactory{make_option_patch<3>},
                                       dream::boot::PatchFactory{make_option_patch<4>},
                                       dream::boot::PatchFactory{make_option_patch<5>},
                                       dream::boot::PatchFactory{make_option_patch<6>},
                                       dream::boot::PatchFactory{make_option_patch<7>},
                                       dream::boot::PatchFactory{make_music_patch},
                                       dream::boot::PatchFactory{make_option_patch<8>},
                                       dream::boot::PatchFactory{make_option_patch<9>},
                                       dream::boot::PatchFactory{make_option_patch<10>},
                                       dream::boot::PatchFactory{make_option_patch<11>},
                                       dream::boot::PatchFactory{make_option_patch<12>},
                                       dream::boot::PatchFactory{make_option_patch<13>},
                                       dream::boot::PatchFactory{make_option_patch<14>},
                                       dream::boot::PatchFactory{make_option_patch<15>},
                                       dream::boot::PatchFactory{make_dev_menu_patch}};

// Without a PS2 disc the last ones have nothing to offer.
inline constexpr std::size_t kArcadeFactories = 3;

}  // namespace hnk
