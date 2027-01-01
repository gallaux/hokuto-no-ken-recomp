"""Try a download, unpacked, without the game: check.py FOLDER. Its own Python, translator and zig must make a program that starts.

The game is the stand-in of tools/hnk/stub.py.
"""

from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MAC = sys.platform == 'darwin'
FRAMES = ['--window', '--no-audio', '--unthrottled', '--max-frames', '600']


def check_app(app: Path, data: Path) -> None:
    """The Mac app is whole, and opens as from the Finder."""
    subprocess.run(['codesign', '--verify', '--deep', '--strict', '--verbose=2', app], check=True)
    subprocess.run(['plutil', '-lint', app / 'Contents/Info.plist'], check=True)
    said = data.with_name('said.txt')
    subprocess.run(['open', '-W', '-n', '--stdout', said, app, '--args', '--play', '--data', data], check=True, timeout=120)
    if 'not made yet' not in said.read_text(encoding='utf-8'):
        sys.exit(f'opened, the app says: {said.read_text(encoding="utf-8")}')
    print('the app opens')


def run(command: list, **more: object) -> subprocess.CompletedProcess:
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, encoding='utf-8', errors='replace', **more)


def make_program(folder: Path, python: Path, data: Path) -> Path:
    """What setup.py does, with the stand-in in place of the cartridge."""
    stand_in = data.parent / 'stand-in'
    for name in ('game', 'tools'):
        shutil.copytree(folder / name, stand_in / name)
    subprocess.run([python, stand_in / 'tools/hnk/stub.py'], check=True)
    shutil.copytree(stand_in / 'local', data / 'local', dirs_exist_ok=True)
    shutil.copytree(stand_in / 'game', data / 'game', dirs_exist_ok=True)
    code = (f'import sys; sys.path[:0] = [{str(folder)!r}]; import setup; from pathlib import Path; '
            f'request = setup.Request(Path({str(data)!r})); setup.make_program(request); request.done.write_text("")')
    subprocess.run([python, '-X', 'utf8', '-B', '-c', code], check=True, timeout=1500)
    return next(p for p in (data / 'game').glob('FistOfTheNorthStar*'))


def starts(start: list, data: Path, filters: list[str]) -> None:
    screen = [] if MAC or os.name == 'nt' else ['xvfb-run', '-a', '-s', '-screen 0 1600x1200x24']
    for name in ['original', *filters]:
        settings = data / 'local/config.toml'
        settings.write_text(f'[video]\nfilter = "{name}"\n', encoding='utf-8')
        began = time.time()
        ran = run([*screen, *start, *FRAMES], env={**os.environ, 'DREAM_HIDDEN': '1'}, timeout=900)
        said = ran.stdout + ran.stderr
        log = ''.join(p.read_text(encoding='utf-8', errors='replace') for p in (data / 'local/logs').glob('*.log'))
        if 'stop: frame limit' not in said + log or re.search(r'librashader.*(fail|error)|filter.*fail', said, re.I):
            sys.exit(f'with {name} it does not run: {ran.returncode}\n{said[-3000:]}')
        print(f'{name}: runs, {time.time() - began:.0f} s', flush=True)


def main(folder: Path) -> None:
    app, data = folder, folder.parent / 'données of a player'
    print(f'{folder}: {sum(p.stat().st_size for p in folder.rglob("*") if p.is_file()) / 1e6:.0f} MB')
    if folder.suffix == '.app':
        check_app(app, data)
        folder = app / 'Contents/Resources'
    python = folder / 'toolchain/python' / ('python.exe' if os.name == 'nt' else 'bin/python3')
    start = next(p for name in ('HokutoRecomp.exe', 'AppRun', 'Contents/MacOS/HokutoRecomp') if (p := app / name).exists())
    unready = run([start, '--play', '--data', data])
    if unready.returncode != 20:
        sys.exit(f'--play without a game: {unready.returncode}\n{unready.stdout}{unready.stderr}')
    refused = run([start, '--prepare', f'--game={__file__}', '--data', data])
    if refused.returncode != 1 or 'wrong-input game' not in refused.stdout:
        sys.exit(f'--prepare with no game: {refused.returncode}\n{refused.stdout}{refused.stderr}')
    node = folder / 'toolchain/node' / ('node.exe' if os.name == 'nt' else 'node')
    for script in ('build_pack.js', 'build_menu.js'):
        subprocess.run([node, '--check', folder / 'tools/hnk' / script], check=True)
    subprocess.run([python, '-c', 'import numpy; print("NumPy", numpy.__version__)'], check=True)
    program = make_program(folder, python, data)
    made = [p for p in (data / 'work').rglob('*.lib')] if (data / 'work').exists() else []
    if made:
        sys.exit(f'zig built libraries, which takes players minutes: {made}')
    print(f'{program.name}: {program.stat().st_size / 1e6:.0f} MB')
    if os.name == 'nt':  # GitHub's Windows has no OpenGL 3.3: it only has to say so
        ran = run([program, '--config', data / 'game/game.toml', '--help'], timeout=60)
        if ran.returncode not in (0, 1, 2):
            sys.exit(f'what it made does not run: {ran.returncode} {ran.stderr}')
    else:
        offered = json.loads((ROOT / 'recomplauncher.json').read_text(encoding='utf-8'))
        choices = next(s for s in offered['settings'] if s['id'] == 'filter')['choices'][1:]
        names = [c['set']['video/filter'].strip('"') for c in choices]
        # GitHub's computers have no graphics card: these two take a quarter of an hour
        starts([start, '--play', '--data', data], data, [n for n in names if n not in ('crt_royale', 'crt_guest')])
    print('the download works')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve())
