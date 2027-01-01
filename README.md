<p align="center"><img src="docs/images/title.jpg" alt="Fist of the North Star" width="640"></p>

# Fist of the North Star Recomp

**Static recompilation of *Hokuto no Ken* (Arc System Works / SEGA, Atomiswave arcade, 2005) to native C++.**

No emulator: the arcade's SH-4 program is translated to C++ and built for your computer. On top of it comes what only the PlayStation 2
version had: its modes, menus, cleaner pictures and stereo music. In English or Japanese. **Windows.**

<p align="center"><img src="docs/images/fight.jpg" alt="A fight in widescreen" width="853"></p>

> 💿 **You need your own copies of the game**, arcade and PS2. This repository contains no game files and no code made from them.

## Features

| | |
|---|---|
| 🥊 **The arcade game** | The original program, with its own rules, balance and computer players |
| 📀 **All PS2 modes** | VS CPU, VS 2P, Training, Survival, and History with its 80 pictures to earn |
| 🎨 **The better of both** | PS2 pictures, colours and 48 kHz stereo music in place of the arcade's. [What comes from where, and why](docs/versions.md) |
| 🖥️ **Widescreen** | Fights show real stage art at both sides, and the fight area is as wide as the picture |
| 🎮 **Controllers** | Found by themselves. The menus show the buttons of the one you have: Xbox, PlayStation, Switch or keyboard |
| 🌐 **VS ONLINE** | One hosts and gets a short code, the other types it. No server, no account |
| 👑 **Ken-Oh** | Press Start on Raoh |
| ⚖️ **PS2 balance** | The PS2's changes to five fighters, as an option. Arcade by default |
| 📺 **Filters** | RetroArch's picture tubes and scanlines, xBRZ, ScaleFX |
| ⏩ **Game speed** | 25 % to 200 % |
| 🕹️ **Two editions** | *Console*, with the PS2's menus, and *Arcade*, the original machine, coins included |

<p align="center"><img src="docs/images/vs-online.jpg" alt="VS ONLINE: the host waits, and a match" width="853"></p>

| KEY CONFIG | DISPLAY SETTINGS |
|---|---|
| ![Key config](docs/images/key-config.jpg) | ![Display settings](docs/images/display.jpg) |

## Status

| | |
|---|---|
| Arcade, VS, Training, Survival, History, options | ✅ |
| English and Japanese | ✅ |
| Windows | ✅ |
| Widescreen | 🚧 fights and most screens are done; some menus still mirror their picture at the sides |
| Mac and Linux | 🚧 drawn with OpenGL so that they can follow. Only built and tried on Windows so far |
| Online | 🚧 works between two copies on one computer, also over a line made bad on purpose. Not tried between two homes yet |
| Setup inside the game | 🚧 needs Python and Node.js for now |

## Get it running

You need:

