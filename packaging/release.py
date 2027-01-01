"""Put a download together, with everything it needs to make the game: release.py SYSTEM VERSION OUT

release.py SYSTEM --zig OUT only fetches the compiler, for engine.py. What that made has to be in engine/.

Runs on GitHub (.github/workflows/ci.yml). Nothing from the game is in it, nor can be: check_clean.py ran before.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import os
import platform
import re
import shutil
import stat
import struct
import subprocess
import sys
import tarfile
import time
import urllib.request
import zipfile
from pathlib import Path, PurePosixPath

ROOT = Path(__file__).resolve().parent.parent
CACHE = ROOT / "build/downloads"
OURS = (
    "setup.py",
    "recomplauncher.json",
    "engine",
    "tools",
    "framework",
    "game",
    "LICENSE",
    "THIRD_PARTY_NOTICES.md",
    "notices",
    "README.md",
)

ZIG, PYTHON, NUMPY, NODE, LIBRASHADER = "0.17.1", "3.13.18+20261215", "2.5.4", "24.22.2", "0.12.0"
SHADERS = "3f4b8a3570d77de3f954effe053f62e855350885"  # of libretro/slang-shaders
PYPI = "https://files.pythonhosted.org/packages/"
PARTS = {  # system: zig, Python, NumPy, Node.js, librashader: name and SHA-256
    "windows-x64": (
        ("x86_64-windows", "b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e"),
        ("x86_64-pc-windows-msvc", "8eeb270d51cc9cd544cb6c314719f170b251859b61016ec7915494d016ef5932"),
        ("90/8c/140a40398a66b4471211be1affdb6ed24c486d581bd28d07b7f2fcb69540", "win_amd64", "8b4d2fd2d34e5f8c9235ee787de5631a37a28402b15cb80814df973d2be54129"),
        ("win-x64.zip", "ca1bff5d8ead13c9f2ea404a176db46bd430704d5b5113734049fa365e7799e2"),
        ("x86_64-windows", "521fe0f364bfa705883f9e99fb1733a3a24f0f403bcc5591b6b78f6cff289183"),
    ),
    "linux-x64": (
        ("x86_64-linux", "3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a"),
        ("x86_64-unknown-linux-gnu", "ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7"),
        ("da/24/3bd070f3269dc609d8f26b2643f62ef91bb415841c0b294805aaf7fe06da", "manylinux_2_27_x86_64.manylinux_2_28_x86_64", "6ffa07666f8da0eef81d149934a626d0d95fbd6838432a33e66245423a9062c0"),
        ("linux-x64.tar.xz", "48cc0e21e048790e54c0cf5749c2725005313d652651c40b7a21feb9697aaf75"),
        None,
    ),
    "macos-arm64": (
        ("aarch64-macos", "75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d"),
        ("aarch64-apple-darwin", "d48c41b0e03bb060c3a87e18b00e4b1947671fb0286fa6c9066e1637f40c82c8"),
        ("83/8c/b0ea9477fb1f0d4484bbc5cba21678cc9969704d8d7f3f158d1db35f8e14", "macosx_11_0_arm64", "7415db95818b39ec475a5eea54d9e3b6bc83e3912158e46da3438cdce399804d"),
        ("darwin-arm64.tar.xz", "1f5ac075be50bed4780ea3be19a007fda95ea4d527d28d76d0b91de47d915115"),
        ("aarch64-macos", "49808004a4904f6a99e0231092dcfdfe52b7b61f68430a4c9f1e165749c4c90e"),
    ),
    "macos-x64": (
        ("x86_64-macos", "9af07b20319fbd0c92ee46ad23e81d6a782b1aaea2cfb8dcbff35f1d2c7ddbb7"),
        ("x86_64-apple-darwin", "f42a1c210e73a27dcbecb5bafc0ef6733b5d9f2606c73fc714ecef3e3428cfc0"),
        ("67/14/1c3ee0118a8fce08565a5d8482631608426a33af10a01077fada5dc7c119", "macosx_10_13_x86_64", "2377da2dd3ba2c1200956acbab2a358c83b8e1f8531191672d1cd6ad83250d53"),
        ("darwin-x64.tar.xz", "6965578fd823e72c1b5387f5ab84cb25368f886e02eb8779e6f0fce6b91c27b7"),
        None,
    ),
}
APPIMAGE = "https://github.com/AppImage/"
APPIMAGE_SHA = {
    "appimagetool-x86_64.AppImage": "e8c1169c4af66c3184d7ee110713d4be04befe671fa358e2c1591ee840553b03",
    "appimagetool-aarch64.AppImage": "d6a061996de690434996c2a523eafedd0a23780aaf02d69ce364537e71607e94",
    "runtime-x86_64": "617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46",
    "runtime-aarch64": "9a72a744d221576c9347ec074243acc5c3c7568896b12714e0e82e9f0bf47900",
}


def download(url: str, sha256: str = "", headers: dict[str, str] | None = None) -> bytes:
    CACHE.mkdir(parents=True, exist_ok=True)
    kept = CACHE / hashlib.sha256(url.encode()).hexdigest()
    if not kept.exists():
        for wait in (5, 20, 60, 0):  # servers can be busy
            try:
                with urllib.request.urlopen(urllib.request.Request(url, headers=headers or {}), timeout=120) as answer:
                    kept.write_bytes(answer.read())
                break
            except OSError as problem:
                print(f"{url}: {problem}", flush=True)
                if not wait:
                    raise
                time.sleep(wait)
    data = kept.read_bytes()
    if sha256 and hashlib.sha256(data).hexdigest() != sha256:
        kept.unlink()
        sys.exit(f"{url} is not what it was")
    return data


def github_file(repository: str, commit: str, path: str) -> bytes:
    """With GitHub's token when there is one: raw.githubusercontent.com turns its own computers away when it is busy."""
    if token := os.environ.get("GITHUB_TOKEN"):
        headers = {"Authorization": f"Bearer {token}", "Accept": "application/vnd.github.raw+json"}
        return download(f"https://api.github.com/repos/{repository}/contents/{path}?ref={commit}", headers=headers)
    return download(f"https://raw.githubusercontent.com/{repository}/{commit}/{path}")


