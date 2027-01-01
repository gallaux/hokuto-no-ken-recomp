#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "dream/runtime/memory.h"
#include "dream/runtime/sh4/ctx.h"

namespace dream {
struct AudioLevels;
}

namespace hnk {

std::filesystem::path save_folder();  // where settings and records are kept
// Writes a small file in one step, so that a crash never leaves half of one.
void write_save(const std::filesystem::path& path, const std::string& text);
void stop_extra_song();  // "Namida", which plays over an arcade song
void apply_options(dream::Memory& m);
void save_options();
std::string login_name();  // of this computer's user, in letters the game has. Maybe nothing
const std::string&
online_name();  // in VS ONLINE. Until the player picks one: login_name, or PLAYER and a number
void set_online_name(std::string name);  // saved
// What the host of an online match decides for both: language, level, time, wins, violence, Ken-Oh
// and balance as one number.
constexpr int kOnlineRuleSets = 2 * 5 * 6 * 5 * 2 * 2 * 2 * 2;
std::uint32_t online_rules();
void use_online_rules(std::uint32_t rules);
void leave_online_rules();
// The first page, for others to cover.
void draw_option_page(const dream::sh4::Ctx& c, dream::Memory& m, int heading);  // empty
void draw_option_background(const dream::sh4::Ctx& c, dream::Memory& m);
bool option_screen(const dream::sh4::Ctx& c, dream::Memory& m, std::uint32_t keys);
// Loads voices asked for by the Option screen. Must be the last thing a native override does: the
// loader switches guest tasks, which drops every host frame below it.
void load_pending_voices(dream::sh4::Ctx& c, dream::Memory& m);
void scale_audio(dream::AudioLevels& levels);  // audio side; safe at any time

}  // namespace hnk
