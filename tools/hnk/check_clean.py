"""Fail if a file that git would publish could hold something of the game: pieces of the arcade program or of the PS2 disc,
translated code, or a kind of file that does not belong here. check_clean.py [--no-game]

--no-game: without comparing with the game, where there is none (GitHub)
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / 'local'
PIECE = 48  # bytes in a row that are no coincidence
LARGEST = 1_500_000
LARGEST_CLIP = 5_000_000
IMAGES = ROOT / 'docs' / 'images'
THIRD_PARTY = ('third_party/', 'notices/')
NEVER = {'.iso', '.cue', '.chd', '.zip', '.7z', '.pak', '.wav', '.ppm', '.bmp', '.adx', '.elf', '.state', '.exe', '.dll', '.aot', '.obj', '.lib', '.rep'}
BINARY = {'.bin', '.jpg', '.png', '.ico'}
TRANSLATED = re.compile(r'static void fn_[0-9a-f]{8}__resume|\bfn_8c[0-9a-f]{6}\(c, m\)')


def published() -> list[Path]:
    out = subprocess.run(['git', 'ls-files', '-co', '--exclude-standard', '-z'], cwd=ROOT, capture_output=True, check=True).stdout
    return [ROOT / name for name in out.decode().split('\0') if name and (ROOT / name).is_file()]


def pieces(data: bytes, step: int) -> set[bytes]:
    found = (data[i : i + PIECE] for i in range(0, len(data) - PIECE, step))
    return {p for p in found if len(set(p)) > 12}  # not filling


def game_pieces() -> set[bytes]:
    """What the game is made of, cut into pieces: any longer stretch of it holds at least one of them whole."""
    found: set[bytes] = set()
    for folder in ('extracted', 'rom', 'ps2'):
        for path in sorted((GAME / folder).rglob('*')) if (GAME / folder).is_dir() else ():
            if path.is_file() and path.suffix not in {'.zip', '.pak'} and path.stat().st_size < 64 << 20:
                found |= pieces(path.read_bytes(), PIECE)
    return found


def hex_bytes(text: str) -> bytes:
    """Long tables of hexadecimal numbers, as the bytes they stand for, low byte first."""
    out = bytearray()
    for digits in re.findall(r'\b0x([0-9a-fA-F]{2}|[0-9a-fA-F]{4}|[0-9a-fA-F]{8})\b', text):
        out += bytes.fromhex(digits)[::-1]
    return bytes(out)


def problem(path: Path, game: set[bytes]) -> str | None:
    name = path.relative_to(ROOT).as_posix()
    if path.suffix.lower() in NEVER:
        return 'this kind of file does not belong here'
    data = path.read_bytes()
    if len(data) > (LARGEST_CLIP if path.suffix == '.webp' else LARGEST):
        return 'too large'
    if path.suffix in {'.jpg', '.webp'}:
        return None if path.parent == IMAGES else 'pictures belong in docs/images'
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        text = None
        if path.suffix not in BINARY and not name.startswith(THIRD_PARTY):
            return 'neither text nor a known kind of file'
    if text and TRANSLATED.search(text) and path != Path(__file__).resolve() and not name.startswith(('translator/', 'tools/')):
        return 'looks like translated code of the game'
    for what in (data, hex_bytes(text) if text else b''):
        if game and any(what[i : i + PIECE] in game for i in range(len(what) - PIECE)):
            return 'holds a piece of the game'
    return None


def main() -> None:
    game = set() if '--no-game' in sys.argv else game_pieces()
    if not game and '--no-game' not in sys.argv:
        sys.exit('local/ holds no game to compare with (or --no-game)')
    files = published()
    wrong = [f'{p.relative_to(ROOT).as_posix()}: {what}' for p in files if (what := problem(p, game))]
    print('\n'.join(wrong) or f'clean: {len(files)} files, nothing of the game in them')
    sys.exit(bool(wrong))


if __name__ == '__main__':
    main()
