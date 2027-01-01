#pragma once

#include <array>
#include <cstdint>

#include "dream/render/window.h"
#include "dream/runtime/maple/maple.h"

namespace dream::boot {

// Both window modes use the same cabinet wiring. Service and Test are
// system controls, added separately by the offline cabinet.
struct PanelButtons {
    std::uint16_t buttons = 0;
    bool coin = false;

    maple::ControllerState controller() const {
        maple::ControllerState pad{};
        pad.buttons = static_cast<std::uint16_t>(~buttons);
        return pad;
    }
};

// What the held gamepad buttons do together, by a game's own table: see pad_roles.
constexpr unsigned roles_of(unsigned buttons, std::uint64_t table) {
    unsigned roles = 0;
    for (unsigned b = 0; b < 8; ++b)
        if (buttons >> b & 1)
            roles |= static_cast<unsigned>(table >> (8 * b) & 0xff);
    return roles;
}
constexpr std::uint16_t attack_bits(unsigned roles) {
    constexpr std::array bits{maple::kA, maple::kB, maple::kC, maple::kX, maple::kY};
    unsigned out = 0;
    for (unsigned i = 0; i < bits.size(); ++i)
        if (roles >> i & 1)
            out |= bits[i];
    return static_cast<std::uint16_t>(out);
}

inline PanelButtons read_panel(const render::Window& window, render::ArcadeAction first) {
    using render::ArcadeAction;
    constexpr std::array bits{maple::kUp, maple::kDown, maple::kLeft, maple::kRight,
                              maple::kA,  maple::kB,    maple::kC,    maple::kX,
                              maple::kY,  maple::kZ,    maple::kStart};
    const auto read = [&](unsigned offset) {
        auto action = static_cast<ArcadeAction>(static_cast<unsigned>(first) + offset);
        return window.arcade_held(action);
    };
    PanelButtons panel;
    for (unsigned i = 0; i < bits.size(); ++i)
        if (read(i))
            panel.buttons |= bits[i];
    panel.coin = read(static_cast<unsigned>(bits.size()));
    return panel;
}

}  // namespace dream::boot
