// The Option screens: a rebuild of the PS2's (SLPM_666.60 0x2b1a00 and its pages).
//
// Pictures and positions come from running the PS2 code in a small interpreter that records every
// sprite it creates. Settings are kept in a text file. SAVE/LOAD has no purpose here, so its line
// leads to the settings only this port has.
#include "game/menu/options.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "dream/render/video_options.h"
#include "dream/runtime/audio_levels.h"
#include "dream/runtime/system.h"

#include "game/menu/balance.h"
#include "game/menu/cheats.h"
#include "game/menu/dev_menu.h"
#include "game/menu/engine.h"
#include "game/menu/key_config.h"
#include "game/menu/pictures.h"
#include "game/menu/pointer.h"
#include "game/menu/ranking.h"
#include "game/menu/session.h"
#include "game/menu/testing.h"
#include "game/ps2/mapped_file.h"
#include "patches/patch.h"

namespace hnk {

using namespace engine;

extern bool g_ps2_mixes;
extern std::atomic<std::uint32_t> g_namida;
bool has_namida();

namespace {

constexpr std::uint32_t kSetSpeed = 0x8c01320c;
constexpr std::uint32_t kLoadMusic = 0x8c06ecb6, kMusicVolume = 0x8c06edc8,
                        kStartMusic = 0x8c06eda8, kStopMusic = 0x8c06ed8a;
constexpr std::array<std::int32_t, 6> kSeconds{7, 33, 55, 77, 99, -1};  // PS2 0x2e6960

struct Options {
    std::int32_t level = 2, time = 3, wins = 1, violence = 0;
    std::int32_t music = 96, voice = 64, effects = 64;  // of 128, as on the PS2
    std::int32_t language = 1, mixes = 0, clear_text = 0, history = 0, balance = 0;
    Cheats cheats;  // not saved
};
Options options;
std::optional<Options> agreed;  // for an online match, in place of the player's own
std::string player_name;
bool loaded = false;
bool option_drawn = false;
std::int32_t shown_language = 0;                                       // when the screen was opened
std::atomic<int> music_level{96}, voice_level{64}, effects_level{64};  // read by the audio side

struct Saved {
    const char* key;
    std::int32_t Options::* value;
    int count;
};
constexpr std::array kSaved{
    Saved{"level", &Options::level, 5},         Saved{"round_time", &Options::time, 6},
    Saved{"win_point", &Options::wins, 5},      Saved{"violence", &Options::violence, 2},
    Saved{"bgm_level", &Options::music, 129},   Saved{"voice_level", &Options::voice, 129},
    Saved{"se_level", &Options::effects, 129},  Saved{"language", &Options::language, 2},
    Saved{"ps2_mixes", &Options::mixes, 2},     Saved{"history_open", &Options::history, 2},
    Saved{"ps2_balance", &Options::balance, 2}, Saved{"clear_text", &Options::clear_text, 2},
};

std::filesystem::path file() {
    if (const char* path = std::getenv("HNK_OPTIONS_FILE"))
        return path;
    return pack_dir().parent_path() / "console_options.txt";
}

}  // namespace

std::filesystem::path save_folder() {
    return file().parent_path();
}

void write_save(const std::filesystem::path& path, const std::string& text) {
    auto fresh = path;
    fresh += ".new";
    std::error_code error;
    {
        std::ofstream out(fresh, std::ios::binary);
        out << text;
        if (!out.flush())
            error = std::make_error_code(std::errc::io_error);
    }
    if (!error)
        std::filesystem::rename(fresh, path, error);
    if (error)
        std::fprintf(stderr, "could not save %s\n", path.string().c_str());
}

void stop_extra_song() {
    g_namida = 0;
}

namespace {

void load() {
    loaded = true;
    options.mixes = g_ps2_mixes;
    std::ifstream in(file());
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        if (line.compare(0, eq, "online_name") == 0) {
            player_name = line.substr(eq + 1, 10);
            continue;
        }
        if (read_layouts(line.substr(0, eq), line.substr(eq + 1)))
            continue;
        for (const auto& s : kSaved)
            if (line.compare(0, eq, s.key) == 0) {
                const int v = std::atoi(line.c_str() + eq + 1);
                if (v >= 0 && v < s.count)
                    options.*s.value = v;
            }
    }
}

void save() {
    std::string text;
    for (const auto& s : kSaved)
        text += std::string(s.key) + '=' + std::to_string(options.*s.value) + '\n';
    text += layouts_text();
    if (!player_name.empty())
        text += "online_name=" + player_name + '\n';
    write_save(file(), text);
}

// --- sound --------------------------------------------------------------------------------------

// PS2 song order (0x2fbda0) as track numbers. Its last song, "Namida", is not in the arcade and
// comes from the PS2 disc.
constexpr std::array kSongs{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 20, 23};
constexpr std::array<std::string_view, kSongs.size() + 1> kSongNames{
    "Ai wo Torimodose!!",
    "Raoh's Last Moments",
    "Staff Roll",
    "Character Select",
    "Versus",
    "Continue",
    "Game Over",
    "New Challenger",
    "Victory",
    "Ranking",
    "Lin's Village",
    "Southern Cross",
    "Mamiya's Village",
    "Heliport",
    "Juda's Castle",
    "Land of Beginning",
    "Hokuto Renki Touza",
    "Holy Emperor's Cross Mausoleum",
    "Fatal KO",
    "Title",
    "Namida (Inst.)"};
constexpr std::array kVoiceLines{108, 111, 84, 97, 85,
                                 112, 88,  91, 86, 75};  // the same on both machines
constexpr std::array<std::string_view, kVoiceLines.size()> kFighterNames{
    "Kenshiro", "Raoh", "Toki", "Jagi", "Shin", "Rei", "Juda", "Souther", "Mr. Heart", "Mamiya"};
// After the fighters: the announcer, and the effects every fight shares. Both are ours, from the
// arcade's own debug menu (0x8c111c1a).
constexpr int kFighters = static_cast<int>(kVoiceLines.size()), kAnnouncerRow = kFighters,
              kEffectsRow = kFighters + 1, kSpeakers = kFighters + 2;
// Of its 126 numbers these make no sound.
constexpr std::array kSilent{2,  3,  4,  5,  7,  9,  23, 33, 40, 47, 49,
                             56, 58, 62, 64, 65, 67, 68, 69, 70, 78};
constexpr int kEffects = 126 - static_cast<int>(kSilent.size());
constexpr int effect_number(int line) {
    for (const int silent : kSilent) line += line >= silent;
    return line;
}
constexpr int line_count(int speaker) {
    return speaker < kFighters        ? kVoiceLines[static_cast<std::size_t>(speaker)]
           : speaker == kAnnouncerRow ? 8
                                      : kEffects;
}
constexpr std::uint32_t kVoiceTag = 0x43564947, kAnnouncer = 10200, kFighterVoices = 10100;
constexpr std::uint32_t kLoadVoices = 0x8c01858e, kVoicesReady = 0x8c01852e,
                        kVoiceData = 0x8c018650;
constexpr std::uint32_t kStream = 0x8c143cbc, kStreamBuffer = 0x8c143cc4;
constexpr std::uint32_t kStreamBusy = 0x8c06e6e0, kStreamStop = 0x8c06e5e8,
                        kStreamOpen = 0x8c06e59c, kStreamStart = 0x8c06e5ca;

int song_count() {
    return static_cast<int>(kSongs.size()) + (has_namida() ? 1 : 0);
}

void stop_song(const Ctx& c, Memory& m) {
    call(c, m, kStopMusic);
    g_namida = 0;
}

void play_song(const Ctx& c, Memory& m, int song) {
    static std::uint32_t starts = 0;
    stop_song(c, m);
    const bool namida = song >= static_cast<int>(kSongs.size());
    if (namida)
        g_namida = ++starts;
    call(c, m, kLoadMusic,
         static_cast<std::uint32_t>(kSongs[namida ? 0 : static_cast<std::size_t>(song)]));
    Call k(c, m);
    k.c.fr[4] = 1.0f;
    k.c.fr[5] = 0.0f;
    k.run(kMusicVolume);
    call(c, m, kStartMusic, 1);
}

// The announcer's voices share this slot, so they are put back when the screen closes.
void want_voices(int bank) {
    if (session.voice_bank == bank)
        return;
    session.voice_bank = bank;
    session.voice_load = 1;
}

// The arcade's streamed-voice call (0x8c06f064) without its two special cases for announcer lines.
void play_voice(const Ctx& c, Memory& m, int line) {
    const auto stream = m.read32(kStream);
    if (!stream)
        return;
    if (call(c, m, kStreamBusy, stream))
        call(c, m, kStreamStop, stream);
    Call k(c, m);
    const auto at = k.scratch();
    k.c.r[4] = static_cast<std::uint32_t>(line);
    k.c.r[5] = at;
    const auto data = k.run(kVoiceData);
    if (data == 0 || data == ~0u)
        return;
    constexpr std::uint32_t rate = 11025;
    const auto size = m.read32(at);
    if (test_trace)
        std::fprintf(stderr, "voice bank %d line %d at %08x size %u\n", session.voice_bank, line,
                     data, size);
    const std::uint32_t what[6]{
        m.read32(kStreamBuffer),
        data,
        size,
        rate,
        4,
        static_cast<std::uint32_t>(static_cast<float>(size) / (rate / 60.0f / 2.0f))};
    for (std::uint32_t i = 0; i < 6; ++i) m.write32(at + 16 + 4 * i, what[i]);
    call(c, m, kStreamOpen, stream, at + 16);
    call(c, m, kStreamStart, stream);
}

// --- pages --------------------------------------------------------------------------------------

enum class OptionPage : std::int32_t { kRoot, kGame, kSound, kRanking, kKeys, kDisplay };
OptionPage page() {
    return static_cast<OptionPage>(session.option_page);
}
void turn_to(OptionPage to, int row) {
    session.option_page = static_cast<std::int32_t>(to);
    session.option_row = row;
}

int root_row(OptionPage which) {
    switch (which) {
        case OptionPage::kGame:
            return 0;
        case OptionPage::kKeys:
            return 1;
        case OptionPage::kRanking:
            return 2;
        case OptionPage::kDisplay:
            return 3;
        default:
            return 4;
    }
}

// Back to the first page, on the line this one was opened from.
void leave_page() {
    turn_to(OptionPage::kRoot, root_row(page()));
}

constexpr int kTitlePicture = 1, kExitTitle = 10;
// The lines of ours are 203 to 224, in the order of the tool that makes them.
constexpr int kDefaultPicture = 18, kExitPicture = 19;
constexpr std::array kRootRows{4, 5, 6, 7, 8, kExitTitle};
constexpr std::array kGameRows{14, 15, 16, 17, 212, 206, kDefaultPicture, kExitPicture};
constexpr std::array kSoundRows{87, 88, 89, 90, 91, 92, 223, 209, kDefaultPicture, kExitPicture};
// The PS2's own two settings, ANTI ALIAS and POSITION, are for the televisions of its day.
// A line of a page of ours: a setting kept here and the names of its two values, or one the host
// keeps.
struct Row {
    int picture;
    std::int32_t Options::* value = nullptr;
    std::array<const char*, 2> names{};
    int display = -1;  // of dream::boot::DisplaySetting
};
// As in Profile::shown_patches.
constexpr int kArtSetting = dream::boot::kPatchSetting, kMusicSetting = dream::boot::kPatchSetting1;
constexpr std::array kDisplayRows{Row{207, &Options::language, {"Japanese", "English"}},
                                  Row{203, nullptr, {}, dream::boot::kFilterSetting},
                                  Row{204, nullptr, {}, dream::boot::kScreenSetting},
                                  Row{205, nullptr, {}, dream::boot::kWideSetting},
                                  Row{222, nullptr, {}, dream::boot::kStretchSetting},
                                  Row{224, nullptr, {}, kArtSetting},
                                  Row{210, &Options::clear_text, {"Off", "On"}},
                                  Row{kDefaultPicture},
                                  Row{kExitPicture}};
// After the PS2's four on GAME OPTION.
constexpr std::array kGameOwn{Row{212, &Options::balance, {"Arcade", "PS2"}},
                              Row{206, nullptr, {}, dream::boot::kSpeedSetting}};
constexpr std::array<std::int32_t Options::*, 4> kGameValues{&Options::level, &Options::time,
                                                             &Options::wins, &Options::violence};
constexpr std::array kGameCounts{5, 6, 5, 2}, kGamePictures{20, 25, 31, 36};
constexpr std::array<std::int32_t Options::*, 3> kVolumes{&Options::music, &Options::voice,
                                                          &Options::effects};
enum SoundRow {
    kSongRow = 3,
    kFighterRow,
    kLineRow,
    kMusicRow,
    kMixRow,
    kSoundDefault,
    kSoundExit
};

std::span<const Row> own_rows() {
    return page() == OptionPage::kDisplay ? std::span<const Row>(kDisplayRows)
                                          : std::span<const Row>{};
}

int row_count() {
    switch (page()) {
        case OptionPage::kGame:
            return static_cast<int>(kGameRows.size());
        case OptionPage::kSound:
            return static_cast<int>(kSoundRows.size());
        case OptionPage::kDisplay:
            return static_cast<int>(own_rows().size());
        default:
            return static_cast<int>(kRootRows.size());
    }
}

int turned(int value, int by, int count) {
    return (value + by + count) % count;
}

// Depths follow the PS2 order, squeezed in front of the title screen.
constexpr float kBlack = 35.9f, kBack = 35.8f, kFrame = 35.7f, kGlow = 35.65f, kLines = 35.6f,
                kShade = 35.5f, kBar = 35.4f, kFront = 35.3f, kNear = 35.2f;
enum Palette {
    kRootOn = 3,
    kRootOff = 4,
    kArrowOn = 5,
    kArrowOff = 6,
    kBarColours = 7,
    kHeading = 8,
    kOn = 9,
    kOff = 10,
    kValue = 11,
    kSong = 12,
    kOffClear = 40
};

struct Painter {
    const Ctx& c;
    Memory& m;
    void at(int picture, int palette, float x, float y, float depth = kFront) const {
        draw_picture(c, m, picture_key(kOptionArt, picture, palette), x, y, depth);
    }
    // Around the point the disc's own table gives (animation file 0x5ea3800).
    void centred(int picture, int palette, float x, float y, float depth = kFront,
                 int language = 0) const {
        const auto key = picture_key(kOptionArt, picture, palette, language);
        const auto* p = find_picture(key);
        if (!p)
            return;
        const int left = picture == kTitlePicture ? 231
                         : picture == kExitTitle  ? 40
                                                  : p->w / 2,
                  up = picture == kTitlePicture ? 45 : p->h / 2;
        draw_picture(c, m, key, x - static_cast<float>(left), y - static_cast<float>(up), depth);
    }
    void arrows(float left, float right, float y, bool on) const {
        const auto key = picture_key(kOptionArt, 11, on ? kArrowOn : kArrowOff);
        draw_centred(c, m, key, left, y, kFront);
        draw_centred(c, m, key, right, y, kFront, true);
    }
    // PS2 0x2b33c0: the flame behind the chosen line is drawn twice, growing and fading over 120
    // frames, half a cycle apart.
    void flame(float x, float y) const {
        const auto* flame = find_picture(picture_key(kOptionArt, 3, 2));
        if (!flame)
            return;
        const auto w = static_cast<float>(flame->w), h = static_cast<float>(flame->h);
        for (const int start : {60, 0}) {
            const int n = (session.option_clock + start) % 120;
            const auto t = static_cast<float>(n);
            const int alpha = n < 21 ? n * 8 : n < 61 ? 160 : 160 - 2 * (n - 60);
            const float across = w / 2 * (404.0f / 228.0f) * (0.5f + t / 240.0f),
                        up = h / 2 * (0.5f + 0.0025f * t);
            draw_part(c, m, *flame, {0, 0, w, h}, {x - across, y - up, x + across, y + up}, kGlow,
                      static_cast<std::uint32_t>(alpha) << 24 | 0xffffffu);
        }
    }
    void value(const char* s, float x, float y) const {
        draw_small(c, m, s, std::floor(x - small_width(s) / 2), y - 8, kFront);
    }
    // Over two lines when it is wider than the room between the arrows.
    void title(std::string_view text, float x, float y) const {
        const std::string whole(text);
        if (small_width(whole.c_str()) <= 186) {
            value(whole.c_str(), x, y);
            return;
        }
        std::size_t cut = whole.find(' ');
        for (auto at = cut; at != whole.npos; at = whole.find(' ', at + 1))
            if (small_width(whole.substr(0, at).c_str()) <= 186)
                cut = at;
        value(whole.substr(0, cut).c_str(), x, y - 8);
        value(whole.substr(cut + 1).c_str(), x, y + 8);
    }
    void number(int value, float ones, float y) const {
        for (float x = ones;; x -= 13) {
            centred(46 + value % 10, kValue, x, y);
            if ((value /= 10) == 0)
                break;
        }
    }
};

// A 16:9 screen has room beside the PS2's picture: ruins in the brown of its sky.
void sides(const Ctx& c, Memory& m) {
    constexpr int kLeftRuins = 225, kRightRuins = 226;
    if (!dream::boot::wide_view)
        return;
    draw_picture(c, m, picture_key(kOptionArt, kLeftRuins), -107, 64, kBack);
    draw_picture(c, m, picture_key(kOptionArt, kRightRuins), 640, 64, kBack);
}

// The first page. On the PS2 it stays in view behind the others, darkened.
void draw_root(const Painter& p, int row) {
    option_drawn = true;
    const auto& [c, m] = p;
    rectangle(c, m, 0, 0, 640, 480, kBlack, 0xff000000u);
    p.at(0, 0, 0, 0, kBack);
    sides(c, m);
    p.centred(kTitlePicture, 1, 320, 80, kFrame);
    p.at(2, 1, 0, 64, kFrame);
    if (const auto* side = find_picture(picture_key(kOptionArt, 2, 1))) {
        const auto w = static_cast<float>(side->w), h = static_cast<float>(side->h);
        draw_part(c, m, *side, {w, 0, 0, h}, {640 - w, 64, 640, 64 + h}, kFrame);
    }
    p.flame(320, 175.0f + 40.0f * static_cast<float>(row));
    for (std::size_t i = 0; i < kRootRows.size(); ++i) {
        const float y = 180.0f + 40.0f * static_cast<float>(i);
        p.centred(kRootRows[i], static_cast<int>(i) == row ? kRootOn : kRootOff, 320, y, kLines);
        if (page() == OptionPage::kRoot)
            pointer_line(static_cast<int>(i), 190, y - 20, 450, y + 20);
    }
}

std::string filter_name(int setting) {
    using dream::render::VideoFilter;
    switch (const auto filter = static_cast<VideoFilter>(setting)) {
        case VideoFilter::Original:
            return "Original";
        case VideoFilter::ScaleNxPlus:
            return "ScaleNx";
        case VideoFilter::SpriteXbrzAuto:
            return "xBRZ";
        case VideoFilter::LinearSoftening:
            return "Smooth";
        default:
            return dream::render::filter_option(filter).label;
    }
}

std::string value_name(const Row& row) {
    if (row.value)
        return row.names[static_cast<std::size_t>(options.*row.value)];
    if (row.display < 0)
        return {};
    const int now = dream::boot::display_now[static_cast<std::size_t>(row.display)];
    constexpr std::array kScreens{"Window", "Borderless", "Full Screen"};
    switch (row.display) {
        case dream::boot::kFilterSetting:
            return filter_name(now);
        case dream::boot::kScreenSetting:
            return kScreens[static_cast<std::size_t>(now) % kScreens.size()];
        case dream::boot::kWideSetting:
        case dream::boot::kStretchSetting:
            return now ? "On" : "Off";
        case kArtSetting:
            return now ? "PS2" : "Arcade";
        default:
            return std::to_string(now) + "%";
    }
}

// The artwork and the music are chosen as the game starts.
void restart_note(const Painter& p) {
    static const int art = dream::boot::display_now[kArtSetting],
                     music = dream::boot::display_now[kMusicSetting];
    if ((page() == OptionPage::kDisplay && dream::boot::display_now[kArtSetting] != art) ||
        (page() == OptionPage::kSound && dream::boot::display_now[kMusicSetting] != music))
        p.value("From the next start of the game", 446, 100);
}

void draw(const Ctx& c, Memory& m) {
    const Painter p{c, m};
    const int row = session.option_row;
    const int off = options.clear_text ? kOffClear : kOff;  // the PS2 colour is dark red
    draw_root(p, page() == OptionPage::kRoot ? row : root_row(page()));
    if (page() == OptionPage::kRoot || page() == OptionPage::kKeys)
        return;
    rectangle(c, m, kSideLeft, 0, kSideRight, 480, kShade, 0xc0000000u);
    p.at(12, kBarColours, 0, 35, kBar);
    // The PS2's distance, as long as the lines fit.
    const float apart = row_count() > 9 ? 35.0f : 40.0f;
    const auto line = [&](int i) { return 120.0f + apart * static_cast<float>(i); };
    if (page() == OptionPage::kGame) {
        p.at(13, kHeading, 40, 45, kNear);
        for (int i = 0; i < row_count(); ++i) {
            const auto n = static_cast<std::size_t>(i);
            p.at(kGameRows[n], i == row ? kOn : off, 80, line(i));
            if (n < kGameValues.size()) {
                p.centred(kGamePictures[n] + options.*kGameValues[n], kValue, 480, line(i) + 12);
                p.arrows(400, 560, line(i) + 12, i == row);
            } else if (const auto own = n - kGameValues.size(); own < kGameOwn.size()) {
                p.value(value_name(kGameOwn[own]).c_str(), 480, line(i) + 12);
                p.arrows(400, 560, line(i) + 12, i == row);
            }
        }
    } else if (page() == OptionPage::kSound) {
        p.at(86, kHeading, 40, 45, kNear);
        for (int i = 0; i < row_count(); ++i)
            p.at(kSoundRows[static_cast<std::size_t>(i)], i == row ? kOn : off,
                 i == kLineRow ? 76.0f : 56.0f, line(i));
        for (int i = 0; i < 3; ++i) {
            const int v = options.*kVolumes[static_cast<std::size_t>(i)];
            const float y = line(i) + 12;
            p.number(v, 348, y);
            rectangle(c, m, 360, y - 8, 616, y + 8, kFront + 0.03f, 0x50600000u);
            if (v)
                rectangle(c, m, 360, y - 8, 360 + 2.0f * static_cast<float>(v), y + 8, kNear,
                          0x80d00000u);
        }
        // The disc has these names in a small thin font, and in the language of the game. Ours are
        // in the lettering of the other values, and in English like the page.
        p.title(kSongNames[static_cast<std::size_t>(session.option_track)], 480,
                line(kSongRow) + 12);
        if (session.option_fighter < kFighters)
            p.title(kFighterNames[static_cast<std::size_t>(session.option_fighter)], 480,
                    line(kFighterRow) + 12);
        else
            p.value(session.option_fighter == kAnnouncerRow ? "Announcer" : "Effects", 480,
                    line(kFighterRow) + 12);
        p.number(session.option_line + 1, 488, line(kLineRow) + 12);
        p.value(dream::boot::display_now[kMusicSetting] ? "PS2" : "Arcade", 480,
                line(kMusicRow) + 12);
        p.value(options.mixes ? "PS2" : "Arcade", 480, line(kMixRow) + 12);
        for (int i = kSongRow; i <= kMixRow; ++i) p.arrows(370, 590, line(i) + 12, i == row);
    } else {
        p.at(38, kHeading, 40, 45, kNear);
        int i = 0;
        for (const auto& own : own_rows()) {
            p.at(own.picture, i == row ? kOn : off, 56, line(i));
            if (const auto name = value_name(own); !name.empty()) {
                p.value(name.c_str(), 480, line(i) + 12);
                p.arrows(370, 590, line(i) + 12, i == row);
            }
            ++i;
        }
    }
    restart_note(p);
    // A line with values goes on to the next, its arrows both ways. A song or a voice is played.
    const bool sound = page() == OptionPage::kSound;
    for (int i = 0; i < row_count(); ++i) {
        const bool last = i >= row_count() - 2;
        const float top = line(i) + 12 - apart / 2, bottom = top + apart;
        const bool volume = sound && i < static_cast<int>(kVolumes.size());
        const bool plays = sound && i >= kSongRow && i <= kLineRow;
        const auto keys = last || plays ? kAttack : volume ? 0u : kRight;
        pointer_line(i, 40, top, last ? 330.0f : 630.0f, bottom, keys);
        if (last || volume)
            continue;
        const float left = page() == OptionPage::kGame ? 400.0f : 370.0f,
                    right = page() == OptionPage::kGame ? 560.0f : 590.0f;
        pointer_line(i, left - 22, top, left + 22, bottom, kLeft);
        pointer_line(i, right - 22, top, right + 22, bottom, kRight);
    }
}

// --- controls -----------------------------------------------------------------------------------

void defaults(OptionPage which) {
    const Options fresh;
    if (which == OptionPage::kGame) {
        for (const auto v : kGameValues) options.*v = fresh.*v;
        options.balance = fresh.balance;
        dream::boot::display_step[dream::boot::kSpeedSetting] = dream::boot::kToFullSpeed;
    } else if (which == OptionPage::kSound)
        for (const auto v : kVolumes) options.*v = fresh.*v;
    if (which == OptionPage::kSound)
        options.mixes = fresh.mixes;
    if (which == OptionPage::kDisplay)
        options.clear_text = fresh.clear_text;  // and the language stays
}

void adjust(const Ctx& c, Memory& m, int by) {
    const int row = session.option_row;
    const auto n = static_cast<std::size_t>(row);
    if (page() == OptionPage::kGame && n < kGameValues.size()) {
        auto& v = options.*kGameValues[n];
        v = turned(v, by, kGameCounts[n]);
    } else if (page() == OptionPage::kGame && n == kGameValues.size()) {
        options.balance ^= 1;
    } else if (page() == OptionPage::kGame && n == kGameValues.size() + 1) {
        dream::boot::display_step[dream::boot::kSpeedSetting] += by;
    } else if (!own_rows().empty() && own_rows()[n].display >= 0) {
        dream::boot::display_step[static_cast<std::size_t>(own_rows()[n].display)] += by;
    } else if (!own_rows().empty() && own_rows()[n].value) {
        auto& v = options.*own_rows()[n].value;
        v = turned(v, by, 2);
    } else if (page() == OptionPage::kSound && n < kVolumes.size()) {
        auto& v = options.*kVolumes[n];
        v = std::clamp(v + by, 0, 128);
    } else if (page() == OptionPage::kSound && row == kMusicRow) {
        dream::boot::display_step[kMusicSetting] += by;
    } else if (page() == OptionPage::kSound && row == kMixRow) {
        options.mixes ^= 1;
    } else if (page() == OptionPage::kSound && row == kSongRow) {
        session.option_track = turned(session.option_track, by, song_count());
    } else if (page() == OptionPage::kSound && row == kFighterRow) {
        session.option_fighter = turned(session.option_fighter, by, kSpeakers);
        session.option_line = 0;
    } else if (page() == OptionPage::kSound && row == kLineRow) {
        session.option_line = turned(session.option_line, by, line_count(session.option_fighter));
    } else {
        return;
    }
    apply_options(m);
    play(c, m, kMove);
}

// PS2 0x2bcb44: six pages, and "RANKING CLEAR?" on Select with NO chosen first.
void ranking_page(const Ctx& c, Memory& m, std::uint32_t keys) {
    constexpr float x = 110, y = 440, depth = 34.6f;
    const std::int32_t select = dream::boot::coin_switches.load() != 0;
    if (select && !session.select_held)
        keys |= kThird;
    session.select_held = select;
    draw_ranking(c, m, session.rank_page, kBack);
    draw_picture(c, m, rank_art(58), 40, 424, depth);
    if (session.clear_shown) {
        text(c, m, "RANKING CLEARED.", x, y, depth);
        --session.clear_shown;
        return;
    }
    if (session.clear_prompt) {
        keys |= follow_pointer(c, m, session.clear_no);
        pointer_line(0, 280, y - 8, 334, y + 24);
        pointer_line(1, 344, y - 8, 400, y + 24);
    } else {
        keys |= pointed().keys;
        pointer_line(0, -107, 0, 320, 480, kLeft);
        pointer_line(0, 320, 0, 747, 480, kRight);
        pointer_line(0, 30, y - 12, 330, 480, kThird);
    }
    if (keys & kThird) {
        session.clear_prompt ^= 1;
        session.clear_no = 1;
        forget_pointer();
        play(c, m, kMove);
        keys = 0;
    }
    if (!session.clear_prompt) {
        text(c, m, "RANKING CLEAR", x, y, depth);
        const bool back = keys & kSecond, up = keys & (kUp | kLeft),
                   down = keys & (kDown | kRight | kAttack | kStart);
        if (back)
            turn_to(OptionPage::kRoot, 2);
        else if (up || down)
            session.rank_page = turned(session.rank_page, up ? -1 : 1, kRankPages);
        if (back || up || down)
            play(c, m, back ? kDenied : kMove);
        return;
    }
    if (keys & (kLeft | kRight)) {
        session.clear_no ^= 1;
        play(c, m, kMove);
    }
    text(c, m, "RANKING CLEAR?", x, y, depth);
    text(c, m, "YES", 290, y, depth, session.clear_no ? kGrey : kWhite);
    text(c, m, "/", 338, y, depth);
    text(c, m, "NO", 354, y, depth, session.clear_no ? kWhite : kGrey);
    if (!(keys & (kAttack | kSecond)))
        return;
    session.clear_prompt = 0;
    if (session.clear_no || (keys & kSecond)) {
        play(c, m, kDenied);
        return;
    }
    clear_rankings(c, m);
    play(c, m, kConfirm);
    session.clear_shown = 30;
}

// False when the player leaves for the main menu.
bool accept(const Ctx& c, Memory& m) {
    const int row = session.option_row;
    if (page() == OptionPage::kRoot) {
        play(c, m, kConfirm);
        switch (row) {
            case 0:
                turn_to(OptionPage::kGame, 0);
                break;
            case 1:
                turn_to(OptionPage::kKeys, 0);
                open_key_config();
                break;
            case 3:
                turn_to(OptionPage::kDisplay, 0);
                break;
            case 2:
                turn_to(OptionPage::kRanking, 0);
                session.rank_page = session.clear_prompt = session.clear_shown = 0;
                break;
            case 4:
                turn_to(OptionPage::kSound, 0);
                break;
            default:
                return false;
        }
        return true;
    }
    if (page() == OptionPage::kSound && row == kSongRow) {
        play_song(c, m, session.option_track);
        return true;
    }
    if (page() == OptionPage::kSound && (row == kFighterRow || row == kLineRow)) {
        if (session.option_fighter == kEffectsRow) {
            if (test_trace)
                std::fprintf(stderr, "effect %d\n", effect_number(session.option_line));
            play(c, m, static_cast<Sound>(effect_number(session.option_line)));
            return true;
        }
        want_voices(session.option_fighter == kAnnouncerRow ? 0 : session.option_fighter + 1);
        session.voice_wait = 1;
        return true;
    }
    if (page() == OptionPage::kDisplay && row == row_count() - 2) {
        defaults(page());
        apply_options(m);
        dream::boot::display_reset = true;
        dream::boot::display_step[dream::boot::kScreenSetting] = dream::boot::kToWindow;
        play(c, m, kReset);
        return true;
    }
    const bool reset = (page() == OptionPage::kGame && row == row_count() - 2) ||
                       (page() == OptionPage::kSound && row == kSoundDefault);
    const bool leave = row == row_count() - 1;
    if (reset) {
        defaults(page());
        apply_options(m);
    }
    if (reset || leave)
        play(c, m, reset ? kReset : kConfirm);
    if (leave)
        leave_page();
    return true;
}

}  // namespace

