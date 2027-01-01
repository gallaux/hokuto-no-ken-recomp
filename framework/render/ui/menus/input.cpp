#include <algorithm>
#include <array>
#include <cstdio>
#include <span>
#include <utility>

#include "dream/render/ui/overlay.h"
#include "dream/render/window.h"
#include "dream/runtime/i18n.h"

#include "../widgets.h"

namespace dream::render::ui {

namespace {

constexpr int kSystemSlot = 2;

const char* arrow(std::string_view direction) {
    if (direction == "up")
        return "↑";
    if (direction == "down")
        return "↓";
    if (direction == "left")
        return "←";
    if (direction == "right")
        return "→";
    return "";
}

// The buttons a game's own screen has: left, top, bottom, right, then the shoulders.
constexpr std::array<std::string_view, 8> kOwnCodes{
    "x", "y", "a", "b", "rightshoulder", "righttrigger", "leftshoulder", "lefttrigger"};

std::string sign(std::size_t code) {  // in UTF-8
    return {static_cast<char>(0xe0 | code >> 12), static_cast<char>(0x80 | (code >> 6 & 63)),
            static_cast<char>(0x80 | (code & 63))};
}

// The picture of a button or direction, or nothing when there is none.
std::string button_sign(const Binding& b, const input::DeviceInfo* device) {
    if (!menu_skin || !menu_skin.values->FindGlyphNoFallback(kButtonSigns) || !device ||
        device->raw)
        return {};
    const std::string_view code = b.code;
    constexpr std::array<std::string_view, 4> kDirections{"dpup", "dpdown", "dpleft", "dpright"};
    for (std::size_t i = 0; i < kDirections.size(); ++i)
        if (code == kDirections[i])
            return sign(kPadSigns + i);
    if (code == "leftx" || code == "lefty")
        return sign(kStickSigns + (code == "leftx" ? 2u : 0u) + (b.sign > 0 ? 1u : 0u));
    const auto at = std::ranges::find(kOwnCodes, code);
    if (at == kOwnCodes.end() || device->learnt)
        return {};
    const auto guide = device->labels.find("guide");
    const std::string_view maker = guide == device->labels.end() ? "" : guide->second;
    const std::size_t kind = maker == "PS" ? 1 : maker == "Home" ? 2 : 0;
    return sign(kButtonSigns + 8 * kind + static_cast<std::size_t>(at - kOwnCodes.begin()));
}

std::string pretty_key_label(const Binding& b, const input::DeviceInfo* device) {
    if (!b.bound())
        return dream::i18n::tr("ui.unbound");
    if (const auto picture = button_sign(b, device); !picture.empty())
        return picture;
    if (b.source == BindSource::Key)
        return b.code == "`" ? "~" : b.label();
    const std::string_view code = b.code;
    if (code.starts_with("raw_b"))
        return dream::i18n::format("ui.raw_button", {code.substr(5)});
    if (code.starts_with("raw_a"))
        return dream::i18n::format("ui.raw_axis", {code.substr(5)}) + (b.sign < 0 ? " -" : " +");
    if (code.starts_with("raw_h")) {
        const auto sep = code.find('_', 5);
        if (sep != std::string_view::npos)
            return dream::i18n::format("ui.raw_hat", {code.substr(5, sep - 5)}) + " " +
                   arrow(code.substr(sep + 1));
    }
    if (code.starts_with("dp") && *arrow(code.substr(2)))
        return std::string(dream::i18n::tr("ui.dpad")) + " " + arrow(code.substr(2));
    if (code == "leftx" || code == "lefty" || code == "rightx" || code == "righty") {
        const auto* stick =
            dream::i18n::tr(code.front() == 'l' ? "ui.left_stick" : "ui.right_stick");
        return std::string(stick) + " " +
               (code.back() == 'x' ? (b.sign < 0 ? "←" : "→") : (b.sign < 0 ? "↑" : "↓"));
    }
    if (device) {
        const auto it = device->labels.find(b.code);
        if (it != device->labels.end())
            return it->second;
    }
    return b.label();
}

// The menu draws its value against the right edge. Clip long USB names at a UTF-8 boundary,
// leaving space for both the label and a disconnected device's status.
std::string fit_value(std::string value, const char* label, float scale, const char* suffix = "") {
    const float available = ImGui::GetContentRegionAvail().x - 32.0f * scale -
                            ImGui::CalcTextSize(label).x - ImGui::CalcTextSize(suffix).x;
    if (ImGui::CalcTextSize(value.c_str()).x > available) {
        const char* end = nullptr;
        ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),
                                        std::max(1.0f, available - ImGui::CalcTextSize("...").x),
                                        0.0f, value.c_str(), nullptr, &end);
        if (end)
            value.resize(static_cast<std::size_t>(end - value.c_str()));
        value += "...";
    }
    return value + suffix;
}

