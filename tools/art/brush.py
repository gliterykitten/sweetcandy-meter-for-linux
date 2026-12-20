# SPDX-License-Identifier: GPL-3.0-or-later
"""Ink-and-watercolour brushes for SweetCandy's artwork, on top of pencil.Sketch.

The output is still plain SVG Tiny 1.2 (paths, fills, opacity), so Qt SVG
renders it everywhere. The hand-drawn look comes from geometry:

* ink lines are filled shapes, not strokes: each line swells from a fine tip
  to its full weight and thins out again, with a little pen pressure noise
  and hand tremor, and it is heavier on the shadow side of a shape;
* closed outlines are drawn in two or three strokes that overlap or leave a
  hair-thin gap, the way an illustrator lifts the pen;
* watercolour washes are translucent fills whose edges wander a little, laid
  in two layers, with a slightly darker rim where pigment pools at the edge;
* shadows are crescents (the shape minus itself shifted towards the light).

Every random choice comes from the drawing's fixed seed, so output is stable.
"""
import math

from shapely.affinity import translate
from shapely.geometry import LineString, Polygon

from pencil import Sketch, catmull, _polys


def _smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def _resample(pts, step):
    ls = LineString(pts)
    L = ls.length
    n = max(2, int(L / step))
    return [ls.interpolate(L * i / n).coords[0] for i in range(n + 1)], L


