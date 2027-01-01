"""Draws docs/images/banner.png, packaging/icon.png and icon.ico: the Big Dipper, the seven stars of the north, and the star beside it. Nothing of the
game is in them. Needs Pillow and NumPy, and a heavy font: banner.py FONT.ttf"""

from __future__ import annotations

import io
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

WIDE, HIGH = 1280, 360
OUT = Path(__file__).resolve().parents[1] / 'docs' / 'images' / 'banner.png'
# Alkaid, Mizar, Alioth, Megrez, Phecda, Merak, Dubhe, as they stand in the sky
DIPPER = [(58, 96), (128, 84), (176, 104), (232, 124), (252, 186), (356, 196), (366, 122)]
LINES = [(0, 1), (1, 2), (2, 3), (3, 4), (4, 5), (5, 6), (6, 3)]
OMEN = (142, 64)  # Alcor: who sees it will die before the year is over
BIG = 2  # drawn larger, for smooth edges


def sky() -> Image.Image:
    dice = np.random.default_rng(7)
    y, x = np.mgrid[0 : HIGH * BIG, 0 : WIDE * BIG] / BIG
    glow = np.exp(-(((x - 230) / 330) ** 2 + ((y - 140) / 170) ** 2))
    dust = Image.fromarray(dice.integers(0, 255, (12, 40), dtype=np.uint8)).resize((WIDE * BIG, HIGH * BIG), Image.Resampling.BICUBIC)
    cloud = np.asarray(dust.filter(ImageFilter.GaussianBlur(40))) / 255
    base = np.stack([6 + 16 * glow + 20 * cloud, 9 + 34 * glow + 12 * cloud, 24 + 92 * glow + 34 * cloud], axis=-1)
    small = np.zeros(base.shape[:2])
    for _ in range(520):
        small[dice.integers(0, HIGH * BIG), dice.integers(0, WIDE * BIG)] = dice.uniform(80, 255)
    points = np.asarray(Image.fromarray(small.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))).astype(float) * 3.2
    return Image.fromarray(np.clip(base + points[..., None], 0, 255).astype(np.uint8))


def shine(picture: Image.Image, at: tuple[int, int], size: float, colour: tuple[int, int, int]) -> Image.Image:
    y, x = np.mgrid[0 : HIGH * BIG, 0 : WIDE * BIG] / BIG
    dx, dy = x - at[0], y - at[1]
    far = np.hypot(dx, dy)
    light = np.exp(-((far / (size * 0.42)) ** 2)) * 1.6 + 0.5 * np.exp(-far / (size * 1.5))
    light += 0.9 * np.exp(-np.abs(dx) / (size * 2.6)) * np.exp(-((dy / 1.1) ** 2)) + 0.9 * np.exp(-np.abs(dy) / (size * 2.6)) * np.exp(-((dx / 1.1) ** 2))
    return Image.fromarray(np.clip(np.asarray(picture) + light[..., None] * np.array(colour), 0, 255).astype(np.uint8))


def stars(down: int = 0) -> Image.Image:
    picture = sky()
    draw = ImageDraw.Draw(picture, 'RGBA')
    at = [(x, y + down) for x, y in DIPPER]
    for a, b in LINES:
        draw.line([c * BIG for c in (*at[a], *at[b])], fill=(150, 190, 255, 90), width=3)
    for star in at:
        picture = shine(picture, star, 9, (190, 215, 255))
    return shine(picture, (OMEN[0], OMEN[1] + down), 5, (255, 70, 50))


