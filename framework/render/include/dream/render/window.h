// SDL3 window and input shared by every graphics backend.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "dream/render/arcade_input.h"
#include "dream/render/backend.h"
#include "dream/render/input.h"

#include "input/device_manager.h"
#include "input/input_capture.h"
#include "input/input_mapper.h"
#include "input/pad_setup.h"

struct SDL_Window;
struct SDL_Gamepad;

namespace dream::render {

#ifdef DREAM_WITH_VULKAN
namespace vk {
class Swapchain;
}
#endif

// Window shortcuts and menu navigation. ArcadeInputMap holds the configurable arcade controls.
enum class Control : unsigned {
    Up,
    Down,
    Left,
    Right,
    A,
    B,
    X,
    Y,
    Start,
    LeftTrigger,
    RightTrigger,
    Screenshot,
    Capture,
    ToggleFps,
    Menu,
    Back,
    Coin,
    QuickSave,
    QuickLoad,
    Count
};

class Window {
public:
    Window();
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // How finished frames reach the display. FIFO is vsync and is the only mode Vulkan guarantees,
    // so it is the default and the fallback.
    enum class PresentMode { Fifo, Mailbox, Immediate };
    // Call before create(). A mode the surface does not offer falls back to FIFO rather than
    // failing: a benchmark flag should not be able to stop the window opening.
    void set_present_mode(PresentMode m) noexcept { wanted_present_ = m; }
    PresentMode present_mode() const noexcept { return wanted_present_; }

    // Opens the window and creates the context, surface and swapchain. False on failure with
    // error() set; a machine with no display is an ordinary failure, not an exception.
    bool create(const char* title, int width, int height, bool want_validation,
                float aspect_ratio = 0.0f, Backend backend = kDefaultBackend, bool hidden = false);
    bool is_open() const noexcept { return window_ != nullptr; }
    static void show_error(const char* title, const char* message) noexcept;
    Backend backend() const noexcept { return backend_; }
    // Queue an aspect-ratio change for the SDL event thread. (0, 0) allows free resizing.
    void set_aspect_ratio(std::uint32_t guest_w, std::uint32_t guest_h);
    void destroy();
    // 0 a window, 1 borderless over the whole display, 2 full screen in the display's own mode.
    void set_screen_mode(int mode);
    int screen_mode() const;

#ifdef DREAM_WITH_VULKAN
    bool has_vulkan() const noexcept { return vulkan_ != nullptr; }
    vk::Swapchain& vulkan() noexcept { return *vulkan_; }
#endif

    // True while the user has not closed the window; pumps the event queue and refreshes the
    // control state below.
    // Menu visibility belongs to the current run. A soft reset reuses the SDL window.
    bool poll(bool menu_open = false);

    // Held down as of the last poll().
    bool held(Control c) const noexcept;
    // Went down since the previous poll(): for controls that act once rather than hold.
    bool pressed(Control c) const noexcept;

    // Escape closes the window by default. The binding screen turns that off while it is up, so
    // that backing out of a capture is not also the end of the run; Control::Back still reports
    // the press either way.
    void set_escape_quits(bool yes) noexcept { escape_quits_ = yes; }

    // --- the guest pad, through the player's bindings ------------------------------------------
    //
    // Resolves the portable names in `b` to SDL codes once, here, rather than per frame.
    void set_bindings(const Bindings& b);
    const Bindings& bindings() const noexcept { return bindings_; }

    // Multi-binding P1 / P2 / System arcade map (PPSSPP-style).
    void set_arcade_input(const ArcadeInputMap& map);
    const ArcadeInputMap& arcade_input() const noexcept { return arcade_map_; }
    bool arcade_held(ArcadeAction a) const noexcept;
    bool arcade_pressed(ArcadeAction a) const noexcept;
    // For a game with its own button screen, see InputMapper.
    void set_own_buttons(unsigned player, bool own, const std::array<int, 12>& keys) noexcept;
    unsigned own_keys(unsigned player) const noexcept;
    std::uint32_t typed_key() const noexcept;
    static std::string key_name(int scancode);
    static int key_code(const std::string& name);  // of key_name, or 0
    bool pad_ready(unsigned player) const noexcept;
    unsigned pad_buttons(unsigned player) const noexcept;

    // While on, the keyboard writes and does nothing else: characters, "\b", "\r" and "\x1b".
    void set_typing(bool on) noexcept;
    // The mouse over the picture while no menu of the program is open: a place from 0 to 1 in the
    // window, and how often it moved, clicked, and clicked with its right button so far.
    struct Pointer {
        float x = -1, y = -1;
        unsigned moves = 0, clicks = 0, backs = 0;
        int wheel = 0;  // steps, away from the player counting up
    };
    const Pointer& pointer() const noexcept { return pointer_; }
    std::string take_typed() { return std::exchange(typed_text_, {}); }

    // Setting up a controller by pressing its buttons one after the other.
    enum class Setup { Off, Choosing, Running, Finished };
    void load_learnt_controllers(const std::filesystem::path& file);
    // With `offered`, pressing a button on a controller nobody knows starts it.
    void offer_setup(bool offered) noexcept { setup_offered_ = offered; }
    void begin_setup() noexcept;  // for the next controller that presses a button
    void end_setup() noexcept;
    Setup setup() const noexcept { return setup_; }
    const input::PadSetup& pad_setup() const noexcept { return pad_setup_; }
    const std::string& setup_device() const noexcept { return setup_device_; }

