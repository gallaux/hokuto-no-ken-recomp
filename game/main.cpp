#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <utility>
#include <vector>

#include "game.h"
#include "game/menu/home.h"
#include "game/ps2/mapped_file.h"

#ifdef DREAM_NETPLAY
#include "game/menu/pictures.h"
#include "game/online/match.h"
#include "netplay/launch.h"
#endif

namespace {

// What tools/hnk/prepare_ps2.py made of the player's PS2 disc. Without it there is only the Arcade
// edition, with the arcade's own pictures and music.
void find_ps2_pack(int argc, char** argv) {
    namespace fs = std::filesystem;
    std::vector<fs::path> places;
    if (const char* dir = std::getenv("HNK_PS2_DIR"))
        places.emplace_back(dir);
    std::error_code ec;
    const auto exe = fs::absolute(argv[0], ec).parent_path();
    places.push_back(exe / "data" / "ps2");
    for (int i = 1; i + 1 < argc; ++i)
        if (!std::strcmp(argv[i], "--config"))
            places.push_back(fs::absolute(argv[i + 1], ec).parent_path().parent_path() / "local" /
                             "ps2");
    places.push_back(fs::current_path(ec) / "local" / "ps2");
    for (const auto& dir : places) {
        if (fs::exists(dir / "art.pak", ec) && fs::exists(dir / "music.pak", ec) &&
            fs::exists(dir / "menu.pak", ec)) {
            hnk::set_pack_dir(dir);
            return;
        }
    }
    // Our settings are kept beside that folder.
    hnk::set_pack_dir(std::getenv("HNK_PS2_DIR") || places.size() < 3 ? places.front() : places[1]);
    hnk::arcade_only = true;
    std::fprintf(stderr,
                 "No data from the PS2 disc: only the Arcade edition. For the rest, run\n"
                 "python tools/hnk/prepare_ps2.py --iso <your PS2 disc image>\n");
}

// Takes "--edition console|arcade" out of the command line. False if the name is unknown.
bool take_edition(int& argc, char** argv) {
    int kept = 1;
    bool ok = true;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--edition")) {
            argv[kept++] = argv[i];
            continue;
        }
        const char* name = i + 1 < argc ? argv[++i] : "";
        if (!std::strcmp(name, "console"))
            hnk::override_edition(hnk::Edition::kConsole);
        else if (!std::strcmp(name, "arcade"))
            hnk::override_edition(hnk::Edition::kArcade);
        else
            ok = false;
    }
    argc = kept;
    argv[argc] = nullptr;
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    if (!take_edition(argc, argv)) {
        std::fprintf(stderr, "--edition needs console or arcade.\n");
        return 2;
    }
    bool help = false;
    for (int i = 1; i < argc; ++i) help = help || !std::strcmp(argv[i], "--help");
    if (!help)
        find_ps2_pack(argc, argv);
    const auto profile = game::profile();
#ifdef DREAM_NETPLAY
    const auto adapter = hnk::online_adapter();
#ifdef AW_NETPLAY_DRIVER
    return dream::netplay::headless(argc, argv, profile, {}, adapter);
#else
    if (hnk::arcade_only)  // VS ONLINE is in the Console edition
        return dream::boot::run_game(argc, argv, profile);
    auto online = dream::netplay::bind_adapter(profile, adapter);
    // Menu pictures take room in the game's memory, so both players need the same.
    online.compatibility.rules = hnk::pictures_mark();
    return dream::boot::run_game(argc, argv, profile, {},
                                 dream::netplay::online_play(std::move(online)));
#endif
#else
    return dream::boot::run_game(argc, argv, profile);
#endif
}
