#pragma once

#include <array>
#include <cstdint>

namespace hnk {

// PS2 mode numbers (game record + 532 there).
enum class Mode : std::int32_t { kArcade, kVsCpu, kVs2P, kSurvival, kTraining, kHistory };

// Training's DISPLAY. The PS2 has the first four.
enum TrainingDisplay : std::int32_t {
    kShowNothing,
    kShowInput,
    kShowDamage,
    kShowBoth,
    kShowBoxes,
    kShowAll
};

// Training settings, in the PS2 order, as indexes into the menu's choices.
struct TrainingSettings {
    std::int32_t aura = 0, boost = 0, star = 0, display = 0, recovery = 1;
    std::int32_t opponent = 2, action = 0, guard = 0, reaction = 0, air = 0, standing = 0,
                 memory = 0, level = 0;
};
struct Training : TrainingSettings {
    std::int32_t started = 0, have_spots = 0, clock = 0, frames = 0, holding = 0;
    std::int32_t last_life = 0, in_combo = 0, damage = 0, best = 0;
    std::int32_t guard_wait = 0, guard_open = 0;  // see run_guard_type
    std::int32_t recording = 0, playing = 0, coin = 0;
    std::uint32_t extra = 0;  // recorder buttons held
    std::array<std::uint32_t, 4> spots{};
    std::array<std::uint32_t, 10> inputs{};
};

enum class PausePage : std::int32_t { kMain, kTraining, kEnemy };
struct Pause {
    std::int32_t open = 0;
    PausePage page = PausePage::kMain;
    std::int32_t cursor = 0, hidden = 0, moves = 0, side = 0, scroll = 0, held = 0, frames = 0;
};

struct Survival {
    std::array<std::int32_t, 10> order{};  // opponents, shuffled
    std::int32_t wins = 0, score = 0;      // score: seconds left over from every win
    std::int32_t life = 0;                 // carried into the next fight, 0 for a full bar
    std::int32_t was_live = 0, counted = 0;
    // The result screen: 0 off, 1 plates coming in and name entry, 2 leaving, 3 ranking pages, 4
    // over.
    std::int32_t step = 0, clock = 0, idle = 0, page = 0;
    std::int32_t place = -1, naming = 0, letter = 0, seconds = 0;
    std::array<char, 4> name{};
};

struct History {
    std::int32_t open = 0;                                              // 1 opening, 2 on screen
    std::int32_t step = 0, clock = 0, frames = 0, still = 0, held = 0;  // still: frames on this row
    std::int32_t cursor = 14, swapped = 0, leaving = 0, bare = 0, reward = 0, staff_roll = 0;
    float zoom = 0, pan_x = 0, pan_y = 0;
    std::int32_t battle = -1, started = 0, notice = 0;
    std::array<std::int32_t, 4> did{};  // halves of the paired moves
    std::int32_t traps = 0;
    std::array<std::int32_t, 2> stars{};
    std::array<std::int32_t, 77> found{}, fresh{};  // earned since the album was open; marked NEW
};

// What the player chose on our menus. Lives beside guest memory and is saved with it.
struct Session {
    Mode mode = Mode::kArcade;
    std::int32_t human = 0;      // the side whose pad started the game
    std::int32_t stage = -1;     // VS stage select: -1 lets the arcade pick, 8 is random
    std::int32_t cursor = 0;     // main menu line
    std::int32_t menu_open = 0;  // past "PRESS START BUTTON"
    std::int32_t title_clock = 0;
    std::uint32_t copyright = 0;                // the line at the foot of the title
    std::int32_t quit_prompt = 0, quit_no = 1;  // "QUIT THE GAME?" open, on NO
    std::uint32_t launch = 0;      // players whose Start is being pressed for them, one bit each
    std::int32_t join_second = 0;  // both sides play: the title joins one, the other follows
    std::array<std::int32_t, 2> kenoh{};
    std::int32_t option_open = 0, option_page = 0, option_row = 0;
    std::int32_t new_language = 0, dev_asked = 0, dev_leaving = 0;  // in the menu of the Tab key
    std::int32_t cheated = 0;                // some fight since the title had a cheat on
    std::array<std::uint32_t, 60> scores{};  // the rankings before it
    std::int32_t dev_menu = 0, dev_page = 0, dev_held = 0, dev_clock = 0;
    std::int32_t option_track = 0, option_fighter = 0, option_line = 0, option_clock = 0;
    std::int32_t voice_bank = 0, voice_wait = 0,
                 voice_load = 0;  // voices loaded, 0 the announcer's; play when ready
    std::int32_t rank_page = 0;
    std::int32_t clear_prompt = 0, clear_no = 1,
                 clear_shown = 0;  // "RANKING CLEAR?" open, on NO, frames of the answer
    std::int32_t select_held = 0;
    std::int32_t key_open = 0, key_frames = 0;  // KEY CONFIG
    std::array<std::int32_t, 2> key_line{};
    std::uint32_t key_typed = 0;
    std::int32_t key_last = 0;                   // the side somebody moved on last
    std::array<std::int32_t, 2> key_side{0, 1};  // whose half each player works on
    std::array<std::uint32_t, 2> key_held{}, menu_held{}, extra_held{};
    std::array<std::uint32_t, 2> raw_keys{};       // pressed this frame, before anyone changes them
    std::int32_t setup_shown = 0, setup_step = 0;  // the controller setup
    std::int32_t wide = 0, view_clock = 0;         // the fight has the walls of a 16:9 picture
    std::int32_t reload_title = 0;                 // show the title again in the new language
    std::array<std::int32_t, 2> coin{};            // Select held last frame
    std::int32_t online = 0, online_exit = 0;      // a match with another computer; leaving it
    std::array<std::uint32_t, 2> online_input{};
    std::array<std::array<char, 12>, 2> online_names{};
    std::int32_t online_page = 0, online_row = 0, online_clock = 0, online_copied = 0,
                 online_games = 0;  // its screens
    Training training;
    Survival survival;
    History history;
    Pause pause;

    // One pad picks both fighters.
    bool picks_both() const { return mode == Mode::kVsCpu || mode == Mode::kTraining; }
    bool two_sided() const { return versus() || mode == Mode::kTraining; }
    bool versus() const { return mode == Mode::kVsCpu || mode == Mode::kVs2P; }
    int other() const { return 1 - human; }
};

extern Session session;
extern bool console_edition;
extern bool skip_warning;  // the warning of the Japanese arcade machine
extern bool history_open_all;

}  // namespace hnk
