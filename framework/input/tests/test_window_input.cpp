// Exercise the event loop without a desktop, a graphics device or any guest code.
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "dream/render/window.h"

#include "doctest.h"
#include <SDL3/SDL.h>

namespace {

using namespace dream::render;

struct Fixture {
    Window window;
    bool menu_open = false;
    int confirms = 0;
    int arrows_down = 0, arrows_up = 0, menu_events = 0;

    Fixture() {
        REQUIRE(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        // Only the virtual pads of these tests, whatever is plugged into this computer.
        for (const char* driver :
             {SDL_HINT_XINPUT_ENABLED, SDL_HINT_JOYSTICK_HIDAPI, SDL_HINT_JOYSTICK_RAWINPUT,
              SDL_HINT_JOYSTICK_DIRECTINPUT, SDL_HINT_JOYSTICK_WGI, SDL_HINT_JOYSTICK_GAMEINPUT})
            SDL_SetHint(driver, "0");
        // No graphics API is initialized by this test.
        REQUIRE_MESSAGE(window.create("input", 640, 480, false, 4.0f / 3.0f, Backend::Automatic),
                        window.error());
        window.set_escape_quits(false);
        window.set_event_callback(
            [](const void* data, void* user) {
                const auto& ev = *static_cast<const SDL_Event*>(data);
                auto& fixture = *static_cast<Fixture*>(user);
                if (ev.type != SDL_EVENT_KEY_DOWN && ev.type != SDL_EVENT_KEY_UP)
                    return;
                if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == SDL_SCANCODE_RETURN)
                    ++fixture.confirms;
                if (ev.key.scancode == SDL_SCANCODE_DOWN)
                    ++(ev.key.down ? fixture.arrows_down : fixture.arrows_up);
                if (ev.key.scancode == SDL_SCANCODE_TAB || ev.key.scancode == SDL_SCANCODE_ESCAPE)
                    ++fixture.menu_events;
            },
            this);
        REQUIRE(window.poll(menu_open));
    }

    bool fullscreen() const {
        return (SDL_GetWindowFlags(window.sdl_window()) & SDL_WINDOW_FULLSCREEN) != 0;
    }

    void queue_key(SDL_Scancode scan, SDL_Keymod mod = SDL_KMOD_NONE, bool down = true,
                   bool repeat = false) {
        SDL_Event ev{};
        ev.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        ev.key.windowID = SDL_GetWindowID(window.sdl_window());
        ev.key.down = down;
        ev.key.repeat = repeat;
        ev.key.scancode = scan;
        ev.key.key = SDL_GetKeyFromScancode(scan, mod, false);
        ev.key.mod = mod;
        REQUIRE(SDL_PushEvent(&ev));
    }

    void key(SDL_Scancode scan, SDL_Keymod mod = SDL_KMOD_NONE, bool down = true,
             bool repeat = false) {
        queue_key(scan, mod, down, repeat);
        REQUIRE(window.poll(menu_open));
    }

    void tap(SDL_Scancode scan) {
        queue_key(scan);
        queue_key(scan, SDL_KMOD_NONE, false);
        REQUIRE(window.poll(menu_open));
    }

    SDL_JoystickID attach_pad() {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.name = "Virtual players";
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.vendor_id = 0xaaa3;
        desc.product_id = 0x2201;
        desc.nbuttons = 15;
        desc.naxes = 6;
        const auto id = SDL_AttachVirtualJoystick(&desc);
        REQUIRE(id != 0);
        return id;
    }

