#include "input/pad_setup.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <utility>

#include "dream/log.h"

#include <SDL3/SDL.h>

namespace dream::input {
namespace {

// Steady for this long before it counts: contacts bounce, and sticks pass through on their way.
constexpr std::uint64_t kSteady = 30'000'000;
constexpr int kPressed = 20000;

// In the order of the steps: the directions, then left, top, bottom and right, the shoulders as a
// game with eight buttons takes them, Start and Select.
constexpr std::array<const char*, PadSetup::kSteps> kNames{
    "dpup", "dpdown",        "dpleft",       "dpright",      "x",           "y",     "a",
    "b",    "rightshoulder", "righttrigger", "leftshoulder", "lefttrigger", "start", "back"};

std::string guid_of(SDL_Joystick* joystick) {
    char guid[33]{};
    SDL_GUIDToString(SDL_GetJoystickGUID(joystick), guid, sizeof guid);
    // SDL puts a checksum of the name there, and looks mappings up without it.
    std::fill(guid + 4, guid + 8, '0');
    return guid;
}

std::filesystem::path g_file;
std::vector<std::string> g_learnt;

bool is_mapping(const std::string& line) {
    return line.size() > 33 && line[32] == ',' &&
           line.find_first_not_of("0123456789abcdefABCDEF") == 32;
}

}  // namespace

void PadSetup::begin(SDL_Joystick* joystick, std::string name) {
    *this = {};
    joystick_ = joystick;
    name_ = std::move(name);
}

// Everything held, a stick's half or a trigger as one input each.
std::vector<std::string> PadSetup::inputs() const {
    std::vector<std::string> held;
    for (int i = 0; i < SDL_GetNumJoystickButtons(joystick_); ++i)
        if (SDL_GetJoystickButton(joystick_, i))
            held.push_back("b" + std::to_string(i));
    for (int i = 0; i < SDL_GetNumJoystickHats(joystick_); ++i)
        for (const unsigned bit : {1u, 2u, 4u, 8u})
            if (SDL_GetJoystickHat(joystick_, i) & bit)
                held.push_back("h" + std::to_string(i) + "." + std::to_string(bit));
    for (std::size_t i = 0; i < rest_.size(); ++i) {
        const auto axis = "a" + std::to_string(i);
        const int by = SDL_GetJoystickAxis(joystick_, static_cast<int>(i)) - rest_[i];
        if (std::abs(by) < kPressed)
            continue;
        // A trigger rests at one end and has the whole way for itself.
        if (std::abs(rest_[i]) > kPressed)
            held.push_back(by > 0 ? axis : axis + "~");
        else
            held.push_back((by > 0 ? "+" : "-") + axis);
    }
    return held;
}

// Some controllers report one press twice: a hat that is also a stick, a trigger that is also a
// button. The first kind counts, and two of that kind are a slip of the thumb.
std::string PadSetup::pressed(const std::vector<std::string>& held) const {
    if (held.empty())
        return {};
    const auto kind = [](const std::string& s) { return s[s[0] == '+' || s[0] == '-']; };
    return held.size() > 1 && kind(held[0]) == kind(held[1]) ? std::string{} : held[0];
}

bool PadSetup::update(std::uint64_t now) {
    if (!active() || step_ >= kSteps)
        return false;
    if (rest_.empty()) {
        // The press that started all this has to end before the axes are read as at rest.
        if (!inputs().empty()) {
            since_ = 0;
            return false;
        }
        if (!since_)
            since_ = now;
        if (now - since_ < 10 * kSteady)
            return false;
        rest_.resize(static_cast<std::size_t>(std::max(0, SDL_GetNumJoystickAxes(joystick_))));
        for (std::size_t i = 0; i < rest_.size(); ++i)
            rest_[i] = SDL_GetJoystickAxis(joystick_, static_cast<int>(i));
        rest_.push_back(0);  // never empty; no controller has this one
        waiting_ = false;
        return false;
    }
    const auto held = inputs();
    if (waiting_) {
        if (std::ranges::find(held, seen_) != held.end())
            since_ = now;
        // Let everything go, but do not wait for ever for an axis that never rests.
        waiting_ = !held.empty() && now - since_ < 1'000'000'000;
        return false;
    }
    if (const auto input = pressed(held); input.empty() || input != seen_) {
        seen_ = input;
        since_ = now;
        return false;
    }
    if (now - since_ < kSteady)
        return false;
    waiting_ = true;
    accept(seen_);
    return step_ == kSteps;
}

void PadSetup::accept(const std::string& input) {
    refused_ = false;
    auto& answer = answers_[static_cast<std::size_t>(step_)];
    if (step_ >= kFirstButton && input == answers_[kDown]) {
        answer = "-";
        ++step_;
        return;
    }
    if (step_ >= kFirstButton && input == answers_[kUp]) {
        // One back, or the directions again: they only make sense together.
        step_ = step_ == kFirstButton ? 0 : step_ - 1;
        for (int i = step_; i < kSteps; ++i) answers_[static_cast<std::size_t>(i)].clear();
        return;
    }
    if (std::ranges::find(answers_, input) != answers_.end()) {
        refused_ = true;
        return;
    }
    answer = input;
    ++step_;
}

std::string PadSetup::mapping() const {
    auto name = name_;
    std::ranges::replace_if(name, [](char ch) { return ch == ',' || ch == '\n'; }, ' ');
    std::string text = guid_of(joystick_) + ',' + name + ',';
    const auto map = [&](const char* to, const std::string& input) {
        if (!input.empty() && input != "-")
            text += std::string(to) + ':' + input + ',';
    };
    const auto& up = answers_[kUp];
    const auto &left = answers_[kLeft], &right = answers_[kRight];
    const auto half = [](const std::string& s) { return s[0] == '+' || s[0] == '-'; };
    const auto pair = [&](const std::string& low, const std::string& high) {
        return half(low) && half(high) && low[0] != high[0] && low.substr(1) == high.substr(1);
    };
    const bool stick = pair(left, right) && pair(up, answers_[kDown]);
    if (stick) {
        // Shown on a stick: that is the left stick, and the pad beside it gives directions too.
        map("leftx", left.substr(1) + (left[0] == '-' ? "" : "~"));
        map("lefty", up.substr(1) + (up[0] == '-' ? "" : "~"));
        if (SDL_GetNumJoystickHats(joystick_) > 0)
            text += "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";
    } else if (SDL_GetNumJoystickAxes(joystick_) >= 2 && !half(up) && !half(left)) {
        text += "leftx:a0,lefty:a1,";
    }
    for (int i = stick ? int{kFirstButton} : 0; i < kSteps; ++i)
        map(kNames[static_cast<std::size_t>(i)], answers_[static_cast<std::size_t>(i)]);
    return text + "platform:" + SDL_GetPlatform() + ',';
}

void load_learnt_mappings(const std::filesystem::path& file) {
    g_file = file;
    g_learnt.clear();
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);)
        if (is_mapping(line) && SDL_AddGamepadMapping(line.c_str()) >= 0)
            g_learnt.push_back(line);
}