void load_pending_voices(Ctx& c, Memory& m) {
    if (!session.voice_load)
        return;
    session.voice_load = 0;
    const auto bank = static_cast<std::uint32_t>(session.voice_bank);
    c.r[4] = kVoiceTag;
    c.r[5] = bank ? kFighterVoices + bank - 1 : kAnnouncer;
    c.r[6] = 0;
    if (const auto entry = dream::sh4::find_function(kLoadVoices, &m))
        entry(c, m);
}

void scale_audio(dream::AudioLevels& levels) {
    if (!console_edition)
        return;
    // The PS2's starting levels stand for the arcade's own mix.
    levels.music = levels.music * music_level / 96;
    levels.voice = levels.voice * voice_level / 64;
    levels.effects = levels.effects * effects_level / 64;
}

namespace {
// What is heard follows at once.
void apply_sound() {
    g_ps2_mixes = options.mixes != 0;  // everybody's own, also online
    music_level = options.music;
    voice_level = options.voice;
    effects_level = options.effects;
}
}  // namespace

// The arcade reads these from its game record at the start of each match.
void apply_options(Memory& m) {
    if (!loaded)
        load();
    const Options& now = agreed ? *agreed : options;
    m.write8(kLanguage, static_cast<std::uint8_t>(now.language));  // both editions
    if (!console_edition || !is_ram(game(m)))
        return;
    const auto g = game(m);
    const auto word = [&](std::uint32_t at, std::int32_t v) {
        m.write16(g + at, static_cast<std::uint16_t>(v));
    };
    word(40, now.level);
    word(44, kSeconds[static_cast<std::size_t>(now.time)]);
    word(46, kSeconds[static_cast<std::size_t>(now.time)]);
    word(48, now.wins + 1);
    word(50, now.wins + 1);
    if (session.mode == Mode::kSurvival) {  // PS2 0x1b5810, 0x1b5b40
        word(44, 77);
        word(48, 1);
        word(50, 1);
    }
    m.write8(g + 55, static_cast<std::uint8_t>(now.violence));
    history_open_all = now.history != 0;
    g_ps2_balance = now.balance != 0;
    apply_sound();
}

