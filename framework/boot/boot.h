#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "dream/runtime/audio_levels.h"

#include "boot/arcade_settings.h"
#ifdef DREAM_WITH_RENDERER
#include "dream/render/presentation.h"
#include "dream/render/ui/theme.h"

#include "boot/lobby.h"
#endif
#include "patches/patches.h"

namespace dream {
class Memory;
}

namespace dream::aw {
struct CartChip;
}

namespace dream::render {
struct SpriteLayout;
}

namespace dream::rom {
struct Cartridge;
}

namespace dream::boot {

struct GameProfile {
    std::string_view id;
    const char* title;
    std::span<const aw::CartChip> cart;
    std::span<const PatchFactory> patches;
    const rom::Cartridge* cartridge = nullptr;
    const char* embedded_config = nullptr;
    void (*set_native)(bool) = nullptr;
    ArcadeSettingsFactory arcade_settings = nullptr;
    void (*enable_sprite_tags)(bool) = nullptr;
    std::vector<std::uint32_t> (*capture_sprite_tags)(std::span<const std::uint32_t>) = nullptr;
    void (*capture_state)(Checkpoint&) = nullptr;
    AudioSources (*audio_sources)(Memory&) = nullptr;
    void (*scale_audio)(AudioLevels&) =
        nullptr;  // the game's own volume settings, on top of the menu's
#ifdef DREAM_WITH_RENDERER
    // Authorize only identity pairs with interchangeable machine and frame layouts.
    bool (*accept_legacy_slot)(std::uint64_t stored, std::uint64_t current) = nullptr;
    bool show_master_volume = false;
    std::span<const char* const> button_names = {};  // the lines of key_roles
    // Patches the game's own menus show as well, from kPatchSetting on.
    std::span<const char* const> shown_patches = {};
    bool (*own_volumes)() = nullptr;  // the game's menus have them, and share them with ours
    AudioMenu audio_menu(bool match = false) const noexcept {
        if (!match && own_volumes && own_volumes())
            return AudioMenu::Master;
        if (audio_sources)
            return AudioMenu::Groups;
        return show_master_volume ? AudioMenu::Master : AudioMenu::Hidden;
    }
    render::VerticalCrop crop{};
    const render::SpriteLayout* sprite_layout = nullptr;
    // For the 16:9 view: what the game shows, asked with each render, and its chance to fill the
    // sides of it.
    std::uint32_t (*picture_scene)(Memory&) = nullptr;
    void (*widen)(render::Frame&, std::uint32_t scene) = nullptr;
    render::ui::MenuTheme (*menu_theme)() = nullptr;  // the look of the menu of the Tab key
    LobbyExit (*open_lobby)(Live&, const std::string&, StartMatch&) = nullptr;
#endif
#ifdef DREAM_DEV_INTERPRETER
    std::uint32_t (*scene_id)(Memory&) = nullptr;
#endif
    // A stable superset of all texture types any registered patch may change.
    // Omit it to keep dispatching every decoded texture to legacy patches.
    TextureTransformFilter texture_transform_filter = nullptr;
};

#ifdef DREAM_WITH_RENDERER
int run_game(int argc, char** argv, const GameProfile& game, OpenLobby lobby,
             OpenLobby online = {});
#endif
int run_game(int argc, char** argv, const GameProfile& game);

}  // namespace dream::boot
