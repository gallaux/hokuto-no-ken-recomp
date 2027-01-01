"""Build our part of the program with zig, for the downloads: engine.py ZIG OUT [--sdl FOLDER]

On GitHub, around the stand-in of tools/hnk/stub.py: nothing of the game is in it. A player's computer then only has to translate and
compile the game itself (tools/compile.py). OUT gets the objects, the translator, and how.json, which says how to compile and link.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shlex
import shutil
import stat
import struct
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'engine'
WINDOWS, MAC = os.name == 'nt', sys.platform == 'darwin'
OBJECTS = {'.obj', '.o', '.a', '.lib', '.dylib', '.res'}


def target() -> str:
    machine = {'amd64': 'x86_64', 'x86_64': 'x86_64', 'arm64': 'aarch64', 'aarch64': 'aarch64'}[platform.machine().lower()]
    return f'{machine}-' + ('windows-gnu' if WINDOWS else 'macos.13.3' if MAC else 'linux-gnu.2.35')


def resource(kind: int, name: int, data: bytes) -> bytes:
    ids = struct.pack('<4H', 0xFFFF, kind, 0xFFFF, name)
    entry = struct.pack('<2I', len(data), 32) + ids + struct.pack('<I2H2I', 0, 0x1030 if data else 0, 0, 0, 0) + data
    return entry + bytes(-len(entry) % 4)


def icon(path: Path) -> None:
    """Windows' icon, packaging/icon.ico, as a .res file."""
    data = (ROOT / 'packaging' / 'icon.ico').read_bytes()
    count = struct.unpack_from('<H', data, 4)[0]
    pictures, group = b'', data[:6]
    for i in range(count):
        entry = data[6 + 16 * i : 22 + 16 * i]
        size, at = struct.unpack_from('<2I', entry, 8)
        pictures += resource(3, i + 1, data[at : at + size])
        group += entry[:12] + struct.pack('<H', i + 1)
    path.write_bytes(resource(0, 0, b'') + pictures + resource(14, 1, group))


def wrapper(zig: Path, tool: str) -> Path:
    """CMake wants one program for each of these."""
    BUILD.mkdir(parents=True, exist_ok=True)
    path = BUILD / (f'{tool}.cmd' if WINDOWS else tool)
    path.write_text(f'@"{zig}" {tool} %*\n' if WINDOWS else f'#!/bin/sh\nexec "{zig}" {tool} "$@"\n')
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return path


def mac_compiler(zig: Path, tool: str) -> Path:
    """zig, without the folder of Apple's headers that CMake insists on: zig has its own, and a player's Mac may have none."""
    path = BUILD / 'tools' / tool
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"""#!/bin/sh
skip=
for word do
    shift
    if [ -n "$skip" ]; then skip=; continue; fi
    case $word in
        -isysroot | -arch) skip=1 ;;
        -mmacosx-version-min=*) ;;
        *) set -- "$@" "$word" ;;
    esac
done
exec "{zig}" {tool} "$@"
""")
    path.chmod(0o755)
    return path