    dream::input::DeviceInfo connect() {
        const auto id = attach_pad();
        REQUIRE(window.poll(menu_open));
        for (const auto& info : window.input_devices())
            if (info.instance == id)
                return info;
        FAIL("Window missed the joystick connection");
        return {};
    }
};

TEST_CASE_FIXTURE(Fixture, "stretch frees the window and restores the selected aspect") {
    auto* sdl = window.sdl_window();
    const auto check_aspect = [&](float expected) {
        float lo = -1, hi = -1;
        REQUIRE(SDL_GetWindowAspectRatio(sdl, &lo, &hi));
        CHECK(lo == doctest::Approx(expected));
        CHECK(hi == doctest::Approx(expected));
    };
    check_aspect(4.f / 3.f);
    window.set_aspect_ratio(0, 0);
    REQUIRE(window.poll(menu_open));
    check_aspect(0);
    REQUIRE(SDL_SetWindowSize(sdl, 800, 400));
    REQUIRE(window.poll(menu_open));
    int w = 0, h = 0;
    REQUIRE(SDL_GetWindowSize(sdl, &w, &h));
    CHECK(w == 800);
    CHECK(h == 400);

    window.set_aspect_ratio(640, 448);
    REQUIRE(window.poll(menu_open));
    check_aspect(10.f / 7.f);
    REQUIRE(SDL_GetWindowSize(sdl, &w, &h));
    CHECK(w == 800);
    CHECK(h == 560);
    window.set_aspect_ratio(640, 480);
    REQUIRE(window.poll(menu_open));
    check_aspect(4.f / 3.f);
}

TEST_CASE_FIXTURE(Fixture, "short menu taps survive one poll without also reaching ImGui") {
    tap(SDL_SCANCODE_TAB);
    CHECK(window.arcade_pressed(ArcadeAction::SysMenu));
    CHECK_FALSE(window.arcade_held(ArcadeAction::SysMenu));
    menu_open = true;
    key(SDL_SCANCODE_TAB, SDL_KMOD_NONE, true, true);
    CHECK_FALSE(window.arcade_pressed(ArcadeAction::SysMenu));
    tap(SDL_SCANCODE_ESCAPE);
    CHECK(window.pressed(Control::Back));
    CHECK_FALSE(window.held(Control::Back));
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.pressed(Control::Back));
    CHECK(menu_events == 0);

    auto map = ArcadeInputMap::defaults();
    map.set_device_binding(ArcadeAction::SysMenu, false, {BindSource::Key, "F6"});
    window.set_arcade_input(map);
    tap(SDL_SCANCODE_TAB);
    CHECK_FALSE(window.arcade_pressed(ArcadeAction::SysMenu));
    tap(SDL_SCANCODE_F6);
    CHECK(window.arcade_pressed(ArcadeAction::SysMenu));

    window.begin_capture();
    tap(SDL_SCANCODE_ESCAPE);
    Binding binding;
    bool cancelled = false;
    REQUIRE(window.take_capture(binding, cancelled));
    CHECK(cancelled);
    CHECK_FALSE(window.pressed(Control::Back));
}

TEST_CASE_FIXTURE(Fixture, "memory slot keys are single taps outside menus and binding capture") {
    tap(SDL_SCANCODE_F7);
    CHECK(window.pressed(Control::QuickSave));
    CHECK_FALSE(window.pressed(Control::QuickLoad));
    key(SDL_SCANCODE_F7, SDL_KMOD_NONE, true, true);
    CHECK_FALSE(window.pressed(Control::QuickSave));
    tap(SDL_SCANCODE_F8);
    CHECK(window.pressed(Control::QuickLoad));
    key(SDL_SCANCODE_F8, SDL_KMOD_LALT);
    CHECK_FALSE(window.pressed(Control::QuickLoad));
    menu_open = true;
    tap(SDL_SCANCODE_F7);
    CHECK_FALSE(window.pressed(Control::QuickSave));
    window.begin_capture();
    tap(SDL_SCANCODE_F8);
    CHECK(window.capturing());
    CHECK_FALSE(window.pressed(Control::QuickLoad));
}

TEST_CASE_FIXTURE(Fixture, "the pad's game button cannot leave a running match") {
    const auto device = connect();
    auto* pad = SDL_GetJoystickFromID(device.instance);
    REQUIRE(pad);
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, true));
    REQUIRE(window.poll(false));
    CHECK_FALSE(window.pressed(Control::Back));
    REQUIRE(window.poll(true));
    CHECK_FALSE(window.pressed(Control::Back));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, false));
    REQUIRE(window.poll(true));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, true));
    REQUIRE(window.poll(true));
    CHECK(window.pressed(Control::Back));
    REQUIRE(SDL_DetachVirtualJoystick(device.instance));
    tap(SDL_SCANCODE_ESCAPE);
    CHECK(window.pressed(Control::Back));
}