std::string format_combo_mask(std::uint8_t mask) {
    std::string out;
    for (unsigned b = 0; b < 6; ++b) {
        if (mask & (1u << b)) {
            if (!out.empty())
                out += '+';
            out += static_cast<char>('1' + b);
        }
    }
    return out;
}

}  // namespace

bool ImGuiOverlay::capture_pending() const {
    std::lock_guard lock(mutex_);
    return is_capturing();
}

void ImGuiOverlay::sync_arcade_input(const ArcadeInputMap& map) {
    std::lock_guard lock(mutex_);
    arcade_map_ = map;
}

std::vector<ArcadeInputMap::Pad> ImGuiOverlay::known_pads() const {
    std::vector<ArcadeInputMap::Pad> pads;
    for (const auto& d : devices_) pads.push_back({d.key, d.name, d.raw});
    return pads;
}

bool ImGuiOverlay::sync_devices(const std::vector<input::DeviceInfo>& devices) {
    std::lock_guard lock(mutex_);
    if (choices_ &&
        (page_ == Page::SystemInput || page_ == Page::GameInput || page_ == Page::ComboList))
        choices_.reset();
    devices_ = devices;
    return arcade_map_.assign_pads(known_pads());
}

void ImGuiOverlay::use_keyboard(int player, bool yes) {
    std::lock_guard lock(mutex_);
    // Taking the keyboard back must not undo a gamepad chosen by hand.
    if (!yes && !(arcade_map_.chosen[player] && arcade_map_.selected_device[player].empty()))
        return;
    arcade_map_.select_device(player, "", "", false);
    arcade_map_.chosen[player] = yes;
    arcade_map_.assign_pads(known_pads());
    save_config_toml();
}

void ImGuiOverlay::bind_key(ArcadeAction action, const std::string& key) {
    std::lock_guard lock(mutex_);
    arcade_map_.set_device_binding(action, false, {BindSource::Key, key});
    save_config_toml();
}

bool ImGuiOverlay::pad_learnt(int player) const {
    std::lock_guard lock(mutex_);
    const auto* device = active_device(player);
    return device && device->learnt;
}

std::string ImGuiOverlay::pad_label(int player, const std::string& button) const {
    std::lock_guard lock(mutex_);
    const auto* device = active_device(player);
    if (!device)
        return {};
    const auto label = device->labels.find(button);
    return label == device->labels.end() ? std::string{} : label->second;
}

const input::DeviceInfo* ImGuiOverlay::active_device(int slot) const {
    const auto& key = arcade_map_.selected_device[slot];
    for (const auto& d : devices_)
        if (d.key == key)
            return &d;
    return nullptr;
}

// The game's own button screen has no use for a controller whose layout nobody knows.
bool ImGuiOverlay::own_buttons_for(int slot) const {
    const auto* device = active_device(slot);
    return own_buttons_ && !(device && device->raw);
}

bool ImGuiOverlay::device_available(int slot) const {
    return arcade_map_.selected_device[slot].empty() || active_device(slot) != nullptr;
}

std::string ImGuiOverlay::capture_device() const {
    std::lock_guard lock(mutex_);
    return is_capturing() ? capture_device_ : std::string{};
}

