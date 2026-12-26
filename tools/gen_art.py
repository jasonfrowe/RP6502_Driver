#!/usr/bin/env python3
"""Draws everything: the road, the cars, the scenery, the skies, the big digits and the logo.

  .venv/bin/python tools/gen_art.py [--sheet DIR]

Writes, all of it committed, so that a build needs neither numpy nor pillow:
  images/road.bin         a picture of the road, one line high, for each of its widths; 2 bits a pixel
  images/pics.bin         the pictures every stage has, 4 bits; images/hud.bin: digits, logo, sprites of the HUD
  images/stage<n>.bin     what differs: tables, palettes, tall scenery, mountains, low scenery (stage_file_t in src/track.c)
  src/gen/assets.h, .c    where it all is

Pictures are drawn big, in units of a line of the screen, and sampled down to SIZES. Whatever comes in more than one colour
(red or blue, day or night) is drawn in each, and its 15 colours are picked for all of them at once: so one picture does for
all, with a palette each. Every palette also comes faded to the stage's haze, for what's far off.
"""
import math
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import lettering  # noqa: E402
from stages import NAMES, PATTERNS, STAGES, length, script  # noqa: E402

FONT = "/System/Library/Fonts/Supplemental/Impact.ttf"
S = 8                       # samples a line
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16 + 1 / 32


def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], float)


def mix(a, b, t):
    return a + (b - a) * t


def rgb555(c, opaque=True):
    r, g, b = (int(min(31, max(0, round(v * 31 / 255)))) for v in c)
    return r | g << 6 | b << 11 | (0x20 if opaque else 0)


def words(v):
    return struct.pack(f"<{len(v)}H", *v)


# ---------------------------------------------------------------- the road

ROAD_PAD = 12               # how far off the screen its edge may go before it's held there (src/road.c)
ROAD_KERB = 1.13            # with its kerb, it's this much wider
WIDTHS = list(range(1, 65)) + list(range(67, 128, 3)) + list(range(131, 192, 4)) + [192]        # half a road, in pixels
WIDTH_MAX = 192


def road_pixels(w):
    return (int(320 + 2 * (ROAD_KERB * w + ROAD_PAD)) + 3) // 4 * 4


def road_line(w):
    """1 the verge, 2 the kerb, 3 the lines, 0 the tarmac"""
    n = road_pixels(w)
    x = np.arange(n) - n / 2 + 0.5
    r = np.abs(x)
    a = np.ones(n, int)
    a[r < w + max(1.0, w * 0.12)] = 2
    a[r < w] = 0
    if w >= 16:
        half = max(0.5, w * 0.021)
        for lane in (-1, 1):
            a[np.abs(x - lane * w / 3) < half] = 3
    if w >= 40:             # and a thin line along each edge
        a[np.abs(r - w * 0.955) < max(0.5, w * 0.008)] = 3
    return a


def pack2(a):
    a = np.asarray(a, int).reshape(-1, 4)
    return (a[:, 0] << 6 | a[:, 1] << 4 | a[:, 2] << 2 | a[:, 3]).astype(np.uint8).tobytes()


def pack4(a):
    a = np.asarray(a, int).reshape(-1, 2)
    return (a[:, 0] << 4 | a[:, 1]).astype(np.uint8).tobytes()


# ---------------------------------------------------------------- drawing

class Pic:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = np.zeros((int(h * S), int(w * S), 4))

    def _mask(self, f):
        m = Image.new("L", (self.im.shape[1], self.im.shape[0]))
        f(ImageDraw.Draw(m))
        return np.asarray(m) > 127

    def _paint(self, m, c, to=None, axis=0):
        """c, or from c to another colour across the shape"""
        if not m.any():
            return self
        c = rgb(c) if isinstance(c, str) else c
        if to is None:
            self.im[m, :3] = c
        else:
            to = rgb(to) if isinstance(to, str) else to
            at = np.nonzero(m)[axis]
            t = (at - at.min()) / max(1, at.max() - at.min())
            self.im[m, :3] = c + (to - c) * t[:, None]
        self.im[m, 3] = 1
        return self

    def poly(self, pts, c, to=None, axis=0):
        return self._paint(self._mask(lambda d: d.polygon([(x * S, y * S) for x, y in pts], fill=255)), c, to, axis)

    def rect(self, x0, y0, x1, y1, c, to=None, axis=0):
        return self._paint(self._mask(lambda d: d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=255)), c, to, axis)

    def round(self, x0, y0, x1, y1, r, c, to=None, axis=0):
        return self._paint(self._mask(lambda d: d.rounded_rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], r * S, fill=255)), c, to, axis)

    def disc(self, x, y, r, c, ry=None, to=None):
        ry = r if ry is None else ry
        return self._paint(self._mask(lambda d: d.ellipse([(x - r) * S, (y - ry) * S, (x + r) * S, (y + ry) * S], fill=255)), c, to)

    def line(self, pts, w, c, to=None, axis=0):
        return self._paint(self._mask(lambda d: d.line([(x * S, y * S) for x, y in pts], fill=255, width=max(1, int(w * S)), joint="curve")), c, to, axis)

    def sample(self, w, h, solid=0.45, fit=True):
        """(RGB, opaque) at w x h, or as near as holds its shape in a cell whose sides are multiples of 4"""
        w, h = max(3, w), max(2, h)
        cw, ch = (math.ceil(w / 4 - .2) * 4, math.ceil(h / 4 - .2) * 4) if fit else (w, h)
        w, h = min(w, cw), min(h, ch)
        pre = np.dstack([self.im[..., :3] * self.im[..., 3:], self.im[..., 3] * 255])
        out = np.stack([np.asarray(Image.fromarray(pre[..., k].astype(np.float32)).resize((round(w), round(h)), Image.BOX)) for k in range(4)], -1)
        a = out[..., 3] / 255
        col = out[..., :3] / np.maximum(a, 1e-3)[..., None]
        big, on = np.zeros((ch, cw, 3)), np.zeros((ch, cw), bool)
        y, x = ch - round(h), (cw - round(w)) // 2
        big[y:, x:x + round(w)], on[y:, x:x + round(w)] = np.clip(col, 0, 255), a >= solid
        return big, on


def kmeans(x, k, weight=None, rounds=30):
    """k colours for the rows of x: begun at the ones farthest apart, so small bright things keep theirs"""
    x = np.asarray(x, float)
    u, inv, n = np.unique((x / 6).round(), axis=0, return_inverse=True, return_counts=True)
    inv = inv.ravel()
    p = np.stack([np.bincount(inv, x[:, j]) / n for j in range(x.shape[1])], -1)
    n = n ** 0.6
    c = [p[np.argmax(n)]]
    d = ((p - c[0]) ** 2).sum(1)
    while len(c) < min(k, len(p)):
        c.append(p[np.argmax(d * n)])
        d = np.minimum(d, ((p - c[-1]) ** 2).sum(1))
    c = np.array(c)
    for _ in range(rounds):
        at = ((p[:, None] - c[None]) ** 2).sum(-1).argmin(1)
        for j in range(len(c)):
            if (at == j).any():
                c[j] = np.average(p[at == j], axis=0, weights=n[at == j])
    return c