TEST_CASE_FIXTURE(Fixture, "menu directions share one hold across keyboard and gamepad") {
    const auto device = connect();
    auto* pad = SDL_GetJoystickFromID(device.instance);
    REQUIRE(pad);
    menu_open = true;
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true));
    REQUIRE(window.poll(menu_open));
    REQUIRE(window.poll(menu_open));
    CHECK(arrows_down == 1);
    CHECK(arrows_up == 0);
    key(SDL_SCANCODE_DOWN);
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN, false));
    REQUIRE(window.poll(menu_open));
    CHECK(arrows_down == 1);
    CHECK(arrows_up == 0);
    key(SDL_SCANCODE_DOWN, SDL_KMOD_NONE, false);
    CHECK(arrows_up == 1);
    tap(SDL_SCANCODE_DOWN);
    CHECK(arrows_down == 2);
    CHECK(arrows_up == 2);

    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
    REQUIRE(window.poll(menu_open));
    REQUIRE(window.poll(menu_open));
    tap(SDL_SCANCODE_RETURN);
    CHECK(confirms == 1);
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_EAST, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.pressed(Control::Back));
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.pressed(Control::Back));
    REQUIRE(SDL_DetachVirtualJoystick(device.instance));
}

TEST_CASE("menu navigation and binding clear keys take precedence over system actions") {
    dream::input::InputMapper mapper;
    dream::input::DeviceManager empty;
    auto map = ArcadeInputMap::defaults();
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    for (const auto scan : {SDL_SCANCODE_HOME, SDL_SCANCODE_END, SDL_SCANCODE_PAGEUP,
                            SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_DELETE, SDL_SCANCODE_BACKSPACE}) {
        map.set_device_binding(ArcadeAction::SysMenu, false,
                               {BindSource::Key, SDL_GetScancodeName(scan)});
        mapper.configure(map);
        CHECK(mapper.menu_key(scan, false));
        CHECK_FALSE(mapper.menu_key(scan, true));
        mapper.update(empty, keys.data(), false, true);
        keys[scan] = true;
        mapper.update(empty, keys.data(), false, true);
        CHECK_FALSE(mapper.pressed(ArcadeAction::SysMenu));
        mapper.update(empty, keys.data(), false, false);
        CHECK_FALSE(mapper.held(ArcadeAction::SysMenu));
        keys[scan] = false;
    }
}

