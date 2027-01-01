"""A stand-in for the arcade program, so that everything compiles, links and starts where there is no game (GitHub): stub.py

Every routine of it returns at once. Refuses to touch a real one.
"""

from __future__ import annotations

import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RETURN = bytes.fromhex('0b000900')  # rts, nop


def main() -> None:
    cartridge = tomllib.loads((ROOT / 'game' / 'cartridge.toml').read_text(encoding='utf-8'))
    game = tomllib.loads((ROOT / 'game' / 'game.toml').read_text(encoding='utf-8'))
    size = find(cartridge, 'payload_size') or find(cartridge, 'size')
    name = find(game, 'id') or find(cartridge, 'id')
    target = ROOT / 'local' / 'extracted' / f'{name}_payload.bin'
    if target.exists():
        sys.exit(f'{target} is there already')
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(RETURN * (size // len(RETURN)))
    print(f'{target}: {size} bytes of nothing')


def find(table: dict, key: str):
    """The first value of that name, however deep."""
    for name, value in table.items():
        if name == key:
            return value
    return next((found for value in table.values() if isinstance(value, dict) and (found := find(value, key))), None)


if __name__ == '__main__':
    main()
