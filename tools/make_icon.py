# SPDX-FileCopyrightText: 2026 Jean-Cyril Poiraud <jclgms@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later
"""Génère assets/appicon.png et src/TraySlim.ico (aucune dépendance hors Pillow)."""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]

GRADIENT_START = (37, 99, 235)    # bleu
GRADIENT_END = (109, 40, 217)     # violet
WHITE = (255, 255, 255, 255)
ACCENT = (249, 115, 22, 255)      # point orange du bouton compact


def gradient(size):
    grad = Image.new("RGB", (size, size))
    px = grad.load()
    for y in range(size):
        for x in range(size):
            t = (x * 0.42 + y * 0.58) / (size - 1)
            px[x, y] = tuple(
                round(GRADIENT_START[i] + (GRADIENT_END[i] - GRADIENT_START[i]) * t)
                for i in range(3)
            )
    return grad


def render(size, preview=False):
    """Dessine l'icône à 'size' px (coordonnées normalisées sur 1024)."""
    k = size * 4 / 1024  # suréchantillonnage x4 puis réduction
    work = size * 4
    grad = gradient(work)
    mask = Image.new("L", (work, work), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (0, 0, work - 1, work - 1), radius=round(230 * k), fill=255
    )
    img = Image.new("RGBA", (work, work), (0, 0, 0, 0))
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)

    # Aux petites tailles, on agrandit légèrement le glyphe pour rester lisible.
    scale = 1.12 if size <= 24 else 1.0

    def sx(value):
        return round((512 + (value - 512) * scale) * k)

    def sy(value):
        return round((512 + (value - 512) * scale) * k)

    def box(x0, y0, x1, y1):
        return (sx(x0), sy(y0), sx(x1), sy(y1))

    def radius(value):
        return round(value * scale * k)

    # Barre des tâches / zone de notification.
    d.rounded_rectangle(box(150, 676, 874, 782), radius=radius(53), fill=WHITE)
    # Trois boutons d'applications qui se réduisent de gauche à droite.
    d.rounded_rectangle(box(178, 330, 438, 600), radius=radius(64), fill=WHITE)
    d.rounded_rectangle(box(476, 360, 660, 600), radius=radius(62), fill=WHITE)
    d.rounded_rectangle(box(700, 410, 846, 600), radius=radius(60), fill=WHITE)
    # Point orange dans le bouton compact (icône seule).
    cx, cy, r = 773, 505, 34
    d.ellipse(box(cx - r, cy - r, cx + r, cy + r), fill=ACCENT)

    if preview:
        return img
    return img.resize((size, size), Image.Resampling.LANCZOS)


def main():
    big = render(1024)
    big.save(ROOT / "assets" / "appicon.png")

    rendered = [render(s) for s in SIZES]
    rendered[-1].save(
        ROOT / "src" / "TraySlim.ico",
        format="ICO",
        sizes=[(s, s) for s in SIZES],
        append_images=rendered[:-1],
    )
    print("OK", ROOT / "assets" / "appicon.png", ROOT / "src" / "TraySlim.ico")


if __name__ == "__main__":
    main()
