#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "dream/render/arcade_input.h"

namespace dream::input {

class DeviceManager;

// Compiled on rebind. Only the selected profile for each seat is sampled.
class InputMapper {
public:
    void configure(const render::ArcadeInputMap& map);
    bool menu_key(int scan, bool menu_open) const;
    void update(const DeviceManager& devices, const bool* keys, bool blocked, bool menu_open,
                bool menu_press = false);
    bool player_active(unsigned slot) const { return slot < 2 && active_[slot]; }
    // For a game with its own button screen: the attack buttons' bindings then do nothing, and it
    // gets the eight gamepad buttons and up to 12 keys of its choice instead.
    using Keys = std::array<int, 12>;
    void set_own_buttons(unsigned slot, bool own, const Keys& keys) {
        own_buttons_[slot] = own;
        own_keys_[slot] = keys;
    }
    unsigned own_keys(unsigned slot) const { return key_lines_[slot]; }
    // The last key pressed that has no other use, with a counter from bit 16.
    std::uint32_t typed_key() const { return typed_; }
    bool pad_ready(unsigned slot) const { return ready_[slot]; }
    unsigned pad_buttons(unsigned slot) const { return pad_buttons_[slot]; }
    bool held(render::ArcadeAction a) const { return held_[static_cast<unsigned>(a)]; }
    bool pressed(render::ArcadeAction a) const { return pressed_[static_cast<unsigned>(a)]; }

private:
    using Actions = std::array<bool, render::kArcadeActionCount>;
    struct Rule {
        int scan = 0;
        render::Binding pad;
        unsigned slot = 0;
        unsigned action = 0;
        unsigned mask = 0;
        bool spare = false;  // a key for a player who chose a gamepad: while that is not there
        void apply(Actions& out) const;
    };
    bool free_key(int scan) const;
    std::vector<Rule> rules_;
    std::array<std::string, 3> selected_{};
    std::array<std::uint32_t, 3> instance_{};
    Actions held_{}, pressed_{}, wait_release_{};
    std::array<bool, 2> active_{}, own_buttons_{}, ready_{}, keyboard_{}, chosen_{};
    std::array<Keys, 2> own_keys_{};
    std::array<unsigned, 2> key_lines_{}, key_wait_{};
    std::array<bool, 512> keys_before_{};
    std::uint32_t typed_ = 0;
    std::array<unsigned, 2> pad_buttons_{}, pad_wait_{};
    bool rearm_ = true;
};

}  // namespace dream::input
