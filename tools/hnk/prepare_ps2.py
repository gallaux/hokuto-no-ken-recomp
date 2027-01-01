"""One-time setup: builds local/ps2/{art,music,menu}.pak from your own PS2 disc and arcade cartridge.

Usage: python tools/hnk/prepare_ps2.py --iso "<Hokuto no Ken PS2 disc>.iso" [--patch HNK_ENGLISH_RC01.zip | --download-patch]

One disc is enough. The original Japanese disc with the English patch gives both languages; the patch is found by
itself when it lies next to the disc. A disc that is already patched works alone, with English PS2 menus only.
Needs NumPy and Node.js, and the cartridge chips already placed by tools/prepare.py.
"""
import argparse
import hashlib
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from awtool.cartridge import load_cartridge  # noqa: E402
import awdec  # noqa: E402
import english_patch  # noqa: E402

# Sector, size and MD5 of the disc's index file, which pins the layout everything else relies on.
INDEX = (1942585, 6688, "951dff3aa8ca8c72bd09dfe430f71160")


def decrypt(cart: dict, roms: Path, out: Path) -> None:
    image = bytearray(b"\xff" * 0x8000000)
    for chip in cart["chips"]:
        image[chip["offset"]:chip["offset"] + chip["size"]] = (roms / chip["name"]).read_bytes()
    out.write_bytes(awdec.AWCipher(cart["key"]).decrypt_bytes(bytes(image)))


UNKNOWN = "this is not a Hokuto no Ken PS2 disc (SLPM-66660, Japanese or fan-translated) this port knows"


class WrongDisc(Exception):
    pass


def is_known(iso: Path) -> bool:
    with iso.open("rb") as f:
        f.seek(INDEX[0] * 2048)
        return hashlib.md5(f.read(INDEX[1])).hexdigest() == INDEX[2]


def make(iso: Path, english: Path | None, roms: Path, out: Path, node: str = "node") -> None:
    """Writes the three .pak files. `english` is the translation's zip."""
    if not is_known(iso):
        raise WrongDisc(UNKNOWN)
    patch = english_patch.Patch(english) if english else None
    if patch and patch.already_on(iso):
        print("this disc is already in English: its PS2 menus will have no Japanese")
        patch = None
    if not english:
        print(f"no English patch given: PS2 menus keep the disc's own language. It is at {english_patch.URL}")
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        cart = Path(tmp) / "cart.bin"
        decrypt(load_cartridge(ROOT / "game" / "cartridge.toml"), roms, cart)
        here = Path(__file__).parent
        folder = [str(patch.unpack(Path(tmp) / "english"))] if patch else []
        # Three programs that do not need each other.
        commands = [[node, str(here / "build_pack.js"), str(cart), str(iso), str(out / "art.pak")],
                    [node, str(here / "build_menu.js"), str(out / "menu.pak"), str(iso), *folder],
                    [sys.executable, "-B", str(here / "build_music.py"), str(cart), str(iso), str(out / "music.pak")]]
        running = [subprocess.Popen(c) for c in commands]
        failed = [c[1] for c, r in zip(commands, running) if r.wait()]
        if failed:
            raise RuntimeError(f"failed: {', '.join(Path(f).name for f in failed)}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--iso", required=True, type=Path)
    english = ap.add_mutually_exclusive_group()
    english.add_argument("--patch", type=Path, help=f"wakabayashy's English patch, {english_patch.NAME}")
    english.add_argument("--download-patch", action="store_true", help="get the patch from its author's page and keep it next to the disc")
    ap.add_argument("--roms", type=Path, default=ROOT / "local" / "rom")
    ap.add_argument("--out", type=Path, default=ROOT / "local" / "ps2")
    a = ap.parse_args()
    if not a.iso.is_file():
        ap.error(f"there is no file {a.iso}")
    if not shutil.which("node"):
        ap.error("Node.js is needed for this step: https://nodejs.org")
    beside = a.iso.resolve().parent / english_patch.NAME
    try:
        if a.download_patch and not beside.is_file():
            english_patch.download(beside)
        make(a.iso, a.patch or (beside if beside.is_file() else None), a.roms, a.out)
    except (WrongDisc, english_patch.PatchError, OSError, RuntimeError) as e:
        ap.error(str(e))
    return 0


if __name__ == "__main__":
    sys.exit(main())
