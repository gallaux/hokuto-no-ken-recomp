"""What a download runs: it makes the game from the player's own copies, once, and plays it. Nothing has to be installed.

    HokutoRecomp [fotns.zip] [PS2 DISC.iso] [HNK_ENGLISH_RC01.zip]     plays; the first time, or with another file, it makes the game first

For launchers (recomplauncher.json), without a window or a question:

    HokutoRecomp --prepare --game=ZIP [--ps2=ISO] [--english=ZIP] [--data FOLDER]
    HokutoRecomp --play [--data FOLDER] [options of the game...]

Everything it makes is in FOLDER: --data, or RECOMPLAUNCHER_DATA, or else recompdata/ next to this file.
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import shutil
import subprocess
import sys
import threading
import zipfile
import zlib
from collections.abc import Callable
from dataclasses import dataclass, field
from functools import partial
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'tools' / 'hnk')]

import compile as compiler  # noqa: E402
import english_patch  # noqa: E402
import prepare as cartridge  # noqa: E402
import prepare_ps2  # noqa: E402
from awtool.cartridge import load_cartridge  # noqa: E402

TITLE = 'Fist of the North Star'
WINDOWS = os.name == 'nt'
MAC_APP = ROOT.parent.name == 'Contents'  # in HokutoRecomp.app
PROGRAM = 'FistOfTheNorthStar.exe' if WINDOWS else 'FistOfTheNorthStar'
NOT_BUILT = 20  # recomplauncher.json says what the exit codes mean
INPUTS = ('game', 'ps2', 'english')
MADE_FROM = ('setup.py', 'engine', 'tools', 'game', 'framework')
PACKS = ('art.pak', 'menu.pak', 'music.pak')
FIRST_SETTINGS = '[video]\nwidescreen = true\n'  # everything else starts as the program has it


class Failed(Exception):
    pass


def progress(part: float, what: str) -> None:
    print(f'progress {part:.2f} {what}', flush=True)


def wrong(name: str, why: str) -> Failed:
    print(f'wrong-input {name} {why}', flush=True)
    return Failed(why)


# ---------------------------------------------------------------- where things are
def writable(folder: Path) -> bool:
    try:
        folder.mkdir(parents=True, exist_ok=True)
        (folder / 'test').write_text('')
        (folder / 'test').unlink()
    except OSError:
        return False
    return True


def usual_data() -> Path:
    if given := os.environ.get('RECOMPLAUNCHER_DATA'):
        return Path(given)
    if MAC_APP:
        return Path.home() / 'Library/Application Support/HokutoRecomp'
    here = ROOT / 'recompdata'
    if writable(here):
        return here
    home = Path(os.environ.get('LOCALAPPDATA') or os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share')
    return home / 'HokutoRecomp'  # an AppImage cannot write next to itself


def fingerprint(*names: str) -> str:
    total = hashlib.sha256()
    for name in names:
        for path in [ROOT / name] if (ROOT / name).is_file() else sorted((ROOT / name).rglob('*')):
            if path.is_file() and '__pycache__' not in path.parts:
                total.update(path.relative_to(ROOT).as_posix().encode() + path.read_bytes())
    return total.hexdigest()


@dataclass
class Request:
    data: Path
    files: dict[str, Path] = field(default_factory=dict)  # by the names of INPUTS

    @property
    def program(self) -> Path:
        return self.data / 'game' / PROGRAM

    @property
    def local(self) -> Path:  # as in the repository: the game's data, and what the player makes
        return self.data / 'local'

    @property
    def done(self) -> Path:
        return self.data / 'ready.txt'


def described(path: Path) -> str:
    about = path.stat()
    return f'{path.resolve()}|{about.st_size}|{about.st_mtime_ns}'


def read_done(path: Path) -> dict[str, str]:
    if not path.exists():
        return {}
    return dict(line.split('=', 1) for line in path.read_text(encoding='utf-8').splitlines() if '=' in line)


def write_done(request: Request, done: dict[str, str]) -> None:
    fresh = request.done.with_suffix('.new')
    fresh.write_text(''.join(f'{name}={said}\n' for name, said in done.items()), encoding='utf-8')
    fresh.replace(request.done)


# ---------------------------------------------------------------- making the game
def slowly(begin: float, end: float, what: str, work: Callable[[], object], seconds: float) -> None:
    """For work that cannot say how far it is: about so long."""
    over = threading.Event()

    def tick() -> None:
        passed = 0.0
        while not over.wait(1):
            passed += 1
            progress(begin + (end - begin) * passed / (passed + seconds), what)

    progress(begin, what)
    clock = threading.Thread(target=tick, daemon=True)
    clock.start()
    try:
        work()
    finally:
        over.set()
        clock.join()


def unpack_cartridge(request: Request) -> None:
    folder = request.data / 'game'
    folder.mkdir(parents=True, exist_ok=True)
    for name in ('game.toml', 'cartridge.toml'):
        shutil.copy2(ROOT / 'game' / name, folder)
    program = request.local / 'extracted' / f'{compiler.NAME}_payload.bin'
    wanted = load_cartridge(folder / 'cartridge.toml')['payload_crc32']
    if 'game' in request.files:
        try:
            cartridge.prepare(request.data, request.files['game'])
        except (ValueError, OSError, KeyError, zipfile.BadZipFile) as e:
            raise wrong('game', f'This is not the arcade game as this program knows it, fotns.zip: {e}') from None
    if not program.exists() or zlib.crc32(program.read_bytes()) != wanted:
        raise wrong('game', 'The arcade game is needed: fotns.zip.')


def put_beside(folder: Path) -> None:
    """What the program looks for next to itself."""
    for source in [*(ROOT / 'engine').glob('*SDL3*'), *(ROOT / 'toolchain/filters').glob('librashader.*')]:
        if source.suffix != '.lib':
            shutil.copy2(source, folder)
    if (ROOT / 'toolchain/filters/shaders').is_dir():
        shutil.copytree(ROOT / 'toolchain/filters/shaders', folder / 'shaders', dirs_exist_ok=True)


def make_program(request: Request) -> None:
    work = request.data / 'work'
    shutil.rmtree(work, ignore_errors=True)
    for cache in ('ZIG_GLOBAL_CACHE_DIR', 'ZIG_LOCAL_CACHE_DIR'):  # else it is in the user's own folders
        os.environ[cache] = str(work / 'zig')
    slowly(0.05, 0.09, 'Translating the game', partial(compiler.translate, request.data / 'game/game.toml', work / 'gen'), 10)
    fresh = work / PROGRAM
    compiler.build(work / 'gen', work / 'objects', fresh, lambda part: progress(0.09 + 0.5 * part, 'Compiling the game'))
    put_beside(request.program.parent)
    fresh.replace(request.program)
    shutil.rmtree(work, ignore_errors=True)  # some 400 MB, of no more use


def english_for(request: Request) -> Path | None:
    """The PS2 menus in English: the player's file, or from its author's page. Without it they are in Japanese."""
    if given := request.files.get('english'):
        return given
    for folder in (request.files['ps2'].parent, request.data / 'downloads'):
        if (folder / english_patch.NAME).is_file():
            return folder / english_patch.NAME
    try:
        (request.data / 'downloads').mkdir(exist_ok=True)
        return english_patch.download(request.data / 'downloads' / english_patch.NAME)
    except (english_patch.PatchError, OSError) as e:
        print(f'The English translation could not be fetched, so the PS2 menus are in Japanese: {e}', flush=True)
        return None


def make_packs(request: Request) -> None:
    fresh, node = request.data / 'work/ps2', ROOT / 'toolchain/node' / ('node.exe' if WINDOWS else 'node')
    shutil.rmtree(fresh, ignore_errors=True)
    fresh.mkdir(parents=True)
    try:
        prepare_ps2.make(request.files['ps2'], english_for(request), request.local / 'rom', fresh, str(node) if node.exists() else 'node')
    except prepare_ps2.WrongDisc as e:
        raise wrong('ps2', str(e)) from None
    except english_patch.PatchError as e:
        raise wrong('english', str(e)) from None
    there = request.local / 'ps2'
    shutil.rmtree(there, ignore_errors=True)
    fresh.replace(there)


def from_last_time(said: str | None) -> Path | None:
    path = Path(said.split('|')[0]) if said else None
    return path if path and path.exists() else None


def prepare(request: Request) -> None:
    before = read_done(request.done)
    now = dict(before)
    for name, path in request.files.items():
        if not path.exists():
            raise wrong(name, 'The file is not there any more.')
        now[name] = described(path)
    now['program'], now['packs'] = fingerprint(*MADE_FROM), fingerprint('tools/hnk')
    has_packs = all((request.local / 'ps2' / name).exists() for name in PACKS)
    if 'ps2' not in request.files and (disc := from_last_time(before.get('ps2'))):
        request.files['ps2'] = disc  # a new release may take more from it
    same_program = before.get('program') == now['program'] and before.get('game') == now.get('game') and request.program.exists()
    same_packs = has_packs and all(before.get(name) == now.get(name) for name in ('ps2', 'english', 'packs'))
    wants_packs = 'ps2' in request.files and not same_packs
    if same_program and not wants_packs:
        progress(1, 'Already built')
        return
    if wants_packs and not prepare_ps2.is_known(request.files['ps2']):
        raise wrong('ps2', prepare_ps2.UNKNOWN)
    if not same_program:
        slowly(0.01, 0.05, 'Reading the arcade game', partial(unpack_cartridge, request), 5)
        request.done.unlink(missing_ok=True)
        make_program(request)
    if wants_packs:
        slowly(0.60, 0.98, 'Taking pictures and music from the PS2 disc', partial(make_packs, request), 60)
        shutil.rmtree(request.data / 'work', ignore_errors=True)
    settings = request.local / 'config.toml'
    if not settings.exists():
        settings.write_text(FIRST_SETTINGS, encoding='utf-8')
    write_done(request, now)
    progress(1, 'Ready to play')


# ---------------------------------------------------------------- playing
def play(request: Request, options: list[str]) -> int:
    if not (request.done.exists() and request.program.exists()):  # a set-up that was stopped leaves pieces
        print('The game is not made yet.', flush=True)
        return NOT_BUILT
    if os.environ.get('RECOMPLAUNCHER_MODE') == 'bigpicture':
        options = ['--fullscreen', *options]
    return subprocess.run([str(request.program), '--config', str(request.data / 'game/game.toml'), '--window', *options]).returncode


# ---------------------------------------------------------------- by hand
def pick_on_windows() -> list[Path]:
    class OpenFileName(ctypes.Structure):
        _fields_ = [
            ('size', ctypes.c_uint32),
            ('owner', ctypes.c_void_p),
            ('instance', ctypes.c_void_p),
            ('filter', ctypes.c_wchar_p),
            ('custom', ctypes.c_wchar_p),
            ('custom_size', ctypes.c_uint32),
            ('filter_index', ctypes.c_uint32),
            ('file', ctypes.c_void_p),
            ('file_size', ctypes.c_uint32),
            ('title_out', ctypes.c_wchar_p),
            ('title_size', ctypes.c_uint32),
            ('folder', ctypes.c_wchar_p),
            ('title', ctypes.c_wchar_p),
            ('flags', ctypes.c_uint32),
            ('rest', ctypes.c_byte * 64),
        ]

    names = ctypes.create_unicode_buffer(8192)
    ask = OpenFileName(size=0, file=ctypes.addressof(names), file_size=8192)
    ask.size = 152  # of the 64-bit structure
    ask.filter = 'Your games (*.zip; *.iso)\0*.zip;*.iso\0'
    ask.title = 'The arcade game (fotns.zip), and with Ctrl your PS2 disc (.iso)'
    ask.flags = 0x00080000 | 0x00000200 | 0x00001000 | 0x00000008  # explorer, several, must exist, keep the folder
    if not ctypes.windll.comdlg32.GetOpenFileNameW(ctypes.byref(ask)):
        return []
    folder, *files = names[:].rstrip("\0").split("\0")
    return [Path(folder) / f for f in files] or [Path(folder)]


def apple_script(*lines: str) -> list[str]:
    return ['osascript', *(part for line in lines for part in ('-e', line))]


PICK_ON_MAC = apple_script(
    'activate',
    'set chosen to choose file with prompt "The arcade game (fotns.zip), and with Cmd your PS2 disc (.iso)" with multiple selections allowed',
    'set found to ""',
    'repeat with one in chosen',
    'set found to found & POSIX path of one & linefeed',
    'end repeat',
    'found',
)
WAIT_ON_MAC = apple_script(
    'activate',
    f'display dialog "Making the game from your copy. It starts by itself in some minutes." with title "{TITLE}" buttons {{"Hide"}} giving up after 3600',
)


def say_on_mac(what: str) -> None:
    text = what.replace('\\', '\\\\').replace('"', '\\"')
    subprocess.run(apple_script('activate', f'display dialog "{text}" with title "{TITLE}" buttons {{"OK"}} with icon stop'))


def pick() -> list[Path]:
    if WINDOWS:
        return pick_on_windows()
    if MAC_APP:
        said = subprocess.run(PICK_ON_MAC, capture_output=True, text=True).stdout
        return [Path(line) for line in said.splitlines() if line]
    if shutil.which('zenity'):
        command = ['zenity', '--file-selection', '--multiple', '--separator=\n', '--title=The arcade game (fotns.zip), and your PS2 disc (.iso)']
        said = subprocess.run(command, capture_output=True, text=True).stdout
        return [Path(line) for line in said.splitlines() if line]
    sys.exit('Give it your games: HokutoRecomp fotns.zip [PS2 DISC.iso] [HNK_ENGLISH_RC01.zip]')


def sort_out(paths: list[Path]) -> dict[str, Path]:
    """Which file is which."""
    found: dict[str, Path] = {}
    for path in paths:
        if path.suffix.lower() == '.iso':
            found['ps2'] = path
        elif path.name == english_patch.NAME or (path.is_file() and path.stat().st_size == english_patch.SIZE):
            found['english'] = path
        else:
            found['game'] = path
    return found


def by_hand(request: Request, arguments: list[str]) -> int:
    paths = [Path(a) for a in arguments if not a.startswith('-')]
    options = [a for a in arguments if a.startswith('-')]
    if not paths and not (request.local / 'extracted').exists():
        paths = pick()
        if not paths:
            return 0
    request.files = sort_out(paths)
    waiting = subprocess.Popen(WAIT_ON_MAC, stdout=subprocess.DEVNULL) if MAC_APP and not request.done.exists() else None
    try:
        prepare(request)
    finally:
        if waiting:
            waiting.kill()
    return play(request, options)


def main(arguments: list[str]) -> int:
    request, rest, mode = Request(usual_data()), [], ''
    waiting = iter(arguments)
    for argument in waiting:
        name, _, value = argument.removeprefix('--').partition('=')
        if argument in ('--prepare', '--play'):
            mode = argument
        elif argument == '--data':
            request.data = Path(next(waiting, '.'))
        elif argument.startswith('--') and value and name in INPUTS:
            request.files[name] = Path(value)
        elif argument in ('-h', '--help'):
            print(__doc__)
            return 0
        else:
            rest.append(argument)
    request.data = request.data.resolve()
    try:
        if mode == '--prepare':
            prepare(request)
            return 0
        return play(request, rest) if mode == '--play' else by_hand(request, rest)
    except (Failed, OSError, RuntimeError, subprocess.CalledProcessError) as e:
        print(e, flush=True)
        if not mode and WINDOWS:
            ctypes.windll.user32.MessageBoxW(None, str(e)[-1500:], TITLE, 0x10)
        elif not mode and MAC_APP:
            say_on_mac(str(e)[-600:])
        return 1


if __name__ == '__main__':
    for stream in (sys.stdout, sys.stderr):
        if stream:
            stream.reconfigure(encoding='utf-8', errors='replace')
    sys.exit(main(sys.argv[1:]))