class Art:
    """Pictures that share a palette, in several colourings: groups[name][colouring] is a list of (RGB, opaque)"""
    def __init__(self, pics, colours=15):
        """pics: a list, for each picture, of the same picture in each colouring"""
        flat = [np.concatenate([v[0][p[0][1]] for v in p], 1) for p in pics]
        self.centres = kmeans(np.concatenate(flat), colours)
        self.idx = []
        for p in pics:
            on = p[0][1]
            f = np.concatenate([v[0][on] for v in p], 1)
            a = np.zeros(on.shape, int)
            a[on] = 1 + ((f[:, None] - self.centres[None]) ** 2).sum(-1).argmin(1)
            self.idx.append(a)

    def palette(self, k):
        c = self.centres[:, 3 * k:3 * k + 3]
        return np.vstack([c, np.zeros((15 - len(c), 3))])


# ---------------------------------------------------------------- the cars

DAY = dict(glass="1c2836", glass2="5c7c9c", tyre="16161a", shade="24242a", chrome="d8dce4", plate="f4f0d8", tail="d01818", tail2="ff6048", trim="30303a",
           skin="e8b088", hair="5a3018", scarf="f8f8f8", cream="f0ead8", box="e8ecf4", box2="b8c0d0")
NIGHT = dict(glass="080a12", glass2="283048", tyre="08080c", shade="0a0a10", chrome="70788c", plate="b0a880", tail="ff2010", tail2="ff9070", trim="14141c",
             skin="906850", hair="2c1a10", scarf="a0a0b0", cream="8c8878", box="70768c", box2="4c5268")
PAINTS = dict(red=("e82838", "8c0c20", "ff8078"), blue=("2c68e8", "10308c", "80b4ff"), yellow=("f8c820", "a87808", "fff090"))


def colouring(paint, night):
    a, b, c = (rgb(v) for v in PAINTS[paint])
    k = 0.62 if night else 1.0
    return dict(NIGHT if night else DAY, body=a * k, dark=b * k, light=c * (k + .05))


def player(turn, c):
    """Our car from behind, 80 x 30: an open two-seater. turn: how many degrees its nose is round to the right"""
    if turn:
        return turned(turn, c)
    p = Pic(80, 30)
    p.round(3, 25.5, 77, 30, 2, c["shade"])
    p.poly([(16, 8), (64, 8), (72, 15), (8, 15)], c["light"], c["body"])
    p.poly([(18, 8), (62, 8), (58, 0.6), (22, 0.6)], c["chrome"])
    p.poly([(20.6, 7.4), (59.4, 7.4), (56.4, 2), (23.6, 2)], c["glass2"], c["glass"])
    p.poly([(16, 9), (64, 9), (67, 14), (13, 14)], c["trim"])
    for x, hair in ((29, c["scarf"]), (51, c["hair"])):
        p.round(x - 6, 8, x + 6, 14, 1.6, c["cream"], c["dark"])
        p.disc(x, 6.6, 4.3, hair, 4.4).rect(x - 2.4, 8.6, x + 2.4, 10.6, c["skin"])
    p.poly([(6, 13), (74, 13), (78, 17.5), (78, 23), (76, 25), (4, 25), (2, 23), (2, 17.5)], c["body"], c["dark"])
    p.poly([(6.5, 13), (73.5, 13), (75, 15), (5, 15)], c["light"])
    for x in (4, 61):
        p.round(x, 21, x + 15, 30, 1.6, c["tyre"]).rect(x + 3, 24, x + 12, 25, c["trim"])
    p.round(6, 16.6, 25, 21, 1.2, c["trim"]).round(55, 16.6, 74, 21, 1.2, c["trim"])
    p.rect(7.4, 17.6, 16, 20.2, c["tail"]).rect(64, 17.6, 72.6, 20.2, c["tail"]).rect(17, 17.6, 23, 20.2, c["tail2"]).rect(57, 17.6, 63, 20.2, c["tail2"])
    p.round(31, 17, 49, 22, 1, c["plate"]).rect(34, 18.7, 46, 20.4, c["trim"])
    p.rect(20, 23.4, 60, 25, c["chrome"]).rect(24, 25, 30, 27.4, c["chrome"]).rect(50, 25, 56, 27.4, c["chrome"])
    return p


TURNS = (0, 13, 27)         # degrees


def turned(deg, c):
    """The same car with its nose round to the right, in perspective: x across, h up and z along it from the back, where it's 74 wide"""
    p = Pic(80, 30)
    sn, cs = math.sin(math.radians(deg)), math.cos(math.radians(deg))
    LONG, FAR, EYE = 104, 330, 58
    k = 1 - .0068 * deg

    def at(x, h, z):
        x, z = x * cs + (z - LONG * .42) * sn, (z - LONG * .42) * cs - x * sn + LONG * .42
        s = FAR / (FAR + z)
        return 40 + x * s * k + deg * .06, 29.8 - (h * s + EYE * (1 - s)) * (1 - .001 * deg)

    def quad(pts, *how):
        p.poly([at(*v) for v in pts], *how)

    def back(x0, y0, x1, y1, *how):             # on its back, where the picture from behind has it
        quad([(x - 40, 30 - y, 0) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], *how)

    def side(z0, h0, z1, h1, *how):             # on its right side
        quad([(37, h0, z0), (37, h1, z0), (37, h1, z1), (37, h0, z1)], *how)

    def wheel(z, r):
        for q, col in ((r, "tyre"), (r * .5, "chrome"), (r * .2, "trim")):
            quad([(37.4, 8 + q * math.sin(v / 8 * math.pi), z + q * math.cos(v / 8 * math.pi)) for v in range(16)], c[col])

    quad([(-35, 0, 2), (35, 0, 2), (36, 0, LONG - 4), (-36, 0, LONG - 4)], c["shade"])
    quad([(-34, 15, LONG), (34, 15, LONG), (37, 17, 46), (-37, 17, 46)], c["body"], c["light"])      # the bonnet
    # the side: its sill, its lower half in shade, the wheels in it
    quad([(37, 4, 0), (37, 17, 0), (37, 17, 50), (34, 14, LONG), (34, 5, LONG)], c["body"], c["dark"])
    side(2, 13.4, 90, 14.8, c["light"])
    side(24, 4, 70, 6, c["shade"])
    wheel(15, 8.4)
    wheel(LONG - 27, 7.6)
    quad([(-37, 17, 0), (37, 17, 0), (37, 17, 50), (-37, 17, 50)], c["light"], c["body"])            # the deck, and the cockpit in it
    quad([(-31, 17, 15), (31, 17, 15), (31, 17, 48), (-31, 17, 48)], c["trim"])
    quad([(-31, 17, 49), (31, 17, 49), (27, 25.6, 43), (-27, 25.6, 43)], c["chrome"])
    quad([(-28, 18, 48.6), (28, 18, 48.6), (24.6, 23.8, 43.6), (-24.6, 23.8, 43.6)], c["glass2"], c["glass"])
    for x, hair in ((-12.5, c["scarf"]), (12.5, c["hair"])):
        quad([(x - 7, 16, 18), (x + 7, 16, 18), (x + 6, 20, 19), (x - 6, 20, 19)], c["cream"], c["dark"])
        hx, hy = at(x, 21.6, 27)
        p.disc(hx, hy, 4.2, hair, 4.3).rect(hx - 1.4, hy + 1.6, hx + 3.2, hy + 3.6, c["skin"])
    quad([(x - 40, 30 - y, 0) for x, y in ((5, 13), (76, 13), (77.4, 16), (77.4, 24), (76, 25), (4, 25), (2, 23), (2, 17))], c["body"], c["dark"])
    back(4.6, 13, 76, 15, c["light"])
    for x in (4, 61):
        back(x, 21, x + 15, 30, c["tyre"])
        back(x + 3, 24, x + 12, 25, c["trim"])
    for x in (6, 55):
        back(x, 16.6, x + 19, 21, c["trim"])
    back(7.4, 17.6, 16, 20.2, c["tail"])
    back(64, 17.6, 72.6, 20.2, c["tail"])
    back(17, 17.6, 23, 20.2, c["tail2"])
    back(57, 17.6, 63, 20.2, c["tail2"])
    back(31, 17, 49, 22, c["plate"])
    back(34, 18.7, 46, 20.4, c["trim"])
    back(20, 23.4, 60, 25, c["chrome"])
    back(24, 25, 30, 27.4, c["chrome"])
    back(50, 25, 56, 27.4, c["chrome"])
    return p