TEST_CASE_FIXTURE(Fixture, "fullscreen, debug capture and menu confirmation are exclusive") {
    menu_open = true;
    key(SDL_SCANCODE_F11);
    CHECK(fullscreen());
    key(SDL_SCANCODE_F11, SDL_KMOD_NONE, true, true);
    CHECK(fullscreen());
    key(SDL_SCANCODE_F11, SDL_KMOD_NONE, false);
    key(SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    CHECK_FALSE(fullscreen());
    key(SDL_SCANCODE_RETURN, SDL_KMOD_NONE, true, true);
    key(SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    CHECK(confirms == 0);
    key(SDL_SCANCODE_KP_ENTER, SDL_KMOD_RALT);
    CHECK(fullscreen());
    key(SDL_SCANCODE_KP_ENTER, SDL_KMOD_NONE, false);
    key(SDL_SCANCODE_F11, SDL_KMOD_LCTRL);
    CHECK(window.pressed(Control::Capture));
    key(SDL_SCANCODE_F11, SDL_KMOD_NONE, true, true);
    CHECK_FALSE(window.pressed(Control::Capture));
    CHECK(fullscreen());
    key(SDL_SCANCODE_F11, SDL_KMOD_NONE, false);
    key(SDL_SCANCODE_F11);
    CHECK_FALSE(fullscreen());
    int width = 0, height = 0;
    REQUIRE(SDL_GetWindowSize(window.sdl_window(), &width, &height));
    CHECK(width == 640);
    CHECK(height == 480);
    key(SDL_SCANCODE_RETURN);
    CHECK(confirms == 1);
}

TEST_CASE_FIXTURE(Fixture, "reserved chords cannot be recorded as modifier-only bindings") {
    Binding result;
    bool cancelled = false;
    window.begin_capture();
    key(SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL);
    key(SDL_SCANCODE_F11, SDL_KMOD_LCTRL);
    CHECK_FALSE(window.pressed(Control::Capture));
    key(SDL_SCANCODE_LCTRL, SDL_KMOD_NONE, false);
    key(SDL_SCANCODE_LALT, SDL_KMOD_LALT);
    key(SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    key(SDL_SCANCODE_LALT, SDL_KMOD_NONE, false);
    CHECK_FALSE(fullscreen());
    CHECK(window.capturing());
    key(SDL_SCANCODE_LCTRL, SDL_KMOD_LCTRL);
    key(SDL_SCANCODE_LCTRL, SDL_KMOD_NONE, false);
    REQUIRE(window.take_capture(result, cancelled));
    CHECK_FALSE(cancelled);
    CHECK(result.code == SDL_GetScancodeName(SDL_SCANCODE_LCTRL));
}

TEST_CASE_FIXTURE(Fixture, "player routing, capture and menu buttons survive hot-plug") {
    const auto a = connect();
    const auto b = connect();
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, a.key, a.name, false));
    REQUIRE(map.select_device(1, b.key, b.name, false));
    REQUIRE(map.select_device(2, b.key, b.name, false));
    map.set_device_binding(ArcadeAction::SysPause, true, {BindSource::Button, "a"});
    window.set_arcade_input(map);
    REQUIRE(window.poll(menu_open));
    auto* p1 = SDL_GetJoystickFromID(a.instance);
    auto* p2 = SDL_GetJoystickFromID(b.instance);
    REQUIRE(p1);
    REQUIRE(p2);
    REQUIRE(SDL_SetJoystickVirtualButton(p2, 0, true));
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));
    CHECK(window.arcade_pressed(ArcadeAction::P2Btn1));
    CHECK(window.arcade_pressed(ArcadeAction::SysPause));
    REQUIRE(SDL_DetachVirtualJoystick(a.instance));
    REQUIRE(window.poll(menu_open));
    CHECK(window.arcade_held(ArcadeAction::P2Btn1));
    const auto replugged = connect();
    REQUIRE(replugged.key == a.key);
    p1 = SDL_GetJoystickFromID(replugged.instance);
    REQUIRE(p1);
    REQUIRE(SDL_SetJoystickVirtualButton(p1, SDL_GAMEPAD_BUTTON_LEFT_STICK, true));
    REQUIRE(SDL_SetJoystickVirtualButton(p2, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true));
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.pad_menu_pressed());
    REQUIRE(SDL_SetJoystickVirtualButton(p1, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.pad_menu_pressed());
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.pad_menu_pressed());
    menu_open = true;
    window.begin_capture(b.key);
    REQUIRE(SDL_SetJoystickVirtualButton(p1, 1, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.capturing());
    CHECK_FALSE(window.pressed(Control::Back));
    REQUIRE(SDL_SetJoystickVirtualButton(p2, 1, true));
    REQUIRE(window.poll(menu_open));
    Binding result;
    bool cancelled = false;
    REQUIRE(window.take_capture(result, cancelled));
    CHECK_FALSE(cancelled);
    CHECK(result.code == "b");
    REQUIRE(SDL_SetJoystickVirtualButton(p2, 0, false));
    REQUIRE(window.poll(menu_open));
    REQUIRE(SDL_SetJoystickVirtualButton(p2, 0, true));
    REQUIRE(window.poll(menu_open));
    CHECK(confirms == 1);
    CHECK_FALSE(window.arcade_pressed(ArcadeAction::SysPause));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P2Btn1));
    menu_open = false;
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.arcade_pressed(ArcadeAction::SysPause));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P2Btn1));
    window.begin_capture(a.key);
    REQUIRE(SDL_DetachVirtualJoystick(replugged.instance));
    REQUIRE(window.poll(menu_open));
    REQUIRE(window.take_capture(result, cancelled));
    CHECK(cancelled);
    REQUIRE(SDL_DetachVirtualJoystick(b.instance));
}