bool save_learnt_mapping(const std::string& mapping) {
    if (SDL_AddGamepadMapping(mapping.c_str()) < 0) {
        DREAM_LOG_WARN(Input, "Controller mapping refused: %s", SDL_GetError());
        return false;
    }
    std::erase_if(g_learnt,
                  [&](const auto& row) { return row.starts_with(mapping.substr(0, 33)); });
    g_learnt.push_back(mapping);
    if (g_file.empty())
        return true;
    auto fresh = g_file;
    fresh += ".new";
    std::error_code error;
    {
        std::ofstream out(fresh, std::ios::binary);
        out << "# Controllers set up by hand. Remove a line to forget that one.\n";
        for (const auto& row : g_learnt) out << row << '\n';
        if (!out.flush())
            error = std::make_error_code(std::errc::io_error);
    }
    if (!error)
        std::filesystem::rename(fresh, g_file, error);
    if (error)
        DREAM_LOG_WARN(Input, "Controller mapping not saved");
    return true;
}

bool is_learnt(SDL_Joystick* joystick) {
    const auto guid = guid_of(joystick);
    return std::ranges::any_of(g_learnt, [&](const auto& row) { return row.starts_with(guid); });
}

std::string input_label(std::string_view input) {
    if (input.empty())
        return {};
    if (input[0] == 'h')
        return "HAT";
    const bool half = input[0] == '+' || input[0] == '-';
    if (half && input.size() == 1)
        return "NONE";
    const auto number = std::atoi(std::string(input.substr(half ? 2 : 1)).c_str()) + 1;
    return (input[half] == 'a' ? "AXIS " : "") + std::to_string(number);
}

}  // namespace dream::input