def car(c):
    p = Pic(80, 30)
    p.round(4, 25.5, 76, 30, 2, c["shade"])
    p.poly([(21, .6), (59, .6), (68, 12), (12, 12)], c["light"], c["body"])
    p.poly([(23, 2.6), (57, 2.6), (63, 11.2), (17, 11.2)], c["glass"], c["glass2"])
    p.poly([(27, 3), (36, 3), (30, 11), (20, 11)], c["glass2"])
    p.poly([(8, 11.4), (72, 11.4), (77, 16), (77, 25), (3, 25), (3, 16)], c["body"], c["dark"])
    p.poly([(8.5, 11.4), (71.5, 11.4), (74, 13.6), (6, 13.6)], c["light"])
    p.round(5, 22, 19, 30, 1.6, c["tyre"]).round(61, 22, 75, 30, 1.6, c["tyre"])
    p.round(5, 14.8, 21, 19.4, 1, c["tail"]).round(59, 14.8, 75, 19.4, 1, c["tail"]).rect(15, 15.6, 19.6, 18.6, c["tail2"]).rect(60.4, 15.6, 65, 18.6, c["tail2"])
    p.round(30, 16, 50, 20.8, 1, c["plate"]).rect(33.5, 17.6, 46.5, 19.2, c["trim"])
    p.rect(4, 21.6, 76, 23.4, c["chrome"], c["trim"]).rect(19, 23.6, 61, 26, c["trim"])
    return p


def truck(c):
    p = Pic(88, 56)
    p.round(4, 50.5, 84, 56, 2, c["shade"])
    p.round(3, 1, 85, 46, 1.6, c["body"], c["dark"]).rect(6, 4, 82, 42.6, c["box"], c["box2"])
    p.rect(6, 4, 82, 6, c["chrome"]).rect(43.2, 4, 44.8, 42.6, c["trim"])
    for x in (10, 47):
        p.rect(x, 12, x + 31, 27, c["body"], c["dark"]).rect(x + 3, 14.4, x + 28, 16.6, c["light"])
    p.rect(39, 28, 41, 36, c["trim"]).rect(47, 28, 49, 36, c["trim"])
    p.rect(3, 42.6, 85, 46.6, c["trim"]).rect(8, 46, 80, 51, c["shade"])
    for x in (6, 65):
        p.round(x, 45.4, x + 17, 56, 1.4, c["tyre"]).rect(x + 7.8, 46, x + 9.2, 56, c["trim"])
    p.rect(26, 45, 35, 48.6, c["tail"]).rect(53, 45, 62, 48.6, c["tail"]).rect(37, 45, 51, 49.4, c["plate"])
    return p


# ---------------------------------------------------------------- signs

SIGN = dict(white="ffffff", red="d82030", red2="a81020", post="9098a4", yellow="ffd838", dark="20242c")
SIGN_N = dict(white="e8e8ff", red="c01828", red2="7c0c1c", post="484e60", yellow="ffd838", dark="0c0e18")


def chevron(c):
    """To the right"""
    p = Pic(64, 36)
    p.rect(9, 22, 13, 36, c["post"]).rect(51, 22, 55, 36, c["post"])
    p.round(0, 0, 64, 25, 1.6, c["white"]).round(1.6, 1.6, 62.4, 23.4, 1, c["red"], c["red2"])
    for x in (7, 25, 43):
        p.poly([(x, 4), (x + 7, 4), (x + 15.5, 12.5), (x + 7, 21), (x, 21), (x + 8, 12.5)], c["white"])
    return p


