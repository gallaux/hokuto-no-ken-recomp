# How it works

1. `tools/prepare.py` checks and decrypts the cartridge into `local/`.
2. The build translates its SH-4 program to C++ (`translator/`), one C++ function per game function.
3. `framework/` stands in for the machine: processor, picture chip, sound chip, controls. [The engine](framework/README.md)
4. `tools/hnk/prepare_ps2.py` makes `art.pak`, `menu.pak` and `music.pak` from the PS2 disc.
5. `game/` adds what this port has on top.

## Where things are

| `game/` | |
|---|---|
| `native/overrides.def` | every game routine we step into, with its address |
| `menu/engine.h` | the game's addresses and routines the menus use |
| `menu/session.h` | everything the player chose. Saved with a save state |
| `menu/home.cpp` | title, main menu, editions |
| `menu/options.cpp`, `key_config.cpp`, `pad_setup.cpp` | OPTION and its pages, settings file, setup of an unknown controller |
| `menu/pause.cpp`, `training.cpp` | pause menu, command lists, Training |
| `menu/versus.cpp` | VS modes, stage select, Ken-Oh |
| `menu/survival.cpp`, `ranking.cpp` | Survival and the rankings |
| `menu/history.cpp`, `history_battle.cpp`, `unlocks.cpp` | album, its battles, what earns each picture |
| `menu/balance.cpp` | the PS2's changes to the fighters |
| `menu/cheats.cpp` | the cheats |
| `menu/pointer.cpp` | the mouse in the game's own menus. They say where their lines are as they draw them |
| `menu/dev_menu.cpp` | the developers' menu and the debug pages of a fight |
| `menu/wide.cpp` | widescreen |
| `menu/pictures.cpp` | draws PS2 pictures with the game's own routine |
| `menu/tab_theme.cpp` | the lettering and headings of the Tab key's menu, from the PS2 files |
| `online/screen.cpp` | the pages of VS ONLINE |
| `online/match.cpp` | what an online match needs from the game: whose buttons, whose settings, when it is over |
| `menu/testing.cpp` | hooks for tests |
| `ps2/art.cpp`, `music.cpp` | PS2 pictures and music in place of the arcade's |

`tools/hnk/` reads the disc: `build_pack.js` (stages, portraits, colours), `build_menu.js` (menus), `build_music.py`, `codecs.js` (the PS2's
picture formats), `english_patch.py` (the translation, laid over the disc in memory).

## Rules