TEST_CASE_FIXTURE(Fixture, "reusing a window after a menu restart cannot block player controls") {
    const auto device = connect();
    auto* pad = SDL_GetJoystickFromID(device.instance);
    REQUIRE(pad);
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, device.key, device.name, false));
    window.set_arcade_input(map);
    REQUIRE(window.poll(false));

    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
    REQUIRE(window.poll(true));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));

    // Restart from inside the menu. The old run never polls with the menu closed.
    window.set_arcade_input(map);
    REQUIRE(window.poll(false));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, true));
    REQUIRE(window.poll(false));
    CHECK(window.arcade_pressed(ArcadeAction::P1Right));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, false));
    REQUIRE(window.poll(false));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, true));
    REQUIRE(window.poll(false));
    CHECK(window.arcade_held(ArcadeAction::P1Right));
    CHECK(window.arcade_pressed(ArcadeAction::P1Btn1));
    REQUIRE(SDL_DetachVirtualJoystick(device.instance));
}

TEST_CASE_FIXTURE(Fixture, "a held coin switch cannot insert a credit on reconnect") {
    const auto first = connect();
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, first.key, first.name, false));
    window.set_arcade_input(map);
    REQUIRE(window.poll(menu_open));
    REQUIRE(SDL_DetachVirtualJoystick(first.instance));
    REQUIRE(window.poll(menu_open));
    // Hold a switch before Window sees the new instance's add event.
    const auto id = attach_pad();
    auto* pad = SDL_OpenJoystick(id);
    REQUIRE(pad);
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_BACK, true));
    REQUIRE(window.poll(menu_open));
    REQUIRE(window.poll(menu_open));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Coin));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_BACK, false));
    REQUIRE(window.poll(menu_open));
    REQUIRE(SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_BACK, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.arcade_pressed(ArcadeAction::P1Coin));
    SDL_CloseJoystick(pad);
    REQUIRE(SDL_DetachVirtualJoystick(id));
}

TEST_CASE_FIXTURE(Fixture,
                  "a plugged-in gamepad is the default device and the keyboard the fallback") {
    const auto a = connect();
    const auto b = connect();
    const ArcadeInputMap::Pad first{a.key, a.name}, second{b.key, b.name};
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.assign_pads({first, second}));
    CHECK(map.selected_device[0] == a.key);
    CHECK(map.selected_device[1] == b.key);
    CHECK_FALSE(map.assign_pads({first, second}));
    window.set_arcade_input(map);
    REQUIRE(window.poll(menu_open));
    auto* p1 = SDL_GetJoystickFromID(a.instance);
    REQUIRE(SDL_SetJoystickVirtualButton(p1, 0, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.arcade_held(ArcadeAction::P1Btn1));
    CHECK_FALSE(window.arcade_held(ArcadeAction::P2Btn1));
    // Unplugged: back to the keyboard. The other player keeps their gamepad.
    REQUIRE(map.assign_pads({second}));
    CHECK(map.selected_device[0].empty());
    CHECK(map.selected_device[1] == b.key);
    // The keyboard picked by hand stays, also in the saved settings.
    map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, "", "", false));
    map = ArcadeInputMap::from_text(map.to_text());
    REQUIRE(map.assign_pads({first}));
    CHECK(map.selected_device[0].empty());
    CHECK(map.selected_device[1] == a.key);
    // A gamepad given out by itself is not taken for a choice when loaded again.
    map = ArcadeInputMap::defaults();
    REQUIRE(map.assign_pads({first}));
    map = ArcadeInputMap::from_text(map.to_text());
    CHECK(map.selected_device[0] == a.key);
    REQUIRE(map.assign_pads({}));
    CHECK(map.selected_device[0].empty());
    REQUIRE(SDL_DetachVirtualJoystick(a.instance));
    REQUIRE(SDL_DetachVirtualJoystick(b.instance));
}