def arch(c):
    """The gate's pieces, exactly as big as they're drawn; arch() in things.c puts them together. Poles, the same all the way up;
    a checkered beam, which is laid from both ends; and the sign over where its halves meet"""
    out = []
    for w, h in ((12, 48), (8, 48), (4, 32)):
        at = (np.arange(w) + .5) / w
        row = np.array([rgb(c["white"]) if .2 < v < .45 else rgb(c["dark"]) if v > .85 and w > 4 else rgb(c["post"]) for v in at])
        out.append((np.tile(row, (h, 1, 1)), np.ones((h, w), bool)))
    for w, h, q in ((32, 32, 8), (24, 24, 6), (32, 16, 4), (24, 12, 3), (32, 8, 2), (32, 4, 1)):
        y, x = np.mgrid[0:h, 0:w]
        im = np.where(((x // q + y // q) % 2 == 0)[..., None], rgb(c["white"]), rgb(c["dark"]))
        if h > 4:
            edge = 1 + h // 20
            im[:edge] = im[-edge:] = rgb(c["yellow"])
        out.append((im.astype(float), np.ones((h, w), bool)))
    p = Pic(60, 36)
    p.round(0, 0, 60, 36, 5, c["yellow"]).round(2.6, 2.6, 57.4, 33.4, 3, c["red"])
    for x, lines in ((8, [[(9, 3), (1.5, 3), (1.5, 17), (8.5, 17), (8.5, 10), (5.4, 10)]]), (20, [[(1.5, 3), (8.5, 3), (8.5, 17), (1.5, 17), (1.5, 1.6)]]),
                     (32, [[(1.5, 18.5), (1.5, 3), (8.5, 3), (8.5, 18.5)], [(1.5, 11), (8.5, 11)]]), (44, [[(1.5, 1.5), (1.5, 17), (9, 17)]])):
        for pts in lines:
            p.line([(x + u, 8 + v) for u, v in pts], 3, c["white"])
    return out + [p.sample(w, h, fit=False) for w, h in ((48, 28), (40, 24), (28, 16), (20, 12), (12, 8), (8, 4))]


# ---------------------------------------------------------------- scenery: no colourings, as each belongs to its stage

def palm():
    p = Pic(80, 96)
    p.line([(37, 96), (38, 74), (42, 50), (46, 28)], 6.6, "6c4422").line([(35.6, 96), (36.8, 74), (40.8, 50), (45, 28)], 3, "b07c44")
    for y in range(34, 94, 7):
        p.line([(34.5 + (94 - y) * .13, y), (41.5 + (94 - y) * .13, y + 1)], 1.4, "583418")
    for a, c in ((-150, "1c6e2c"), (-95, "1c6e2c"), (-30, "1c6e2c"), (30, "1c6e2c"), (-168, "2c9038"), (-122, "3cac40"), (-74, "3cac40"), (-52, "2c9038"),
                 (-14, "3cac40"), (14, "2c9038"), (198, "3cac40"), (166, "2c9038")):
        r = math.radians(a)
        pts = [(46 + 36 * u * math.cos(r), 26 + 24 * u * math.sin(r) + 20 * u * u) for u in (k / 10 for k in range(11))]
        for k in range(10):
            p.line(pts[k:k + 2], 8.4 * (1 - k / 10) ** .6 + 1.6, c)
        p.line(pts[1:9], 1.4, "7ad860")
    return p.disc(43.6, 29, 3.4, "7c4c20").disc(49.6, 30, 3.2, "a06830").disc(46.4, 32, 3, "8c5828")


def bush():
    p = Pic(64, 30)
    for x, y, r in ((13, 19, 12), (32, 14, 14), (51, 19, 12), (22, 21, 11), (42, 21, 11)):
        p.disc(x, y, r, "58b848", r * .95, "1c5c28")
    for x, y, r in ((10, 13, 4), (28, 6, 5), (48, 13, 4.4), (38, 14, 4), (20, 17, 3.4)):
        p.disc(x, y, r, "90e068", r * .7, "58b848")
    for x, y in ((16, 14), (34, 9), (49, 19), (26, 20), (42, 24), (8, 22)):
        p.disc(x, y, 2.2, "ff70a0").disc(x - .4, y - .5, .9, "fff0a0")
    return p.rect(4, 28.6, 60, 30, "184c20")


def cactus():
    p = Pic(56, 80)
    for w, c in ((12, "1c5428"), (9, "348c3c")):
        for pts in ([(28, 80), (28, 7)], [(28, 52), (10, 52), (10, 30)], [(28, 42), (46, 42), (46, 18)]):
            p.line(pts, w, c)
            for x, y in pts[1:]:
                p.disc(x, y, w / 2, c)
    for pts in ([(25.6, 78), (25.6, 8)], [(8, 50), (8, 31)], [(44, 40), (44, 19)]):
        p.line(pts, 1.8, "88d068")
    for pts in ([(30.5, 78), (30.5, 9)], [(12.4, 48), (12.4, 32)], [(48.4, 38), (48.4, 20)]):
        p.line(pts, 1.4, "1c5428")
    return p.disc(28, 3.4, 3.2, "ff6088").disc(46, 14, 2.6, "ff6088")


def rock(snow):
    p = Pic(72, 34)
    a, b, c = ("a8b0c0", "687088", "404860") if snow else ("d07848", "9c4c2c", "642c1c")
    p.poly([(2, 34), (8, 18), (20, 12), (28, 2), (44, 4), (52, 14), (64, 18), (70, 34)], a, b)
    p.poly([(44, 4), (52, 14), (64, 18), (70, 34), (46, 34), (40, 18)], b, c)
    p.poly([(8, 34), (14, 24), (24, 26), (26, 34)], b).poly([(20, 12), (28, 2), (30, 14), (24, 20)], "e8ecf8" if snow else "f0a070")
    if snow:
        p.poly([(8, 18), (20, 12), (28, 2), (44, 4), (52, 14), (64, 18), (54, 19), (46, 12), (36, 10), (28, 13), (20, 19)], "ffffff", "d8e4f8")
    return p


def pine(snow):
    p = Pic(64, 100)
    p.rect(27, 84, 37, 100, "6c4428", "3c2414", 1)
    a, b = ("2c7c50", "124030") if snow else ("38603c", "1a3420")
    for y0, y1, w in ((52, 90, 31), (28, 66, 24), (2, 42, 17)):
        p.poly([(32, y0), (32 + w, y1), (32 + w * .5, y1 - 3), (32, y1 + 1), (32 - w * .5, y1 - 3), (32 - w, y1)], a, b)
        p.poly([(32, y0), (32 + w, y1), (32 + w * .5, y1 - 3), (36, y1 - 2)], b)
        if snow:
            h = y1 - y0
            p.poly([(32, y0), (32 + w * .5, y0 + h * .5), (32 + w * .25, y0 + h * .44), (32, y0 + h * .56), (32 - w * .3, y0 + h * .48), (32 - w * .66, y0 + h * .68)], "ffffff", "c8dcf4")
    return p


def lamp(neon):
    p = Pic(48, 100)
    if neon:                                    # a paper lantern, lit from inside
        p.rect(33, 6, 38, 100, "b48cf0", "6440a8", 1).rect(8, 5, 38, 9, "b48cf0").rect(17, 9, 19, 14, "b48cf0")
        p.disc(18, 30, 16, "e02c70", 15).disc(18, 30, 11.6, "ff6080", 15).disc(18, 31, 7, "ffd070", 11)
        for y in (23, 30, 37):
            p.line([(3.4, y), (32.6, y)], .9, "e02c70")
        return p.rect(10, 13, 26, 17, "ffc040").rect(10, 43, 26, 47, "ffc040").rect(16.4, 47, 19.6, 58, "ffc040")
    p.rect(34, 12, 38, 100, "8088a8", "3c4460", 1).rect(32.6, 88, 39.4, 100, "50587c", "30364e", 1)
    p.line([(36, 14), (33, 8), (26, 5.4), (16, 5)], 3.4, "8088a8")
    p.disc(12, 14, 11.6, "5c3c34", 10.4).disc(12, 13, 8.8, "b86c28", 7.6)                             # its glow, then the lamp
    return p.disc(12, 11.6, 7.4, "ffc050", 4.8).disc(12, 11.4, 5.6, "fffad8", 3).poly([(1, 9.4), (5, 4), (20, 3), (24, 9.4)], "707898", "50587c")


def post():
    p = Pic(16, 30)
    return p.round(4, 0, 12, 30, 1.6, "d8dcf0", "80869c", 1).rect(4, 4.4, 12, 13, "ff5030").rect(5.4, 6, 8, 11.4, "ffc0a0").rect(4, 21, 12, 24, "20243c")


def neon():
    """A bar's sign, on a post at the road's side of it: tubes, each with a hot middle"""
    p = Pic(72, 120)
    p.rect(8, 4, 14, 120, "8c7cc0", "3a2c68", 1).rect(10, 16, 24, 20, "8c7cc0").rect(10, 72, 24, 76, "8c7cc0")
    p.round(16, 2, 70, 90, 7, "ff50c8").round(19.4, 5.4, 66.6, 86.6, 5, "1c0c3c", "34145c")
    for pts in ([(28, 18), (58, 18), (43, 38), (28, 18)], [(43, 38), (43, 54)], [(33, 55), (53, 55)]):
        p.line(pts, 4, "40d8ff").line(pts, 1.6, "d0ffff")
    p.poly([(33, 23), (53, 23), (43, 36)], "ff5090", "ffb040").disc(53, 15, 4.4, "a0ff60")
    return p.disc(29, 73, 4.6, "ffe060").disc(43, 73, 4.6, "ff50c8").disc(57, 73, 4.6, "40d8ff")


SCENERY = dict(palm=(palm, (84, 88)), bush=(bush, (80, 34)), cactus=(cactus, (56, 72)), rock=(lambda: rock(False), (80, 36)), snowrock=(lambda: rock(True), (80, 36)),
               pine=(lambda: pine(False), (68, 92)), snowpine=(lambda: pine(True), (68, 92)), lamp=(lambda: lamp(False), (54, 96)), post=(post, (16, 30)),
               lantern=(lambda: lamp(True), (44, 72)), neon=(neon, (70, 110)))


# ---------------------------------------------------------------- the sizes

# Half a road's width, in pixels, that each size is for. WIDE: a picture's width and height where that's 148
SIZES = [156, 120, 92, 71, 55, 42, 32, 24, 17, 12, 8]
TOP = 114                   # nothing but a car is drawn any bigger than here
WIDE = dict(car=(80, 30), truck=(84, 54), chevron=(72, 40))
THIN = ("lamp", "lantern", "palm", "cactus", "post", "neon")


def sizes(name, pic, wide=None):
    w, h = wide or WIDE[name]
    out = []
    for s in SIZES:
        k = (s if name == "car" else min(s, TOP)) / 148
        out.append(pic.sample(min(w * k, 64) if name != "car" else w * k, h * k, .3 if name in THIN else .45))
    return out


# ---------------------------------------------------------------- what's behind

FAR_ROWS, FAR_W = 24, 512


def mountains(kind, seed):
    """512 x 24, going round. 1 the mass, 2 its lit side (or windows), 3 what's in front; 0 the sky"""
    rng = np.random.default_rng(seed)
    n, H = FAR_W, FAR_ROWS
    a, x = np.zeros((H, n), int), np.arange(n)
    off = lambda c: (x - c + n / 2) % n - n / 2
    row = H - np.arange(H)[:, None] - .5                    # a line's height
    if kind == "peaks":
        for c in range(0, n, 42):
            c += rng.integers(-12, 13)
            h, w = rng.integers(12, 24), rng.integers(26, 46)
            top = h * np.maximum(0, 1 - np.abs(off(c)) / w) + np.sin(x * .9 + c) * .7
            on = top > row
            edge = np.sin(row * 1.7 + c) * 2.2
            a = np.where(on, np.where((off(c) < edge - 1) | (row > h * .72 + np.sin(x * 1.3) * 1.4), 2, 1), a)
        a[(3 + 1.6 * np.sin(x * 2 * np.pi * 7 / n) + 1.2 * np.sin(x * 2 * np.pi * 31 / n)) > row] = 3
    elif kind == "mesa":
        for c in range(0, n, 73):
            c += rng.integers(-16, 17)
            h, w = rng.integers(10, 22), rng.integers(18, 36)
            top = np.minimum(h, (h + 12) * np.maximum(0, 1 - np.abs(off(c)) / w) * 1.6)
            on = top > row
            lit = (row > h - 2) | ((row > h - 7) & (row < h - 5)) | ((np.abs(off(c)) % 7 < 1.2) & (off(c) < 0))
            a = np.where(on, np.where(off(c) > w * .3, 3, np.where(lit, 2, 1)), a)
        a[(1.8 + 1.3 * np.sin(x * 2 * np.pi * 5 / n)) > row] = 3
    elif kind == "mist":                # two rows of pines, the far one paler; their feet dissolve
        for k, (gap, lo, hi, wide, c) in enumerate(((9, 12, 22, .30, 1), (17, 9, 19, .36, 2))):
            for t in range(0, n, gap):
                t += rng.integers(-3, 4)
                h = rng.integers(lo, hi) - 3 * k
                tier = (h - row) % 4 * .5                       # branches
                a = np.where((np.abs(off(t)) < np.maximum(.6, (h - row) * wide - tier)) & (row < h), c, a)
        solid = np.clip((row - 1) / 9, 0, 1) * np.ones(n)
        a[solid < np.tile(BAYER, (H // 4, n // 4))] = 0
    elif kind == "hills":
        top = 10 + 4 * np.sin(x * 2 * np.pi * 4 / n) + 3 * np.sin(x * 2 * np.pi * 10 / n + 1)
        a[(top > row)] = 1
        a[(top > row) & (top <= row + 1.6)] = 2
        front = 5 + 2.2 * np.sin(x * 2 * np.pi * 6 / n + 2) + 1.4 * np.abs(np.sin(x * 2 * np.pi * 40 / n))
        a[front > row] = 3
    else:                               # a town: 1 walls, 2 and 3 windows
        c = 0
        while c < n:
            w, h = int(rng.integers(9, 24)), int(rng.integers(6, 23))
            a[H - h:, c:c + w] = 1
            for y in range(H - h + 2, H - 1, 3):
                for i in range(c + 2, min(c + w - 2, n), 3):
                    if rng.random() < .45:
                        a[y, i:i + 1 + (w > 16)] = 2 if rng.random() < .8 else 3
            if h > 17:
                a[H - h - 2:H - h, c + w // 2] = 1
            c += w + int(rng.integers(0, 4))
    return a


SKY_ROWS, SKY_W = 136, 32                   # lines 0 to 135: what's below is always behind the road, or it's the haze


def sky_pattern():
    """16 colours from the top down, dithered into each other"""
    y = np.minimum(np.arange(SKY_ROWS) / 124, 1) ** .9 * 14.96
    b = np.tile(BAYER, (SKY_ROWS // 4 + 1, SKY_W // 4))[:SKY_ROWS]
    return np.minimum(np.floor(y[:, None] + b * .96), 15).astype(int)


def sky_colours(st):
    a, b, c = (rgb(v) for v in st["sky"])
    out = [mix(a, b, t / .55) if t < .55 else mix(b, c, (t - .55) / .45) for t in (k / 14 for k in range(15))]
    return out + [mix(rgb(st["sky"][2]), rgb(st["haze"]), .8)]


ORB = 48


def orb(kind):
    """What hangs in the sky, 48 x 48"""
    p = Pic(ORB, ORB)
    if kind == "sun":
        p.disc(24, 24, 21, "9cd8ff").disc(24, 24, 17, "ffe880").disc(24, 24, 14, "fff8c8")
    elif kind == "setting":
        p.disc(24, 24, 22, "ff9850", to="ffe070")
        for y in (28, 33, 38, 42):
            p.im[int(y * S):int((y + 1.4 + (y - 28) * .06) * S)] = 0
    elif kind == "neon":
        p.disc(24, 24, 22, "ffe868", to="ff3c9c")
        for y in (24, 29, 34, 38, 42):
            p.im[int(y * S):int((y + 1 + (y - 22) * .1) * S)] = 0
    elif kind == "moon":
        p.disc(24, 24, 17, "f0f0ff", to="b8bce0")
        for x, y, r in ((18, 18, 4), (30, 22, 3), (23, 32, 5), (32, 32, 2.4)):
            p.disc(x, y, r, "c4c8e4")
    elif kind == "cloud":
        for x, y, r in ((12, 30, 9), (22, 24, 12), (34, 27, 10), (41, 32, 6)):
            p.disc(x, y, r, "ffffff", to="c0d8f8")
        p.im[int(37 * S):] = 0
    return p


def boom(k):
    p = Pic(80, 48)
    star = lambda r0, r1, c, n=11: p.poly([(40 + (r1 if i % 2 else r0) * 1.6 * math.cos(i * math.pi / n), 24 + (r1 if i % 2 else r0) * math.sin(i * math.pi / n)) for i in range(2 * n)], c)
    for r, c in ((((14, 24), "e04010"), ((11, 19), "ff9020"), ((7, 13), "ffe860"), ((3, 7), "ffffff")) if k == 0 else
                 (((13, 23), "503830"), ((12, 19), "a03810"), ((9, 13), "ff8020"), ((4, 7), "ffd850")))[:4]:
        star(*r, c)
    return p


def dust():
    p = Pic(24, 12)
    for x, y, r in ((7, 7, 4.6), (16, 6, 4.8), (12, 4, 3.4)):
        p.disc(x, y, r, "f4f4f8", to="a8a8b4")
    return p


def mist(k):
    """A bank of fog, 64 x 16: thinner towards its edges, by leaving pixels out. 1 the haze, 2 its lit top"""
    y, x = np.mgrid[0:16, 0:64] + .5
    d = np.zeros((16, 64))
    for cx, cy, rx, ry in (((20, 10, 19, 5), (42, 9, 20, 6), (32, 7, 14, 6)) if k == 0 else ((16, 11, 15, 4), (34, 9, 24, 5), (50, 11, 13, 4))):
        d = np.maximum(d, 1.15 * np.exp(-(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2) * 1.3))
    d *= np.minimum(1, np.minimum(x, 64 - x) / 8)
    on = d > np.tile(BAYER, (4, 16)) + .06
    return np.where(on, np.where((d > .5) & (y < 8), 2, 1), 0)


# ---------------------------------------------------------------- the HUD's

def digits():
    """0-9, 16 x 24, 2 bits: 1 the edge, 2 and 3 the face"""
    f, out = ImageFont.truetype(FONT, 27 * S), b""
    for ch in "0123456789":
        im = Image.new("L", (16 * S, 24 * S))
        d = ImageDraw.Draw(im)
        x0, y0, x1, y1 = d.textbbox((0, 0), ch, font=f)
        d.text((8 * S - (x0 + x1) / 2, 12 * S - (y0 + y1) / 2), ch, font=f, fill=255)
        a = np.asarray(im.resize((16, 24), Image.BOX)) > 110
        g = np.pad(a, 1)
        edge = sum(np.roll(g, (dy, dx), (0, 1)) for dy in (-1, 0, 1) for dx in (-1, 0, 1))[1:-1, 1:-1] > 0
        out += pack2(np.where(a, np.where(np.arange(24)[:, None] < 12, 3, 2), np.where(edge, 1, 0)).ravel())
    return out


LOGO_W, LOGO_H, STRIP = 256, 48, 4


def logo():
    """6502 DRIVER, leaning, chrome over a horizon: 256 x 48, 2 bits, in strips of 4 lines with a palette each. 1 is the edge"""
    f = ImageFont.truetype(FONT, 46 * 4)
    im = Image.new("L", (300 * 4, 60 * 4))
    ImageDraw.Draw(im).text((20, 0), "6502 DRIVER", font=f, fill=255)
    im = im.crop(im.getbbox()).resize((236 * 4, 42 * 4), Image.LANCZOS)
    big = Image.new("L", (LOGO_W * 4, LOGO_H * 4))
    big.paste(im, (10 * 4, 3 * 4))
    big = big.transform(big.size, Image.AFFINE, (1, .22, -.22 * 26 * 4, 0, 1, 0), Image.BILINEAR)
    a = np.asarray(big.resize((LOGO_W, LOGO_H), Image.BOX)) > 120
    g = np.pad(a, 2)
    edge = sum(np.roll(g, (dy, dx), (0, 1)) for dy in (-1, 0, 1, 2) for dx in (-1, 0, 1, 2))[2:-2, 2:-2] > 0
    shades = [mix(rgb("1c3cb0"), rgb("d8f4ff"), k / 6) for k in range(7)] + [mix(rgb("5c1c08"), rgb("ffe860"), k / 6) for k in range(7)]
    img, pals, view = b"", [], np.zeros((LOGO_H, LOGO_W, 3))
    for y in range(0, LOGO_H, STRIP):
        face = [min(13, max(0, (v - 3) // 3)) for v in range(y, y + STRIP)]
        two = sorted(set(face))
        assert len(two) <= 2
        pals += [0, rgb555(rgb("08081c")), rgb555(shades[two[0]]), rgb555(shades[two[-1]])]
        px = np.where(a[y:y + STRIP], np.array([2 + (v != two[0]) for v in face])[:, None], np.where(edge[y:y + STRIP], 1, 0))
        for k in range(STRIP):
            view[y + k] = np.where(a[y + k][:, None], shades[face[k]], np.where(edge[y + k][:, None], rgb("08081c"), rgb("6e786e")))
        img += b"".join(pack2(px[:, x:x + 64].ravel()) for x in range(0, LOGO_W, 64))
    return img, pals, view


def banner(text, theme):
    """A line of big leaning letters, 256 x 24, made as the logo is; its palettes first"""
    W, H = lettering.BANNER_W, lettering.BANNER_H
    f = ImageFont.truetype(FONT, 24 * 4)
    im = Image.new("L", (W * 4, 40 * 4))
    x = 0
    for ch in text:                         # a little apart, for the edges
        ImageDraw.Draw(im).text((20 + x, 0), ch, font=f, fill=255)
        x += int(f.getlength(ch)) + 7
    ref = f.getbbox("H")
    im = im.crop((20, ref[1] - 2, 20 + x, ref[3] + 4)).resize((min(W - 16, round(x / 4)) * 4, 20 * 4), Image.LANCZOS)
    big = Image.new("L", (W * 4, H * 4))
    big.paste(im, ((W * 4 - im.width) // 2, 2 * 4))
    big = big.transform(big.size, Image.AFFINE, (1, .2, -.2 * 12 * 4, 0, 1, 0), Image.BILINEAR)
    a = np.asarray(big.resize((W, H), Image.BOX)) > 120
    g = np.pad(a, 2)
    edge = sum(np.roll(g, (dy, dx), (0, 1)) for dy in (-1, 0, 1, 2) for dx in (-1, 0, 1, 2))[2:-2, 2:-2] > 0
    c = [rgb(v) for v in lettering.THEMES[theme]]
    shade = lambda v: mix(c[0], c[1], v / 11) if v < 11 else mix(c[1], c[2], (v - 11) / 10)
    img, pals = b"", []
    for y in range(0, H, STRIP):
        pals += [0, rgb555(rgb("08081c")), rgb555(shade(y + 1)), rgb555(shade(y + 3))]
        px = np.where(a[y:y + STRIP], np.array([2, 2, 3, 3])[:, None], np.where(edge[y:y + STRIP], 1, 0))
        img += b"".join(pack2(px[:, x:x + 64].ravel()) for x in range(0, W, 64))
    return words(pals) + img


def font():
    """A page a line: 128 glyphs, its palette, and room for what gfx.c keeps there"""
    g, p = lettering.glyphs(), lettering.palettes(rgb, mix, rgb555)
    return b"".join(g[l].tobytes() + words(p[l]) + bytes(96) for l in range(8))


class Veiled:
    """The sun behind fog: its glow leaves pixels out, so it's right on any part of the sky"""
    y, x = np.mgrid[0:ORB, 0:ORB] + .5
    r = np.hypot(x - ORB / 2, y - ORB / 2)
    on = np.clip((23.5 - r) / 14, 0, 1) ** 1.5 > np.tile(BAYER, (ORB // 4, ORB // 4))
    idx = [np.where(r < 9.5, 1, np.where(r < 12, 2, np.where(on, np.where(r < 17, 3, 4), 0)))]

    def palette(self, k):
        return np.vstack([[rgb(c) for c in ("fffbe8", "fdf3d4", "ece6d0", "d0d2c8")], np.zeros((11, 3))])


# ---------------------------------------------------------------- putting it together

FADES = 12                  # of the road, by distance
ROAD_FADE = [0, .02, .05, .1, .16, .24, .33, .45, .6, .75, .88, 1]
SPR_FADE = [0, .16, .42, .72]
FOG_SPR = [.05, .4, .7, .92]
# Where each fade begins, in segments. In fog they're even steps of a haze that's whole just before the road ends
CLEAR_Z = [0, 1.5, 2, 2.5, 3, 4, 5.5, 7.5, 10, 13, 17, 21]
FOG_FADE = [.03] + [k / 11 for k in range(1, 12)]
FOG_Z = [0] + [1 + 2.5 * (-math.log(1 - min(f, .985))) ** (1 / 1.5) for f in FOG_FADE[1:]]


def road_palettes(st):
    """A page: 12 fades of (light, dark), then the mountains', and one that shows nothing"""
    haze, k, out = rgb(st["haze"]), st["fade"], b""
    for f in FOG_FADE if st["sight"] < 25 else ROAD_FADE:
        # the stripes melt together before they're too fine to draw
        for dark in (0, 1):
            m = min(1, f * 2.2)
            pair = lambda key: mix(rgb(st[key][dark]), (rgb(st[key][0]) + rgb(st[key][1])) / 2, m)
            line = rgb(st["line"]) if not dark else mix(rgb(st["road"][1]), rgb(st["line"]), .5 * m)
            out += words([rgb555(mix(c, haze, f * k)) for c in (pair("road"), pair("verge"), pair("kerb"), line)])
    out += words([0] + [rgb555(rgb(c)) for c in st["far"]]) + bytes(8)
    return out + bytes(256 - len(out))


def spr_palette(c, haze=None, f=0):
    return words([0] + [rgb555(v if haze is None else mix(v, haze, f)) for v in c])


def cells(on):
    """A picture's bytes: in columns of 64 pixels at most, as a sprite is no wider"""
    return b"".join(pack4(on[:, x:x + 64].ravel()) for x in range(0, on.shape[1], 64))


def table(pics, base):
    """(a (width, height, offset) each, the bytes)"""
    out, blob, seen = [], b"", {}
    for a in pics:
        b = cells(a)
        if (a.shape, b) not in seen:            # the biggest two sizes of scenery are the same
            seen[a.shape, b] = base + len(blob)
            blob += b
        out.append((a.shape[1], a.shape[0], seen[a.shape, b]))
    return out, blob


def main():
    for d in ("images", "src/gen"):
        (ROOT / d).mkdir(parents=True, exist_ok=True)

    road, at, wide = b"", [], []
    for w in WIDTHS:
        at.append(len(road))
        wide.append(road_pixels(w))
        road += pack2(road_line(w))
    (ROOT / "images/road.bin").write_bytes(road)

    # what every stage has. Colourings, in this order: day, night; and paints
    paints = ("blue", "yellow", "red")
    cc = [colouring(p, n) for n in (0, 1) for p in paints]
    by = lambda f, name: [list(v) for v in zip(*[sizes(name, f(c)) for c in cc])]
    cars, trucks = Art(by(car, "car")), Art(by(truck, "truck"))
    signs = Art([list(v) for v in zip(*[sizes("chevron", chevron(c)) + arch(c) for c in (SIGN, SIGN_N)])])
    small = 2 / 3
    pc = [colouring(p, n) for n in (0, 1) for p in ("red", "blue")]
    pl = [[player(t, c).sample(w, h) for c in pc] for w, h in ((76, 28.5), (76 * small, 28.5 * small)) for t in TURNS]
    us = Art(pl)
    fx = Art([[boom(k).sample(w, h)] for w, h in ((48, 32),) for k in (0, 1)] + [[dust().sample(w, h)] for w, h in ((24, 12), (16, 8))])
    common = cars.idx + trucks.idx + signs.idx + us.idx + fx.idx + [mist(0), mist(1)]
    tab, blob = table(common, 0)
    (ROOT / "images/pics.bin").write_bytes(blob)
    n = len(SIZES)
    names, pic = [], 0
    for nm, many in (("CAR", n), ("TRUCK", n), ("CHEV", n), ("POLE", 3), ("BEAM", 6), ("GOAL", 6), ("US", 6), ("BOOM", 2), ("DUST", 2), ("MIST", 2)):
        names.append((nm, pic))
        pic += many

    big, lg = digits(), logo()
    (ROOT / "images/hud.bin").write_bytes(big + bytes(len(lg[0])))
    (ROOT / "images/logo.bin").write_bytes(lg[0])
    (ROOT / "images/font.bin").write_bytes(font())
    (ROOT / "images/banners.bin").write_bytes(b"".join(banner(*v) for v in lettering.BANNERS))
    (ROOT / "images/sky.bin").write_bytes(pack4(sky_pattern().ravel()))

    # the stages
    stage = []
    art = {}
    for i, st in enumerate(STAGES):
        pair = []
        for key in ("tall", "low"):
            nm = st[key]
            if st["name"] == "PINE PASS":
                nm = "snow" + nm
            if nm not in art:
                f, wh = SCENERY[nm]
                art[nm] = Art([[p] for p in sizes(nm, f(), wh)])
            pair.append(art[nm])
        stage.append(pair)
    tall_max = max(len(table(t.idx, 0)[1]) for t, _ in stage)
    low_max = max(len(table(l.idx, 0)[1]) for _, l in stage)
    for i, (st, (tall, low)) in enumerate(zip(STAGES, stage)):
        night = st["name"] == "NIGHT DRIVE"
        haze = rgb(st["haze"])
        fades = FOG_SPR if st["sight"] < 25 else [v * st["fade"] for v in SPR_FADE]
        fade4 = lambda c: b"".join(spr_palette(c, haze, f) for f in fades)
        ob = Veiled() if st["orb"] == "veiled" else Art([[orb(st["orb"]).sample(ORB, ORB)]]) if st["orb"] else None
        k = 3 * night
        pal = road_palettes(st)
        pal += fade4(cars.palette(k)) + fade4(cars.palette(k + 1)) + fade4(trucks.palette(k)) + fade4(trucks.palette(k + 1))
        pal += fade4(tall.palette(0)) + fade4(low.palette(0)) + fade4(signs.palette(int(night))) + fade4(cars.palette(k + 2))
        pal += spr_palette(us.palette(2 * night)) + spr_palette(us.palette(2 * night + 1)) + spr_palette(fx.palette(0))
        pal += spr_palette(ob.palette(0)) if ob else bytes(32)
        pal += spr_palette(np.vstack([haze, mix(haze, rgb("ffffff"), .35), np.zeros((13, 3))]))
        pal += words([rgb555(c) for c in sky_colours(st)])
        tt, tb = table(tall.idx, 0)
        lt, lb = table(low.idx, 0)
        L = length(st)
        info = struct.pack("<HBBBB", L, st["time"], st["extra"], st["sight"], ["Coast", "Mesa", "Night", "City", "Pass", "Moor"].index(st["song"]))
        info += st["name"].encode() + b"\0"
        head = info.ljust(32, b"\0") + script(st)
        for t in (tt, lt):
            head += bytes(v[0] for v in t) + bytes(v[1] for v in t) + words([v[2] for v in t])
        far = pack2(mountains(st["mountains"], i + 1).ravel())
        far += pack4(ob.idx[0].ravel()) if ob else bytes(ORB * ORB // 2)
        (ROOT / f"images/stage{i + 1}.bin").write_bytes(head.ljust(512, b"\0") + pal + tb.ljust(tall_max, b"\0") + far + lb.ljust(low_max, b"\0"))
        pal_n = len(pal)

    arr = lambda t, nm, v: [f"const {t} {nm}[{len(v)}] = {{"] + ["    " + ", ".join(map(str, v[k:k + 20])) + "," for k in range(0, len(v), 20)] + ["};"]
    h = ["/* Generated by tools/gen_art.py: do not edit by hand. */", "#ifndef ASSETS_H", "#define ASSETS_H", "#include <stdint.h>", "",
         f"#define ROAD_BYTES {len(road)}", f"#define ROAD_IMAGES {len(WIDTHS)}", f"#define ROAD_PAD {ROAD_PAD}", f"#define WIDTH_MAX {WIDTH_MAX}",
         f"#define PICS_BYTES {len(blob)}", f"#define HUD_BYTES {(ROOT / 'images/hud.bin').stat().st_size}", f"#define SIZES {n}",
         f"#define TALL_BYTES {tall_max}", f"#define LOW_BYTES {low_max}", f"#define FAR_ROWS {FAR_ROWS}", f"#define FAR_W {FAR_W}", f"#define ORB {ORB}",
         f"#define SKY_ROWS {SKY_ROWS}", f"#define SKY_W {SKY_W}", f"#define LOGO_W {LOGO_W}", f"#define LOGO_H {LOGO_H}", f"#define PAL_BYTES {pal_n}", f"#define FADES {FADES}", ""]
    h += [f"#define PIC_{a} {b}" for a, b in names] + [f"#define PIC_COMMON {len(tab)}", ""]
    h += ["extern const uint16_t road_at[ROAD_IMAGES], road_w[ROAD_IMAGES];", "extern const uint8_t road_half[ROAD_IMAGES];",
          "extern const uint8_t common_w[PIC_COMMON], common_h[PIC_COMMON];", "extern const uint16_t common_at[PIC_COMMON];",
          "extern const uint16_t fade_z[2][FADES]; /* 8.8 segments: clear, and in fog */", "extern const uint8_t size_for[SIZES];", "extern const uint8_t patterns[];", "extern const uint16_t logo_pal[LOGO_H / 4 * 4];", "", "#endif", ""]
    (ROOT / "src/gen/assets.h").write_text("\n".join(h))
    c = ["/* Generated by tools/gen_art.py: do not edit by hand. */", '#include "assets.h"', ""]
    c += arr("uint16_t", "road_at", at) + arr("uint16_t", "road_w", wide) + arr("uint8_t", "road_half", WIDTHS)
    c += arr("uint8_t", "common_w", [t[0] for t in tab]) + arr("uint8_t", "common_h", [t[1] for t in tab]) + arr("uint16_t", "common_at", [t[2] for t in tab])
    c += ["const uint16_t fade_z[2][FADES] = {"] + ["    {" + ", ".join(str(round(v * 256)) for v in z) + "}," for z in (CLEAR_Z, FOG_Z)] + ["};"]
    c += arr("uint8_t", "size_for", SIZES) + arr("uint8_t", "patterns", [v for nm in NAMES for v in PATTERNS[nm]]) + arr("uint16_t", "logo_pal", lg[1])
    (ROOT / "src/gen/assets.c").write_text("\n".join(c) + "\n")
    print(f"road {len(road)}, pictures {len(blob)}, tall {tall_max}, low {low_max}, far {len(far)}, hud {(ROOT / 'images/hud.bin').stat().st_size}, palettes {pal_n}")
    if "--sheet" in sys.argv:
        sheet(Path(sys.argv[sys.argv.index("--sheet") + 1]), cars, trucks, signs, us, fx, art, lg)


def sheet(out, cars, trucks, signs, us, fx, art, lg):
    im = np.full((1500, 900, 3), (110, 120, 110), float)
    x = y = 4
    tall = 0
    def row(a, k=0, only=None):
        nonlocal x, y, tall
        pal = np.vstack([[0, 0, 0], a.palette(k)])
        for p in a.idx if only is None else a.idx[only]:
            if x + p.shape[1] > 890:
                x, y, tall = 4, y + tall + 4, 0
            v = im[y:y + p.shape[0], x:x + p.shape[1]]
            v[p > 0] = pal[p[p > 0]]
            x, tall = x + p.shape[1] + 4, max(tall, p.shape[0])
        x, y, tall = 4, y + tall + 4, 0
    for k in (0, 1, 2, 3):
        row(cars, k)
    row(trucks, 0), row(trucks, 1), row(signs), row(us, 0), row(us, 1), row(us, 2), row(fx)
    for a in art.values():
        row(a)
    im[y:y + LOGO_H, 4:4 + LOGO_W] = lg[2]
    im = im[:y + LOGO_H + 4]
    Image.fromarray(im.clip(0, 255).astype(np.uint8)).resize((1800, im.shape[0] * 2), Image.NEAREST).save(out / "sheet.png")


if __name__ == "__main__":
    main()