namespace {
using dream::MenuOption;
using dream::PatchPage;
constexpr std::array<const char*, 5> kLevels{"Beginner", "Easy", "Normal", "Hard", "Mania"},
    kWins{"1", "3", "5", "7", "9"};
constexpr std::array<const char*, 6> kTimes{"7", "33", "55", "77", "99", "No limit"};
constexpr std::array<const char*, 2> kViolence{"Strong", "Mild"}, kLanguages{"Japanese", "English"},
    kBalances{"Arcade", "PS2"}, kAlbum{"Earned", "All open"};

struct Shared {
    std::int32_t& (*value)(Options&);
    const char *key, *label, *description;
    PatchPage page;
    MenuOption option;
};
constexpr Options kFresh;
constexpr auto volume = [](std::int32_t Options::* v) {
    return MenuOption::number(0, 128, 1, kFresh.*v);
};
constexpr std::array<const char*, 4> kWho{"Off", "1P", "2P", "Both"};
template <std::int32_t Options::* V>
std::int32_t& of(Options& o) {
    return o.*V;
}
template <std::int32_t Cheats::* V>
std::int32_t& cheat(Options& o) {
    return o.cheats.*V;
}
constexpr std::array kShared{
    Shared{&of<&Options::language>, "game_language", "Game language",
           "Of the game's texts and pictures. What is on the screen changes with the next one.",
           PatchPage::Display, MenuOption::choice(kLanguages, 1)},
    Shared{&of<&Options::level>, "level", "Game level", "How strong the computer plays.",
           PatchPage::Game, MenuOption::choice(kLevels, kFresh.level)},
    Shared{&of<&Options::time>, "round_time", "Time limit", "Of a round. From the next match.",
           PatchPage::Game, MenuOption::choice(kTimes, kFresh.time)},
    Shared{&of<&Options::wins>, "win_point", "Win point", "Rounds in a match. From the next match.",
           PatchPage::Game, MenuOption::choice(kWins, kFresh.wins)},
    Shared{&of<&Options::violence>, "violence", "Violence",
           "How bloody it gets. From the next match.", PatchPage::Game,
           MenuOption::choice(kViolence, kFresh.violence)},
    Shared{&of<&Options::balance>, "balance", "Balance",
           "The fighters as strong as on the arcade or on the PS2. From the next match.",
           PatchPage::Game, MenuOption::choice(kBalances)},
    Shared{&of<&Options::clear_text>, "clear_text", "Clear text",
           "Sharper letters for the help on the KEY CONFIG screen.", PatchPage::Display,
           MenuOption::toggle(false)},
    Shared{&of<&Options::music>, "bgm_level", "BGM volume",
           "Of 128, as on the PS2, which starts at 96.", PatchPage::Sound, volume(&Options::music)},
    Shared{&of<&Options::voice>, "voice_level", "Voice volume",
           "Of 128, as on the PS2, which starts at 64.", PatchPage::Sound, volume(&Options::voice)},
    Shared{&of<&Options::effects>, "se_level", "SE volume",
           "Of 128, as on the PS2, which starts at 64.", PatchPage::Sound,
           volume(&Options::effects)},
    Shared{&of<&Options::mixes>, "song_mixes", "Song mixes",
           "Two songs were remixed for the PS2. Needs its music.", PatchPage::Sound,
           MenuOption::choice(kBalances)},
    Shared{&of<&Options::history>, "history_open", "History",
           "The pictures of the album: as you earn them, or all of them.", PatchPage::Cheats,
           MenuOption::choice(kAlbum)},
    Shared{&cheat<&Cheats::life>, "cheat_life", "Endless life", "The life bar stays full.",
           PatchPage::Cheats, MenuOption::choice(kWho)},
    Shared{&cheat<&Cheats::aura>, "cheat_aura", "Endless aura", "Super moves at any time.",
           PatchPage::Cheats, MenuOption::choice(kWho)},
    Shared{&cheat<&Cheats::boost>, "cheat_boost", "Endless boost", "The boost gauge stays full.",
           PatchPage::Cheats, MenuOption::choice(kWho)},
    Shared{&cheat<&Cheats::fatal>, "cheat_fatal", "Fatal KO ready",
           "The other one has no star left: the Fatal KO can come at any time.", PatchPage::Cheats,
           MenuOption::choice(kWho)},
    Shared{&cheat<&Cheats::one_hit>, "cheat_one_hit", "One hit wins",
           "The other one is always one hit from defeat.", PatchPage::Cheats,
           MenuOption::choice(kWho)}};

dream::PatchMenuEntry entry_of(std::size_t n) {
    const auto& s = kShared[n];
    dream::PatchMenuEntry entry{s.key, s.label, s.description, s.option, true, {}, s.page};
    entry.shared = true;
    entry.above = n == 0;
    if (n) {
        entry.needs_key = "edition";
        entry.needs_value = 0;
    }
    return entry;
}

// The menu asks from another thread: the choice waits for the next picture of the game.
class OptionPatch final : public dream::boot::Patch {
public:
    explicit OptionPatch(std::size_t n) : Patch(entry_of(n)), shared_(kShared[n]) {}
    bool configure(int, const dream::boot::PatchOptions&) override { return true; }
    void request_live_change(int value) override { asked_ = value; }
    std::optional<int> live_value(dream::System&) const override {
        if (const int asked = asked_; asked >= 0)
            return asked;
        if (!loaded)
            load();
        return shared_.value(options);
    }
    void on_guest_vblank(dream::System& sys) override {
        const int asked = asked_.exchange(-1);
        if (asked < 0 || shared_.value(options) == asked)
            return;
        shared_.value(options) = asked;
        save();
        if (console_edition)
            apply_sound();
        // The title is drawn again, in the other language. Option does that as it closes.
        if (&shared_.value(options) == &options.language && scene(sys.memory) == kTitle &&
            !session.option_open)
            session.new_language = 1;
    }

private:
    const Shared& shared_;
    std::atomic<int> asked_{-1};
};
class DevMenuPatch final : public dream::boot::Patch {
public:
    DevMenuPatch() : Patch(entry()) {}
    bool configure(int, const dream::boot::PatchOptions&) override { return true; }
    void request_live_change(int) override { asked_ = true; }
    std::optional<int> live_value(dream::System& sys) const override {
        const int now = scene(sys.memory);
        return console_edition && !session.online && !session.dev_menu &&
               ((now == kTitle && !session.history.open && !session.online_page) || now == kFight);
    }
    void on_guest_vblank(dream::System&) override {
        if (asked_.exchange(false))
            session.dev_asked = 1;
    }

private:
    static dream::PatchMenuEntry entry() {
        dream::PatchMenuEntry e{"dev_menu", "Dev menu",
                                "The developers' own, left in the arcade program. From the title "
                                "or a fight, which ends.",
                                MenuOption::toggle(false), true};
        e.action = true;
        e.needs_key = "edition";
        e.needs_value = 0;
        return e;
    }
    std::atomic<bool> asked_{false};
};
}  // namespace

