#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/menu/engine.h"

namespace hnk {

// What one player's attack buttons do. Lines are those of the KEY CONFIG screen, P to PLAY MEMORY.
struct ButtonLayout {
    static constexpr int kLines = 12;
    // For each of the eight gamepad buttons, in the order of dream::boot::pad_roles. PS2 0x2fb550.
    std::array<std::uint8_t, 8> pad{0, 1, 2, 3, 4, 5, 10, 11};
    std::array<std::uint16_t, kLines> keys{};  // for each line, an SDL scancode or 0
    std::int32_t type = 0;                     // of ButtonType
};
enum ButtonType : std::int32_t { kAuto, kXbox, kPlayStation, kSwitch, kKeyboard, kTypes };
extern std::array<ButtonLayout, 2> layouts;

std::string layouts_text();  // lines for the settings file
bool read_layouts(const std::string& key, const std::string& value);
void use_layouts();  // tells the host, every frame
std::string button_name(int player, int line);
std::string menu_button_name(int player, bool top);  // the left or the top one, for menus

void reset_buttons(int player);  // the gamepad's
void open_key_config();
// One frame of the screen, drawn over whatever is there. False once the player leaves it.
bool key_config(const engine::Ctx& c, engine::Memory& m, float depth, bool clear_text);

// Buttons for menus. A gamepad confirms with its bottom button and goes back with its right one,
// whatever the fight buttons are set to. Call once a frame.
std::uint32_t menu_keys(engine::Memory& m, int player, bool shoulders = false);
std::uint32_t menu_held(engine::Memory& m, int player);

// Directions pressed or repeating while held, by the game's own rule: after 40 frames, then a
// quarter sooner each time.
inline std::uint32_t repeating(engine::Memory& m, int player) {
    return m.read32(engine::pad(player) + 56) & engine::kDirections;
}

}  // namespace hnk
