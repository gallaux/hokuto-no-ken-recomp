# Build it yourself

For working on it. To play, take a [download](../README.md#get-it-running): it does all this by itself. Building takes about ten minutes, most of it waiting.

## 1. What you need

**The game**

- The arcade cartridge: `fotns.zip`.
- For everything beyond the arcade game, **one** PS2 disc image: the Japanese *Hokuto no Ken*, SLPM-66660, as an `.iso`.
- For the PS2's menus in English, wakabayashy's translation, `HNK_ENGLISH_RC01.zip`, from [its author's page](https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English). Put it
  next to the disc image. It is not included here. A disc that is already translated works as well.

**Tools**

| | |
|---|---|
| All | [Python](https://www.python.org) 3.11 or newer, and for the PS2 disc `pip install numpy` and [Node.js](https://nodejs.org) |
| Windows | Visual Studio with C++, CMake, Ninja, and SDL3's [VC development package](https://github.com/libsdl-org/SDL/releases) unpacked in `third_party/win-deps/sdl3/` |
| Mac | `xcode-select --install`, then `brew install cmake ninja` |
| Linux | a C++20 compiler (GCC 13 or newer), CMake, Ninja, git, and [what SDL3 is built with](https://wiki.libsdl.org/SDL3/README-linux) |

**Filters**, if you want them, on Windows: `librashader.dll` from [librashader](https://github.com/SnowflakePowered/librashader) and RetroArch's
[slang-shaders](https://github.com/libretro/slang-shaders) as `shaders`, both in `third_party/win-deps/librashader/`. Without them there is no choice of filter.

## 2. Prepare the game's data

```
python tools/prepare.py --roms fotns.zip
python tools/hnk/prepare_ps2.py --iso "<your disc>.iso"
```

Leave the second line out if you have no disc. You can run it later: the next start has everything, with nothing to build again.
`--download-patch` on that line fetches the translation from its author.

## 3. Build

| | Build | Start |
|---|---|---|
| Windows | `build.bat` | `build-window\game\hnk_boot.exe --config game\game.toml --window` |
| Mac, Linux | `sh build.sh` | `build/game/hnk_boot --config game/game.toml --window` |

Add `--edition arcade` for the original machine.

Mac and Linux: everything compiles there and passes the tests that need no game, [with every change](../.github/workflows/ci.yml). The game itself has not been
played there yet, so tell us how it goes.

## When something goes wrong

| | |
|---|---|
| `prepare.py` says a chip is missing or wrong | The cartridge is checked chip by chip. It has to be `fotns`, complete |
| `prepare_ps2.py` does not know the disc | It has to be SLPM-66660. Other PS2 discs have their files elsewhere |
| *Node.js is needed for this step* | Install it, and open a new terminal |
| *SDL3 was not found* | In `third_party/win-deps/sdl3/` there has to be a folder `SDL3-3.…` with `cmake` in it |
| *only the Arcade edition* at the start | The PS2 files are not there. Run `prepare_ps2.py` |
| The PS2's menus are in Japanese | The translation was not found. Put its zip next to the disc image and run `prepare_ps2.py` again |
| A picture, a sound or a fight is wrong | Write down the mode, the fighters and the settings, take a picture, and open an issue |

`local/` holds the game. **Never share it.**
