#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dream/runtime/patch_menu.h"

namespace dream {
class Checkpoint;
class System;
namespace aica {
class Aica;
}
namespace aw {
class Machine;
}
namespace render {
struct Frame;
struct Polygon;
struct TextureInfo;
}  // namespace render
}  // namespace dream

namespace dream::boot {

// The player chose in the menu: from the next start on that counts, not the command line.
inline std::atomic<bool> menu_chose{false};

// Small channels between a game's own menus and the host.
inline std::atomic<bool> request_controls{false};  // set by the game: open the overlay's input page
inline std::atomic<bool> request_quit{
    false};  // set by the game: close as the window's own button does
inline std::atomic<bool> wide_view{false};       // the picture is 16:9
inline std::atomic<int> wide_asked{-1};          // set by the game: 0 or 1 in place of the setting
inline std::atomic<unsigned> coin_switches{0};   // bit per player, updated every input frame
inline std::atomic<bool> coin_is_button{false};  // set by the game: do not count coins

// Display settings a game shows on a screen of its own. The host owns and saves them.
enum DisplaySetting : unsigned {
    kFilterSetting,  // render::VideoFilter
    kScreenSetting,  // 0 window, 1 borderless full screen, 2 full screen
    kWideSetting,    // 0 or 1
    kSpeedSetting,   // percent
    kStretchSetting,
    // Patches, by their place in GameProfile::shown_patches: what is chosen for the next start.
    kPatchSetting,
    kPatchSetting1,
    kDisplaySettings
};
inline std::array<std::atomic<int>, kDisplaySettings> display_now{};  // as they are
inline std::array<std::atomic<int>, kDisplaySettings>
    display_step{};                             // set by the game: steps to turn
constexpr int kToWindow = 100;                  // as a step of kScreenSetting
constexpr int kToFullSpeed = 100;               // as a step of kSpeedSetting
inline std::atomic<bool> display_reset{false};  // set by the game: back to defaults

// A game with its own KEY CONFIG screen says what each attack button does, on a gamepad and on the
// keyboard. The eight gamepad buttons are, by their place: left, top, bottom, right, right
// shoulder, right trigger, left shoulder, left trigger. A role is one byte: bits 0-4 the arcade's
// attack buttons 1-5, bits 5-7 the extra switches below.
constexpr unsigned kKeyLines = 12;
inline std::atomic<bool> own_buttons{false};
inline std::array<std::atomic<std::uint64_t>, 2> pad_roles{};  // per player, one byte a button
// Per player: an SDL scancode, or 0, and its role from bit 16.
inline std::array<std::array<std::atomic<std::uint32_t>, kKeyLines>, 2> key_roles{};
inline std::atomic<unsigned> want_keyboard{
    0};  // bit per player: the keyboard even with a gamepad there
enum class PadKind { kKeyboard, kXbox, kPlayStation, kSwitch, kNumbered };
inline std::array<std::atomic<PadKind>, 2> pad_kind{};  // what each player has now
inline std::atomic<unsigned> pad_buttons{0};  // the eight buttons held, player 2 from bit 8
// What the program's own menu changes of those: a line, and the button or key it gets. Line -1 is
// everything as at first. They wait for the next picture of the game, which keeps and saves them.
struct ButtonChange {
    int player = 0, line = 0, button = 0;
    bool pad = false;
};
struct ButtonChanges {
    std::mutex mutex;
    std::vector<ButtonChange> asked;
    bool waiting() {
        std::lock_guard lock(mutex);
        return !asked.empty();
    }
};
inline ButtonChanges button_changes;
// Start and Select of each player: the key of the keyboard as a scancode, what the controller calls
// its button, and, set by the game, a key to use from now on.
inline std::array<std::array<std::atomic<int>, 2>, 2> start_keys{}, start_asked{};
inline std::array<std::array<std::atomic<std::uint64_t>, 2>, 2> start_names{};
// The mouse: its place in the game's picture of 640x480, two floats in one, and how often it moved,
// clicked, and clicked with its right button.
inline std::atomic<std::uint64_t> pointer_at{0};
inline std::atomic<unsigned> pointer_moves{0}, pointer_clicks{0}, pointer_backs{0};
inline std::atomic<int> pointer_wheel{0};        // steps turned, up counting up
inline std::atomic<std::uint32_t> typed_key{0};  // last free key pressed; a counter from bit 16
inline std::atomic<unsigned> extra_buttons{0};   // three extra switches held, player 2 from bit 3

// Up to eight characters in one atomic.
constexpr std::uint64_t pack_text(std::string_view s) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < s.size() && i < 8; ++i)
        v |= std::uint64_t{static_cast<unsigned char>(s[i])} << (8 * i);
    return v;
}
inline std::string unpack_text(std::uint64_t v) {
    std::string s;
    for (; v; v >>= 8) s += static_cast<char>(v & 0xff);
    return s;
}
// What the eight buttons of a controller are called that has only numbers.
inline std::array<std::array<std::atomic<std::uint64_t>, 8>, 2> pad_numbers{};