def configure(zig: Path, sdl: Path) -> None:
    flags = f'-target {target()} -fno-sanitize=all -w'
    # math.h of a Mac asks for one half of float.h, which zig's copy takes for the whole: read both halves first
    first = ' -include __float_float.h -include __float_infinity_nan.h' if MAC else ''
    crc = tomllib.loads((ROOT / 'game' / 'cartridge.toml').read_text(encoding='utf-8'))['payload_crc32']
    options = ['RENDERER=ON', 'NETPLAY=ON', 'RUNTIME_INTERPRETER=ON', 'WIN32_GUI=ON', 'BUILD_TESTS=OFF', 'WERROR=OFF']
    command = ['cmake', '-S', ROOT, '-B', BUILD, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', *(f'-DDREAM_{o}' for o in options),
               '-DAW_FRAMEWORK_DLL=OFF', f'-DAW_MINGW_WIN7={"ON" if WINDOWS else "OFF"}', f'-DAW_PAYLOAD_CRC32={crc}',
               f'-DCMAKE_C_FLAGS={flags}', f'-DCMAKE_CXX_FLAGS={flags}{first}', f'-DCMAKE_PREFIX_PATH={sdl.as_posix()}',
               f'-DCMAKE_AR={wrapper(zig, "ar").as_posix()}', f'-DCMAKE_RANLIB={wrapper(zig, "ranlib").as_posix()}']
    if WINDOWS:
        command.append(f'-DCMAKE_RC_COMPILER={wrapper(zig, "rc").as_posix()}')
    compilers = {'CC': f'{zig.as_posix()} cc', 'CXX': f'{zig.as_posix()} c++'}
    if MAC:
        compilers = {'CC': str(mac_compiler(zig, 'cc')), 'CXX': str(mac_compiler(zig, 'c++'))}
    subprocess.run(command, check=True, env={**os.environ, **compilers})


def words(text: str) -> list[str]:
    return [w.strip('"') for w in re.findall(r'(?:[^\s"]|"[^"]*")+', text)] if WINDOWS else shlex.split(text)


def commands() -> tuple[list[str], list[str]]:
    """How CMake compiles a part of the game, and how it links."""
    made = subprocess.run(['ninja', '-C', BUILD, '-t', 'commands', 'hnk_boot'], capture_output=True, text=True, check=True).stdout.splitlines()
    one = next(line for line in made if 'hnk_part_00.cpp' in line and ' -c ' in line)
    last = next(line for line in reversed(made) if 'aw_translated' in line and 'aw_boot_entry' in line and ' -o ' in line)
    link = next(part for part in last.split(' && ') if 'aw_boot_entry' in part)
    return words(one), words(link)


def compiler_end(command: list[str]) -> int:
    return next(i for i, word in enumerate(command) if word == 'c++' or word.endswith('/c++')) + 1


def compile_flags(command: list[str]) -> list[str]:
    kept, skip = [], False
    for word in command[compiler_end(command):]:
        if skip or word in ('-o', '-c', '-MT', '-MF', '-isystem'):
            skip = not skip
        elif word == '-target' or word.startswith(('-D', '-O', '-f', '-std', '-w')) or word == target():
            kept.append(word)
    return [*kept, '-g0', *(f'-I{{root}}/{folder}' for folder in ('framework/runtime/include', 'framework/log/include'))]


def put(path: Path, out: Path, done: dict[Path, str]) -> str:
    path = path if path.is_absolute() else BUILD / path
    if path not in done:
        name = path.name if 'SDL3' in path.name else f'{len(done):03}-{path.name}'
        if '.so' in path.name:  # by the name that the program will look for
            name = 'libSDL3.so.0'
        shutil.copy2(path, out / name)
        done[path] = f'{{engine}}/{name}'
    return done[path]


def link_words(command: list[str], out: Path) -> list[str]:
    """The same command, with our files from where they will be."""
    kept: list[str] = ['c++']
    done: dict[Path, str] = {}
    rest = iter(command[compiler_end(command):])
    for word in rest:
        if word == '-o':
            next(rest)
            kept += ['-o', '{program}']
        elif 'aw_translated' in word:
            kept += [] if '{translated}' in kept else ['{translated}']
        elif word.startswith(('-Wl,-rpath', '-Wl,--out-implib', '-Wl,--major-image', '-Wl,--dependency-file')):
            continue
        elif not word.startswith('-') and (Path(word).suffix in OBJECTS or '.so' in word):
            kept.append(put(Path(word), out, done))
        else:
            kept.append(word)
    return [*kept, '-s', *([] if WINDOWS else ['-Wl,-rpath,' + ('@loader_path' if MAC else '$ORIGIN')])]