def unpack(data: bytes, out: Path, inside: str = "") -> None:
    """A zip or tar, or one folder in it; its only top folder goes away."""
    new = out.with_name(out.name + ".new")
    shutil.rmtree(new, ignore_errors=True)
    if data[:2] == b"PK":
        zipfile.ZipFile(io.BytesIO(data)).extractall(new)
    else:
        with tarfile.open(fileobj=io.BytesIO(data)) as tar:
            tar.extractall(new, filter="tar")
    top = list(new.iterdir())
    source = top[0] if len(top) == 1 and top[0].is_dir() and not inside else new / inside
    out.parent.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(out, ignore_errors=True)
    shutil.move(source, out)
    shutil.rmtree(new, ignore_errors=True)


def put_zig(system: str, out: Path) -> None:
    (name, sha), *_ = PARTS[system]
    unpack(
        download(f"https://ziglang.org/download/{ZIG}/zig-{name}-{ZIG}.{'zip' if 'windows' in name else 'tar.xz'}", sha), out
    )
    machine, kind = name.split("-")
    kept = {
        "windows": ("any-windows-any",),
        "linux": ("any-linux-any", "generic-glibc"),
        "macos": ("any-darwin-any", "any-macos-any"),
    }[kind]
    short = {"x86_64": ("x86_64", "x86"), "aarch64": ("aarch64",)}[machine]
    for folder in (out / "lib/libc/include").iterdir():
        mine = folder.name.startswith(short) and re.search(
            {"windows": "windows", "linux": "linux-(gnu|any)", "macos": "macos|darwin"}[kind], folder.name
        )
        if folder.name not in kept and not mine:
            shutil.rmtree(folder)
    shutil.rmtree(out / "doc", ignore_errors=True)


def put_python(system: str, out: Path) -> None:
    _, (name, sha), (place, wheel, wheel_sha), *_ = PARTS[system]
    release = PYTHON.split("+")[1]
    url = "https://github.com/astral-sh/python-build-standalone/releases/download/"
    unpack(download(f"{url}{release}/cpython-{PYTHON.replace('+', '%2B')}-{name}-install_only_stripped.tar.gz", sha), out)
    library = out / "Lib" if "windows" in system else next((out / "lib").glob("python3.*"))
    zipfile.ZipFile(io.BytesIO(download(f"{PYPI}{place}/numpy-{NUMPY}-cp313-cp313-{wheel}.whl", wheel_sha))).extractall(
        library / "site-packages"
    )
    for name in ("test", "idlelib", "tkinter", "ensurepip", "turtledemo", "lib2to3", "site-packages/pip", "site-packages/numpy/tests"):
        shutil.rmtree(library / name, ignore_errors=True)
    for name in ("include", "libs", "tcl", "share", "Scripts"):
        shutil.rmtree(out / name, ignore_errors=True)
    for left in [*out.glob("lib/tcl*"), *out.glob("lib/tk*"), *out.glob("lib/itcl*"), *out.glob("lib/thread*")]:
        shutil.rmtree(left, ignore_errors=True)