- **Never share `local/`**: it holds the game. Nothing from it may get into the repository, and neither may the English translation.
- **The PS2 is the model for the Console edition.** Read its program, do not guess. What we do differently is listed in
  [versions.md](versions.md#where-this-port-differs-from-the-ps2).
- **Pictures never change how a fight goes. Widescreen does one thing: the walls stand at the sides of the wide picture.** Online, the host's setting
  counts for both, or the two games would come apart.
- Some of the game's routines leave by a jump that unwinds the stack. Call them with `Call::run` or `run_original` (`engine.h`), never directly.
- Only one override per address.

## Replacing a game routine

1. Add its address to `game/native/overrides.def`: `NATIVE_OVERRIDE(0x8c0860ea, draw_text)`.
2. Write `bool native::draw_text(Ctx& c, Memory& m)`. Arguments are in `c.r[4]` to `c.r[7]` and `c.fr[4]` on, the result goes to `c.r[0]`.
   Return `true` when it is done, `false` to let the original run.
3. Build. A new address translates part of the program again, so that takes longer.

## VS ONLINE

Both computers run the whole game and send each other only what is pressed (`framework/netplay/`, [netplay.md](framework/netplay.md)). Until the other
one's presses arrive a computer guesses, and when the guess was wrong it goes back a few frames and plays them again. Every 60 frames both
compare their memory.

- **Whatever changes how the game goes must be in the save state (`Session`) or agreed before the match (`online_rules`).** Never read the
  controller, a setting or the clock directly from game code: `online/match.h` has the switches both sides know.
- `game/online/screen.cpp` asks through `framework/boot/online.h`; `framework/netplay/online_service.cpp` does it. `room_code.cpp` makes the code,
  `router.cpp` opens the port.
- A match starts the game afresh on both sides, and so does leaving it.
- Windows, Mac and Linux share this code: `framework/netplay/transport/sockets.h` and `fiber.h` hide what differs. Matches have been played on Windows only.

## Testing

    python tests/hnk/run.py [GROUP or TEST ...] [--pictures] [--keep] [--jobs N]

Plays about 200 short games in hidden windows and says what failed: seven minutes for all. Groups: `dev`, `picking`, `walls`, `states`, `startup`, `modes`, `options`, `kenoh`,
`training`, `survival`, `history`, `pictures`, `computer`, `balance`, `jagi`, `soak`. `--pictures` puts an overview of each in
`local/test-runs/sheets`. The tests are in `cases.py`; a test is a list of presses, `a@1200` being button A at frame 1200, and a check.

    python tests/hnk/online.py [NAME ...] [--keep]

Two copies meet on the VS ONLINE pages, by list and by code with a pretend router, and play: with names, to the end, over a bad line, with one of them
switched off, and with nobody there. In real time, two minutes. Run it by itself: it needs a computer that is not busy.

    build-window\game\hnk_lan.exe --config game\game.toml --verify --pulse --start 240 --steps 900 --d1 2 --d2 2 --ra 1

plays with wrong guesses on purpose and compares everything after each step back. Run it after a change to anything that is remembered.

| Variable | |
|---|---|
| `HNK_GAME`, `HNK_TIMEOUT` | for `run.py`: another build to test, such as one with `/fsanitize=address`, and seconds for each test |
| `DREAM_HIDDEN=1`, `DREAM_SETTINGS=FILE` | no visible window; another settings file |
| `HNK_OPTIONS_FILE`, `HNK_PS2_DIR` | another `console_options.txt`; other PS2 files |
| `HNK_PLAIN_START=1` | straight to the main menu, without logos and film |
| `HNK_SCENE_TRACE=1` | say which scene begins when, and what menus do |
| `HNK_ACTS=0:155,1:99` | make a side's fighter start a move, one every 90 frames |
| `HNK_STARS=N`, `HNK_WEAK=1`, `HNK_ROUND_FRAMES=N` | stars, weak opponents in Survival, short rounds |
| `HNK_PADS=0sq@10,0k20@90`, `HNK_PAD_KIND=1` | on KEY CONFIG: buttons and keys; which controller to be |
| `DREAM_SAVE_AT=N`, `DREAM_LOAD_AT=N`, `DREAM_CHOOSE_AT=N` | save and load a state at a frame; restart as after choosing the other edition |
| `DREAM_MATCH_KEYS`, `_SEED`, `_LINE`, `_PORT`, `_PICTURES` | one side of an online match: buttons, chance, a bad line, its port, pictures |
| `DREAM_MENU_AT`, `DREAM_MENU_SET=level=4` | opens the menu of the Tab key at a picture; turns a line of it |
| `HNK_DEV_AT` | opens the developers' menu at a picture |
| `HNK_MOUSE="200,310@1100 c200,310@1120 r0,0@1200"` | where the mouse goes, clicks, and clicks with its right button. `w0,-3@1250` turns the wheel |
| `DREAM_NO_ROUTER`, `DREAM_ROUTER=URL` | leave the router alone; a pretend one |
| `HNK_TYPE=TEXT` | what is typed on TYPE A CODE |
| `HNK_ONLINE="3 1"` | the VS ONLINE pages in a given state, without a network |
| `HNK_SCENE=0`, `HNK_STAGE=N`, `HNK_DEBUG=1:8` | [hidden content](hidden-content.md): a screen in place of the title, a stage, a page of the debug menu |
| `HNK_SETUP="2 7"` | the setup of an unknown controller, at its eighth question |

The controllers and the engine's menu have tests of their own: configure with `-DDREAM_BUILD_TESTS=ON`, build and run `dream_window_input_tests`.

## Downloads

A finished program would contain the game, so a download makes it on the player's computer. `packaging/engine.py` compiles our part with [zig](https://ziglang.org), around
the stand-in below. `packaging/release.py` puts that together with zig, Python, Node.js and the filters, each pinned by its checksum. On the player's computer `setup.py` then
only has to translate the cartridge, compile that (`tools/compile.py`), link, and read the PS2 disc.

- It computes the same as the Visual Studio build, to the last bit, so the two can play each other online.
- `recomplauncher.json` tells [RecompLauncher](https://recomplauncher.com) what to ask for and which settings there are. A new setting of ours can be added there too.
- To make them: GitHub > Actions > CI > Run workflow, or push a tag `v1.2.3` with its text in `docs/releases/v1.2.3.md`. Each is tried on its system by `packaging/check.py`.

## GitHub

GitHub never has the game, so `tools/hnk/stub.py` makes a program that does nothing, and everything is built around that: on Windows, Linux, and Macs with both
kinds of processor. It has to compile, pass every test that needs no game, and start with OpenGL. [ci.yml](../.github/workflows/ci.yml)

`python tools/hnk/check_clean.py` runs first, there and before each commit of yours. It fails if a file holds a piece of the cartridge or the disc, translated
code, or is of a kind that does not belong here. Only with the game in `local/` can it compare; without it, `--no-game`.

To try a build without the game yourself: clone into another folder, `python tools/hnk/stub.py`, then build as usual.

## Style

`clang-format` (`.clang-format`) for C++.

The banner is drawn by `packaging/banner.py`. All other pictures were taken from the game, without a visible window.
