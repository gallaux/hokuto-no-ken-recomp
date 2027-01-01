// The PS2 main menu, rebuilt on the arcade title screen.
//
// The PS2 draws its menu (SLPM_666.60, 0x19c968) with the engine's own text and rectangle calls:
// centred lines 24 pixels apart from y = 255, a half-black sheet over the title at depth 35, the
// chosen line in front of it at 34 and the others behind it at 36. The arcade has the same calls,
// so the same recipe gives the same picture and the title keeps running underneath.
#include "game/menu/home.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <optional>

#include "dream/runtime/checkpoint.h"
#include "dream/runtime/system.h"

#include "boot/online.h"
#include "game/menu/cheats.h"
#include "game/menu/dev_menu.h"
#include "game/menu/engine.h"
#include "game/menu/history.h"
#include "game/menu/key_config.h"
#include "game/menu/options.h"
#include "game/menu/pad_setup.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/session.h"
#include "game/menu/survival.h"
#include "game/menu/testing.h"
#include "game/native/native.h"
#include "game/online/match.h"
#include "game/online/screen.h"

namespace hnk {
namespace {

using namespace engine;

constexpr std::uint32_t kFreePlay = 0x8c1c1434;    // the coin library's live copy, never saved
constexpr std::uint32_t kPromptText = 0x8c1a829c;  // 32 bytes the arcade formats "CONTINUE? %2d" in
constexpr std::uint32_t kCoinNotice1 = 0x8c084312, kCoinNotice2 = 0x8c08462e;  // return addresses
constexpr std::uint32_t kTitleWait = 0x8c0be548, kTitleState = 0x8c0cdcac;
enum TitleResult : std::uint32_t { kShowDemo = 1, kStartGame = 2 };

struct Item {
    const char* label;
    Mode mode;
};
// The PS2 order.
constexpr std::array kItems{Item{"ARCADE", Mode::kArcade},     Item{"VS CPU", Mode::kVsCpu},
                            Item{"VS 2P", Mode::kVs2P},        Item{"VS ONLINE", Mode::kVs2P},
                            Item{"TRAINING", Mode::kTraining}, Item{"SURVIVAL", Mode::kSurvival},
                            Item{"HISTORY", Mode::kHistory},   Item{"OPTION", Mode::kArcade},
                            Item{"QUIT", Mode::kArcade}};
constexpr int kOnline = 3, kOption = 7, kQuit = 8;  // VS ONLINE is ours

bool in_original = false;  // the wrapped guest function is being run by us

// What the PS2 shows on the side of a player who is not playing (0x140bac): "PUSH START" where they
// can join an arcade game, and nothing in demos, on the continue screen or in the other modes.
const char* idle_text(Memory& m) {
    const auto one = player_state(m, 0), two = player_state(m, 1);
    const bool playing = one == kPlaying || two == kPlaying;
    if (playing && session.mode == Mode::kSurvival && scene(m) != kSelect)
        return "SURVIVAL MODE";
    if (playing && session.mode == Mode::kHistory)
        return "HISTORY MODE";
    const bool entering = one == kEntering || two == kEntering;
    return playing && !entering && session.mode == Mode::kArcade && scene(m) != kContinue
               ? "PUSH START"
               : "";
}

void return_text(Ctx& c, Memory& m, const char* text) {
    write_text(m, kPromptText, text);
    c.r[0] = kPromptText;
}

bool joining_closed(Memory& m) {
    return is_ram(game(m)) && m.read8(game(m) + 32) != 0;
}

void draw_subtitle(const Ctx& c, Memory& m) {
    // The PS2 places both at 308. The English words are not in the middle of their picture: here
    // they are under the middle of the logo.
    const bool in_english = english(m);
    draw_centred(c, m, picture_key(kOptionArt, 202, 0, in_english ? 1 : 0),
                 in_english ? 335.0f : 308.0f, 223, 37);
}

constexpr float kCopyrightY = 410;
// The title's copyright line sits where the menu goes. The PS2 leaves it there, behind the menu;
// here it is away while the menu is open. The title starts anew after it, line included.
void hide_copyright(Memory& m) {
    constexpr std::uint32_t kOpacity = 38;
    if (session.menu_open && is_ram(session.copyright))
        m.write8(session.copyright + kOpacity, 0);
}

// PS2 0x19d520: on for 20 frames, off for 20.
void press_start(const Ctx& c, Memory& m) {
    draw_subtitle(c, m);
    pointer_line(0, -107, 0, 747, 480, kStart);
    if (session.title_clock++ % 40 < 20)
        text(c, m, "PRESS START BUTTON", 210, 355, 31);
}

// Only on the way out of the program: the PS2's QUIT goes back to the makers' names.
void quit_prompt(const Ctx& c, Memory& m, std::uint32_t keys) {
    constexpr float y = 351, depth = 34;
    draw_subtitle(c, m);
    rectangle(c, m, 0, 0, 640, 480, 35, 0x80000000u);
    centred(c, m, "QUIT THE GAME?", 327, depth);
    text(c, m, "YES", 266, y, depth, session.quit_no ? kGrey : kWhite);
    text(c, m, "/", 314, y, depth);
    text(c, m, "NO", 338, y, depth, session.quit_no ? kWhite : kGrey);
    pointer_line(0, 250, y - 8, 320, y + 24);
    pointer_line(1, 322, y - 8, 386, y + 24);
    if (keys & kDirections) {
        session.quit_no ^= 1;
        play(c, m, kMove);
    } else if (keys & kSecond || (keys & (kAttack | kStart) && session.quit_no)) {
        session.quit_prompt = 0;
        play(c, m, kDenied);
    } else if (keys & (kAttack | kStart)) {
        play(c, m, kConfirm);
        // The machine writes its own memory, rankings included, as it closes.
        dream::boot::request_quit = true;
    }
}

// As far apart as on the PS2. With our own line there are nine, so the list ends lower.
void draw_menu(const Ctx& c, Memory& m) {
    draw_subtitle(c, m);
    rectangle(c, m, 0, 0, 640, 480, 35, 0x80000000u);
    for (int i = 0; i < static_cast<int>(kItems.size()); ++i) {
        const float top = 256.0f + 24.0f * static_cast<float>(i);
        pointer_line(i, 220, top, 420, top + 24);
        centred(c, m, kItems[i].label, 260.0f + 24.0f * static_cast<float>(i),
                i == session.cursor ? 34.0f : 36.0f,
                i == kOnline && !online_available() ? kGrey : kWhite);
    }
}

// Back to "PRESS START BUTTON". The PS2 shows the title again from its beginning.
void leave_to_title(std::int32_t& open) {
    open = 0;
    if (!test_plain_start)
        session.reload_title = 1;
}

// Starts a mode as the player of that pad.
void begin_mode(const Ctx& c, Memory& m, Mode mode, int pad) {
    session.mode = mode;
    session.human = pad;
    session.stage = -1;
    session.kenoh = {};
    session.join_second = session.two_sided();
    session.pause = {};
    begin_survival(c, m);
    for (int p = 0; p < 2; ++p) {
        m.write8(side(m, p) + 1, 0);
        m.write16(side(m, p) + 6, 0);
    }
    // The original title code joins the player itself once it sees Start.
    session.launch = 1u << pad;
}

void choose(const Ctx& c, Memory& m, int pad) {
    const auto& item = kItems[static_cast<std::size_t>(session.cursor)];
    play(c, m, kConfirm);
    if (session.cursor == kOption) {
        session.option_open = 1;
        session.option_row = 0;
        return;
    }
    if (session.cursor == kQuit) {
        session.quit_prompt = session.quit_no = 1;
        return;
    }
    if (item.mode == Mode::kHistory) {
        session.history.open = 1;
        return;
    }
    if (session.cursor == kOnline) {
        if (online_available())
            open_online();
        return;
    }
    begin_mode(c, m, item.mode, pad);
}

// The ranking scene hosts the Survival result and only leaves on Start. Once the result is over,
// this presses it.
void leave_ranking(Memory& m) {
    for (int p = 0; p < 2; ++p) m.write32(pad(p) + kPadPressed, pressed(m, p) | kStart);
}

constexpr std::array<const char*, 2> kEditionNames{"Console", "Arcade"};
constexpr std::array<const char*, 1> kOnlyArcade{"Arcade"};
std::optional<Edition> forced_edition;

class EditionPatch final : public dream::boot::Patch {
public:
    EditionPatch()
        : Patch({"edition",
                 "Edition",
                 arcade_only
                     ? "The Console edition, with the PS2's modes, pictures and music, needs "
                       "your PS2 disc too."
                     : "Console: PS2 main menu and on-screen text, no coins. Arcade: the "
                       "original machine, coins included.",
                 arcade_only ? dream::MenuOption::choice(kOnlyArcade)
                             : dream::MenuOption::choice(kEditionNames),
                 false,
                 {},
                 dream::PatchPage::Game}) {}
    ~EditionPatch() override { console_edition = dream::boot::coin_is_button = false; }
    bool configure(int value, const dream::boot::PatchOptions&) override {
        session = {};
        leave_online_rules();
        if (dream::boot::menu_chose.exchange(false))
            forced_edition.reset();
        console_edition = !arcade_only &&
                          forced_edition.value_or(static_cast<Edition>(value)) == Edition::kConsole;
        dream::boot::coin_is_button = console_edition;
        return console_edition;
    }
    std::optional<int> running_value() const override {
        return console_edition || arcade_only ? 0 : 1;
    }
    void on_texture_decoded(const dream::render::TextureInfo& info, std::uint64_t,
                            std::span<std::uint32_t> pixels) const override {
        decode_picture(info, pixels);
    }
    void capture(dream::Checkpoint& state) override {
        // A state belongs to the edition it was made in: the other one starts from the beginning.
        const std::uint8_t edition = console_edition;
        state.require(state.value(edition) == edition);
        state.keep(session);
    }
    void on_guest_vblank(dream::System& sys) override {
        if (console_edition)
            sys.memory.write8(kFreePlay, 1);
        if (session.survival.step == 4 && scene(sys.memory) == kRanking)
            leave_ranking(sys.memory);
        else if (session.survival.step == 4)
            session.survival.step = 0;
        if (scene(sys.memory) != kTitle)
            dream::boot::controller_setup.offered = false;
        if (!session.option_open)
            stop_extra_song();  // also after loading a state from another screen
        test_frame(sys.memory);
        pointer_refresh();
        online_frame();
        use_layouts();
    }
};

class WarningPatch final : public dream::boot::Patch {
public:
    WarningPatch()
        : Patch({"skip_warning",
                 "Skip warning screen",
                 "Start without the Japanese arcade machine's warning, which only its Japanese "
                 "version shows.",
                 dream::MenuOption::toggle(true),
                 false,
                 {},
                 dream::PatchPage::Extra,
                 false,
                 "edition",
                 1}) {}
    ~WarningPatch() override { skip_warning = true; }
    bool configure(int value, const dream::boot::PatchOptions&) override {
        return skip_warning = value != 0;
    }
};

}  // namespace

Session session;
bool skip_warning = true;
bool console_edition = false;
bool arcade_only = false;

bool native::title_wait(Ctx& c, Memory& m) {
    if (!console_edition || in_original)
        return false;

    std::array<std::uint32_t, 2> keys{};
    for (int p = 0; p < 2; ++p) {
        session.raw_keys[static_cast<std::size_t>(p)] = pressed(m, p);
        keys[static_cast<std::size_t>(p)] = menu_keys(m, p, session.history.open != 0);
        m.write32(pad(p) + kPadPressed,
                  session.launch >> p & 1 ? pressed(m, p) | kStart : pressed(m, p) & ~kStart);
    }

    // After a minute the title lets go of its pictures and leaves for its demo, but not from the
    // menu: so its clock stands still there.
    const bool in_menu =
        (session.menu_open && !test_plain_start) || session.option_open || session.history.open ||
        session.online_page ||
        dream::boot::controller_setup.state.load() != dream::boot::SetupState::kOff;
    if (in_menu)
        m.write32(call(c, m, kTitleState), 0);

    // Let the arcade animate its title. It only reports a start that we allowed.
    in_original = true;
    if (const auto entry = dream::sh4::find_function(kTitleWait, &m))
        entry(c, m);
    in_original = false;
    const auto result = c.r[0];
    if (result == kStartGame || result == kShowDemo) {
        session.launch = 0;
        return true;
    }
    hide_copyright(m);
    if (session.launch)
        return true;

    apply_options(m);
    settle_cheats(c, m);
    if (session.dev_asked && !session.option_open) {
        session.dev_asked = 0;
        open_dev_menu();
        session.reload_title = 0;
        c.r[0] = kShowDemo;  // set_next_scene knows where to
        return true;
    }
    if (session.new_language && !session.option_open && !session.online_page &&
        !session.history.open) {
        session.new_language = 0;
        session.reload_title = 1;
        c.r[0] = kShowDemo;
        return true;
    }
    if (session.online) {  // straight to the fighters, for both
        begin_mode(c, m, Mode::kVs2P, 0);
        return true;
    }
    // Not over the album or a page of Option, where a press means something else.
    if (pad_setup_screen(c, m, 35,
                         !session.option_open && !session.history.open && !session.online_page))
        return true;
    if (session.option_open) {
        if (!option_screen(c, m, keys[0] | keys[1]))
            leave_to_title(session.option_open);
        if (session.dev_menu) {
            session.reload_title = 0;
            c.r[0] = kShowDemo;  // set_next_scene knows where to
            return true;
        }
        if (session.reload_title)
            c.r[0] = kShowDemo;  // leave the title, said once; set_next_scene brings it back
        return true;
    }
    if (session.online_page) {
        // The keyboard may be writing: then its keys come as text.
        online_screen(c, m, keys[0] | keys[1] | repeating(m, 0) | repeating(m, 1));
        return true;
    }
    if (session.history.open) {
        const int by = keys[1] && !keys[0] ? 1 : 0;
        const bool stay =
            history_screen(c, m, by, keys[0] | keys[1], menu_held(m, 0) | menu_held(m, 1));
        if (session.history.staff_roll == 1) {
            session.history.staff_roll = 2;
            c.r[0] = kShowDemo;
        }
        if (stay)
            return true;
        keys = {};  // the button that left the album is not also for the menu
        if (!session.history.open && session.history.staff_roll == 0)
            leave_to_title(session.history.open);
        if (session.reload_title) {
            c.r[0] = kShowDemo;
            return true;
        }
    }
    if (!session.menu_open) {
        keys[0] |= pointed().keys & kStart;
        press_start(c, m);
        if ((keys[0] | keys[1]) & (kStart | kAttack)) {
            session.menu_open = 1;
            play(c, m, kConfirm);
        }
        return true;
    }
    keys[0] |= follow_pointer(c, m, session.quit_prompt ? session.quit_no : session.cursor);
    if (session.quit_prompt) {
        quit_prompt(c, m, keys[0] | keys[1]);
        if (!session.quit_prompt)
            forget_pointer();
        return true;
    }
    if ((keys[0] | keys[1]) & kSecond && !test_plain_start) {
        play(c, m, kDenied);
        leave_to_title(session.menu_open);
        c.r[0] = kShowDemo;
        return true;
    }
    const int count = static_cast<int>(kItems.size());
    for (int p = 0; p < 2; ++p) {
        const auto k = keys[static_cast<std::size_t>(p)];
        if (k & (kUp | kDown)) {
            session.cursor = (session.cursor + (k & kUp ? count - 1 : 1)) % count;
            play(c, m, kMove);
            break;
        }
        if (k & (kAttack | kStart)) {
            choose(c, m, p);
            break;
        }
    }
    draw_menu(c, m);
    if (session.quit_prompt)
        forget_pointer();
    return true;
}

// Coin and credit lines have no place on the home menu.
bool native::hud_text(Ctx& c, Memory& m) {
    if (console_edition && session.survival.step == 4 && scene(m) == kRanking) {
        rectangle(c, m, 0, 0, 640, 480, 1.9f, 0xff000000u);  // while the scene fades out
        return true;
    }
    if (console_edition && survival_result_open() && scene(m) == kRanking) {
        survival_result(c, m);
        for (int p = 0; p < 2; ++p) m.write32(pad(p) + kPadPressed, 0);
        return true;
    }
    if (!console_edition || scene(m) != kTitle)
        return false;
    load_pending_voices(c, m);
    return true;
}

// r4 is the player's state: "CONTINUE?" and "PLEASE WAIT" read the same on both machines.
bool native::prompt_text(Ctx& c, Memory& m) {
    if (!console_edition || c.r[4] == kContinuing)
        return false;
    const char* text = idle_text(m);
    if (*text && joining_closed(m))
        return false;
    return_text(c, m, text);
    return true;
}

// "FREE PLAY" and credit counts. The PS2 leaves its version of this line empty.
bool native::credit_text(Ctx& c, Memory& m) {
    if (!console_edition)
        return false;
    const bool coin_notice = c.pr == kCoinNotice1 || c.pr == kCoinNotice2;
    return_text(c, m, coin_notice || joining_closed(m) ? "" : idle_text(m));
    return true;
}

bool native::new_sprite(Ctx& c, Memory& m) {
    // The falling figure in Shin's move 231, a little deeper on the PS2 (0x242ffc).
    constexpr std::uint32_t kFallingShin = 20413, kFromShin = 0x8c04b31e;
    if (console_edition && c.r[4] == kFallingShin && c.pr == kFromShin)
        c.fr[6] = 1030;
    constexpr std::uint32_t kTitleArt = 30070, kNewSprite = 0x8c0e8c04;
    static bool inside = false;
    if (inside || !console_edition || c.r[4] != kTitleArt || c.fr[4] != 320.0f ||
        c.fr[5] != kCopyrightY || scene(m) != kTitle)
        return false;
    inside = true;
    if (run_original(c, m, kNewSprite))
        session.copyright = c.r[0];
    inside = false;
    return true;
}

void override_edition(Edition edition) {
    forced_edition = edition;
}

std::unique_ptr<dream::boot::Patch> make_edition_patch() {
    return std::make_unique<EditionPatch>();
}

std::unique_ptr<dream::boot::Patch> make_warning_patch() {
    return std::make_unique<WarningPatch>();
}

}  // namespace hnk
