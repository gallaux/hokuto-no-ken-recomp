#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

#include "dream/runtime/menu_option.h"

namespace dream {

// Retain TOML types and precision until the registered option validates the value.
using PatchSettings = std::map<std::string, std::variant<bool, std::int64_t>, std::less<>>;

bool read_patch_settings(const std::filesystem::path& path, PatchSettings& settings,
                         std::string& error, bool require_patches_table = false);

enum class PatchPage { Game, Display, Sound, Cheats };

// The overlay stores these descriptors for one run. Their text is owned by the game profile.
struct PatchMenuEntry {
    const char* key;
    const char* label;
    const char* description;
    MenuOption option;
    bool live = false;
    std::span<const std::string_view> legacy_keys = {};

    PatchPage page = PatchPage::Game;
    bool separator_before = false;
    // Too much of a change to wait for some later start: asks to restart, and forgets it if
    // refused.
    bool ask_restart = false;
    // Shown only while another entry has this value: it does nothing otherwise.
    const char* needs_key = nullptr;
    int needs_value = 0;
    std::optional<int> running = {};  // what this run uses, when a command line chose otherwise

    // Cheats have an immediate, persistent selection. Other live patches report guest state.
    bool persistent() const { return !live || page == PatchPage::Cheats; }

    // A missing key uses the declared default. A malformed value has no valid selection.
    std::optional<int> configured_value(const PatchSettings& settings) const;
};

}  // namespace dream