TEST_CASE_FIXTURE(Fixture, "a game can read the eight gamepad buttons itself") {
    const auto a = connect();
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.assign_pads({{a.key, a.name}}));
    window.set_arcade_input(map);
    REQUIRE(window.poll(menu_open));
    CHECK(window.pad_ready(0));
    CHECK_FALSE(window.pad_ready(1));
    auto* pad = SDL_GetJoystickFromID(a.instance);
    window.set_own_buttons(0, true, {});
    REQUIRE(SDL_SetJoystickVirtualButton(pad, 0, true));
    REQUIRE(window.poll(menu_open));
    CHECK(window.pad_buttons(0) == 1u << 2);  // the bottom button
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));
    CHECK(window.pad_buttons(1) == 0);
    window.set_own_buttons(0, false, {});
    REQUIRE(window.poll(menu_open));
    CHECK(window.arcade_held(ArcadeAction::P1Btn1));
    REQUIRE(SDL_DetachVirtualJoystick(a.instance));
}

// A controller with a hat, a trigger and buttons in no known order.
struct Unknown {
    Window& window;
    SDL_JoystickID id = 0;

    explicit Unknown(Window& w, const char* name = "No such, controller") : window(w) {
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.name = name;
        desc.type = SDL_JOYSTICK_TYPE_ARCADE_STICK;
        desc.vendor_id = 0xaaa3;
        desc.product_id = 0x2207;
        desc.nbuttons = 12;
        desc.naxes = 3;
        desc.nhats = 1;
        id = SDL_AttachVirtualJoystick(&desc);
        REQUIRE(id != 0);
        REQUIRE(window.poll(false));
        axis(2, -32768);
        wait(20);
    }
    ~Unknown() { SDL_DetachVirtualJoystick(id); }
    // Asked for every time: it is opened anew once it is known.
    SDL_Joystick* pad() const { return SDL_GetJoystickFromID(id); }
    void wait(unsigned ms) {
        // One look after the time is up, however slow the computer is, and three in all.
        bool over = false;
        const auto end = SDL_GetTicks() + ms;
        for (int looks = 0; !over || looks < 3; ++looks) {
            over = SDL_GetTicks() >= end;
            REQUIRE(window.poll(false));
            SDL_Delay(2);
        }
    }
    void axis(int n, int value) {
        REQUIRE(SDL_SetJoystickVirtualAxis(pad(), n, static_cast<Sint16>(value)));
    }
    void button(int n, bool down) { REQUIRE(SDL_SetJoystickVirtualButton(pad(), n, down)); }
    void hat(Uint8 way) { REQUIRE(SDL_SetJoystickVirtualHat(pad(), 0, way)); }
    void press(int n) {
        button(n, true);
        wait(50);
        button(n, false);
        wait(10);
    }
    void push(Uint8 way) {
        hat(way);
        wait(50);
        hat(SDL_HAT_CENTERED);
        wait(10);
    }
    // The press that starts it, and the four directions.
    void begin() {
        button(9, true);
        wait(10);
        button(9, false);
        wait(350);
        for (const unsigned way : {SDL_HAT_UP, SDL_HAT_DOWN, SDL_HAT_LEFT, SDL_HAT_RIGHT})
            push(static_cast<Uint8>(way));
    }
};