def windows_link(zig: Path, link: list[str], out: Path) -> list[str]:
    """zig makes the C and C++ libraries at its first use: minutes, and version 0.17.1 can stop for ever while doing so. With what it made
    here, and its own command for the linker, a player's computer only has to link."""
    icon(out / 'icon.res')
    cache = BUILD / 'cache'
    translated = [str(p) for p in (BUILD / 'game').rglob('aw_translated.dir/**/*.obj')]
    program = BUILD / 'try.exe'
    command = [str(zig)]
    for word in link:
        command += translated if word == '{translated}' else [word.replace('{engine}', str(out)).replace('{program}', str(program))]
    answers = BUILD / 'try.txt'
    answers.write_text('\n'.join('"' + w.replace('\\', '\\\\') + '"' for w in command[2:]))
    places = {'ZIG_GLOBAL_CACHE_DIR': str(cache), 'ZIG_LOCAL_CACHE_DIR': str(cache), 'ZIG_VERBOSE_LINK': '1'}
    for _ in range(4):  # each goes on where the last one stopped
        try:
            done = subprocess.run([*command[:2], f'@{answers}'], capture_output=True, text=True, timeout=300, env={**os.environ, **places})
            break
        except subprocess.TimeoutExpired:
            print('zig stopped: again', flush=True)
    else:
        sys.exit('zig does not get its libraries made')
    line = next((text for text in done.stderr.splitlines() if text.startswith('lld-link')), '')
    if done.returncode or not line:
        sys.exit(f'linking failed\n{done.stderr[-4000:]}')
    kept, used, was_translated = [], {}, {Path(t).resolve() for t in translated}
    for word in words(line)[1:]:
        path = Path(word)
        if word.upper().startswith(('-OUT:', '-PDB:', '-DEBUG', '-IMPLIB:', '-LIBPATH:')):
            kept += ['-OUT:{program}'] if word.upper().startswith('-OUT:') else []
        elif word.startswith('-'):
            kept.append(word)
        elif path.resolve() in was_translated:
            kept += [] if '{translated}' in kept else ['{translated}']
        elif out in path.resolve().parents:
            kept.append(f'{{engine}}/{path.name}')
        else:
            name = used.setdefault(path, f'zig-{len(used):02}-{path.name}')
            shutil.copy2(path, out / name)
            kept.append(f'{{engine}}/{name}')
    # No console; and one operation of the game nests deep enough to need some 5 MB of stack.
    kept = [word for word in kept if not word.startswith(('-STACK:', '-SUBSYSTEM:', '-ERRORLIMIT:'))]
    return ['lld-link', *kept, '-STACK:67108864', '-SUBSYSTEM:windows,6.0', '-ENTRY:mainCRTStartup', '{engine}/icon.res']


def main() -> None:
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument('zig', type=Path)
    options.add_argument('out', type=Path)
    options.add_argument('--sdl', type=Path, required=True, help='SDL3: the folder with its cmake/ or lib/')
    given = options.parse_args()
    zig, out = given.zig.resolve(), given.out.resolve()
    os.environ.setdefault('ZIG_GLOBAL_CACHE_DIR', str(ROOT / 'build' / 'zig'))
    os.environ.setdefault('ZIG_LOCAL_CACHE_DIR', str(ROOT / 'build' / 'zig'))
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    configure(zig, given.sdl.resolve())
    subprocess.run(['cmake', '--build', BUILD, '--target', 'hnk_boot', '--parallel', str(os.cpu_count())], check=True)
    one, last = commands()
    link = link_words(last, out)
    if WINDOWS:
        link = windows_link(zig, link, out)
        shutil.copy2(BUILD / 'game' / 'SDL3.dll', out)
    shutil.copy2(BUILD / 'translator' / ('dream-translate.exe' if WINDOWS else 'dream-translate'), out)
    (out / 'how.json').write_text(json.dumps({'compile': compile_flags(one), 'link': link}, indent=1))
    print(f'{out}: {sum(p.stat().st_size for p in out.iterdir()) / 1e6:.0f} MB')


if __name__ == '__main__':
    main()