def small(size: int) -> Image.Image:
    """The stars in a square with round corners, leaning to fill it. Each size is drawn for itself: the smaller, the bolder."""
    more = 2048 // size
    n = size * more
    y, x = np.mgrid[0:n, 0:n] / n
    glow = np.exp(-(((x - 0.45) / 0.5) ** 2 + ((y - 0.5) / 0.42) ** 2))
    ground = np.stack([6 + 22 * glow, 10 + 44 * glow, 30 + 130 * glow], axis=-1)
    lean = np.radians(24)
    points = np.array([*DIPPER, OMEN], float) - (212, 138)
    points = points @ np.array([[np.cos(lean), np.sin(lean)], [-np.sin(lean), np.cos(lean)]]) / 366 + 0.5
    bold = max(1.0, (48 / size) ** 0.75)
    picture = Image.fromarray(np.clip(ground, 0, 255).astype(np.uint8))
    draw = ImageDraw.Draw(picture, 'RGBA')
    at = [tuple(p * n) for p in points]
    for a, b in LINES:
        draw.line([*at[a], *at[b]], fill=(150, 190, 255, 120 if size > 32 else 150), width=round(0.009 * bold * n))
    light = np.zeros((n, n, 3))
    for k, (px, py) in enumerate(points):
        omen = k == len(DIPPER)
        colour = np.array((255, 62, 44) if omen else (205, 224, 255))
        width = (0.021 if omen else 0.027) * bold
        dx, dy = x - px, y - py
        far = np.hypot(dx, dy)
        star = 1.7 * np.exp(-((far / width) ** 4))
        if size >= 48:
            star += 0.45 * np.exp(-far / (width * 1.5))
            star += 0.9 * np.exp(-np.abs(dx) / (width * 2.4)) * np.exp(-((dy / (width * 0.16)) ** 2))
            star += 0.9 * np.exp(-np.abs(dy) / (width * 2.4)) * np.exp(-((dx / (width * 0.16)) ** 2))
        light += star[..., None] * colour
    picture = Image.fromarray(np.clip(np.asarray(picture) + light, 0, 255).astype(np.uint8))
    shape = Image.new('L', (n, n))
    ImageDraw.Draw(shape).rounded_rectangle((0, 0, n - 1, n - 1), 0.19 * n, fill=255)
    picture.putalpha(shape)
    return picture.resize((size, size), Image.Resampling.LANCZOS)


def icon() -> None:
    """icon.png for Linux and the Mac, icon.ico with all its sizes for Windows."""
    sizes = [small(n) for n in (256, 128, 64, 48, 32, 24, 16)]
    here = Path(__file__)
    sizes[0].save(here.with_name('icon.png'), optimize=True)
    files = []
    for picture in sizes:
        made = io.BytesIO()
        picture.save(made, 'PNG', optimize=True)
        files.append((picture.width, made.getvalue()))
    at, table = 6 + 16 * len(files), b''
    for size, data in files:
        table += struct.pack('<4B2H2I', size % 256, size % 256, 0, 0, 1, 32, len(data), at)
        at += len(data)
    here.with_name('icon.ico').write_bytes(struct.pack('<3H', 0, 1, len(files)) + table + b''.join(data for _, data in files))


def main() -> None:
    icon()
    picture = stars()

    def text(words: str, size: int, at: tuple[int, int], top: tuple, bottom: tuple, space: int = 0) -> None:
        font = ImageFont.truetype(sys.argv[1], size * BIG)
        mask = Image.new('L', picture.size)
        pen, x = ImageDraw.Draw(mask), at[0] * BIG
        for letter in words:
            pen.text((x, at[1] * BIG), letter, font=font, fill=255)
            x += pen.textlength(letter, font=font) + space * BIG
        box = mask.getbbox()
        shade = np.zeros((*mask.size[::-1], 3), np.uint8)
        way = np.clip((np.arange(mask.size[1]) - box[1]) / (box[3] - box[1]), 0, 1)[:, None]
        shade[:] = (np.array(top) * (1 - way) + np.array(bottom) * way)[:, None, :]
        picture.paste((0, 0, 0), (0, 0), mask.filter(ImageFilter.GaussianBlur(9)).point(lambda v: min(255, v * 2)))
        picture.paste(Image.fromarray(shade), (0, 0), mask)

    text('FIST OF THE', 86, (440, 42), (255, 255, 255), (120, 170, 250))
    text('NORTH STAR', 124, (440, 128), (255, 255, 255), (70, 130, 245))
    text('RECOMP', 44, (444, 276), (255, 120, 80), (215, 30, 25), space=22)
    picture.resize((WIDE, HIGH), Image.Resampling.LANCZOS).quantize(255, dither=Image.Dither.FLOYDSTEINBERG).save(OUT, optimize=True)
    print(OUT, OUT.stat().st_size // 1024, 'KB')


if __name__ == '__main__':
    main()