std::unique_ptr<dream::boot::Patch> make_dev_menu_patch() {
    return std::make_unique<DevMenuPatch>();
}

std::unique_ptr<dream::boot::Patch> option_patch(std::size_t n) {
    return std::make_unique<OptionPatch>(n);
}

namespace {
struct Digit {
    std::int32_t Options::* value;
    std::uint32_t count;
};
constexpr std::array kDigits{Digit{&Options::language, 2}, Digit{&Options::level, 5},
                             Digit{&Options::time, 6},     Digit{&Options::wins, 5},
                             Digit{&Options::violence, 2}, Digit{&Options::balance, 2}};
}  // namespace

std::uint32_t online_rules() {
    if (!loaded)
        load();
    std::uint32_t rules = 0;
    for (const auto& d : kDigits)
        rules = rules * d.count + static_cast<std::uint32_t>(options.*d.value);
    return rules * 2 + dream::boot::wide_view;  // the walls stand where the host sees them
}

void use_online_rules(std::uint32_t rules) {
    if (!loaded)
        load();
    agreed = options;
    session.wide = static_cast<std::int32_t>(rules % 2);
    dream::boot::wide_asked = session.wide;
    rules /= 2;
    for (auto d = kDigits.rbegin(); d != kDigits.rend(); ++d) {
        (*agreed).*(d->value) = static_cast<std::int32_t>(rules % d->count);
        rules /= d->count;
    }
}