    bool arcade_active(unsigned slot) const noexcept { return mapper_.player_active(slot); }

    bool pad_held(PadControl c) const noexcept;
    bool pad_pressed(PadControl c) const noexcept;
    // 0 to 1. A digital source reads 1 while held, except that a trigger with the ramp enabled
    // rises over about 150 ms, because a keyboard accelerator that is only ever fully down or
    // fully up is most of why a driving game needs a pad.
    float pad_value(PadControl c) const noexcept;

    // "KEYBOARD" first, then one row per connected pad. Rebuilt on hot-plug.
    const std::vector<std::string>& devices() const noexcept { return devices_; }
    bool gamepad_connected() const noexcept { return !controllers_.devices().empty(); }
    const auto& input_devices() const noexcept { return controllers_.devices(); }
    std::uint64_t device_revision() const noexcept { return device_revision_; }
    bool pad_menu_pressed() const { return pad_menu_pressed_; }

    // Rebinding: the next physical input becomes a Binding rather than reaching the game. Escape
    // cancels. While capturing, pad_held() reports nothing, so the key being bound cannot also be
    // played.
    void begin_capture(const std::string& device = {});
    void cancel_capture() noexcept;
    bool capturing() const noexcept { return capture_.active(); }
    // True once, on the poll that captured something. `cancelled` distinguishes escape from a
    // binding, because those mean different things to the caller.
    bool take_capture(Binding& out, bool& cancelled) noexcept;

    SDL_Window* sdl_window() const noexcept { return window_; }
    struct DrawableExtent {
        std::uint32_t width, height;
    };
    DrawableExtent drawable_extent() const noexcept {
        const auto size = drawable_size_.load();
        return {static_cast<std::uint32_t>(size >> 32), static_cast<std::uint32_t>(size)};
    }
    const std::string& error() const noexcept;

    // Optional hook receiving every raw SDL_Event (passed as const SDL_Event*) on the poll thread.
    void set_event_callback(void (*fn)(const void* sdl_event, void* user), void* user) noexcept {
        event_cb_ = fn;
        event_cb_user_ = user;
    }

private:
    void apply_window_aspect();
    void toggle_fullscreen();
    int full_kind_ = 1;                     // what F11 turns on: 1 borderless, 2 full screen
    std::array<bool, 2> shortcut_enter_{};  // main Return and keypad Enter until release
    int capture_modifier_ = 0;  // Ctrl/Alt are bindable on release unless used in a chord.

    SDL_Window* window_ = nullptr;
    Backend backend_ = kDefaultBackend;
    bool video_initialized_ = false, gamepads_initialized_ = false;
#ifdef DREAM_WITH_VULKAN
    std::unique_ptr<vk::Swapchain> vulkan_;
#endif
    bool held_[static_cast<unsigned>(Control::Count)]{};
    bool pressed_[static_cast<unsigned>(Control::Count)]{};
    bool running_ = true;
    // SDL publishes drawable size on the event thread. The Vulkan owner keeps its own copy.
    std::atomic<std::uint64_t> drawable_size_{0};
    std::atomic<std::uint64_t> requested_aspect_{0};
    std::uint64_t applied_aspect_ = 0;
    std::string error_;

    // One binding resolved to the codes SDL actually compares against.
    struct Resolved {
        BindSource source = BindSource::None;
        int code = 0;
        int sign = 1;
    };
    Bindings bindings_;
    Resolved key_[kPadControlCount]{};
    Resolved gpad_[kPadControlCount]{};
    ArcadeInputMap arcade_map_ = ArcadeInputMap::defaults();
    input::DeviceManager controllers_;
    input::InputMapper mapper_;
    input::InputCapture capture_;
    std::uint64_t device_revision_ = 0;
    bool focused_ = true;
    bool pad_menu_held_ = false, pad_menu_pressed_ = false;
    // The four arrows and Return have both physical and controller sources.
    std::array<bool, 5> menu_keys_{}, menu_pad_{};
    void update_navigation(const bool* keys, bool blocked, bool menu_open);

    bool pad_held_[kPadControlCount]{};
    bool pad_pressed_[kPadControlCount]{};
    float pad_value_[kPadControlCount]{};
    // How long each trigger has been held, for the ramp. In poll ticks rather than seconds, scaled
    // by the measured frame interval, so a fast host does not ramp faster than a slow one.
    float ramp_[kPadControlCount]{};
    std::uint64_t last_poll_ns_ = 0;

    std::vector<SDL_Gamepad*> pads_;  // Non-owning handles for the legacy Dreamcast pad API.
    std::vector<std::string> devices_;
    void refresh_devices();
    void update_setup();
    input::PadSetup pad_setup_;
    Setup setup_ = Setup::Off;
    bool setup_offered_ = false;
    std::string setup_device_;
    std::vector<std::string> setup_declined_, setup_held_;
    bool typing_ = false, typing_settles_ = false;
    std::string typed_text_;

    bool escape_quits_ = true;
    Pointer pointer_;
    PresentMode wanted_present_ = PresentMode::Fifo;
    void (*event_cb_)(const void*, void*) = nullptr;
    void* event_cb_user_ = nullptr;
};

// Where a player's bindings are kept when nothing else is asked for: the host's own per-user
// settings directory, so one layout follows them across every title rather than being written
// beside whichever game happened to be running. Empty when SDL cannot name such a place, which the
// caller should treat as "do not persist" rather than as a failure.
std::string default_bindings_path();
void sleep_precise_ns(std::uint64_t ns) noexcept;

}  // namespace dream::render
