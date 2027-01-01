#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Joystick;

namespace dream::input {

// Teaches SDL a controller it does not know: asks for one input after the other and writes the
// mapping line that makes an ordinary gamepad of it. For the window thread.
class PadSetup {
public:
    static constexpr int kSteps = 14;
    enum Step { kUp, kDown, kLeft, kRight, kFirstButton, kDone = kSteps };

    void begin(SDL_Joystick* joystick, std::string name);
    void cancel() { joystick_ = nullptr; }
    SDL_Joystick* joystick() const { return joystick_; }
    bool active() const { return joystick_ != nullptr; }
    // Once a poll. True when the last answer has been given.
    bool update(std::uint64_t now_ns);

    int step() const { return step_; }
    const std::string& name() const { return name_; }
    // What was pressed for a step, as SDL writes it ("b3", "h0.1", "-a1"); "-" for a step left out.
    const std::string& answer(int step) const { return answers_[static_cast<std::size_t>(step)]; }
    bool refused() const { return refused_; }  // the last input already has a use
    std::string mapping() const;

private:
    std::vector<std::string> inputs() const;
    std::string pressed(const std::vector<std::string>& held) const;
    void accept(const std::string& input);

    SDL_Joystick* joystick_ = nullptr;
    std::string name_;
    std::array<std::string, kSteps> answers_;
    std::vector<int> rest_;
    int step_ = 0;
    bool waiting_ = true, refused_ = false;  // waiting: for everything to be let go
    std::string seen_;
    std::uint64_t since_ = 0;
};

// The mappings learnt, one a line, in a file of their own.
void load_learnt_mappings(const std::filesystem::path& file);
bool save_learnt_mapping(const std::string& mapping);
bool is_learnt(SDL_Joystick* joystick);
// How to name an input to a person: "b3" is button 4.
std::string input_label(std::string_view input);

}  // namespace dream::input
