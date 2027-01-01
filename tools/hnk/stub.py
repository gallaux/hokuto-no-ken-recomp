"""A stand-in for the arcade program, so that everything compiles, links and starts where there is no game (GitHub): stub.py

It calls every routine that this port replaces, each of which returns at once, and then waits for ever. Refuses to touch a real one.
Its cartridge is empty.
"""

from __future__ import annotations

import re
import struct
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RETURN = struct.pack('<2H', 0x000B, 0x0009)  # rts, nop
WAIT = struct.pack('<2H', 0xAFFE, 0x0009)  # bra to itself, nop


def call(address: int) -> bytes:
    """mov.l <address>,r3; jsr @r3; nop; bra over the address; nop; nop"""
    return struct.pack('<6HI', 0xD302, 0x430B, 0x0009, 0xA003, 0x0009, 0x0009, address)


def main() -> None:
    cartridge = tomllib.loads((ROOT / 'game' / 'cartridge.toml').read_text(encoding='utf-8'))
    game = tomllib.loads((ROOT / 'game' / 'game.toml').read_text(encoding='utf-8'))
    replaced = re.findall(r'^NATIVE_OVERRIDE\((0x[0-9a-f]+)', (ROOT / 'game' / 'native' / 'overrides.def').read_text(encoding='utf-8'), re.M)
    size = cartridge['payload_size']
    target = (ROOT / 'game' / game['binary']['path']).resolve()
    if target.exists():
        sys.exit(f'{target} is there already')
    start = b''.join(call(int(a, 16)) for a in replaced) + WAIT
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(start + RETURN * ((size - len(start)) // len(RETURN)))
    chips = (ROOT / 'game' / game['atomiswave']['cart']).resolve()
    chips.mkdir(parents=True, exist_ok=True)
    for chip in cartridge['chips']:
        with open(chips / chip['name'], 'wb') as file:
            file.truncate(chip['size'])  # empty, and no room taken on the disk
    print(f'{target}: {len(replaced)} routines that do nothing')


if __name__ == '__main__':
    main()
