"""Draws docs/images/banner.png and packaging/icon.png: the Big Dipper, the seven stars of the north, and the star beside it. Nothing of the
game is in them. Needs Pillow and NumPy, and a heavy font: banner.py FONT.ttf"""

from __future__ import annotations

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


def icon() -> None:
    """The stars alone, in a square with round corners."""
    whole = stars(down=46).crop((32 * BIG, 0, 392 * BIG, HIGH * BIG)).resize((1024, 1024), Image.Resampling.LANCZOS)
    shape = Image.new('L', whole.size)
    ImageDraw.Draw(shape).rounded_rectangle((0, 0, 1023, 1023), 200, fill=255)
    whole.putalpha(shape)
    whole.resize((256, 256), Image.Resampling.LANCZOS).save(Path(__file__).with_name('icon.png'), optimize=True)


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
