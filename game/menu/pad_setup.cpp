// Ours: the PS2 only knew its own controllers. In the letters and colours of its KEY CONFIG.
#include "game/menu/pad_setup.h"

#include <array>
#include <cstdlib>
#include <string>

#include "game/menu/key_config.h"
#include "game/menu/options.h"
#include "game/menu/pictures.h"
#include "game/menu/session.h"
#include "patches/patches.h"

namespace hnk {

using namespace engine;
using dream::boot::SetupState;

namespace {

constexpr int kDirectionSteps = 4;
// The lines' pictures: directions, P to PROVOKE, REC and PLAY MEMORY, START, SELECT.
constexpr std::array<int, dream::boot::kSetupSteps> kLines{61, 62, 63, 64, 2,  3,  4,
                                                           5,  6,  7,  12, 13, 65, 66};

struct View {
    SetupState state = SetupState::kOff;
    int step = 0, player = -1;
    bool refused = false;
    std::string name;
    std::array<std::string, dream::boot::kSetupSteps> answers;
};

View look() {
    auto& host = dream::boot::controller_setup;
    View v;
    // HNK_SETUP="state step" draws the screen without a controller, for tests.
    static const char* script = std::getenv("HNK_SETUP");
    if (script) {
        v.state = static_cast<SetupState>(script[0] - '0');
        v.step = std::atoi(script + 1);
        v.name = "Generic   USB  Joystick";
        for (int i = 0; i < v.step; ++i)
            v.answers[static_cast<std::size_t>(i)] = i < kDirectionSteps ? "HAT"
                                                     : i == 10           ? "NONE"
                                                                         : std::to_string(i - 3);
        v.player = 0;
        return v;
    }
    v.state = host.state;
    v.step = host.step;
    v.refused = host.refused;
    v.player = host.player;
    for (const auto& part : host.name) v.name += dream::boot::unpack_text(part);
    for (std::size_t i = 0; i < v.answers.size(); ++i)
        v.answers[i] = dream::boot::unpack_text(host.answers[i]);
    return v;
}

void draw(const Ctx& c, Memory& m, const View& v, float depth) {
    constexpr float right = 336;
    if (scene(m) == kTitle)
        draw_option_background(c, m);
    rectangle(c, m, kSideLeft, 0, kSideRight, 480, depth, 0xc0000000u);
    draw_picture(c, m, picture_key(kKeyArt, 0), 0, 5, depth - 0.1f);
    draw_picture(c, m, picture_key(kKeyArt, 1, 1), 10, 15, depth - 0.2f);
    const auto line_y = [](std::size_t i) { return 100.0f + 22.0f * static_cast<float>(i); };
    if (v.state != SetupState::kChoosing) {
        for (std::size_t i = 0; i < kLines.size(); ++i) {
            const bool on = v.state == SetupState::kRunning && static_cast<int>(i) == v.step;
            draw_picture(c, m, picture_key(kKeyArt, kLines[i], on ? 2 : 3), 20, line_y(i),
                         depth - 0.1f);
            draw_small(c, m, v.answers[i].c_str(), 232, line_y(i) + 2, depth - 0.1f);
        }
    }
    const auto say = [&](const char* text, float y, std::uint32_t colour = kWhite) {
        draw_small(c, m, text, right, y, depth - 0.1f, colour);
    };
    constexpr std::uint32_t kQuiet = 0xffb0b0b0u;
    if (v.state == SetupState::kChoosing) {
        const char* what = "Press a button on the controller";
        draw_small(c, m, what, (640 - small_width(what)) / 2, 200, depth - 0.1f);
        what = "you want to set up";
        draw_small(c, m, what, (640 - small_width(what)) / 2, 224, depth - 0.1f);
        what = "Esc  Cancel";
        draw_small(c, m, what, (640 - small_width(what)) / 2, 408, depth - 0.1f, kQuiet);
        return;
    }
    auto name = v.name;
    while (right + small_width(name.c_str()) > 624) name.pop_back();
    say(name.c_str(), 102, kQuiet);
    if (v.state == SetupState::kFinished) {
        say("Ready", 146);
        if (v.player >= 0)
            say(v.player ? "It plays for player 2" : "It plays for player 1", 168);
        return;
    }
    say(v.step < kDirectionSteps ? "Push the direction" : "Press the button", 146);
    say("for the lit line", 168);
    if (v.refused)
        say("That one is already used", 212);
    if (v.step >= kDirectionSteps) {
        say("Down  I do not have it", 300, kQuiet);
        say("Up    Go back", 322, kQuiet);
    }
    say("Esc   Cancel", 388, kQuiet);
}

}  // namespace

void open_pad_setup() {
    dream::boot::controller_setup.request = 1;
}

bool pad_setup_screen(const Ctx& c, Memory& m, float depth, bool offered) {
    auto& host = dream::boot::controller_setup;
    const auto v = look();
    host.offered = offered && v.state == SetupState::kOff;
    if (v.state == SetupState::kOff) {
        session.setup_shown = session.setup_step = 0;
        return false;
    }
    if (v.step != session.setup_step) {
        play(c, m, v.state == SetupState::kFinished ? kConfirm : kMove);
        session.setup_step = v.step;
    }
    if (v.state == SetupState::kFinished) {
        if (session.setup_shown++ == 0 && v.player >= 0) {
            // It was taught what each button is for, so any earlier change would mix them up.
            reset_buttons(v.player);
            save_options();
        }
        if (session.setup_shown > 75)
            host.request = 2;
    }
    draw(c, m, v, depth);
    return true;
}

}  // namespace hnk