class Brush(Sketch):
    wscale = 1.0       # multiplies every ink width (thicker lines for small icons)
    sketchy = True     # faint pencil pass under outlines
    grainy = True      # pigment specks in shadows

    def _noise(self, amp, freqs=(0.05, 0.13, 0.31)):
        ph = [self.r.uniform(0, 6.3) for _ in freqs]
        w = [1.0, 0.5, 0.22]
        return lambda d: amp * sum(w[i] * math.sin(freqs[i] * d + ph[i]) for i in range(len(freqs))) / 1.72

    def _poly(self, color, opacity, pl):
        if self.items and self.items[-1][0] == "poly" and self.items[-1][1] == color and self.items[-1][2] == opacity:
            self.items[-1][3].append(pl)
        else:
            self.items.append(("poly", color, opacity, [pl]))

    # ------------------------------------------------------------ ink
    def ink(self, pts, color, width=1.6, taper=(9, 11), tips=(0.12, 0.08), opacity=1.0, smooth=True,
            tremor=0.25, weight=None, pressure=0.18):
        """A tapered brush line through pts. taper = lengths (drawing units) of
        the thin start and end; weight(x, y) -> multiplier, e.g. heavier in shadow."""
        if smooth and len(pts) > 2:
            pts = catmull(pts, closed=False, n=10)
        if len(pts) < 2:
            return
        P, L = _resample(pts, 1.5)
        if L < 0.8:
            return
        wob = self._noise(tremor)
        prs = self._noise(pressure, (0.09, 0.23, 0.5))
        ta, tb = min(taper[0], L * 0.45), min(taper[1], L * 0.45)
        left, right = [], []
        n = len(P)
        for i, (x, y) in enumerate(P):
            d = L * i / (n - 1)
            a, b = P[max(0, i - 1)], P[min(n - 1, i + 1)]
            tx, ty = b[0] - a[0], b[1] - a[1]
            tl = math.hypot(tx, ty) or 1
            nx, ny = -ty / tl, tx / tl
            f = 1.0
            if ta > 0 and d < ta:
                f = tips[0] + (1 - tips[0]) * _smoothstep(d / ta)
            if tb > 0 and L - d < tb:
                f = min(f, tips[1] + (1 - tips[1]) * _smoothstep((L - d) / tb))
            w = width * self.wscale * f * (1 + prs(d)) * (weight(x, y) if weight else 1.0)
            off = wob(d)
            cx, cy = x + nx * off, y + ny * off
            left.append((cx + nx * w / 2, cy + ny * w / 2))
            right.append((cx - nx * w / 2, cy - ny * w / 2))
        self._poly(color, opacity, left + right[::-1])

    def ink_shape(self, geom, color, width=1.6, strokes=None, opacity=1.0, tremor=0.25, light=(-0.55, -0.85),
                  heavy=0.65, skip=None, sketch=0.0):
        """Outline a closed shape in a few overlapping tapered strokes. Lines are
        `heavy` thicker on the side facing away from `light`. skip(x, y) -> True
        leaves that part of the outline undrawn (where a shape tucks behind another)."""
        for p in _polys(geom) if not isinstance(geom, Polygon) else [geom]:
            coords = list(p.exterior.coords)
            if sketch and self.sketchy:
                # a faint pencil pass under the ink, slightly off the final line
                self.outline(p, color, width * 0.45, sketch, passes=1, tremor=0.9, grain=False)
            P, L = _resample(coords, 1.4)
            minx, miny, maxx, maxy = p.bounds
            cx, cy = (minx + maxx) / 2, (miny + maxy) / 2
            rx, ry = max(1, (maxx - minx) / 2), max(1, (maxy - miny) / 2)

            def weight(x, y):
                u = -((x - cx) / rx * light[0] + (y - cy) / ry * light[1]) / math.hypot(*light)
                return 1 + heavy * max(-0.6, min(1.0, u))
            k = strokes or (3 if L > 160 else 2 if L > 50 else 1)
            start = self.r.uniform(0, L)
            for s in range(k):
                a = start + s * L / k - (self.r.uniform(1.5, 4) if k > 1 else 0)
                b = start + (s + 1) * L / k + (self.r.uniform(-1.5, 3.5) if k > 1 else 0)
                seg = []
                d = a
                while d <= b:
                    q = P[int((d % L) / L * (len(P) - 1))]
                    seg.append(q)
                    d += 1.4
                if skip:
                    runs, cur = [], []
                    for q in seg:
                        if skip(*q):
                            if len(cur) > 2:
                                runs.append(cur)
                            cur = []
                        else:
                            cur.append(q)
                    if len(cur) > 2:
                        runs.append(cur)
                else:
                    runs = [seg]
                for r in runs:
                    if k == 1 and not skip:
                        r = r + [r[0], r[1]]
                    self.ink(r, color, width, taper=(6, 8), opacity=opacity, smooth=False, tremor=tremor,
                             weight=weight)

    # ------------------------------------------------------------ watercolour
    def _wander(self, poly, amp, step=2.6):
        if amp <= 0:
            return poly
        out = []
        for p in _polys(poly):
            P, L = _resample(list(p.exterior.coords), step)
            nz = self._noise(amp, (0.07, 0.17, 0.4))
            pts = []
            for i, (x, y) in enumerate(P[:-1]):
                a, b = P[max(0, i - 1)], P[min(len(P) - 1, i + 1)]
                tx, ty = b[0] - a[0], b[1] - a[1]
                tl = math.hypot(tx, ty) or 1
                o = nz(L * i / len(P))
                pts.append((x - ty / tl * o, y + tx / tl * o))
            if len(pts) > 3:
                out.append(Polygon(pts).buffer(0))
        if not out:
            return poly
        g = out[0]
        for o in out[1:]:
            g = g.union(o)
        return g

    def wash(self, poly, color, opacity=0.45, layers=2, wander=0.9, rim=0.55, shrink=1.2):
        """A watercolour wash: wandering translucent layers, darker at the rim."""
        if poly.is_empty:
            return
        for k in range(layers):
            p = poly.buffer(-shrink * k * self.r.uniform(0.6, 1.2)) if k else poly
            if p.is_empty:
                break
            p = self._wander(p, wander)
            self.fill(p, color, round(opacity * (0.62 if k == 0 else 0.5), 2))
            if rim and k == 0:
                for q in _polys(p):   # a plain stroke is enough for the pooled rim
                    P, _ = _resample(list(q.exterior.coords), 2.5)
                    self._stroke((color, round(0.8 * self.wscale, 2), round(min(1.0, opacity * rim), 2), None), P)

    def shade(self, poly, color, dx=-4.0, dy=-5.0, opacity=0.4, wander=0.8, soft=True):
        """A shadow crescent on the far side of a shape (light from dx, dy)."""
        # the shape minus itself moved toward the light leaves the far edge
        if soft:   # a broad, pale first layer
            wide = poly.difference(translate(poly, dx * 2.2, dy * 2.2)).buffer(-0.4)
            if not wide.is_empty:
                self.wash(wide, color, opacity * 0.5, layers=1, wander=wander * 1.6, rim=0.25)
        cres = poly.difference(translate(poly, dx, dy)).buffer(-0.4)
        if not cres.is_empty:
            self.wash(cres, color, opacity, layers=1, wander=wander, rim=0.45)
            self.granulate(cres, color, opacity * 0.7)

    def granulate(self, poly, color, opacity=0.4, density=0.05):
        """Pigment specks that settle in the paper's grain inside a wash."""
        from shapely.geometry import Point
        if not self.grainy:
            return
        minx, miny, maxx, maxy = poly.bounds
        n = int(poly.area * density)
        for _ in range(n):
            x, y = self.r.uniform(minx, maxx), self.r.uniform(miny, maxy)
            if not poly.contains(Point(x, y)):
                continue
            r = self.r.uniform(0.25, 0.7)
            k = self.r.randint(4, 6)
            pts = [(x + r * self.r.uniform(0.6, 1.3) * math.cos(2 * math.pi * i / k),
                    y + r * self.r.uniform(0.6, 1.3) * math.sin(2 * math.pi * i / k)) for i in range(k)]
            self._poly(color, round(min(1.0, opacity), 2), pts)
