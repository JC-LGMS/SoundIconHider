# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Génère assets/appicon.png et src/SoundIconHider.ico (aucune dépendance hors Pillow)."""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]


def gradient(size):
    grad = Image.new("RGB", (size, size))
    px = grad.load()
    for y in range(size):
        for x in range(size):
            t = (x + y) / (2 * size - 2)
            px[x, y] = (
                round(30 + (109 - 30) * t),
                round(58 + (40 - 58) * t),
                round(138 + (217 - 138) * t),
            )
    return grad


def render(size, preview=False):
    """Dessine l'icône à 'size' px (coordonnées normalisées sur 1024)."""
    k = size * 4 / 1024  # suréchantillonnage x4 puis réduction
    work = size * 4
    grad = gradient(work)
    mask = Image.new("L", (work, work), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (0, 0, work - 1, work - 1), radius=round(220 * k), fill=255
    )
    img = Image.new("RGBA", (work, work), (0, 0, 0, 0))
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)

    # Aux petites tailles, on simplifie : haut-parleur plus grand et barre
    # rouge sans contour blanc pour rester lisible.
    small = size <= 24
    scale = 1.15 if small else 1.0

    def pt(x, y):
        return (round((512 + (x - 512) * scale) * k), round((512 + (y - 512) * scale) * k))

    d.polygon(
        [pt(300, 410), pt(430, 410), pt(600, 260), pt(600, 764), pt(430, 614), pt(300, 614)],
        fill=(255, 255, 255, 255),
    )

    p1, p2 = (250, 774), (774, 250)
    passes = ((84, (239, 68, 68, 255)),) if small else (
        (130, (255, 255, 255, 255)),
        (72, (239, 68, 68, 255)),
    )
    for width, color in passes:
        w = max(2, round(width * k))
        d.line([pt(*p1), pt(*p2)], fill=color, width=w)
        r = w // 2
        for x, y in (pt(*p1), pt(*p2)):
            d.ellipse((x - r, y - r, x + r, y + r), fill=color)

    if preview:
        return img
    return img.resize((size, size), Image.Resampling.LANCZOS)


def main():
    big = render(1024)
    big.save(ROOT / "assets" / "appicon.png")

    rendered = [render(s) for s in SIZES]
    rendered[-1].save(
        ROOT / "src" / "SoundIconHider.ico",
        format="ICO",
        sizes=[(s, s) for s in SIZES],
        append_images=rendered[:-1],
    )
    print("OK", ROOT / "assets" / "appicon.png", ROOT / "src" / "SoundIconHider.ico")


if __name__ == "__main__":
    main()
