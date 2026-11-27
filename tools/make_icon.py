#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates the app icon in assets/images/: ntfyzero.png (256 px, store), ntfyzero_100.png and
ntfyzero_80.png (launcher).

The bell is the Phosphor "bell" fill glyph from assets/fonts/Phosphor-Fill.ttf (MIT).
Needs Pillow: nix-shell -p python3Packages.pillow --run 'python3 tools/make_icon.py'
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT = ROOT / "assets" / "fonts" / "Phosphor-Fill.ttf"
OUT = ROOT / "assets" / "images"

SIZE = 1024  # drawn large, then downscaled for clean edges
BELL = chr(0xE0CE)  # Phosphor "bell"
BG_TOP = (30, 36, 48)
BG_BOTTOM = (14, 15, 20)
ACCENT = (99, 226, 183)  # theme kPrimary (dark)
BADGE = (242, 201, 125)  # theme kWarning (dark)


def gradient(size, top, bottom):
    image = Image.new("RGB", (size, size))
    draw = ImageDraw.Draw(image)
    for y in range(size):
        t = y / (size - 1)
        draw.line([(0, y), (size, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    return image


def make_icon():
    icon = gradient(SIZE, BG_TOP, BG_BOTTOM).convert("RGBA")

    # Bell, centred by its ink bounds, with a soft glow behind it.
    font = ImageFont.truetype(str(FONT), int(SIZE * 0.58))
    left, top, right, bottom = font.getbbox(BELL)
    x = (SIZE - (right - left)) / 2 - left
    y = (SIZE - (bottom - top)) / 2 - top + SIZE * 0.02

    glow = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    ImageDraw.Draw(glow).text((x, y), BELL, font=font, fill=ACCENT + (150,))
    icon.alpha_composite(glow.filter(ImageFilter.GaussianBlur(SIZE * 0.045)))

    bell = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    ImageDraw.Draw(bell).text((x, y), BELL, font=font, fill=ACCENT + (255,))
    icon.alpha_composite(bell)

    # Unread badge at the top right of the bell.
    radius = SIZE * 0.085
    cx, cy = SIZE * 0.70, SIZE * 0.27
    badge = ImageDraw.Draw(icon)
    ring = radius + SIZE * 0.025
    badge.ellipse([cx - ring, cy - ring, cx + ring, cy + ring], fill=BG_TOP + (255,))
    badge.ellipse([cx - radius, cy - radius, cx + radius, cy + radius], fill=BADGE + (255,))
    return icon.convert("RGB")


def main():
    icon = make_icon()
    for name, size in (("ntfyzero.png", 256), ("ntfyzero_100.png", 100), ("ntfyzero_80.png", 80)):
        icon.resize((size, size), Image.LANCZOS).save(OUT / name, optimize=True)
        print(f"wrote {OUT / name}")


if __name__ == "__main__":
    main()