std::string login_name() {
    const char* given = std::getenv("USERNAME");  // Windows
    if (!given)
        given = std::getenv("USER");  // Mac, Linux
    std::string name;
    for (const char* p = given ? given : ""; *p; ++p) {
        const char up = *p >= 'a' && *p <= 'z' ? static_cast<char>(*p - 32) : *p;
        if (static_cast<unsigned char>(up) >= 0x80)
            return {};  // half a name is worse than none
        if (!((up >= 'A' && up <= 'Z') || (up >= '0' && up <= '9')))
            break;  // the first word only: the other player sees it
        name += up;
    }
    for (const char* nobody :
         {"USER", "ADMIN", "ADMINISTRATOR", "ROOT", "OWNER", "PC", "GUEST", "DEFAULT"})
        if (name == nobody)
            return {};
    return name.size() < 2 ? std::string{} : name.substr(0, 10);
}

const Cheats& cheats() {
    return options.cheats;
}

const std::string& online_name() {
    if (!loaded)
        load();
    if (player_name.empty()) {
        const auto login = login_name();
        set_online_name(!login.empty()
                            ? login
                            : "PLAYER" + std::to_string(1000 + std::random_device{}() % 9000));
    }
    return player_name;
}

void set_online_name(std::string name) {
    player_name = std::move(name);
    save();
}

