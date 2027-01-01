"""Lists the fighters' pictures that nothing in the arcade game shows. Results: docs/hidden-content.md.
usage: python tools/hnk/hidden_content.py [--roms local/rom] [--program local/extracted/hnk_payload.bin]

A picture counts as used when a move script shows an animation frame that has it, or when a table in the
program has it as the pose of somebody who is being hit. Needs the files tools/prepare.py makes of your
own cartridge.
"""
import argparse
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tools')]
import awdec  # noqa: E402
from awtool.cartridge import load_cartridge  # noqa: E402

NAMES = ['Ken', 'Raoh', 'Toki', 'Jagi', 'Shin', 'Rei', 'Juda', 'Souther', 'Mr. Heart', 'Mamiya']
ARCHIVE, FIGHTERS_END = 0x1002800, 0x2a8b800  # in the decrypted cartridge; the second counts from the first
LOADED_AT, DATA, DATA_END = 0x8c010000, 0x8c12c000, 0x8c15a000
SHOW, PICTURE = 0x32, 2  # a script's command (animation, frame, time, mode); a part of a frame
ENDS = (6, 7, 9, 0x1b, 0x1d)


def words(b, at, n):
    return struct.unpack_from(f'<{n}I', b, at)


def animations(b, at):
    """The pictures of every frame of every animation in an ANMH file."""
    out = []
    for k in range(words(b, at + 12, 1)[0]):
        count, _, size, table = words(b, at + 20 + 20 * k, 4)
        starts, frames = words(b, at + table, count) if count else (), []
        for i, start in enumerate(starts):
            p = at + table + start + 12
            end, pictures = at + table + (starts[i + 1] if i + 1 < count else size), []
            while p + 4 <= end:
                kind, length = struct.unpack_from('<hh', b, p)
                if kind <= 0 or length < 4:
                    break
                if kind == PICTURE:
                    pictures.append(struct.unpack_from('<h', b, p + 4)[0])
                p += length
            frames.append(pictures)
        out.append(frames)
    return out


def shown(b, at):
    """(animation, frame) of every SHOW command in a SCRT file."""
    size, first = words(b, at + 4, 1)[0], words(b, at + 12, 1)[0]
    p, end, out = at + first, at + size, set()
    while p + 4 <= end:
        op, length = struct.unpack_from('<HH', b, p)
        if length < 4 or length % 4 or p + length > end:
            p += 4
            continue
        if op == SHOW and length == 20:
            out.add(struct.unpack_from('<2i', b, p + 4))
        p += length
    return out


def poses(b):
    """Victims' poses in the program: (picture, x, y). By fighter where a list of ten says whose they are, and the
    others, which could be anybody's."""
    def pose(a):
        n, x, y = struct.unpack_from('<iff', b, a - LOADED_AT)
        fits = all(v == 0 or (1 <= abs(v) < 2000 and v == int(v)) for v in (x, y))
        return n if 0 <= n < 600 and fits and (x or y) else None

    own, known = {name: set() for name in NAMES}, set()
    for a in range(DATA, DATA_END - 40, 4):
        at = words(b, a - LOADED_AT, 10)
        if all(DATA <= x < DATA_END and x % 4 == 0 and pose(x) is not None for x in at) and len(set(at)) >= 8:
            for name, p in zip(NAMES, at):
                end = min([x for x in at if x > p] + [p + 480])
                while p < end and pose(p) is not None:
                    own[name].add(pose(p))
                    known.add(p)
                    p += 12
    for step in (12, 24):  # a row of ten, one each
        for a in range(DATA, DATA_END - 10 * step, 4):
            row = [pose(a + step * k) for k in range(10)]
            if None not in row:
                for k, name in enumerate(NAMES):
                    own[name].add(row[k])
                    known.add(a + step * k)
    loose = {pose(a) for a in range(DATA, DATA_END, 4) if a not in known and pose(a) is not None}
    return own, loose


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--roms', type=Path, default=ROOT / 'local' / 'rom')
    p.add_argument('--program', type=Path, default=ROOT / 'local' / 'extracted' / 'hnk_payload.bin')
    a = p.parse_args()
    cart = load_cartridge(ROOT / 'game' / 'cartridge.toml')
    image = bytearray(b'\xff' * 0x8000000)
    for chip in cart['chips']:
        image[chip['offset']:chip['offset'] + chip['size']] = (a.roms / chip['name']).read_bytes()
    data = bytes(awdec.AWCipher(cart['key']).decrypt_bytes(bytes(image)))[ARCHIVE:ARCHIVE + FIGHTERS_END]
    own, loose = poses(a.program.read_bytes())

    files = [(at, data[at:at + 4]) for at in range(0, len(data), 2048) if data[at:at + 4] in (b'TEXH', b'ANMH', b'SCRT')]
    names, total, left = iter(NAMES), 0, 0
    for i, (script, kind) in enumerate(files):
        if kind != b'SCRT':
            continue
        last = {k: at for at, k in files[:i]}
        count = words(data, last[b'TEXH'] + 12, 1)[0]
        name = next(names, None)
        if name is None:
            break
        frames, seen = animations(data, last[b'ANMH']), shown(data, script)
        used = {n for m, f in seen if m < len(frames) and f < len(frames[m]) for n in frames[m][f]}
        rest = [n for n in range(count) if n not in used | own[name]]
        sure = [n for n in rest if n not in loose]
        total += count
        left += len(sure)
        print(f'{name}: {len(sure)} of {count}: {sure}', f'   perhaps: {sorted(set(rest) - set(sure))}' if len(rest) > len(sure) else '')
    print(f'{left} of {total}')


if __name__ == '__main__':
    main()
