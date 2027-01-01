<p align="center"><img src="docs/images/banner.png" alt="Fist of the North Star Recomp"></p>

**Static recompilation of *Hokuto no Ken* (Arc System Works / SEGA, Atomiswave arcade, 2005) to native C++.**

No emulator: the arcade's own program is translated to C++ and built for your computer. On top of it comes what only the PlayStation 2 had: its
modes, its menus, cleaner pictures and stereo music. Then what neither had: real widescreen, online matches, filters. In English or Japanese.
**Windows. Mac and Linux downloads are there to try.**

<p align="center"><img src="docs/images/fight.webp" alt="Kenshiro and Raoh, in widescreen" width="854"></p>

> 💿 **You need your own copy of the game.** This repository contains no game files and no code made from them, and every change is checked for that.

## Features

| | |
|---|---|
| 🥊 **The arcade game** | The original program, with its own rules, balance and computer players |
| 📀 **All PS2 modes** | VS CPU, VS 2P, Training, Survival, and History with its 80 pictures to earn |
| 🎨 **The better of both** | PS2 pictures, colours and 48 kHz stereo music in place of the arcade's. [What comes from where, and why](docs/versions.md) |
| 🖥️ **Widescreen** | Fights show real stage art at both sides, and the fight area is as wide as the picture |
| 🌐 **VS ONLINE** | One hosts and gets a code of eight letters, the other types it. Rollback, no server, no account |
| 👑 **Ken-Oh** | The arcade's last boss, playable: [press Start on Raoh](docs/playing.md#ken-oh) |
| 🎯 **Training** | Hitboxes on screen, a dummy you teach, command lists |
| 🎮 **Controllers** | Found by themselves, and the menus show the buttons of the one you have |
| 🧰 **A menu over the game** | Tab opens it at any time: every setting, save states, cheats. The mouse works in every menu |
| 📺 **Filters** | RetroArch's picture tubes and scanlines, xBRZ, ScaleFX |
| ⚖️ **Your rules** | The PS2's balance as an option, game speed from 25 % to 200 % |
| 🔍 **Hidden content** | The developers' own menu and more, [found in the program and documented](docs/hidden-content.md) |

<p align="center"><img src="docs/images/before-after.jpg" alt="The same moment in the original and here"><br><em>The same moment. Left: the arcade original. Right: this version. The sides are real stage art, nothing is stretched.</em></p>

<p align="center"><img src="docs/images/super.jpg" alt="Rei's super" width="854"></p>

| Main menu | Character select |
|---|---|
| ![Main menu](docs/images/menu.jpg) | ![Character select](docs/images/select.jpg) |
| **History, the story in 80 pictures** | **Hitboxes in Training** |
| ![History](docs/images/history.jpg) | ![Hitboxes](docs/images/hitboxes.jpg) |
| **KEY CONFIG, with the buttons you have** | **DISPLAY SETTINGS** |
| ![Key config](docs/images/key-config.jpg) | ![Display settings](docs/images/display.jpg) |
| **OPTION, with the PS2's own ruins at its sides** | **The menu of the Tab key** |
| ![Option](docs/images/option.jpg) | ![Tab menu](docs/images/tab-menu.jpg) |

### Play someone far away

<p align="center"><img src="docs/images/vs-online.jpg" alt="VS ONLINE: the host waits, and a match" width="854"></p>

### Like on an old screen

<p align="center"><img src="docs/images/filters.jpg" alt="Without a filter, and with CRT Royale" width="854"><br><em>Up close. Left: no filter. Right: CRT Royale. Fourteen to choose from.</em></p>

## What do I need?

| | The arcade cartridge alone | With the PS2 disc too |
|---|---|---|
| You get | **The arcade game**, as the machine had it | **Everything** |
| Editions | Arcade | Console, and Arcade whenever you like |
| VS CPU, VS 2P, Training, Survival, History | | ✅ |
| VS ONLINE | | ✅ |
| PS2 pictures and stereo music | | ✅ |
| Widescreen, filters, controllers | ✅ | ✅ |

With both, the best of everything is on from the start. You can begin with the cartridge and add the disc later.

## Get it running

Nothing has to be installed. The download brings its own compiler and makes the game from your copy, in two or three minutes on a fast computer, the first
time only.

<a href="https://recomplauncher.com/game/hokuto-no-ken-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**With [RecompLauncher](https://recomplauncher.com/game/hokuto-no-ken-recomp)**: install the game, give it `fotns.zip` and your PS2 disc, Play. The settings are on its page there, and it backs up
your records.

**By itself**, from the [releases](https://github.com/gallaux/hokuto-no-ken-recomp/releases):

| Computer | File | Start |
|---|---|---|
| Windows 10 or 11 | `…-windows-x64.zip` | Unpack it, open `HokutoRecomp.exe` and choose your files |
| Linux, Steam Deck | `…-linux-x64.AppImage` | Allow it to run, open it and choose your files |
| Mac | `…-macos-arm64.zip` (M1 and later), `…-macos-x64.zip` (Intel) | Unpack it, allow it once in a terminal with `xattr -dr com.apple.quarantine HokutoRecomp.app`, open it and choose your files |

Choose `fotns.zip` and the PS2's `.iso` together. To add the disc later, drop it on the program. The English translation of the PS2's menus is fetched from
[its author's page](https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English) while the game is made. Your PC may warn about a program it does not know: this one is not signed.

For working on it: **[build it yourself](docs/building.md)**.

## Status

| | |
|---|---|
| Arcade, VS, Training, Survival, History, options | ✅ |
| English and Japanese | ✅ |
| Windows | ✅ |
| Widescreen | ✅ fights and all screens. The rankings, the album and the staff roll are black at the sides |
| Mac (M1 and later, Intel), Linux | 🚧 GitHub builds it there, and it passes the tests that need no game. Nobody has played it there yet, so tell us how it goes |
| Online | 🚧 works between two copies on one computer, also over a line made bad on purpose. Not tried between two homes yet |
| Setup from the download | 🚧 works on Windows. [Listed on RecompLauncher](https://recomplauncher.com/game/hokuto-no-ken-recomp), and not tried inside it yet |

## Guides

| | |
|---|---|
| [Playing](docs/playing.md) | buttons, Ken-Oh, Training, settings, where your records are |
| [VS ONLINE](docs/online.md) | host, join, and what to do when it does not connect |
| [Build it yourself](docs/building.md) | Windows, Mac and Linux, and when something goes wrong |
| [Arcade and PS2 compared](docs/versions.md) | every difference we measured |
| [Debug, hidden and cut content](docs/hidden-content.md) | what the developers left in |
| [How it works](docs/how-it-works.md) · [The engine](docs/framework/README.md) | for working on it |

## Thanks

- [dream-recomp](https://github.com/phobos665/dream-recomp) by phobos665, and the Metal Slug 6 port built with it: the translator and the engine.
- [wakabayashy](https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English), for the English translation of the PS2 version.
- [Everything else that is used](THIRD_PARTY_NOTICES.md).

## Licence

GPL-2.0, like the engine.

Not affiliated with the owners of *Fist of the North Star*. The game, its characters and everything in the screenshots belong to them.