def put_shaders(out: Path) -> None:
    """The presets that the settings offer, and what they refer to."""
    wanted = re.findall(r'"([\w/.-]+\.slangp)"', (ROOT / "framework/render/include/dream/render/video_options.h").read_text(encoding="utf-8"))
    seen: set[str] = set()
    while wanted:
        name = wanted.pop()
        if name in seen:
            continue
        seen.add(name)
        ours = ROOT / "packaging/shaders" / name  # Retro Crisis' presets, which are not among RetroArch's
        data = ours.read_bytes() if ours.exists() else github_file("libretro/slang-shaders", SHADERS, name)
        (out / name).parent.mkdir(parents=True, exist_ok=True)
        (out / name).write_bytes(data)
        if not name.endswith((".slangp", ".slang", ".h", ".inc", ".params")):
            continue
        text = data.decode("utf-8", errors="replace")
        found = re.findall(r'^\s*#(?:include|reference)\s+"([^"]+)"', text, re.M)
        if name.endswith(".slangp"):
            found += re.findall(r'^\s*shader\d+\s*=\s*"?([^"\s]+)"?', text, re.M)
            for list_of in re.findall(r'^\s*textures\s*=\s*"?([^"\n]+)"?', text, re.M):
                found += [
                    p
                    for t in list_of.strip().split(";")
                    for p in re.findall(rf'^\s*{re.escape(t)}\s*=\s*"?([^"\s]+)"?', text, re.M)
                ]
        for path in found:
            parts: list[str] = []
            for part in (PurePosixPath(name).parent / path).parts:
                parts = parts[:-1] if part == ".." else [*parts, part]
            wanted.append("/".join(parts))
    print(f"{len(seen)} files of shaders")


def put_node(system: str, out: Path) -> None:
    """The program alone: the disc's pictures are read with it."""
    name, sha = PARTS[system][3]
    new = out.with_name("node.whole")
    unpack(download(f"https://nodejs.org/dist/v{NODE}/node-v{NODE}-{name}", sha), new)
    out.mkdir(parents=True)
    program = new / ("node.exe" if system.startswith("windows") else "bin/node")
    shutil.copy2(program, out)
    shutil.copy2(new / "LICENSE", out)
    shutil.rmtree(new)


def put_filters(system: str, out: Path, built: Path | None) -> None:
    if built:
        shutil.copytree(built, out)
        put_shaders(out / "shaders")
        return
    if not PARTS[system][4]:
        sys.exit("--filters is needed")
    name, sha = PARTS[system][4]
    release = f"https://github.com/SnowflakePowered/librashader/releases/download/librashader-v{LIBRASHADER}"
    new = out / "librashader"
    unpack(download(f"{release}/librashader-{name}-v{LIBRASHADER}-optimized.zip", sha), new)
    ending = ".dll" if "windows" in system else ".dylib"
    library = next(p for p in new.rglob("*") if p.suffix == ending)
    shutil.copy2(library, out / f"librashader{ending}")
    (out / "licenses").mkdir()
    for text in ("LICENSE.md", "LICENSE-GPL.md"):  # not in their zip
        data = github_file("SnowflakePowered/librashader", f"librashader-v{LIBRASHADER}", text)
        (out / "licenses" / text).write_bytes(data)
    shutil.rmtree(new)
    put_shaders(out / "shaders")


def put_starter(system: str, out: Path, zig: Path) -> None:
    if system.startswith("windows"):
        source, target = ROOT / "packaging/start.c", out / "HokutoRecomp.exe"
        flags = ["-target", "x86_64-windows-gnu", "-O2", "-s", "-municode", "-Wl,--subsystem,windows"]
        subprocess.run([str(zig / "zig.exe"), "cc", *flags, str(source), "-o", str(target)], check=True)
        return
    if system.startswith("macos"):
        return  # in mac_app
    target = out / "HokutoRecomp"
    shutil.copy2(ROOT / "packaging/start.sh", target)
    target.chmod(0o755)


def appimage(folder: Path, result: Path) -> None:
    """One file for Linux. A launcher unpacks it; run by itself it keeps its files in ~/.local/share."""
    machine = platform.machine()
    (folder / "HokutoRecomp").rename(folder / "AppRun")
    entry = ("Type=Application", "Name=Fist of the North Star Recomp", "Exec=AppRun", "Icon=hokuto", "Categories=Game;", "Terminal=false")
    (folder / "hokuto.desktop").write_text("\n".join(("[Desktop Entry]", *entry)) + "\n")
    shutil.copy2(ROOT / "packaging/icon.png", folder / "hokuto.png")
    names = {f"appimagetool-{machine}.AppImage": "appimagetool", f"runtime-{machine}": "type2-runtime"}
    for name, project in names.items():
        (CACHE / name).write_bytes(download(f"{APPIMAGE}{project}/releases/download/continuous/{name}", APPIMAGE_SHA[name]))
        (CACHE / name).chmod(0o755)
    tool, runtime = (str(CACHE / name) for name in names)
    settings = {**os.environ, "APPIMAGE_EXTRACT_AND_RUN": "1", "ARCH": machine}
    subprocess.run([tool, "--no-appstream", "--runtime-file", runtime, str(folder), str(result)], check=True, env=settings)


