#include "game/online/match.h"

#include <algorithm>
#include <atomic>

#include "dream/runtime/maple/maple.h"

#include "boot/online.h"
#include "game/menu/options.h"
#include "game/menu/session.h"
#include "patches/patches.h"

namespace hnk {
namespace {

// What travels for each player: the pad the game reads in the low half, and above it Select, the
// eight buttons, the taunt button, and what kind of controller it is.
constexpr unsigned kButtonShift = 17, kTaunt = 1u << 25, kKindShift = 26;

std::uint32_t word(int p) {
    return session.online_input[static_cast<std::size_t>(p)];
}

std::atomic<bool> g_over{false}, g_leaving{false};
constexpr int kSettled = 30;  // refreshes: more than the network ever takes back

}  // namespace

unsigned coin_switches() {
    if (!session.online)
        return dream::boot::coin_switches;
    return (word(0) >> 16 & 1) | (word(1) >> 16 & 1) << 1;
}

unsigned extra_buttons() {
    if (!session.online)
        return dream::boot::extra_buttons;
    return (word(0) & kTaunt ? 1u : 0u) | (word(1) & kTaunt ? 1u << 3 : 0u);
}

unsigned pad_buttons() {
    if (!session.online)
        return dream::boot::pad_buttons;
    return (word(0) >> kButtonShift & 0xff) | (word(1) >> kButtonShift & 0xff) << 8;
}

int pad_kind(int p) {
    if (!session.online)
        return static_cast<int>(dream::boot::pad_kind[static_cast<std::size_t>(p)].load());
    return static_cast<int>(word(p) >> kKindShift & 3);
}

void online_frame() {
    if (!session.online)
        return;
    if (session.online_exit && session.online_exit < kSettled && ++session.online_exit == kSettled)
        g_over = true;
    g_leaving = session.online_exit != 0;
}

bool online_over() {
    return g_over;
}

bool online_leaving() {
    return g_leaving;
}

#ifdef DREAM_NETPLAY
dream::netplay::Adapter online_adapter() {
    using namespace dream::netplay;
    static constexpr std::array<std::string_view, 3> kPatches{"playable_kenoh", "ps2_art",
                                                              "ps2_music"};
    static const std::array<RoomRule, 1> kRules{
        RoomRule{"match", "match", dream::MenuOption::number(0, kOnlineRuleSets - 1, 1, 0)}};
    Adapter a;
    a.enabled_patches = kPatches;
    a.rules = kRules;
    a.set_rules = [](const RuleValues& values) {
        session = {};
        session.online = 1;
        const auto view = dream::boot::online.view();
        for (std::size_t p = 0; p < 2; ++p) {
            const auto& name = view.names[p];
            std::copy_n(name.begin(), std::min<std::size_t>(name.size(), 11),
                        session.online_names[p].begin());
        }
        g_over = g_leaving = false;
        use_online_rules(values[0]);
    };
    a.boot_buttons = [](std::uint64_t frame) {  // past the makers' names and the film
        return static_cast<std::uint16_t>(frame < 130 && frame % 32 < 8 ? dream::maple::kStart : 0);
    };
    a.first_step = 240;  // both have joined on the character select
    a.finished = online_over;
    a.leaving = online_leaving;
    a.latch = [](const std::array<std::uint32_t, 2>& keys) {
        // Only the half above the arcade's own buttons: those may be corrected without running a
        // step again.
        for (std::size_t p = 0; p < keys.size(); ++p) session.online_input[p] = keys[p] & ~0xffffu;
    };
    return a;
}
#endif

}  // namespace hnk