TEST_CASE_FIXTURE(Fixture,
                  "an unknown controller becomes an ordinary one by pressing its buttons") {
    using Setup = Window::Setup;
    const auto file = std::filesystem::temp_directory_path() / "dream-learnt-controllers.txt";
    std::filesystem::remove(file);
    window.load_learnt_controllers(file);
    Unknown it(window);
    const auto info = [&] {
        for (const auto& d : window.input_devices())
            if (d.instance == it.id)
                return d;
        FAIL("the controller is gone");
        return dream::input::DeviceInfo{};
    };
    const auto key = info().key;
    REQUIRE(info().raw);
    // Its buttons were numbered by hand once, which has to give way.
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, key, info().name, true));
    map.add_binding(ArcadeAction::P1Btn1, {BindSource::Button, "raw_b7", 1});
    window.set_arcade_input(map);

    it.press(5);
    CHECK(window.setup() == Setup::Off);  // not offered
    window.offer_setup(true);
    it.wait(10);
    it.begin();
    REQUIRE(window.setup() == Setup::Running);
    const auto& setup = window.pad_setup();
    REQUIRE(setup.step() == 4);
    CHECK(setup.answer(1) == "h0.4");
    it.press(7);  // P
    CHECK_FALSE(window.arcade_held(ArcadeAction::P1Btn1));
    REQUIRE(setup.step() == 5);
    it.press(7);  // taken
    CHECK(setup.refused());
    REQUIRE(setup.step() == 5);
    it.press(3);
    it.push(SDL_HAT_UP);  // one back
    REQUIRE(setup.step() == 5);
    for (const int n : {4, 0, 1, 2}) it.press(n);  // HP, K, HK, S
    it.axis(2, 32767);                             // PROVOKE
    it.wait(50);
    it.axis(2, -32768);
    it.wait(10);
    CHECK(setup.answer(9) == "a2");
    it.push(SDL_HAT_DOWN);  // no REC MEMORY
    CHECK(setup.answer(10) == "-");
    it.press(6);
    it.press(11);
    REQUIRE(setup.step() == 13);
    it.press(10);
    REQUIRE(window.setup() == Setup::Finished);
    window.end_setup();

    CHECK_FALSE(info().raw);
    CHECK(info().learnt);
    CHECK(info().labels["x"] == "8");
    CHECK(info().labels["righttrigger"] == "AXIS 3");
    CHECK(info().key == key);
    map.assign_pads({{key, info().name}});
    CHECK(map.selected_device[0] == key);
    CHECK(map.chosen[0]);
    window.set_arcade_input(map);
    it.wait(10);
    CHECK(window.pad_ready(0));
    const auto holds = [&](auto on, auto off, unsigned mask) {
        on();
        it.wait(6);
        CHECK(window.pad_buttons(0) == mask);
        off();
        it.wait(6);
    };
    const std::array order{7, 4, 0, 1, 2};
    for (unsigned b = 0; b < order.size(); ++b)
        holds([&] { it.button(order[b], true); }, [&] { it.button(order[b], false); }, 1u << b);
    holds([&] { it.axis(2, 32767); }, [&] { it.axis(2, -32768); }, 1u << 5);
    holds([&] { it.button(6, true); }, [&] { it.button(6, false); }, 1u << 7);
    it.hat(SDL_HAT_LEFT);
    it.wait(6);
    CHECK(window.arcade_held(ArcadeAction::P1Left));
    it.hat(SDL_HAT_CENTERED);
    it.axis(1, 30000);
    it.wait(6);
    CHECK(window.arcade_held(ArcadeAction::P1Down));  // its stick works too

    // The file is read again, one line a controller, and other lines are left alone.
    std::ifstream in(file);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    CHECK(text.find(",No such  controller,") != std::string::npos);
    CHECK(std::ranges::count(text, '\n') == 2);
    window.load_learnt_controllers(file);
    CHECK(info().learnt);
    in.close();
    std::filesystem::remove(file);
}

TEST_CASE_FIXTURE(Fixture, "a controller setup can be left, by Escape or by the plug") {
    using Setup = Window::Setup;
    window.load_learnt_controllers({});
    window.offer_setup(true);
    {
        Unknown it(window);
        // Known from the test before: forget it by asking for it by hand.
        window.begin_setup();
        CHECK(window.setup() == Setup::Choosing);
        it.press(3);
        CHECK(window.setup() == Setup::Running);
    }
    REQUIRE(window.poll(menu_open));
    CHECK(window.setup() == Setup::Off);
    Unknown it(window);
    window.begin_setup();
    it.press(3);
    window.set_escape_quits(true);
    tap(SDL_SCANCODE_ESCAPE);
    CHECK(window.setup() == Setup::Off);
    CHECK(window.poll(menu_open));  // and the program goes on
    it.press(3);
    CHECK(window.setup() == Setup::Off);  // not asked twice
}

