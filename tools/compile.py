"""Compile the translated game with zig and link it with our part, which the download brings ready made (packaging/engine.py).

Only setup.py uses this. Developers have build.bat and build.sh.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENGINE = ROOT / 'engine'
WINDOWS = os.name == 'nt'
NAME = 'hnk'
PARTS = 48  # small enough to need little memory each: the largest takes some 600 MB


def zig() -> str:
    return str(ROOT / 'toolchain' / 'zig' / ('zig.exe' if WINDOWS else 'zig'))


def run(command: list[str]) -> None:
    done = subprocess.run(command, capture_output=True, text=True, errors='replace')
    if done.returncode:
        raise RuntimeError(f'{Path(command[0]).name} {command[-1]}\n{done.stdout[-500:]}{done.stderr[-2500:]}')


def translate(config: Path, out: Path) -> None:
    translator = ENGINE / ('dream-translate.exe' if WINDOWS else 'dream-translate')
    run([sys.executable, '-B', str(ROOT / 'tools' / 'translate.py'), '--translator', str(translator), '--config', str(config), '--id', NAME,
         '--out', str(out), '--parts', str(PARTS), '--hle-defs', str(ROOT / 'game' / 'native' / 'overrides.def'), '--hle-namespace', 'hnk::native'])
    (out / f'{NAME}.cpp').unlink()  # the parts hold it all


def workers() -> int:
    """All processors, but no more than the memory is good for."""
    count = os.cpu_count() or 2
    try:
        memory = os.sysconf('SC_PAGE_SIZE') * os.sysconf('SC_PHYS_PAGES')
    except (AttributeError, ValueError, OSError):
        memory = windows_memory() if WINDOWS else 8 << 30
    return max(1, min(count, int(memory / (1 << 30)) - 2))


def windows_memory() -> int:
    import ctypes

    kilobytes = ctypes.c_ulonglong()
    ctypes.windll.kernel32.GetPhysicallyInstalledSystemMemory(ctypes.byref(kilobytes))
    return kilobytes.value * 1024 or 8 << 30


def build(translated: Path, objects: Path, program: Path, progress: Callable[[float], None]) -> None:
    how = json.loads((ENGINE / 'how.json').read_text(encoding='utf-8'))
    shutil.rmtree(objects, ignore_errors=True)
    objects.mkdir(parents=True)
    sources = sorted(translated.glob('*.cpp'), key=lambda p: -p.stat().st_size)
    results = [objects / f'{s.stem}.o' for s in sources]
    flags = [f.replace('{root}', ROOT.as_posix()) for f in how['compile']]
    total, done = sum(s.stat().st_size for s in sources), 0
    with ThreadPoolExecutor(workers()) as pool:
        jobs = {pool.submit(run, [zig(), 'c++', *flags, '-c', '-o', str(r), str(s)]): s for s, r in zip(sources, results)}
        try:
            for job in as_completed(jobs):
                job.result()
                done += jobs[job].stat().st_size
                progress(0.95 * done / total)
        except BaseException:
            pool.shutdown(cancel_futures=True)
            raise
    link = []
    for word in how['link']:
        if word == '{translated}':
            link += map(str, results)
        else:
            link.append(word.replace('{engine}', str(ENGINE)).replace('{program}', str(program)))
    program.parent.mkdir(parents=True, exist_ok=True)
    answers = objects / 'link.txt'  # longer than Windows lets a command be
    answers.write_text('\n'.join('"' + word.replace('\\', '\\\\').replace('"', '\\"') + '"' for word in link[1:]), encoding='utf-8')
    run([zig(), link[0], f'@{answers}'])
