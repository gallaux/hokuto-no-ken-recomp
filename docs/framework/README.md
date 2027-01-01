# The engine

`framework/` and `translator/` come from [dream-recomp](https://github.com/phobos665/dream-recomp) and the Metal Slug 6 port built with it.
These documents came along, and use that game for their examples: read `hnk_boot` for `mslug6_boot`. Its patches, hooks and network code in
`game/` are not in this repository.

| | |
|---|---|
| [atomiswave.md](atomiswave.md) | the arcade board, its memory and inputs |
| [emitter-design.md](emitter-design.md) | how SH-4 code becomes C++ |
| [discovery.md](discovery.md) | finding functions the translator missed |
| [native-overrides.md](native-overrides.md), [native-helpers.md](native-helpers.md) | replacing a game function by hand |
| [runtime-memory.md](runtime-memory.md), [runtime-pvr.md](runtime-pvr.md), [runtime-aica.md](runtime-aica.md) | memory, picture chip, sound chip |
| [runtime-render.md](runtime-render.md), [render-sequence.md](render-sequence.md) | drawing |
| [save-state.md](save-state.md) | save states |
| [netplay.md](netplay.md), [netplay-diagnostics.md](netplay-diagnostics.md) | online play. This game uses its own pages and a code in place of the lobby described there |
| [single-game.md](single-game.md), [framework-aot.md](framework-aot.md), [build-windows-compat.md](build-windows-compat.md) | projects, packages, older Windows |
| [logging.md](logging.md), [validation-tools.md](validation-tools.md) | logs and checks |
| [THIRD-PARTY.md](THIRD-PARTY.md) | included libraries |

## Changed for this game

- A palette hook and a filter for replaced textures, for the PS2's pictures.
- The mixer asks where each sample comes from, so that music, voices and effects have their own volume. A group can go up to 200 %.
- The game can show and change the display settings, read a controller's eight buttons and twelve keys itself, open the input page, and quit
  (`patches/patches.h`).
- Player 2 and coins in scripted presses; hidden windows and separate settings files for tests.
- Direct3D was taken out, so that Windows, Linux and macOS draw with the same OpenGL code. The pages on older Windows, packages and online play
  still name it.
- Online play is reached from the game's own pages, with a code, UPnP and a search on the network (`netplay/online_service.cpp`). Default port 7997.
- RetroArch filters for the finished picture, and a setup for controllers nobody knows.
- Widescreen, game speed, screen modes, and controllers given out by themselves.