void ImGuiOverlay::finish_capture(const Binding& captured, bool cancelled) {
    std::lock_guard lock(mutex_);
    const int slot = page_ == Page::SystemInput ? kSystemSlot : player_tab_;
    const auto* device = active_device(slot);
    const bool is_pad = !capture_device_.empty();
    // Never commit an event from a reconnected device, even if it reused the saved profile.
    if (!cancelled && is_capturing() && captured.bound() &&
        capture_device_ == arcade_map_.selected_device[slot] &&
        is_pad == (captured.source != BindSource::Key) &&
        (!is_pad || (device && device->instance == capture_instance_))) {
        if (capturing_.kind == TargetKind::Action) {
            arcade_map_.set_device_binding(static_cast<ArcadeAction>(capturing_.action), is_pad,
                                           captured);
            if (!is_pad)  // it has one use
                take_key_from_own(Window::key_code(captured.code));
        } else if (capturing_.kind == TargetKind::Own) {
            OwnChange change{player_tab_, capturing_.action, 0, is_pad};
            if (is_pad) {
                const auto at = std::ranges::find(kOwnCodes, captured.code);
                change.button = static_cast<int>(at - kOwnCodes.begin());
                if (at != kOwnCodes.end())
                    ask_own(change);
            } else if (!key_has_use(captured.code)) {
                change.button = Window::key_code(captured.code);
                ask_own(change);
            }
        } else {
            auto& combo = arcade_map_.combos[capturing_.combo_player][capturing_.combo_slot];
            (is_pad ? combo.pad : combo.kbd) = captured;
        }
        save_config_toml();
    }
    capturing_ = {};
    reset_input();
}

void ImGuiOverlay::draw_input_page(float scale) {
    draw_title(dream::i18n::tr("menu.input"), scale);

    if (nav().row("##game_input", dream::i18n::tr("menu.game_input"), scale, ">"))
        page_ = Page::GameInput;
    // The game's own lines have pairs of buttons among them.
    if (!own_buttons_ &&
        nav().row("##combo_input", dream::i18n::tr("menu.combo_input"), scale, ">"))
        page_ = Page::ComboList;
    if (nav().row("##sys_input", dream::i18n::tr("menu.sys_input"), scale, ">"))
        page_ = Page::SystemInput;

    draw_rule(scale);
    if (nav().row("##input_back", dream::i18n::tr("ui.back"), scale))
        page_ = parent_page(page_);
}

ArcadeInputMap ImGuiOverlay::take_arcade_input() const {
    std::lock_guard lock(mutex_);
    return arcade_map_;
}

void ImGuiOverlay::begin_or_toggle_capture(const Target& target, Actions& actions) {
    const int slot = page_ == Page::SystemInput ? kSystemSlot : player_tab_;
    if (!device_available(slot))
        return;
    reset_input();
    if (capturing_ == target) {
        capturing_ = {};
        actions.cancel_capture = true;
    } else if (!is_capturing()) {
        const auto* device = active_device(slot);
        capture_device_ = arcade_map_.selected_device[slot];
        capture_instance_ = device ? device->instance : 0;
        capturing_ = target;
        actions.request_capture = true;
    }
}

void ImGuiOverlay::draw_device_selector(Actions& actions, float scale, bool system) {
    if (!system && !match_mode_) {
        if (const auto player =
                choice_row("##player", i18n::tr("ui.player"), scale, {"1P", "2P"}, player_tab_))
            player_tab_ = *player;
    }
    const int slot = system ? kSystemSlot : player_tab_;
    const auto& key = arcade_map_.selected_device[slot];
    const auto* active = active_device(slot);
    const char* label = dream::i18n::tr("ui.device");
    std::string value = dream::i18n::tr("ui.keyboard");
    if (!key.empty()) {
        const auto& name = active ? active->name : arcade_map_.selected_name[slot];
        const char* status = !active       ? dream::i18n::tr("ui.reconnect")
                             : active->raw ? dream::i18n::tr("ui.raw")
                                           : "";
        // Keep the ordinal visible when two identical controllers have long names.
        auto ordinal = name.rfind(" #");
        if (ordinal != std::string::npos &&
            name.find_first_not_of("0123456789", ordinal + 2) != std::string::npos)
            ordinal = std::string::npos;
        std::string suffix = ordinal == std::string::npos ? "" : name.substr(ordinal);
        suffix += status;
        suffix += " >";
        value = fit_value("< " + name.substr(0, ordinal), label, scale, suffix.c_str());
    }
    // Do not retain pointers in the chooser. Resolve the selected entry against
    // the current snapshots, and discard the list entirely after hot-plug.
    std::vector<const input::DeviceInfo*> devices{nullptr};
    std::vector<std::string> labels{dream::i18n::tr("ui.keyboard_name")};
    int pos = key.empty() ? 0 : -1;
    for (const auto& d : devices_) {
        if (!system && !match_mode_ && d.key == arcade_map_.selected_device[1 - slot])
            continue;
        if (&d == active)
            pos = static_cast<int>(devices.size());
        devices.push_back(&d);
        labels.push_back(d.name + (d.raw ? dream::i18n::tr("ui.raw") : ""));
    }
    if (const auto next =
            choice_row("##device", label, scale, labels, pos, 0, true, value.c_str())) {
        const auto* picked = devices[*next];
        // Both peers play their local P1 profile. A controller assigned to P2
        // offline may be reused here without changing the saved profiles.
        if (match_mode_ && !system && picked && picked->key == arcade_map_.selected_device[1])
            arcade_map_.select_device(1, "", "", false);
        if (arcade_map_.select_device(slot, picked ? picked->key : "", picked ? picked->name : "",
                                      picked && picked->raw)) {
            if (!system) {
                // Picking what a player would get anyway leaves the choice automatic.
                auto automatic = arcade_map_;
                automatic.select_device(slot, "", "", false);
                automatic.chosen[slot] = false;
                automatic.assign_pads(known_pads());
                if (automatic.selected_device[slot] == arcade_map_.selected_device[slot])
                    arcade_map_.chosen[slot] = false;
                // A gamepad given up here may now go to the other player.
                arcade_map_.assign_pads(known_pads());
            }
            actions.bindings_changed = true;
        }
    }
    draw_rule(scale, 6);
}