// Setting up an unknown controller: the host listens to it, the game shows how far it is.
constexpr int kSetupSteps =
    14;  // the directions, the eight buttons in the order asked, Start, Select
enum class SetupState { kOff, kChoosing, kRunning, kFinished };
struct ControllerSetup {
    std::atomic<bool> offered{false};  // set by the game: an unknown one may begin by itself
    std::atomic<int> request{0};       // set by the game: 1 begin, 2 end
    std::atomic<SetupState> state{SetupState::kOff};
    std::atomic<int> step{0};
    std::atomic<bool> unknown{false};  // one is plugged in
    std::atomic<bool> refused{false};  // the last press already has a use
    std::array<std::atomic<std::uint64_t>, kSetupSteps> answers{};
    std::atomic<int> player{-1};  // who has it, once finished
    std::array<std::atomic<std::uint64_t>, 4> name{};
};
inline ControllerSetup controller_setup;

struct PatchOptions {
    std::string_view game_id;
    bool atomiswave;
    bool accurate_load;
    bool window_presentation = false;
};

class Patch;
using PatchFactory = std::unique_ptr<Patch> (*)();
using TextureHash = std::function<std::uint64_t(const render::Polygon&)>;
using TextureTransformFilter = bool (*)(const render::TextureInfo&);

struct RenderBackgroundPatch {
    const Patch* patch;  // owned by Patches until the video worker exits
    std::uint32_t state;
};

class Patches {
public:
    explicit Patches(std::span<const PatchFactory> factories,
                     TextureTransformFilter filter = nullptr);
    ~Patches();

    bool configure(const std::filesystem::path& settings_path,
                   const std::filesystem::path& profile_dir, const PatchOptions& options,
                   std::string& error);
    bool configure(const PatchSettings& settings, const PatchOptions& options, std::string& error);
    std::vector<PatchMenuEntry> menu_entries() const;
    bool requires_full_height() const;
    void request_live_change(std::string_view key, int value);
    void sync_live_values(System& sys, const std::function<void(std::string_view, int)>& changed);
    void on_machine_ready(System& sys, aw::Machine* atomiswave);
    void capture(Checkpoint& slot);
    void on_guest_vblank(System& sys);
    void on_window_vblank(System& sys, const aica::Aica* aica);
    void on_display_render(std::uint64_t frame);
    bool empty() const noexcept { return patches_.empty(); }
    TextureTransformFilter texture_filter() const noexcept { return texture_filter_; }
    void on_texture_decoded(const render::TextureInfo& texture, std::uint64_t content_hash,
                            std::span<std::uint32_t> pixels) const;
    void on_palette(std::span<std::uint32_t, 1024> palette) const;
    std::vector<RenderBackgroundPatch> capture_render_background(System& sys) const;
    static void on_render_background(std::span<const RenderBackgroundPatch> captured,
                                     render::Frame& frame, const render::Polygon& background,
                                     const TextureHash& texture_hash, bool show_overscan);
    void on_run_stopped(System& sys);

private:
    TextureTransformFilter texture_filter_;
    std::vector<std::unique_ptr<Patch>> patches_;
    std::vector<std::pair<Patch*, std::optional<int>>> live_patches_;
};

}  // namespace dream::boot