void leave_online_rules() {
    agreed.reset();
    dream::boot::wide_asked = -1;
}

void save_options() {
    save();
}

bool take_option_drawn() {
    return std::exchange(option_drawn, false);
}

void draw_option_page(const Ctx& c, Memory& m, int heading) {
    option_drawn = true;
    const Painter p{c, m};
    rectangle(c, m, 0, 0, 640, 480, kBlack, 0xff000000u);
    p.at(0, 0, 0, 0, kBack);
    sides(c, m);
    rectangle(c, m, kSideLeft, 0, kSideRight, 480, kShade, 0xc0000000u);
    p.at(12, kBarColours, 0, 35, kBar);
    p.at(heading, kHeading, 40, 45, kNear);
}

void draw_option_background(const Ctx& c, Memory& m) {
    draw_root({c, m}, root_row(OptionPage::kKeys));
}

// One frame of the screen. False once the player leaves it.
bool option_screen(const Ctx& c, Memory& m, std::uint32_t keys) {
    ++session.option_clock;
    if (test_trace && session.option_clock % 200 == 0)
        std::fprintf(stderr, "option update %d\n", session.option_clock);
    if (session.option_open == 1) {
        session.option_open = 2;
        call(c, m, kSetSpeed,
             1);  // 60 updates a second, as on the PS2 (0x2ac3d4). The title has 30.
        session.option_clock = 0;
        turn_to(OptionPage::kRoot, 0);
        shown_language = options.language;
    }
    if (session.dev_asked)
        turn_to(OptionPage::kRoot, 0);
    if (page() == OptionPage::kRanking) {
        ranking_page(c, m, keys);
        return true;
    }
    if (page() == OptionPage::kKeys) {
        draw(c, m);
        if (!key_config(c, m, kShade, options.clear_text != 0)) {
            leave_page();
            save();
        }
        return true;
    }
    keys |= repeating(m, 0) | repeating(m, 1);
    const auto mouse = pointed();
    if (mouse.line >= 0 && mouse.line != session.option_row && mouse.line < row_count()) {
        session.option_row = mouse.line;
        play(c, m, kMove);
    }
    keys |= mouse.keys;
    // A click on the bar of a volume sets it.
    if (mouse.clicked && page() == OptionPage::kSound && mouse.line >= 0 &&
        static_cast<std::size_t>(mouse.line) < kVolumes.size() && mouse.x > 350) {
        options.*kVolumes[static_cast<std::size_t>(mouse.line)] =
            std::clamp(static_cast<int>(mouse.x - 360) / 2, 0, 128);
        apply_options(m);
        play(c, m, kMove);
        save();
    }

    if (session.voice_wait && !session.voice_load && call(c, m, kVoicesReady)) {
        session.voice_wait = 0;
        play_voice(c, m, session.option_line);
    }
    if (keys & (kUp | kDown)) {
        session.option_row = turned(session.option_row, keys & kUp ? -1 : 1, row_count());
        play(c, m, kMove);
    } else if (keys & (kLeft | kRight)) {
        adjust(c, m, keys & kLeft ? -1 : 1);
    }
    bool stay = true;
    if (keys & (kAttack | kStart)) {
        stay = accept(c, m);
    } else if (keys & kSecond) {
        // The PS2's cancel button only goes to the last line. From there ours leaves too.
        const bool last = session.option_row == row_count() - 1;
        play(c, m, last ? kConfirm : kReset);
        if (!last)
            session.option_row = row_count() - 1;
        else if (page() == OptionPage::kRoot)
            stay = false;
        else
            leave_page();
    }
    if (session.dev_asked) {
        session.dev_asked = 0;
        open_dev_menu();
        stay = false;
    }
    if (!stay) {
        call(c, m, kSetSpeed, 2);
        stop_song(c, m);
        want_voices(0);
        session.voice_wait = 0;
        session.reload_title = options.language != shown_language;
    }
    if (keys & (kAttack | kStart | kSecond))
        save();
    if (stay && page() == OptionPage::kRanking)
        draw_ranking(c, m, 0, kBack);
    else if (stay)
        draw(c, m);
    return stay;
}

}  // namespace hnk