void ImGuiOverlay::draw_binding_row(ArcadeAction act, int slot, Actions& actions, float scale) {
    const Target tgt{TargetKind::Action, static_cast<int>(act), 0, 0};
    const bool is_cap = (capturing_ == tgt);
    const bool pad = !arcade_map_.selected_device[slot].empty();
    const auto* device = active_device(slot);
    std::string value;
    if (is_cap) {
        value = dream::i18n::tr("ui.press_key");
    } else {
        for (const auto& binding : arcade_map_[act]) {
            if (!binding.bound() || (binding.source != BindSource::Key) != pad)
                continue;
            if (!value.empty())
                value += button_sign(binding, device).empty() ? " / " : " ";
            value += pretty_key_label(binding, device);
        }
        if (value.empty())
            value = dream::i18n::tr("ui.unbound");
    }
    const char* label = arcade_action_label(act);
    value = fit_value(std::move(value), label, scale);
    const std::string id = std::string("##") + arcade_action_key(act);
    const auto row = nav().row(id.c_str(), label, scale, value.c_str(), is_cap, RowKind::Binding,
                               !pad || device);
    if (row.activate)
        begin_or_toggle_capture(tgt, actions);
    if (row.clear) {
        arcade_map_.toggle_default_binding(act, pad);
        actions.bindings_changed = true;
    }
}

void ImGuiOverlay::change(std::array<OwnButtons, 2>& buttons, const OwnChange& change) {
    auto& mine = buttons[static_cast<std::size_t>(change.player)];
    const auto line = static_cast<std::size_t>(change.line);
    if (change.pad) {
        auto& button = mine.pad[static_cast<std::size_t>(change.button)];
        const auto before = button;
        std::ranges::replace(mine.pad, static_cast<std::uint8_t>(line), before);
        button = static_cast<std::uint8_t>(line);
        return;
    }
    if (change.button) {
        const int before = mine.keys[line];
        std::ranges::replace(buttons[static_cast<std::size_t>(1 - change.player)].keys,
                             change.button, 0);
        std::ranges::replace(mine.keys, change.button, before);
    }
    mine.keys[line] = change.button;
}

void ImGuiOverlay::sync_own_buttons(std::span<const char* const> names,
                                    const std::array<OwnButtons, 2>& buttons) {
    std::lock_guard lock(mutex_);
    own_names_.assign(names.begin(), names.end());
    own_lines_ = buttons;
}

std::vector<ImGuiOverlay::OwnChange> ImGuiOverlay::take_own_changes() {
    std::lock_guard lock(mutex_);
    return std::exchange(own_asked_, {});
}

// Shown at once: the game only hears of it once it runs on.
void ImGuiOverlay::ask_own(const OwnChange& asked) {
    if (asked.line >= 0)
        change(own_lines_, asked);
    own_asked_.push_back(asked);
}

