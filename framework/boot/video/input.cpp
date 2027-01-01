#include "boot/boot_video.h"

#ifdef DREAM_WITH_RENDERER
#include <array>
#include <bit>
#include <fstream>
#include <iterator>
#include <utility>

#include "boot/video/panel.h"
#include "patches/patches.h"

namespace dream::boot {
namespace {

// Gamepad buttons in the order of pad_roles.
constexpr std::array kPadButtonNames{
    "x", "y", "a", "b", "rightshoulder", "righttrigger", "leftshoulder", "lefttrigger"};

}  // namespace

// What the game made of the buttons and keys, and what each player holds.
void Live::use_game_controls() {
    const auto& mouse = window.pointer();
    if (const int before = std::exchange(pointer_wheel_, mouse.wheel); before != mouse.wheel)
        pointer_wheel += mouse.wheel - before;
    const std::array<unsigned, 3> counts{mouse.moves, mouse.clicks, mouse.backs};
    if (const auto before = std::exchange(pointer_counts_, counts); before != counts) {
        const auto [w, h] = window.drawable_extent();
        pointer_at =
            std::bit_cast<std::uint64_t>(presentation_.guest_place(mouse.x, mouse.y, w, h));
        pointer_moves += counts[0] - before[0];
        pointer_clicks += counts[1] - before[1];
        pointer_backs += counts[2] - before[2];
    }
    imgui.set_own_buttons(own_buttons);
    if (const auto asked = imgui.take_own_changes(); !asked.empty()) {
        std::lock_guard lock(button_changes.mutex);
        for (const auto& a : asked)
            button_changes.asked.push_back({a.player, a.line, a.button, a.pad});
    }
    if (own_buttons && !button_changes.waiting()) {
        std::array<render::ui::ImGuiOverlay::OwnButtons, 2> now;
        for (unsigned p = 0; p < 2; ++p)
            for (unsigned k = 0; k < kKeyLines; ++k) {
                const auto key = key_roles[p][k].load();
                now[p].keys[k] = static_cast<int>(key & 0xffff);
                for (unsigned b = 0; b < now[p].pad.size(); ++b)
                    if ((pad_roles[p] >> (8 * b) & 0xff) == key >> 16)
                        now[p].pad[b] = static_cast<std::uint8_t>(k);
            }
        imgui.sync_own_buttons(button_names, now);
    }
    for (unsigned p = 0; p < 2; ++p) {
        std::array<int, kKeyLines> keys{};
        for (unsigned k = 0; k < keys.size(); ++k)
            keys[k] = static_cast<int>(key_roles[p][k] & 0xffff);
        window.set_own_buttons(p, own_buttons, keys);
        auto kind = PadKind::kKeyboard;
        if (window.pad_ready(p) && imgui.pad_learnt(static_cast<int>(p))) {
            kind = PadKind::kNumbered;
            for (unsigned b = 0; b < kPadButtonNames.size(); ++b)
                pad_numbers[p][b] =
                    pack_text(imgui.pad_label(static_cast<int>(p), kPadButtonNames[b]));
        } else if (window.pad_ready(p)) {
            const auto guide = imgui.pad_label(static_cast<int>(p), "guide");
            kind = guide == "PS"     ? PadKind::kPlayStation
                   : guide == "Home" ? PadKind::kSwitch
                                     : PadKind::kXbox;
        }
        pad_kind[p] = kind;
        const auto start = static_cast<unsigned>(p ? dream::render::ArcadeAction::P2Start
                                                   : dream::render::ArcadeAction::P1Start);
        for (unsigned i = 0; i < 2; ++i) {  // the coin is Select
            const auto action = static_cast<dream::render::ArcadeAction>(start + i);
            if (const int key = start_asked[p][i].exchange(0)) {
                imgui.bind_key(action, window.key_name(key));
                window.set_arcade_input(imgui.take_arcade_input());
            }
            const auto& map = window.arcade_input();
            start_keys[p][i] = window.key_code(map.get_device_binding(action, false).code);
            start_names[p][i] = pack_text(
                imgui.pad_label(static_cast<int>(p), map.get_device_binding(action, true).code));
        }
    }
}

void Live::read_controls(dream::maple::ControllerState& pad1, dream::maple::ControllerState& pad2,
                         bool& coin1, bool& coin2) const {
    using dream::render::ArcadeAction;
    auto one = read_panel(window, ArcadeAction::P1Up);
    auto two = read_panel(window, ArcadeAction::P2Up);
    unsigned held = 0, extra = 0;
    for (unsigned p = 0; p < 2; ++p) {
        const unsigned buttons = window.pad_buttons(p), lines = window.own_keys(p);
        held |= buttons << (8 * p);
        if (!own_buttons)
            continue;
        unsigned roles = roles_of(buttons, pad_roles[p]);
        for (unsigned i = 0; i < kKeyLines; ++i)
            if (lines >> i & 1)
                roles |= key_roles[p][i] >> 16;
        (p ? two : one).buttons |= attack_bits(roles);
        extra |= (roles >> 5 & 7) << (3 * p);
    }
    if (window.arcade_held(ArcadeAction::SysService))
        one.buttons |= static_cast<std::uint16_t>(1u << 14);
    if (window.arcade_held(ArcadeAction::SysTest))
        one.buttons |= static_cast<std::uint16_t>(1u << 15);
    pad_buttons = held;
    extra_buttons = extra;
    typed_key = window.typed_key();
    pad1 = one.controller();
    pad2 = two.controller();
    coin1 = one.coin;
    coin2 = two.coin;
}

void Live::load_arcade_input() {
    auto map = dream::render::ArcadeInputMap::defaults();
    if (!bindings_path.empty()) {
        std::ifstream in(bindings_path, std::ios::binary);
        if (in) {
            std::string text((std::istreambuf_iterator<char>(in)), {});
            map = dream::render::ArcadeInputMap::from_text(text);
        }
    }
    window.set_arcade_input(map);
    imgui.sync_arcade_input(map);
}

void Live::save_arcade_input() {
    if (bindings_path.empty())
        return;
    std::ofstream out(bindings_path, std::ios::binary | std::ios::trunc);
    if (out)
        out << window.arcade_input().to_text();
}

}  // namespace dream::boot
#endif