1. the arcade cartridge, `fotns.zip`;
2. **one** PS2 disc image, Japanese (SLPM-66660);
3. for the PS2's menus in English, wakabayashy's translation, `HNK_ENGLISH_RC01.zip`, from [its author's page](https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English).
   Put it next to the disc image. It is not included here;
4. Python 3.11 or newer with NumPy, Node.js, Visual Studio with C++, CMake, Ninja, and SDL3's
   [VC development package](https://github.com/libsdl-org/SDL/releases) unpacked in `third_party/win-deps/sdl3/`.
   For the filters, `librashader.dll` and RetroArch's `shaders` in `third_party/win-deps/librashader/`. Without them there is no choice of filter.

```
python tools/prepare.py --roms fotns.zip
python tools/hnk/prepare_ps2.py --iso "<your disc>.iso"
build.bat
```

`--download-patch` on the second line fetches the translation from its author. Without it the PS2's menus are in Japanese. Then start
`build-window\game\hnk_boot.exe --config game\game.toml --window`, with `--edition arcade` for the original machine.

## Play

| | Controller | Keyboard 1 | Keyboard 2 |
|---|---|---|---|
| Move | stick or D-pad | W A S D | arrows |
| Punch (P), heavy punch (HP) | left, top button | J, K | keypad 1, 2 |
| Kick (K), heavy kick (HK) | bottom, right button | U, I | keypad 4, 5 |
| Boost (S) | right shoulder | L | keypad 3 |
| Taunt (PROVOKE) | right trigger | O | keypad 6 |
| Record, play back in Training | left shoulder, left trigger | N, M | keypad 7, 8 |
| Pause | Start | 1 | 2 |

- These are the PS2's buttons. Change them in **OPTION > KEY CONFIG**, also from the pause menu: go to a line and press the button or key it should have.
  TYPE says what you play with. AUTO finds out.
- In menus a controller's bottom button confirms and the right one goes back.
- **A controller the game does not know**: press a button on it at the title, and the game asks for its buttons one after the other. Again with
  KEY CONFIG > SET UP. What it learns is kept in `controllers.txt`, next to the engine's settings.
- A controller goes to player 1, the next one to player 2. Who has none plays on the keyboard.
- **Training with a dummy you teach:** pause > ENEMY SETTING, MODE on DUMMY and MEMORY on ON. *Record* takes down what you play for the dummy, *play back* makes it do that.
- **Hitboxes in Training:** pause > TRAINING MENU, DISPLAY on HITBOXES, or ALL for inputs and damage as well. Red hits, yellow can be hit, white keeps the
  two apart. They stay in view while the game is paused and the menu hidden.
- **OPTION > DISPLAY SETTINGS**: language, filter, window or full screen, widescreen, clearer menu text. The filters are RetroArch's: eight kinds of
  picture tube, four of scanlines, and xBRZ and ScaleFX for smooth edges.
- **VS ONLINE**: one player picks HOST A GAME and gives the other the code, like `K7RF-3XN`. The other picks TYPE A CODE. A game on the same
  network is listed by itself. The host then picks START.
  - NAME, up to ten letters, is what the other player sees: in the list, when you connect, and over the life bars. Until you pick one it is the first word of your
    login name on the computer, or `PLAYER` and a number.
  - The host is player 1, the other one player 2, and the host's GAME OPTION and EXTRA settings, language and widescreen count for both. Each plays with their own player 1 buttons.
  - The game asks the host's router (UPnP) to let the other one in. If the router refuses, open UDP port 7997 in it, or let the other player host.
  - The code *is* the host's internet address, so give it only to people you want to play with.
  - Both need the same version of the game and the same PS2 files.
- **OPTION > EXTRA**: what changes the game itself. Ken-Oh, the PS2's balance, game speed, all History pictures, and the
  developers' own menu with its debug pages, found in the arcade program: [hidden content](docs/hidden-content.md).
- **OPTION > SOUND SETTINGS** also plays every song, voice, announcer line and sound effect.
- **Tab**: settings of the engine, save states among them. **F11**: full screen.
- Settings and records are kept in `local/`, next to the game's data.

## How it works

```
arcade cartridge                           PS2 disc
   │  tools/prepare.py, tools/translate.py     │  tools/hnk/prepare_ps2.py
   ▼                                           ▼
C++, one function per game function        local/ps2/*.pak
   │  + framework/   the machine: processor, picture, sound, input
   │  + game/        what this port adds, stepping into some 60 of the game's routines
   ▼
build-window/game/hnk_boot.exe
```

[How it works](docs/how-it-works.md) · [Arcade and PS2 compared](docs/versions.md) · [The engine](docs/framework/README.md) ·
[Debug, hidden and cut content](docs/hidden-content.md)

## Thanks

- [dream-recomp](https://github.com/phobos665/dream-recomp) by phobos665, and the Metal Slug 6 port built with it: the translator and the engine.
- [wakabayashy](https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English), for the English translation of the PS2 version.
- [Everything else that is used](THIRD_PARTY_NOTICES.md).

## Licence

GPL-2.0, like the engine.

Not affiliated with the owners of *Fist of the North Star*. The game, its characters and everything in the screenshots belong to them.