// A direction, Start or a key of the program takes it from the attack that had it.
void ImGuiOverlay::take_key_from_own(int key) {
    for (int p = 0; key && own_buttons_ && p < 2; ++p)
        for (std::size_t i = 0; i < kOwnLines; ++i)
            if (own_lines_[static_cast<std::size_t>(p)].keys[i] == key)
                ask_own({p, static_cast<int>(i), 0, false});
}

bool ImGuiOverlay::key_has_use(const std::string& key) const {
    const auto attack = [](unsigned action, ArcadeAction first) {
        const unsigned at = action - static_cast<unsigned>(first);
        return at >= 4 && at < 10;  // the arcade's own, which the game's lines stand for
    };
    for (unsigned a = 0; a < kArcadeActionCount; ++a) {
        if (attack(a, ArcadeAction::P1Up) || attack(a, ArcadeAction::P2Up))
            continue;
        for (const auto& b : arcade_map_[static_cast<ArcadeAction>(a)])
            if (b.source == BindSource::Key && b.code == key)
                return true;
    }
    return false;
}

void ImGuiOverlay::draw_own_row(std::size_t line, Actions& actions, float scale) {
    const Target target{TargetKind::Own, static_cast<int>(line), 0, 0};
    const bool capturing = capturing_ == target;
    const bool pad = !arcade_map_.selected_device[player_tab_].empty();
    const auto* device = active_device(player_tab_);
    const auto& mine = own_lines_[static_cast<std::size_t>(player_tab_)];
    std::string value = "-";
    if (capturing) {
        value = dream::i18n::tr("ui.press_key");
    } else if (!pad && mine.keys[line]) {
        value = pretty_key_label({BindSource::Key, Window::key_name(mine.keys[line])}, nullptr);
    } else if (pad) {
        for (std::size_t b = 0; b < mine.pad.size(); ++b)
            if (mine.pad[b] == line)
                value = pretty_key_label({BindSource::Button, std::string(kOwnCodes[b])}, device);
    }
    const std::string id = "##own_" + std::to_string(line);
    const auto row = nav().row(id.c_str(), own_names_[line], scale, value.c_str(), capturing,
                               RowKind::Binding, !pad || device);
    if (row.activate)
        begin_or_toggle_capture(target, actions);
    if (row.clear && !pad)  // every button of a controller has a use
        ask_own({player_tab_, static_cast<int>(line), 0, false});
}

void ImGuiOverlay::draw_system_input_page(Actions& actions, float scale) {
    draw_title(dream::i18n::tr("menu.sys_input"), scale, true);
    if (menu_skin)
        scale *= 0.80f;

    draw_device_selector(actions, scale, true);

    const ArcadeAction sys_actions[] = {
        ArcadeAction::SysMenu,         ArcadeAction::SysPause,     ArcadeAction::SysTest,
        ArcadeAction::SysService,      ArcadeAction::SysToggleFps, ArcadeAction::SysScreenshot,
        ArcadeAction::SysSlotPrevious, ArcadeAction::SysSlotNext,
    };
    for (ArcadeAction act : sys_actions) {
        if (match_mode_ && act != ArcadeAction::SysMenu && act != ArcadeAction::SysToggleFps &&
            act != ArcadeAction::SysScreenshot)
            continue;
        draw_binding_row(act, kSystemSlot, actions, scale);
    }

    const bool is_pad = !arcade_map_.selected_device[kSystemSlot].empty();
    if (!is_pad) {
        draw_rule(scale, 5);
        nav().row("##fullscreen", dream::i18n::tr("ui.fullscreen"), scale, "F11 / Alt + Enter",
                  false, RowKind::Disabled);
        nav().row("##capture", dream::i18n::tr("ui.frame_capture"), scale, "Ctrl + F11", false,
                  RowKind::Disabled);
    }

    draw_rule(scale, 5);

    if (nav().row("##sys_reset", dream::i18n::tr("ui.reset_default"), scale, nullptr, false,
                  RowKind::Action, device_available(kSystemSlot))) {
        arcade_map_.reset_system_defaults(is_pad);
        actions.bindings_changed = true;
    }
    if (nav().row("##sys_back", dream::i18n::tr("ui.back"), scale)) {
        if (is_capturing()) {
            capturing_ = {};
            actions.cancel_capture = true;
        }
        page_ = parent_page(page_);
    }

    draw_rule(scale, 5);
    draw_centered_text(
        is_capturing() ? dream::i18n::tr("ui.capture_hint") : dream::i18n::tr("ui.input_hint"),
        is_capturing() ? kTitleCol : kHintCol);
}