TEST_CASE("the keyboard plays for a player whose own controller is away") {
    dream::input::InputMapper mapper;
    dream::input::DeviceManager empty;
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, "3c267a39daaf2c45", "Away", false));
    // The choice stays while nothing else is there, and gives way to another controller.
    CHECK_FALSE(map.assign_pads({}));
    CHECK(map.chosen[0]);
    mapper.configure(map);
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    mapper.update(empty, keys.data(), false, false);
    keys[SDL_SCANCODE_W] = true;
    mapper.update(empty, keys.data(), false, false);
    CHECK(mapper.held(ArcadeAction::P1Up));
    CHECK(map.assign_pads({{"0123456789abcdef", "Here"}}));
    CHECK(map.selected_device[0] == "0123456789abcdef");
}

TEST_CASE("a game can choose the keys of the attack buttons itself") {
    dream::input::InputMapper mapper;
    dream::input::DeviceManager empty;
    mapper.configure(ArcadeInputMap::defaults());
    dream::input::InputMapper::Keys own{};
    own[3] = SDL_SCANCODE_Q;
    mapper.set_own_buttons(0, true, own);
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    mapper.update(empty, keys.data(), false, false);
    keys[SDL_SCANCODE_Q] = keys[SDL_SCANCODE_J] = true;
    mapper.update(empty, keys.data(), false, false);
    CHECK(mapper.own_keys(0) == 1u << 3);
    CHECK_FALSE(mapper.held(ArcadeAction::P1Btn1));  // J no longer attacks
    CHECK((mapper.typed_key() & 0xffff) == SDL_SCANCODE_Q);
    const auto before = mapper.typed_key();
    keys[SDL_SCANCODE_W] = true;  // a direction is not free
    mapper.update(empty, keys.data(), false, false);
    CHECK(mapper.held(ArcadeAction::P1Up));
    CHECK(mapper.typed_key() == before);
}

TEST_CASE("keyboard shortcuts remain usable with a selected controller") {
    dream::input::InputMapper mapper;
    dream::input::DeviceManager empty;
    auto map = ArcadeInputMap::defaults();
    REQUIRE(map.select_device(0, "abcdef0123456789", "pad", false));
    REQUIRE(map.select_device(2, "abcdef0123456789", "pad", false));
    mapper.configure(map);
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    mapper.update(empty, keys.data(), false, false);
    keys[SDL_SCANCODE_TAB] = keys[SDL_SCANCODE_5] = keys[SDL_SCANCODE_6] = true;
    mapper.update(empty, keys.data(), false, false);
    CHECK(mapper.pressed(ArcadeAction::SysMenu));
    CHECK(mapper.held(ArcadeAction::P1Coin));  // the chosen pad is not there
    CHECK(mapper.pressed(ArcadeAction::P2Coin));
    mapper.update(empty, keys.data(), true, false);
    mapper.update(empty, keys.data(), false, false);
    CHECK_FALSE(mapper.held(ArcadeAction::P2Coin));
}

}  // namespace

TEST_CASE_FIXTURE(Fixture, "a code can be typed, and the keys do nothing else meanwhile") {
    const auto text = [&](const char* what) {
        SDL_Event ev{};
        ev.type = SDL_EVENT_TEXT_INPUT;
        ev.text.windowID = SDL_GetWindowID(window.sdl_window());
        ev.text.text = what;
        REQUIRE(SDL_PushEvent(&ev));
    };
    window.set_escape_quits(true);
    window.set_typing(true);
    text("k");
    key(SDL_SCANCODE_K);
    text("7");
    key(SDL_SCANCODE_7);
    key(SDL_SCANCODE_BACKSPACE);
    key(SDL_SCANCODE_RETURN);
    key(SDL_SCANCODE_ESCAPE);  // goes back, does not close the program
    CHECK(window.take_typed() == "k7\b\r\x1b");
    CHECK(window.take_typed().empty());
    window.set_typing(false);
    text("x");
    window.poll(menu_open);
    CHECK(window.take_typed().empty());
}
