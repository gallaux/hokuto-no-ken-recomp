#include "game.h"

#include "aw_project.h"
#ifdef DREAM_WITH_RENDERER
#include "dream/render/texture.h"
#endif
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/session.h"
#include "game/menu/tab_theme.h"
#include "game/menu/wide.h"
#include "game/ps2/patches.h"

namespace game {

dream::boot::GameProfile profile() {
    auto result = dream::project::kProfile;
    result.patches = hnk::kFactories;
    if (hnk::arcade_only)
        result.patches = result.patches.first(hnk::kArcadeFactories);
    result.scale_audio = hnk::scale_audio;
    // Fixed addresses in sound memory: the music stream, and one voice stream per player.
    result.audio_sources = [](dream::Memory&) {
        dream::AudioSources s;
        s.music = {0x18000};
        s.voices = {0x1c020, 0x20040};
        return s;
    };
#ifdef DREAM_WITH_RENDERER
    result.picture_scene = hnk::picture_scene;
    result.widen = hnk::widen;
    result.menu_theme = hnk::tab_theme;
    static constexpr std::array<const char*, 2> kShown{"ps2_art", "ps2_music"};
    result.shown_patches = kShown;
    static constexpr std::array<const char*, dream::boot::kKeyLines> kButtons{
        "P",      "HP",     "K",     "HK",      "S",          "Provoke",
        "P & HP", "K & HK", "P & K", "HP & HK", "Rec memory", "Play memory"};
    result.button_names = kButtons;
    result.own_volumes = [] { return hnk::console_edition; };
    // Only VQ textures and our menu pictures are ever replaced. The rest keeps the fast GPU paths.
    result.texture_transform_filter = [](const dream::render::TextureInfo& t) {
        return t.vq || hnk::is_menu_picture(t);
    };
#endif
    return result;
}

}  // namespace game
