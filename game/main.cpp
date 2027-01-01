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

// The port needs the player's PS2 disc as well as the arcade cartridge. Its art and music are
// extracted once by tools/hnk/prepare_ps2.py.
bool find_ps2_pack(int argc, char** argv) {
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
            return true;
        }
    }
    std::fprintf(stderr,
                 "Hokuto no Ken needs data from the PS2 disc as well as the arcade cartridge.\n"
                 "Run: python tools/hnk/prepare_ps2.py --iso <your PS2 disc image>\n");
    return false;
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
    if (!help && !find_ps2_pack(argc, argv))
        return 3;
    const auto profile = game::profile();
#ifdef DREAM_NETPLAY
    const auto adapter = hnk::online_adapter();
#ifdef AW_NETPLAY_DRIVER
    return dream::netplay::headless(argc, argv, profile, {}, adapter);
#else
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
