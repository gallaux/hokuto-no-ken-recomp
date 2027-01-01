"""wakabayashy's English translation of the PS2 game, laid over a Japanese disc without writing a new one.

https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English
The patch is the author's work and is not part of this project: players download it, or let the setup do it.
Only its data is read. The scripts inside the archive are never run.
"""
import hashlib, json, urllib.request, zipfile
from pathlib import Path

URL = "https://github.com/wakabayashy/Hokuto-No-Ken-PS2-English/releases/download/v1.0-rc1/HNK_ENGLISH_RC01.zip"
NAME, SIZE = "HNK_ENGLISH_RC01.zip", 42647201
SHA256 = "b5adcf5e267f21f273438d494e9f600b0bce9bc3e7003f34a7c766ad2086114c"
# The parts the patch replaces, as the Japanese disc has them: hash of their hashes, in the patch's order.
ORIGINAL = "1cfb902240c4eb27c58bf47d1a3ec2c59e68b6045850e0f4b4b4898939c49bc6"
ARCHIVE = 1942589 * 2048  # DATA/HK_B.BIN on the disc


class PatchError(Exception):
    pass


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def download(to: Path) -> Path:
    """Fetches the patch from its author's release page."""
    print(f"downloading {URL}", flush=True)
    with urllib.request.urlopen(URL, timeout=60) as r:
        data = r.read(SIZE + 1)
    if sha(data) != SHA256:
        raise PatchError("the downloaded patch is not the version this port knows")
    to.write_bytes(data)
    return to


class Patch:
    def __init__(self, path: Path):
        if sha(path.read_bytes()) != SHA256:
            raise PatchError(f"{path.name} is not the patch this port knows ({NAME}, from {URL})")
        with zipfile.ZipFile(path) as z:
            manifest = json.loads(z.read("MANIFEST_R26.json"))
            self.data = z.read("R26_DONNEES.bin")
            edits, narrator = json.loads(z.read("EXE_R50.json")), z.read("NARRATOR_R50.bin")
        self.parts = [r for r in manifest["resources"] if r["kind"] == "archive"]
        program = next(r for r in manifest["resources"] if r["kind"] == "exe")
        b = bytearray(self.data[program["payload_offset"]:program["payload_offset"] + program["length"]])
        for e in edits["edits"]:
            old, new = bytes.fromhex(e["old"]), bytes.fromhex(e["new"])
            if b[e["offset"]:e["offset"] + len(old)] != old:
                raise PatchError("the patch's program does not fit together")
            b[e["offset"]:e["offset"] + len(old)] = new
        self.program = bytes(b) + narrator
        if sha(self.program) != edits["new_sha256"]:
            raise PatchError("the patch's program does not fit together")

    def already_on(self, iso: Path) -> bool:
        """True for a disc that has the patch, False for one it can go on."""
        with iso.open("rb") as f:
            def current(r):
                f.seek(ARCHIVE + r["offset"])
                return sha(f.read(r["length"]))
            found = [current(r) for r in self.parts]
        if all(h == r["new_sha256"] for h, r in zip(found, self.parts)):
            return True
        if sha("".join(found).encode()) != ORIGINAL:  # the patch replaces these whole, so English is right anyway
            print("warning: not the original Japanese disc this was tested with; Japanese menus may be wrong")
        return False

    def unpack(self, folder: Path) -> Path:
        """Writes the parts build_menu.js reads."""
        folder.mkdir()
        (folder / "data.bin").write_bytes(self.data)
        (folder / "data.json").write_text(json.dumps([[r["offset"], r["payload_offset"], r["length"]] for r in self.parts]))
        (folder / "program.elf").write_bytes(self.program)
        return folder
