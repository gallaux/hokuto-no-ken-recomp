#pragma once

#include <atomic>

#include "boot/boot_video.h"
#include "boot/video/panel.h"
#include "boot/video/video_queue.h"
#include "netplay/history.h"
#include "patches/patches.h"

namespace dream::netplay {

// Both peers play their own P1 profile. The session assigns the remote seat.
inline void publish_window_input(const render::Window& window, boot::VideoQueue& queue) {
    if (!window.arcade_active(0)) {
        queue.clear_input();
        return;
    }
    const auto held = boot::read_panel(window, render::ArcadeAction::P1Up);
    queue.publish_input(held.controller(), {}, held.coin, false);
}

// For a game with its own button screen: what the pad has no room for travels in bits 17 to 27 of
// the same word. The eight buttons as they are held, the first extra switch, and the kind of
// controller, for the names the game shows.
struct GameInput {
    std::atomic<std::uint32_t> high{0};

    void clear(boot::VideoQueue& queue) {
        queue.clear_input();
        high = 0;
    }
    void publish(boot::Live& live, boot::VideoQueue& queue) {
        if (!live.window.arcade_active(0)) {
            clear(queue);
            return;
        }
        maple::ControllerState mine, other;
        bool coin_switch = false, other_coin_switch = false;
        live.read_controls(mine, other, coin_switch, other_coin_switch);
        mine.buttons |= 0xc000u;  // Service and Test belong to the cabinet at home
        const auto kind = static_cast<unsigned>(boot::pad_kind[0].load());
        high = (boot::pad_buttons & 0xffu) << 17 | (boot::extra_buttons & 1u) << 25 |
               (kind > 3 ? 1u : kind) << 26;
        queue.publish_input(mine, {}, coin_switch, false);
    }
};

// LocalInput owns SOCD and caches the resolved sample for retries of this frame.
inline std::uint32_t read_window_input(const boot::VideoQueue& queue) {
    maple::ControllerState unused;
    bool p1_coin, unused_coin;
    const auto pad = queue.read_input(unused, p1_coin, unused_coin);
    return static_cast<std::uint16_t>(~pad.buttons) | (p1_coin ? coin : 0u);
}

}  // namespace dream::netplay