void ImGuiOverlay::draw_game_input_page(Actions& actions, float scale) {
    const bool own = own_buttons_for(player_tab_) && own_names_.size() == kOwnLines;
    if (menu_skin && own)
        scale *= 0.80f;
    else
        draw_title(dream::i18n::tr("menu.game_input"), scale, true);

    draw_device_selector(actions, scale, false);
    const bool is_pad = !arcade_map_.selected_device[player_tab_].empty();
    const unsigned base =
        static_cast<unsigned>(player_tab_ == 0 ? ArcadeAction::P1Up : ArcadeAction::P2Up);
    constexpr unsigned kOrder[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 10};

    // Leave room for both selectors, reset, back and the hint. Only the
    // bindings list should scroll at the native 640x480 window size.
    const float list_h = menu_skin
                             ? (own ? 260.0f : 156.0f) * scale  // ten lines, or six
                             : std::clamp(ImGui::GetIO().DisplaySize.y * 0.96f - 212.0f * scale,
                                          112.0f * scale, 294.0f * scale);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    if (ImGui::BeginChild("##game_input_list", ImVec2(-1.0f, list_h),
                          ImGuiChildFlags_NavFlattened)) {
        // In the order of the game's own screen, and the directions after that.
        for (std::size_t line = 0; own && line < kOwnLines; ++line)
            draw_own_row(line, actions, scale);
        constexpr unsigned kAfterOwn[6] = {10, 11, 0, 1, 2, 3};
        for (unsigned offset :
             own ? std::span<const unsigned>(kAfterOwn) : std::span<const unsigned>(kOrder)) {
            draw_binding_row(static_cast<ArcadeAction>(base + offset), player_tab_, actions, scale);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    draw_rule(scale, 6);

    if (nav().row("##game_reset", dream::i18n::tr("ui.reset_default"), scale, nullptr, false,
                  RowKind::Action, device_available(player_tab_))) {
        arcade_map_.reset_player_defaults(player_tab_, is_pad);
        if (own)
            ask_own({player_tab_, -1, 0, is_pad});
        actions.bindings_changed = true;
    }
    if (nav().row("##game_back", dream::i18n::tr("ui.back"), scale)) {
        if (is_capturing()) {
            capturing_ = {};
            actions.cancel_capture = true;
        }
        page_ = parent_page(page_);
    }

    draw_rule(scale, 6);
    draw_centered_text(
        is_capturing() ? dream::i18n::tr("ui.capture_hint") : dream::i18n::tr("ui.input_hint"),
        is_capturing() ? kTitleCol : kHintCol);
}

void ImGuiOverlay::draw_combo_list_page(Actions& actions, float scale) {
    draw_title(dream::i18n::tr("menu.combo_input"), scale, true);

    draw_device_selector(actions, scale, false);
    const bool is_pad = !arcade_map_.selected_device[player_tab_].empty();
    const auto* device = active_device(player_tab_);
    const bool available = !is_pad || device;
    for (unsigned c = 0; c < kComboSlotCount; ++c) {
        auto& slot = arcade_map_.combos[static_cast<std::size_t>(player_tab_)][c];
        const Binding& cur_b = is_pad ? slot.pad : slot.kbd;
        const std::string mask_str = format_combo_mask(slot.mask);

        std::string summary;
        if (cur_b.bound() && !mask_str.empty())
            summary = pretty_key_label(cur_b, device) + "  [" + mask_str + "]  >";
        else if (cur_b.bound())
            summary =
                pretty_key_label(cur_b, device) + "  [" + dream::i18n::tr("ui.unset") + "]  >";
        else if (!mask_str.empty())
            summary = std::string(dream::i18n::tr("ui.unbound")) + "  [" + mask_str + "]  >";
        else
            summary = std::string(dream::i18n::tr("ui.unbound")) + "  >";

        char id[24];
        std::snprintf(id, sizeof id, "##combo_slot_%u", c);
        const std::string label = dream::i18n::format("combo.slot", {std::to_string(c + 1)});
        const auto row = nav().row(id, label.c_str(), scale, summary.c_str(),
                                   cur_b.bound() && !mask_str.empty(), RowKind::Action, available);
        if (row.activate) {
            combo_edit_slot_ = static_cast<int>(c);
            page_ = Page::ComboDetail;
        }
        if (row.clear) {
            (is_pad ? slot.pad : slot.kbd) = {};
            slot.mask = 0;
            actions.bindings_changed = true;
        }
    }

    draw_rule(scale);

    if (nav().row("##combo_reset", dream::i18n::tr("ui.reset_default"), scale, nullptr, false,
                  RowKind::Action, available)) {
        arcade_map_.reset_combo_defaults(player_tab_, is_pad);
        actions.bindings_changed = true;
    }
    if (nav().row("##combo_back", dream::i18n::tr("ui.back"), scale)) {
        page_ = parent_page(page_);
    }

    draw_rule(scale);
    draw_centered_text(dream::i18n::tr("combo.list_hint"), kHintCol);
}

void ImGuiOverlay::draw_combo_detail_page(Actions& actions, float scale) {
    const std::string title =
        dream::i18n::format("combo.detail_title",
                            {player_tab_ == 0 ? "1P" : "2P", std::to_string(combo_edit_slot_ + 1)});
    draw_centered_text(title.c_str(), kTitleCol);
    draw_rule(scale);

    const bool is_pad = !arcade_map_.selected_device[player_tab_].empty();
    const auto* device = active_device(player_tab_);
    if (is_pad && !device) {
        if (is_capturing()) {
            capturing_ = {};
            actions.cancel_capture = true;
        }
        page_ = Page::ComboList;
        return;
    }
    auto& slot = arcade_map_.combos[static_cast<std::size_t>(player_tab_)]
                                   [static_cast<std::size_t>(combo_edit_slot_)];
    const Binding& cur_b = is_pad ? slot.pad : slot.kbd;
    const Target tgt{TargetKind::Combo, -1, player_tab_, combo_edit_slot_};
    const bool is_cap = (capturing_ == tgt);

    const std::string key_str =
        is_cap ? dream::i18n::tr("ui.press_key") : pretty_key_label(cur_b, device);
    const auto trigger = nav().row("##combo_trig", dream::i18n::tr("combo.trigger_key"), scale,
                                   key_str.c_str(), is_cap || cur_b.bound(), RowKind::Binding);
    if (trigger.activate)
        begin_or_toggle_capture(tgt, actions);
    if (trigger.clear) {
        if (is_pad)
            slot.pad = Binding{};
        else
            slot.kbd = Binding{};
        actions.bindings_changed = true;
    }

    draw_rule(scale);

    for (unsigned b = 0; b < 6; ++b) {
        const bool on = (slot.mask & (1u << b)) != 0;
        char id[24];
        std::snprintf(id, sizeof id, "##combo_btn_%u", b);
        const std::string label = dream::i18n::format("combo.button", {std::to_string(b + 1)});
        if (toggle_row(id, label.c_str(), scale, on)) {
            slot.mask ^= static_cast<std::uint8_t>(1u << b);
            actions.bindings_changed = true;
        }
    }

    draw_rule(scale);

    if (nav().row("##combo_clear_this", dream::i18n::tr("combo.clear"), scale)) {
        if (is_capturing()) {
            capturing_ = {};
            actions.cancel_capture = true;
        }
        if (is_pad)
            slot.pad = Binding{};
        else
            slot.kbd = Binding{};
        slot.mask = 0;
        actions.bindings_changed = true;
    }
    if (nav().row("##combo_detail_back", dream::i18n::tr("ui.back"), scale)) {
        if (is_capturing()) {
            capturing_ = {};
            actions.cancel_capture = true;
        }
        page_ = Page::ComboList;
    }

    draw_rule(scale);
    draw_centered_text(
        is_capturing() ? dream::i18n::tr("ui.capture_hint") : dream::i18n::tr("combo.detail_hint"),
        is_capturing() ? kTitleCol : kHintCol);
}

}  // namespace dream::render::ui