INFO = """<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Fist of the North Star Recomp</string>
<key>CFBundleIdentifier</key><string>io.github.gallaux.hokuto-no-ken-recomp</string>
<key>CFBundleExecutable</key><string>HokutoRecomp</string>
<key>CFBundleIconFile</key><string>icon</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>{version}</string>
<key>CFBundleVersion</key><string>{version}</string>
<key>LSMinimumSystemVersion</key><string>13.3</string>
<key>LSUIElement</key><true/>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
"""


def mac_app(folder: Path, version: str) -> None:
    """All of it into HokutoRecomp.app, with recomplauncher.json beside it, where launchers read it. (LSUIElement: the game
    itself has the place in the Dock, not this, which only starts it.)"""
    inside = folder.with_name("inside")
    shutil.rmtree(inside, ignore_errors=True)
    folder.rename(inside)
    app = folder / "HokutoRecomp.app"
    (app / "Contents/MacOS").mkdir(parents=True)
    resources = app / "Contents/Resources"
    inside.rename(resources)
    (resources / "recomplauncher.json").rename(folder / "recomplauncher.json")
    (app / "Contents/Info.plist").write_text(INFO.format(version=version.removeprefix("v")))
    picture = (ROOT / "packaging/icon.png").read_bytes()  # ic08: a PNG of 256 x 256
    entry = b"ic08" + struct.pack(">I", len(picture) + 8) + picture
    (resources / "icon.icns").write_bytes(b"icns" + struct.pack(">I", len(entry) + 8) + entry)
    program = app / "Contents/MacOS/HokutoRecomp"
    source = ROOT / "packaging/start_mac.c"
    subprocess.run(["cc", "-O2", "-mmacosx-version-min=13.3", str(source), "-o", str(program)], check=True)
    subprocess.run(["codesign", "--force", "--sign", "-", str(app)], check=True)  # no name behind it, but unbroken


def zipped(folder: Path, result: Path, inside: str) -> None:
    """With the links and the rights to run that zipfile leaves out."""
    with zipfile.ZipFile(result, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for path in sorted(folder.rglob("*")):
            name = inside + path.relative_to(folder).as_posix()
            if path.is_symlink():
                about = zipfile.ZipInfo(name)
                about.create_system = 3
                about.external_attr = (stat.S_IFLNK | 0o777) << 16
                out.writestr(about, os.readlink(path))
            elif path.is_file():
                out.write(path, name)


def main(system: str, version: str, out: Path, filters: Path | None) -> None:
    name = f"HokutoRecomp-{version}-{system}"
    folder, tools = out / name, out / name / "toolchain"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    for ours in OURS:
        source = ROOT / ours
        if source.is_dir():
            shutil.copytree(source, folder / ours, ignore=shutil.ignore_patterns("__pycache__", "tests"))
        else:
            shutil.copy2(source, folder / ours)
    (folder / "VERSION").write_text(version + "\n")
    put_zig(system, tools / "zig")
    put_python(system, tools / "python")
    put_node(system, tools / "node")
    put_filters(system, tools / "filters", filters)
    put_starter(system, folder, tools / "zig")
    if system.startswith("linux"):
        result = out / f"{name}.AppImage"
        appimage(folder, result)
    else:
        result = out / f"{name}.zip"
        if system.startswith("macos"):
            mac_app(folder, version)
        zipped(folder, result, "" if system.startswith("macos") else f"{name}/")
    print(f"{result}: {result.stat().st_size / 1e6:.0f} MB")


if __name__ == "__main__":
    options = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    options.add_argument("system", choices=PARTS)
    options.add_argument("version", nargs="?")
    options.add_argument("out", nargs="?", type=Path)
    options.add_argument("--zig", type=Path)
    options.add_argument("--filters", type=Path, help="what filters.sh made (Linux and Intel Macs)")
    given = options.parse_args()
    if given.zig:
        put_zig(given.system, given.zig.resolve())
    else:
        main(given.system, given.version, given.out.resolve(), given.filters)
