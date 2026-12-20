#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws SweetCandy's artwork into assets/.

    python3 tools/art/draw_art.py [OUT_DIR] [ONLY]   (default: the repository's assets/)

Everything here is original: the app icon (a striped wrapped candy on a soft
pink tile, bold enough to read at 16 px) and small sweets for decoration (a
wrapped candy and a heart candy, a lollipop with a black bow, and a banner of
treats with sprinkles). The style is clean: pastel pink and white shapes with
soft black ink outlines and white highlights. See brush.py for how the ink
lines are made. Requires shapely.
"""
import math
import sys
from pathlib import Path

from shapely.affinity import rotate
from shapely.geometry import LineString, Polygon

from brush import Brush
from pencil import ellipse, heart, rounded_rect

# ---- paint box: pastel pink, white and soft black (matches qml/Theme.qml)
INK = "#231a20"          # outlines and the bow: soft black, never pure
PINK = "#f59bbd"         # candy stripes
PINK_DEEP = "#e06f9a"    # shadows on pink
PINK_PALE = "#f7abc8"    # wrappers
WHITE = "#ffffff"
CREAM = "#fff7fa"        # the white parts of a candy, a touch warm
SPRINKLES = ("#f59bbd", "#231a20", "#f7b6cf", "#e06f9a")


class Clean(Brush):
    """Ink lines without the pencil pass or pigment grain: crisp and modern."""
    sketchy = False
    grainy = False


class IconBrush(Clean):
    wscale = 2.1


def _turn(shape, deg, origin):
    return rotate(shape, deg, origin=origin) if deg else shape


def _pt(cx, cy, x, y, deg):
    a = math.radians(deg)
    return (cx + x * math.cos(a) - y * math.sin(a), cy + x * math.sin(a) + y * math.cos(a))


def stripes(body, cx, cy, r, deg, every=0.62, width=0.3):
    """Diagonal bands across a round shape, clipped to it."""
    out = None
    k = -3
    while k <= 3:
        band = LineString([_pt(cx, cy, k * every * r - 2 * r, -2 * r, deg + 35),
                           _pt(cx, cy, k * every * r + 2 * r, 2 * r, deg + 35)]).buffer(width * r / 2, cap_style=2)
        out = band if out is None else out.union(band)
        k += 1
    return out.intersection(body)


# ---------------------------------------------------------------- parts
def wrapped_candy(sk, cx, cy, r, deg=0.0, lw=1.2, light=True):
    """A round candy with pleated wrapper ends, pink and white stripes."""
    body = _turn(ellipse(cx, cy, r, r * 0.84), deg, (cx, cy))
    for side in (-1, 1):
        # the wrapper fans out from the twist, with a zigzag outer edge
        pts = [(side * 0.78 * r, -0.26 * r), (side * 1.18 * r, -0.12 * r), (side * 1.82 * r, -0.74 * r),
               (side * 1.66 * r, -0.36 * r), (side * 1.86 * r, 0.0), (side * 1.66 * r, 0.36 * r),
               (side * 1.82 * r, 0.74 * r), (side * 1.18 * r, 0.12 * r), (side * 0.78 * r, 0.26 * r)]
        wrap = _poly([_pt(cx, cy, x, y, deg) for x, y in pts])
        sk.fill(wrap, PINK_PALE)
        sk.ink_shape(wrap, INK, lw * 0.85, strokes=1, heavy=0.3, tremor=0.04)
        for y in (-0.4, 0.4):   # pleats
            sk.ink([_pt(cx, cy, side * 1.24 * r, y * 0.2 * r, deg), _pt(cx, cy, side * 1.6 * r, y * r, deg)],
                   INK, lw * 0.45, taper=(1, 3), tips=(0.6, 0.2), smooth=False, tremor=0.02)
    sk.fill(body, CREAM)
    sk.fill(stripes(body, cx, cy, r, deg), PINK)
    sk.shade(body, PINK_DEEP, -r * 0.16, -r * 0.2, 0.35, wander=0.2, soft=False)
    sk.ink_shape(body, INK, lw, strokes=2, heavy=0.4, tremor=0.08)
    if light:
        sk.fill(_turn(ellipse(cx - r * 0.38, cy - r * 0.36, r * 0.28, r * 0.14, -30), deg, (cx, cy)), WHITE, 0.9)


def _poly(pts):
    return Polygon(pts).buffer(0)


def lollipop(sk, cx, cy, r, stick_deg=110.0, lw=1.2, bow=True):
    """A swirled lollipop on a white stick, with a little black bow."""
    end = (cx + 1.9 * r * math.cos(math.radians(stick_deg)), cy + 1.9 * r * math.sin(math.radians(stick_deg)))
    stick = LineString([(cx, cy), end]).buffer(0.13 * r, cap_style=1)
    sk.fill(stick, CREAM)
    sk.ink_shape(stick, INK, lw * 0.8, strokes=1, heavy=0.3, tremor=0.05)
    disc = ellipse(cx, cy, r, r)
    sk.fill(disc, CREAM)
    # an Archimedean swirl from the centre out, as one pink band
    pts = []
    turns = 2.6
    for i in range(160):
        t = i / 159
        a = t * turns * 2 * math.pi
        rr = 0.06 * r + t * 0.98 * r
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    swirl = LineString(pts).buffer(0.17 * r, cap_style=1).intersection(disc)
    sk.fill(swirl, PINK)
    sk.shade(disc, PINK_DEEP, -r * 0.14, -r * 0.18, 0.3, wander=0.2, soft=False)
    sk.ink_shape(disc, INK, lw, strokes=2, heavy=0.4, tremor=0.08)
    sk.fill(ellipse(cx - r * 0.4, cy - r * 0.42, r * 0.24, r * 0.12, -40), WHITE, 0.9)
    if bow:
        bx = cx + 1.2 * r * math.cos(math.radians(stick_deg))
        by = cy + 1.2 * r * math.sin(math.radians(stick_deg))
        tie(sk, bx, by, 0.3 * r, stick_deg - 90, lw)


def tie(sk, x, y, s, deg, lw):
    """A small soft-black ribbon bow."""
    for side in (-1, 1):
        loop = _poly([_pt(x, y, a, b, deg) for a, b in
                      [(0, 0), (side * 0.5 * s, -0.55 * s), (side * 1.05 * s, -0.5 * s), (side * 1.1 * s, 0.1 * s),
                       (side * 0.6 * s, 0.45 * s)]]).buffer(0.08 * s)
        sk.fill(loop, INK)
        tail = _poly([_pt(x, y, a, b, deg) for a, b in
                      [(side * 0.1 * s, 0.1 * s), (side * 0.55 * s, 1.0 * s), (side * 0.3 * s, 1.1 * s),
                       (side * 0.02 * s, 0.25 * s)]])
        sk.fill(tail, INK)
        sk.fill(ellipse(*_pt(x, y, side * 0.62 * s, -0.22 * s, deg), 0.18 * s, 0.07 * s, deg - side * 25),
                WHITE, 0.55)
    sk.fill(ellipse(x, y, 0.24 * s, 0.22 * s), INK)


def heart_candy(sk, cx, cy, size, deg=0.0, lw=1.0):
    h = heart(cx, cy, size, deg)
    sk.fill(h, PINK)
    sk.shade(h, PINK_DEEP, -size * 0.08, -size * 0.1, 0.35, wander=0.2, soft=False)
    sk.ink_shape(h, INK, lw, strokes=1, heavy=0.35, tremor=0.06)
    sk.fill(ellipse(cx - size * 0.22, cy - size * 0.18, size * 0.1, size * 0.05, -35 + deg), WHITE, 0.9)


def sprinkle(sk, x, y, length, deg, color, lw=0.6):
    s = rotate(rounded_rect(x - length / 2, y - length * 0.16, length, length * 0.32, length * 0.16), deg, origin=(x, y))
    sk.fill(s, color)


def sparkle(sk, x, y, s, color=INK, lw=0.9):
    """A four-point twinkle."""
    star = _poly([(x, y - s), (x + 0.22 * s, y - 0.22 * s), (x + s, y), (x + 0.22 * s, y + 0.22 * s),
                  (x, y + s), (x - 0.22 * s, y + 0.22 * s), (x - s, y), (x - 0.22 * s, y - 0.22 * s)])
    sk.fill(star, color)


def scatter(sk, spots):
    for i, (x, y, l, d) in enumerate(spots):
        sprinkle(sk, x, y, l, d, SPRINKLES[i % len(SPRINKLES)])


# ---------------------------------------------------------------- the app icon
def app_icon():
    """A striped wrapped candy on a soft pink tile."""
    sk = IconBrush(256, 256, 93, "SweetCandy app icon: a striped wrapped candy.")
    sk.defs.append('<linearGradient id="bg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff2f7"/>'
                   '<stop offset="1" stop-color="#f8bfd4"/></linearGradient>'
                   '<radialGradient id="lit" cx=".38" cy=".3" r=".7"><stop offset="0" stop-color="#ffffff" '
                   'stop-opacity=".85"/><stop offset="1" stop-color="#ffffff" stop-opacity="0"/></radialGradient>')
    sk.items.append(("begin", "translate(0 0)"))   # background, written as plain SVG below
    sk.items.append(("end",))
    sk.fill(ellipse(132, 214, 78, 9), "#e48aac", 0.35)   # a soft shadow
    wrapped_candy(sk, 128, 126, 50, deg=-24, lw=2.5)
    sparkle(sk, 200, 58, 15, INK)
    sparkle(sk, 54, 196, 10, WHITE)
    sparkle(sk, 222, 92, 7, WHITE)
    svg = sk.svg

    def svg_with_bg():
        s = svg()
        bg = ('<rect x="8" y="8" width="240" height="240" rx="60" fill="url(#bg)"/>'
              '<rect x="8" y="8" width="240" height="240" rx="60" fill="url(#lit)"/>'
              '<rect x="9" y="9" width="238" height="238" rx="59" fill="none" stroke="#ffffff" stroke-opacity=".75" '
              'stroke-width="2"/>')
        return s.replace('<g transform="translate(0 0)">\n</g>', bg, 1)
    sk.svg = svg_with_bg
    return sk


# ---------------------------------------------------------------- decorations
def deco_candies():
    """A wrapped candy and a heart candy: beside page titles and in empty lists."""
    sk = Clean(64, 64, 81, "A wrapped candy and a heart candy.")
    wrapped_candy(sk, 30, 26, 11, deg=-28, lw=1.1)
    heart_candy(sk, 44, 47, 17, deg=12, lw=1.0)
    sparkle(sk, 12, 50, 4.5, INK)
    return sk


def deco_lollipop():
    """A lollipop with a bow, a small candy and sprinkles: a card corner."""
    sk = Clean(120, 56, 87, "A lollipop with a black bow and sprinkles.")
    lollipop(sk, 86, 22, 15, stick_deg=150, lw=1.1)
    wrapped_candy(sk, 30, 36, 8, deg=14, lw=0.95)
    scatter(sk, [(56, 12, 6, 30), (60, 44, 6, -40), (112, 46, 5, 70), (8, 18, 5, -20), (48, 28, 5, 80)])
    sparkle(sk, 112, 8, 4, INK)
    return sk


def deco_treats():
    """A banner of treats: Welcome, Overview and the start screen."""
    sk = Clean(200, 120, 89, "Sweets: a lollipop with a black bow, wrapped candies, a heart candy and sprinkles.")
    lollipop(sk, 146, 46, 30, stick_deg=118, lw=1.4)
    wrapped_candy(sk, 64, 54, 17, deg=-20, lw=1.25)
    heart_candy(sk, 100, 92, 24, deg=-10, lw=1.2)
    wrapped_candy(sk, 178, 100, 9, deg=30, lw=1.0)
    scatter(sk, [(22, 30, 7, 30), (30, 92, 7, -50), (104, 20, 7, 70), (118, 62, 6, -20), (60, 104, 6, 20),
                 (190, 16, 6, -60), (12, 62, 6, 80), (82, 30, 5, -10)])
    sparkle(sk, 186, 66, 6, INK)
    sparkle(sk, 40, 14, 5, INK)
    sparkle(sk, 126, 106, 4, PINK)
    return sk


ARTS = {
    "icons/sweetcandy.svg": app_icon,
    "deco/candies.svg": deco_candies,
    "deco/lollipop.svg": deco_lollipop,
    "deco/treats.svg": deco_treats,
}


def build(out, only=None):
    for rel, fn in ARTS.items():
        if only and only not in rel:
            continue
        p = out / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(fn().svg())
        print(f"{rel}: {p.stat().st_size} bytes")


if __name__ == "__main__":
    out = Path(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1] else Path(__file__).resolve().parents[2] / "assets"
    build(out, sys.argv[2] if len(sys.argv) > 2 else None)
