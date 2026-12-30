"""Draws all icons and packs them into art/icons.bin. Ours alone: lines and circles, no pictures from elsewhere.

  pip install pillow==12.2.0 numpy==2.3.5
  python tools/art/icons.py [preview.png]

Each is 72 dots wide and high, drawn eight times larger and shrunk. Lines sit on whole dots, so they stay sharp.
Packed: for each icon in the order of art::Icon, 72x72 colors (RGB565) and then 72x72 strengths (0..255).
After them the five of the bottom bar, 28x20 strengths each: they take the color of their tab.
"""
import math
import pathlib
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

N, S = 72, 8
CYAN, MAGENTA, YELLOW, GREEN, ORANGE, VIOLET, WHITE, RED = "00E5FF", "FF2E88", "FCEE0A", "39FF88", "FF9A3C", "A56BFF", "DDE6FF", "FF4A4A"
BLUE, CORAL = "4C8CFF", "FF8F7F"


def rgb(c):
    return np.array([int(c[i:i + 2], 16) for i in (0, 2, 4)], float)


class Icon:
    """a: its main color, b: the second one. Coordinates are dots, y goes down."""

    def __init__(self, a, b):
        self.colors, self.color, self.alpha, self.light = (rgb(a), rgb(b), np.array([255., 255, 255])), np.zeros((N, N, 3)), np.zeros((N, N)), []

    def _mask(self, draw):
        im = Image.new("L", (N * S, N * S))
        draw(ImageDraw.Draw(im))
        return np.asarray(im.resize((N, N), Image.Resampling.BOX), float) / 255

    def _over(self, color, k):
        a = k + self.alpha * (1 - k)
        n = np.where(a > 0, k / np.maximum(a, 1e-6), 0)[..., None]
        self.color += (color - self.color) * n
        self.alpha = a

    def _neon(self, mask, c, strength=1.0):
        y = np.linspace(0, 1, N)[:, None, None]
        base = self.colors[c]
        self._over(np.broadcast_to(base + (255 - base) * (.5 - .5 * y), (N, N, 3)), mask * strength)  # lit from above
        if strength > .6:
            self.light.append((mask, base))

    @staticmethod
    def _snap(p, w):
        return [(math.floor(x) + .5, math.floor(y) + .5) if w % 2 else (round(x), round(y)) for x, y in p] if w == int(w) else p

    # Dark glass behind the lines
    def glass(self, *p, dark=.86):
        m = self._mask(lambda d: d.polygon([(x * S, y * S) for x, y in p], 255))
        self._glass(m, dark)

    def _glass(self, m, dark=.86):
        yy, xx = np.mgrid[0:N, 0:N] / N
        k = (1 - dark) * (1.5 - yy) + .10 * (np.abs(xx + yy * .8 - .72) < .09)  # a gleam across it
        self._over(rgb("070816") + (self.colors[0] - rgb("070816")) * k[..., None], m * .96)

    def line(self, *p, w=3, c=0, close=False, k=1.0):
        q = [(x * S, y * S) for x, y in self._snap(p, w)]
        if close:
            q += q[:2]

        def draw(d):
            d.line(q, 255, int(w * S), joint="curve")
            if not close:
                for x, y in (q[0], q[-1]):
                    d.rectangle([x - w * S / 2, y - w * S / 2, x + w * S / 2 - 1, y + w * S / 2 - 1], 255) if self._straight(q) else d.ellipse([x - w * S / 2, y - w * S / 2, x + w * S / 2, y + w * S / 2], 255)
        self._neon(self._mask(draw), c, k)

    @staticmethod
    def _straight(q):
        return all(a[0] == b[0] or a[1] == b[1] for a, b in zip(q, q[1:]))

    def shape(self, *p, w=3, c=0, dark=.86):
        self.glass(*p, dark=dark)
        self.line(*p, w=w, c=c, close=True)

    def fill(self, *p, c=0, k=1.0):
        self._neon(self._mask(lambda d: d.polygon([(x * S, y * S) for x, y in p], 255)), c, k)

    def ring(self, x, y, r, w=3, c=0, a=0, b=360, glass=False, ry=None, k=1.0):
        ry = ry or r
        if glass:
            self._glass(self._mask(lambda d: d.ellipse([(x - r) * S, (y - ry) * S, (x + r) * S, (y + ry) * S], 255)))
        h = w / 2
        self._neon(self._mask(lambda d: d.arc([(x - r - h) * S, (y - ry - h) * S, (x + r + h) * S - 1, (y + ry + h) * S - 1], a, b, 255, int(w * S))), c, k)

    def dot(self, x, y, r, c=0, k=1.0):
        self._neon(self._mask(lambda d: d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S - 1, (y + r) * S - 1], 255)), c, k)

    def box(self, x, y, w, h, c=0, k=1.0):
        self._neon(self._mask(lambda d: d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], 255)), c, k)

    def done(self):
        glow = np.zeros((N, N, 3))
        for mask, base in self.light:
            for r, k in ((1.6, .5), (5, .75)):
                b = np.asarray(Image.fromarray((mask * 255).astype("uint8")).filter(ImageFilter.GaussianBlur(r)), float) / 255
                glow = np.maximum(glow, b[..., None] * base * k)
        g = np.clip(glow.max(axis=2) / 255, 0, 1)
        hue = glow / np.maximum(glow.max(axis=2, keepdims=True), 1) * 255
        lit = np.clip(self.color + glow * .35, 0, 255)
        a = self.alpha + g * (1 - self.alpha)
        color = (lit * self.alpha[..., None] + hue * (g * (1 - self.alpha))[..., None]) / np.maximum(a, 1e-6)[..., None]
        edge = np.minimum(np.minimum(np.arange(N), np.arange(N)[::-1]) / 5, 1)  # nothing may end in a straight cut
        return np.clip(color, 0, 255), np.where(self.alpha > .5, a, a * np.minimum.outer(edge, edge))


def cut(x0, y0, x1, y1, n=6):  # a box without two of its corners, as everything here
    return (x0, y0), (x1 - n, y0), (x1, y0 + n), (x1, y1), (x0 + n, y1), (x0, y1 - n)


def around(x, y, r, n, turn=0.):
    return [(x + r * math.cos(turn + i * 2 * math.pi / n), y + r * math.sin(turn + i * 2 * math.pi / n)) for i in range(n)]


def clock(i):
    i.ring(36, 36, 25, 3, glass=True)
    for k in range(12):
        a = k * math.pi / 6
        big = k % 3 == 0
        i.line((36 + (16 if big else 19) * math.sin(a), 36 - (16 if big else 19) * math.cos(a)), (36 + 21 * math.sin(a), 36 - 21 * math.cos(a)), w=2, c=0 if big else 1, k=1 if big else .8)
    i.line((36, 36), (36, 21), w=3, c=2)
    i.line((36, 36), (46, 42), w=3, c=1)
    i.dot(36.5, 36.5, 3, 2)


def cloud(i, x, y, s=1.):
    p = []
    for cx, cy, r, a, b in ((-13, 3, 9, 90, 262), (-3, -6, 12, 190, 325), (12, 1, 11, 270, 450)):
        p += [(x + s * (cx + r * math.cos(math.radians(t))), y + s * (cy + r * math.sin(math.radians(t)))) for t in range(a, b, 6)]
    i.glass(*p)
    i.line(*p, w=2.8, close=True)


def weather(i):
    i.ring(48, 23, 9, 3, c=1, glass=True)
    for k in range(8):
        a = k * math.pi / 4
        i.line((48 + 13 * math.cos(a), 23 + 13 * math.sin(a)), (48 + 16 * math.cos(a), 23 + 16 * math.sin(a)), w=2, c=1)
    cloud(i, 33, 36, 1.12)
    for x, y in ((24, 53), (34, 56), (44, 53)):
        i.line((x + 2, y), (x - 1, y + 7), w=2.6, c=0)


def radio(i):
    i.ring(36, 37, 23, 3, a=180, b=360)
    for x in (9, 53):
        i.shape(*cut(x, 36, x + 10, 57, 4))
    i.line((23, 47), (28, 47), (31, 38), (36, 56), (40, 42), (43, 47), (49, 47), w=2.6, c=1)


def notes(i):
    p = [(36 + 10 * math.cos(math.radians(t)), 21 + 10 * math.sin(math.radians(t))) for t in range(180, 361, 10)] + [(36 + 10 * math.cos(math.radians(t)), 37 + 10 * math.sin(math.radians(t))) for t in range(0, 181, 10)]
    i.shape(*p)
    for y in (20, 26, 32):
        i.box(29, y, 6, 2, 1)
        i.box(37, y, 6, 2, 1)
    i.line((19, 34), (19, 38), w=3)
    i.line((53, 34), (53, 38), w=3)
    i.ring(36.5, 37.5, 17, 3, a=0, b=180)
    i.line((36, 55), (36, 62), w=3)
    i.line((26, 62), (46, 62), w=3)


def board(i):
    i.shape(*cut(14, 14, 58, 62, 9))
    i.glass(*cut(26, 8, 46, 19, 4))
    i.shape(*cut(26, 9, 46, 18, 4), c=1)
    for k, y in enumerate((29, 40, 51)):
        i.line((20, y), (23, y + 3), (28, y - 4), w=2.6, c=1 if k < 2 else 0) if k < 2 else i.line((21, y - 3), (27, y - 3), (27, y + 3), (21, y + 3), w=2, close=True)
        i.box(33, y - 1, 18 if k != 1 else 13, 3, 0, .9)


def settings(i):
    p = []
    for k in range(8):
        a = k * math.pi / 4 + math.pi / 8
        for r, d in ((19.5, -.25), (26, -.17), (26, .17), (19.5, .25)):
            p.append((36.5 + r * math.cos(a + d), 36.5 + r * math.sin(a + d)))
    i.shape(*p)
    i.ring(36.5, 36.5, 9.5, 3, c=1, glass=True)
    i.dot(36.5, 36.5, 3, 2)


def battery(i):
    i.box(29, 8, 14, 4)
    i.shape(*cut(20, 15, 52, 63, 7))
    for k in range(3):
        i.box(26, 51 - k * 8, 21, 5, 0, .5 - k * .1)
    i.fill((41, 20), (27, 41), (35, 41), (31, 58), (46, 35), (38, 35), c=1)


def system(i):
    for k in range(5):
        v = 21 + k * 7
        for b in ((v, 8, 3, 7), (v, 57, 3, 7), (8, v, 7, 3), (57, v, 7, 3)):
            i.box(*b, 0, .85)
    i.shape(*cut(17, 17, 54, 54, 8))
    i.line(*cut(26, 26, 45, 45, 5), w=2, c=1, close=True)
    i.box(33, 33, 6, 6, 2)


def hopper(i):  # a boot with a rocket in its heel
    i.shape((25, 11), (42, 11), (42, 34), (58, 40), (60, 49), (25, 49))
    i.box(25, 17, 17, 3, 1)
    i.line((42, 34), (36, 34), w=2, c=0, k=.8)
    i.box(24, 51, 37, 3)
    for x, n in ((29, 11), (37, 7), (45, 9), (53, 6)):
        i.fill((x - 2, 56), (x + 3, 56), (x + .5, 56 + n), c=1)


def worm(i):
    q = [(12, 56), (12, 43), (28, 43), (28, 56), (44, 56), (44, 28), (24, 28), (24, 14), (50, 14)]
    i.line(*q, w=9)
    for (x0, y0), (x1, y1) in zip(q, q[1:]):
        n = max(1, int((abs(x1 - x0) + abs(y1 - y0)) / 7))
        for k in range(n):
            i._over(rgb("05140C"), i._mask(lambda d, x=x0 + (x1 - x0) * k / n, y=y0 + (y1 - y0) * k / n: d.rectangle([(x - 1) * S, (y - 1) * S, (x + 2) * S, (y + 2) * S], 255)) * .8)
    i.shape(*cut(45, 7, 61, 22, 5), dark=.7)
    i.dot(54, 14, 2.6, 2)
    i.box(56, 40, 7, 7, 1)


def breaker(i):
    for r, y in enumerate((11, 22)):
        for k in range(3):
            if (r, k) == (1, 1):
                continue
            i.shape(*cut(9 + k * 19, y, 24 + k * 19, y + 7, 3), w=2, c=r and k == 2)
    i.line((36, 24), (31, 29), w=2, c=2, k=.8)
    i.line((38, 25), (43, 28), w=2, c=2, k=.8)
    i.line((26, 52), (34, 38), w=2, c=1, k=.5)
    i.dot(37.5, 35.5, 5, 2)
    i.shape(*cut(18, 55, 52, 61, 3), c=1)


def heart(x, y, r):
    return [(x + r * 16 * math.sin(t) ** 3 / 17, y - r * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) / 17) for t in (k * math.pi / 30 for k in range(60))]


def solitaire(i):
    i.shape((11, 20), (33, 11), (41, 49), (19, 58))
    i.glass(*cut(28, 15, 60, 62, 7))
    i.shape(*cut(28, 15, 60, 62, 7))
    i.fill(*heart(44.5, 39, 11), c=0)
    i.line((34, 27), (36, 21), (38, 27), w=2, c=1)
    i.line((50, 50), (52, 56), (54, 50), w=2, c=1)


def mines(i):
    for k in range(8):
        a = k * math.pi / 4
        i.line((36.5 + 18 * math.cos(a), 38.5 + 18 * math.sin(a)), (36.5 + 25 * math.cos(a), 38.5 + 25 * math.sin(a)), w=4 if k % 2 == 0 else 3, c=0)
    i.ring(36.5, 38.5, 17, 3, glass=True)
    i.ring(36.5, 38.5, 11, 2, c=1, a=190, b=280)
    i.dot(36.5, 38.5, 5, 1)


def merge(i):
    i.shape(*cut(8, 20, 30, 42, 5))
    i.shape(*cut(42, 20, 64, 42, 5), c=1)
    for x, c in ((19, 0), (53, 1)):
        i.line((x - 4, 27), (x + 4, 27), (x + 4, 31), (x - 4, 31), (x - 4, 35), (x + 4, 35), w=2, c=c)
    i.fill((32, 27), (36, 31.5), (32, 36), c=2)
    i.fill((41, 27), (37, 31.5), (41, 36), c=2)
    for x in (18, 53):
        i.line((x, 46), (x, 52), (x + (12 if x < 30 else -12), 52), w=2, c=0 if x < 30 else 1)
    i.line((36, 48), (36, 58), w=3, c=2)
    i.fill((29, 55), (44, 55), (36.5, 63), c=2)


def drop(i):
    def cell(x, y, c):
        i.shape(*cut(x, y, x + 13, y + 13, 4), w=3, c=c, dark=.7)
    for x, y in ((29, 8), (29, 22), (43, 22)):
        cell(x, y, 0)
    for x in (15, 50):
        i.box(x + 6, 11, 2, 10, 0, .4)
    for k in range(4):
        if k != 2:
            cell(8 + k * 14, 50, 1)
    i.line((43, 42), (43, 47), w=2, c=2, k=.7)


def drive(i):
    i.fill((8, 62), (28, 30), (31, 30), (15, 62), c=1, k=.45)
    i.fill((64, 62), (44, 30), (41, 30), (57, 62), c=1, k=.45)
    i.shape((22, 34), (27, 20), (45, 20), (50, 34))
    i.shape((13, 38), (20, 34), (52, 34), (59, 38), (59, 52), (13, 52))
    i.box(18, 41, 9, 4, 1)
    i.box(46, 41, 9, 4, 1)
    i.box(29, 42, 15, 2, 0, .8)
    i.box(17, 54, 8, 6)
    i.box(48, 54, 8, 6)


def raid(i):
    i.shape((36.5, 8), (42, 28), (62, 46), (62, 52), (42, 47), (40, 55), (33, 55), (31, 47), (11, 52), (11, 46), (31, 28))
    i.fill((36.5, 22), (39.5, 34), (33.5, 34), c=2)
    for x in (17, 56):
        i.box(x - 1, 32, 2, 9, 1)
    for x in (34, 39):
        i.fill((x - 2.5, 57), (x + 2.5, 57), (x, 65), c=1)


def echo_pads(i):
    for k, (x, y) in enumerate(((36.5, 20), (20.5, 48), (52.5, 48))):
        i.shape(*around(x, y, 14, 6, math.pi / 6), c=(0, 1, 0)[k])
    i.fill(*around(36.5, 20, 8, 6, math.pi / 6), c=2)
    i.ring(36.5, 39, 5, 2, c=2, k=.7)


def code(i):
    i.ring(36.5, 27, 12, 4, a=180, b=360)
    i.line((24, 27), (24, 33), w=4)
    i.line((48, 27), (48, 33), w=4)
    i.shape(*cut(16, 33, 56, 62, 7))
    for k in range(4):
        i.dot(24.5 + k * 8, 43.5, 2.5, (1, 1, 2, 0)[k])
    i.box(23, 51, 26, 3, 1, .9)


def rally(i):
    i.box(10, 14, 5, 26)
    i.box(57, 32, 5, 26, 1)
    for y in range(10, 62, 9):
        i.box(35, y, 2, 5, 2, .4)
    for k, (x, y) in enumerate(((21, 23), (28, 28), (35, 33))):
        i.dot(x, y, 1.6 + k * .5, 0, .35 + k * .15)
    i.dot(44, 39, 5.5, 2)


def trails(i):
    i.line((9, 58), (9, 30), (26, 30), (26, 14), (48, 14), w=4)
    i.line((62, 12), (62, 42), (42, 42), (42, 58), (24, 58), w=4, c=1)
    i.fill((47, 7), (57, 15), (47, 22), c=2)
    i.fill((25, 51), (15, 59), (25, 66), c=2)


def quick(i):
    i.shape((42, 7), (18, 39), (33, 39), (28, 65), (54, 30), (39, 30))
    i.line((8, 24), (18, 24), w=2, c=1)
    i.line((6, 46), (15, 46), w=2, c=1)
    i.line((54, 48), (65, 48), w=2, c=1)
    i.line((57, 20), (64, 20), w=2, c=1)


def four(i):
    i.shape(*cut(8, 12, 64, 60, 8))
    for r in range(3):
        for k in range(4):
            x, y = 17.5 + k * 12.7, 21.5 + r * 14.5
            on = (r, k) in ((2, 0), (1, 1), (0, 2)) or (r, k) in ((2, 1), (2, 2), (1, 2))
            i.dot(x, y, 4.6, 0 if r + k == 2 else 1) if on else i.ring(x, y, 4, 1.6, c=0, k=.5)


def checkers(i):
    for k in (2, 1, 0):
        y = 28 + k * 10
        side = [(12, y)] + [(36.5 - 24.5 * math.cos(math.radians(t)), y + 9 + 10 * math.sin(math.radians(t))) for t in range(0, 181, 9)] + [(61, y)]
        i.glass(*side)
        i.line(*side, w=2.4, c=k % 2)
    i.ring(36.5, 28, 24.5, 3, ry=11, glass=True)
    i.line((26, 31), (27, 22), (32, 27), (36.5, 20), (41, 27), (46, 22), (47, 31), w=2.6, c=2, close=True)


def dots(i):
    i.box(14, 14, 22, 22, 1, .45)
    for a, b in (((14, 14), (36, 14)), ((14, 14), (14, 58)), ((36, 14), (36, 36)), ((14, 36), (36, 36)), ((36, 58), (58, 58)), ((58, 36), (58, 58))):
        i.line(a, b, w=3)
    for y in range(3):
        for x in range(3):
            i.dot(14.5 + x * 22, 14.5 + y * 22, 5, 2 if (x + y) % 2 else 1)


def reversi(i):
    i.ring(27.5, 42.5, 18, 3, glass=True)
    i.ring(27.5, 42.5, 12, 2, k=.6)
    i.ring(47.5, 27.5, 17, 3, c=1, glass=True)
    i.dot(47.5, 27.5, 11.5, 1)
    i.line((58, 50), (52, 60), w=2, c=2, k=.7)
    i.line((14, 20), (20, 11), w=2, c=2, k=.7)


def puck(i):
    i.ring(36.5, 49, 24.5, 3, ry=10, glass=True)
    i.ring(36.5, 43, 24.5, 3, ry=10, glass=True)
    i.ring(36.5, 41, 11, 2.4, c=1, ry=4.5, glass=True)
    i.glass((30, 17), (43, 17), (43, 41), (30, 41))
    i.line((30, 41), (30, 22), w=3, c=1)
    i.line((43, 41), (43, 22), w=3, c=1)
    i.ring(36.5, 19, 9, 3, c=1, ry=6, glass=True)


def tip(i):
    for k in range(4):
        y = 52 - k * 9
        i.ring(30.5, y, 20, 2.6, ry=7.5, glass=True)
    i.ring(30.5, 25, 12, 2, c=1, ry=4)
    i.ring(53.5, 21.5, 10, 2.6, c=1, glass=True)
    i.line((53, 15), (53, 28), w=2, c=2)
    i.line((49, 21), (58, 21), w=2, c=2)


def discount(i):
    i.shape((9, 34), (31, 10), (62, 10), (62, 41), (39, 63))
    i.dot(53.5, 18.5, 3, 2)
    i.ring(29.5, 32.5, 5, 2.6, c=1)
    i.ring(43.5, 44.5, 5, 2.6, c=1)
    i.line((45, 27), (29, 50), w=2.8, c=1)


def calc(i):
    i.shape(*cut(15, 8, 57, 64, 8))
    i.line(*cut(21, 14, 50, 24, 3), w=2, c=1, close=True)
    i.box(39, 18, 3, 3, 1)
    i.box(44, 18, 3, 3, 1)
    for r in range(3):
        for k in range(3):
            i.box(22 + k * 10, 31 + r * 10, 7, 6, 1 if k == 2 else 0, 1 if k == 2 else .8)


def pays(i):
    i.ring(36.5, 38.5, 24, 3, glass=True)
    for k in range(6):
        a = k * math.pi / 3 + .3
        i.line((36.5 + 8 * math.cos(a), 38.5 + 8 * math.sin(a)), (36.5 + 22 * math.cos(a), 38.5 + 22 * math.sin(a)), w=2, k=.7)
    a, b = -.3 - math.pi / 3 * 2 + .6, -.3 - math.pi / 3 + .6
    i.fill((36.5, 38.5), *[(36.5 + 21 * math.cos(a + (b - a) * t / 8), 38.5 + 21 * math.sin(a + (b - a) * t / 8)) for t in range(9)], c=1, k=.65)
    i.ring(36.5, 38.5, 7, 3, glass=True, c=2)
    i.fill((30, 6), (43, 6), (36.5, 18), c=2)


def dice(i):
    top, left, right = [(36, 8), (61, 21), (36, 34), (11, 21)], [(11, 21), (36, 34), (36, 63), (11, 49)], [(61, 21), (36, 34), (36, 63), (61, 49)]
    for p, d in ((top, .7), (left, .84), (right, .93)):
        i.glass(*p, dark=d)
    for p in (top, left, right):
        i.line(*p, w=2.8, close=True)
    for x, y in ((26, 21), (36, 21), (46, 21)):
        i.dot(x + .5, y + .5, 2.8, 1)
    for x, y in ((18, 33), (29, 50)):
        i.dot(x + .5, y + .5, 2.8, 1)
    for x, y in ((43, 40), (54, 33), (48, 43), (43, 53), (54, 47)):
        i.dot(x + .5, y + .5, 2.5, 1)


def scores(i):
    i.ring(18, 23, 8, 3, a=60, b=290)
    i.ring(55, 23, 8, 3, a=250, b=480)
    i.shape((20, 10), (53, 10), (50, 31), (41, 42), (32, 42), (23, 31))
    i.line((36, 44), (36, 53), w=5)
    i.shape(*cut(23, 54, 49, 62, 3))
    i.fill(*[(36.5 + (8 if k % 2 == 0 else 3.4) * math.sin(k * math.pi / 5), 24.5 - (8 if k % 2 == 0 else 3.4) * math.cos(k * math.pi / 5)) for k in range(10)], c=1)


def light(i):
    p = [(36.5 + 18 * math.cos(math.radians(t)), 27.5 + 18 * math.sin(math.radians(t))) for t in range(125, 416, 6)] + [(44, 50), (29, 50)]
    i.shape(*p)
    i.line((30, 27), (33, 34), (36.5, 26), (40, 34), (43, 27), w=2, c=1)
    i.line((33, 34), (33, 47), w=2, c=1, k=.8)
    i.line((40, 34), (40, 47), w=2, c=1, k=.8)
    i.box(29, 53, 16, 3)
    i.box(31, 58, 12, 3)


def meter(i):
    i.ring(36.5, 44, 27, 3, a=180, b=360, glass=False)
    i._glass(i._mask(lambda d: d.pieslice([11 * S, 18.5 * S, 62 * S, 69.5 * S], 180, 360, 255)))
    i.line((8, 46), (65, 46), w=3)
    for k in range(9):
        a = math.pi + k * math.pi / 8
        i.line((36.5 + 17 * math.cos(a), 44 + 17 * math.sin(a)), (36.5 + 21 * math.cos(a), 44 + 21 * math.sin(a)), w=2, c=1 if k > 5 else 0) if 0 < k < 8 else None
    i.line((36, 43), (47, 27), w=3, c=2)
    i.dot(36.5, 43, 4, 1)
    for k, n in enumerate((4, 8, 5, 11, 7, 9, 4)):
        i.box(16 + k * 6, 63 - n, 4, n, 0 if k < 5 else 1, .85)


def tuner(i):  # a tuning fork that sounds
    i.line((29, 8), (29, 30), w=5)
    i.line((44, 8), (44, 30), w=5)
    i.ring(36.5, 30.5, 7.5, 5, a=0, b=180)
    i.line((36, 39), (36, 58), w=5)
    i.dot(36.5, 61, 4.5, 1)
    for r in (0, 1):
        i.ring(29 - r * 4, 19, 10 + r * 3, 2.4, c=1, a=135, b=225, k=1 - r * .3)
        i.ring(44 + r * 4, 19, 10 + r * 3, 2.4, c=1, a=-45, b=45, k=1 - r * .3)


def scape(i):
    cloud(i, 35, 27, 1.15)
    for k, y in enumerate((47, 55, 63)):
        i.line(*[(x, y + 2.4 * math.sin((x + k * 9) / 4.6)) for x in range(10 + k * 5, 63 - k * 5)], w=2.6, c=1 if k % 2 == 0 else 0, k=1 - k * .15)


def password(i):
    i.ring(24.5, 27.5, 14, 4, glass=True)
    i.ring(24.5, 27.5, 5.5, 2.6, c=1)
    i.line((35, 38), (60, 63), w=4)
    i.line((49, 52), (56, 45), w=4, c=0)
    i.line((57, 60), (63, 54), w=4, c=0)


def convert(i):
    for a, c in ((0, 0), (180, 1)):
        i.ring(36.5, 36.5, 23, 4, c=c, a=a + 20, b=a + 150)
        t = math.radians(a + 158)
        x, y = 36.5 + 23 * math.cos(t), 36.5 + 23 * math.sin(t)
        d = t + math.pi / 2
        i.fill((x + 9 * math.cos(d), y + 9 * math.sin(d)), (x + 9 * math.cos(t), y + 9 * math.sin(t)), (x - 9 * math.cos(t), y - 9 * math.sin(t)), c=c)
    i.line((29, 32), (44, 32), w=3, c=2)
    i.line((29, 40), (44, 40), w=3, c=2)


def wifi(i):
    for k, r in enumerate((14, 25, 36)):
        i.ring(36.5, 53.5, r, 5, a=226, b=314, c=0 if k != 1 else 1)
    i.dot(36.5, 52.5, 5.5, 2)


def bluetooth(i):  # not the brand's rune: something small that calls
    i.shape(*around(36.5, 36.5, 12, 6, 0))
    i.dot(36.5, 36.5, 4, 2)
    for k, r in enumerate((19, 27)):
        for a in (0, 180):
            i.ring(36.5, 36.5, r, 3.4, a=a - 42, b=a + 42, c=1 - k)
    i.box(35, 9, 3, 8, 0, .8)
    i.box(35, 56, 3, 8, 0, .8)


def tracker(i):
    p = [(36.5 + 19 * math.cos(math.radians(t)), 27.5 + 19 * math.sin(math.radians(t))) for t in range(155, 386, 6)] + [(36.5, 61)]
    i.shape(*p)
    i.ring(36.5, 27.5, 7.5, 3, c=1)
    i.dot(36.5, 27.5, 2.6, 2)
    i.ring(36.5, 60, 17, 2, ry=4.5, c=1, a=-60, b=240, k=.8)


def attack(i):
    i.shape((36.5, 8), (60, 16), (59, 36), (52, 51), (36.5, 64), (21, 51), (14, 36), (13, 16))
    i.box(34, 22, 5, 20, 1)
    i.box(34, 46, 5, 5, 1)


def network(i):
    ends = ((15, 17), (58, 17), (15, 56), (58, 56))
    for x, y in ends:
        i.line((36, 36), (x, y), w=2.6)
    for k, (x, y) in enumerate(ends):
        i.ring(x + .5, y + .5, 6.5, 3, c=1 if k in (0, 3) else 0, glass=True)
    i.shape(*around(36.5, 36.5, 12, 6, math.pi / 6))
    i.dot(36.5, 36.5, 4, 2)


def digit(i, n, x, y, c):  # 5 wide, 9 high
    seg = {1: "bc", 2: "abged", 3: "abgcd", 5: "afgcd", 7: "abc", 9: "gfabcd"}[n]
    ends = {"a": ((0, 0), (5, 0)), "b": ((5, 0), (5, 5)), "c": ((5, 5), (5, 10)), "d": ((0, 10), (5, 10)), "e": ((0, 5), (0, 10)), "f": ((0, 0), (0, 5)), "g": ((0, 5), (5, 5))}
    for s in seg:
        i.line(*[(x + u, y + v) for u, v in ends[s]], w=2, c=c)


def sudoku(i):
    i.shape(*cut(9, 9, 63, 63, 8))
    for v in (27, 45):
        i.box(v, 11, 2, 51, 0, .55)
        i.box(11, v, 51, 2, 0, .55)
    for n, x, y, c in ((5, 16, 14, 2), (3, 52, 14, 1), (7, 34, 32, 1), (9, 16, 50, 1), (1, 50, 50, 2)):
        digit(i, n, x, y, c)


def pixels(i):
    art = ["0110110", "1111111", "1111121", "1111211", "0111110", "0011100", "0001000"]
    for r, row in enumerate(art):
        for k, v in enumerate(row):
            i.box(9 + k * 8, 10 + r * 8, 6, 6, {"0": 1, "1": 0, "2": 2}[v], .16 if v == "0" else 1)


def circuit(i):
    i.line((8, 20), (24, 20), (24, 36), (30, 36), w=4)
    i.line((42, 36), (50, 36), (50, 54), (64, 54), w=4, c=1)
    i.line((50, 36), (50, 16), (64, 16), w=4, c=1)
    i.line((8, 54), (24, 54), (24, 42), w=4, k=.45)
    i.shape(*around(36.5, 36.5, 12, 6, math.pi / 6))
    i.fill((39, 27), (31, 38), (36, 38), (34, 46), (42, 35), (37, 35), c=2)


def blackout(i):
    on = {(1, 0), (0, 1), (1, 1), (2, 1), (1, 2)}
    for y in range(3):
        for x in range(3):
            p = cut(9 + x * 19, 9 + y * 19, 24 + x * 19, 24 + y * 19, 4)
            i.shape(*p, w=2, c=0 if (x, y) in on else 1)
            if (x, y) in on:
                i.fill(*cut(12 + x * 19, 12 + y * 19, 22 + x * 19, 22 + y * 19, 3))


def timer(i):  # an hourglass
    i.shape((20, 13), (53, 13), (53, 21), (41, 36), (53, 51), (53, 59), (20, 59), (20, 51), (32, 36), (20, 21))
    i.fill((26, 23), (47, 23), (37.5, 34), (35.5, 34), c=1)
    i.box(36, 36, 2, 12, 1, .8)
    i.fill((25, 56), (48, 56), (37, 45), c=1)
    i.box(15, 9, 43, 4)
    i.box(15, 59, 43, 4)


def stopwatch(i):
    i.box(32, 6, 9, 4)
    i.box(35, 10, 3, 5)
    i.line((55, 19), (59, 15), w=4)
    i.ring(36.5, 40.5, 24, 3, glass=True)
    i.ring(36.5, 40.5, 17, 3, c=1, a=270, b=400)
    i.line((36, 40), (47, 29), w=3, c=2)
    i.dot(36.5, 40.5, 3.5, 1)


def focus(i):
    i.ring(36.5, 36.5, 23, 3, glass=True)
    i.ring(36.5, 36.5, 13, 3, c=1)
    i.dot(36.5, 36.5, 5, 2)
    for b in ((35, 5, 3, 13), (35, 55, 3, 13), (5, 35, 13, 3), (55, 35, 13, 3)):
        i.box(*b)


def workout(i):
    i.box(22, 34, 29, 5, 1)
    for x, w, h in ((14, 8, 36), (51, 8, 36), (7, 7, 22), (59, 7, 22)):
        i.shape((x, 36.5 - h / 2), (x + w, 36.5 - h / 2), (x + w, 36.5 + h / 2), (x, 36.5 + h / 2), dark=.7)


def countdown(i):  # a calendar with one day that counts
    i.shape(*cut(10, 14, 62, 62, 8))
    i.box(12, 25, 49, 3)
    for x in (22, 48):
        i.box(x, 8, 4, 11, 1)
    for r in range(3):
        for k in range(4):
            if (r, k) != (1, 2):
                i.box(18 + k * 10, 33 + r * 9, 5, 4, 0, .5)
    i.ring(40.5, 44, 7, 2.4, c=1)
    i.dot(40.5, 44, 3, 2)


def breathe(i):  # a flower of air
    for k in range(5):
        a = -math.pi / 2 + (k - 2) * .62
        x, y = 36.5 + 15 * math.cos(a), 50 + 15 * math.sin(a)
        p = [(x + 16 * math.cos(t) * math.cos(a) - 6.5 * math.sin(t) * math.sin(a), y + 16 * math.cos(t) * math.sin(a) + 6.5 * math.sin(t) * math.cos(a)) for t in (j * math.pi / 20 for j in range(40))]
        i.shape(*p, w=2.4, c=k % 2)
    i.line((18, 60), (55, 60), w=3, c=2)


def house(i):  # with a light on inside
    i.shape((36, 10), (62, 33), (55, 33), (55, 61), (17, 61), (17, 33), (10, 33))
    i.ring(36, 38, 8, 2.4, c=1)
    i.line((33, 50), (39, 50), w=2.4, c=1)
    i.line((34, 54), (38, 54), w=2.4, c=1)
    for a, b in (((22, 38), (25, 38)), ((47, 38), (50, 38)), ((26, 28), (28, 30)), ((46, 28), (44, 30)), ((36, 23), (36, 26))):
        i.line(a, b, w=2, c=1, k=.9)


def capture(i):  # a frame dropping into storage
    i.shape((18, 35), (46, 35), (54, 43), (54, 62), (18, 62))  # the card it is saved on, with a notched corner
    i.line((26, 56), (46, 56), w=2.4, c=1)
    i.line((36, 10), (36, 31), w=3)  # the frame coming in
    i.line((27, 22), (36, 31), w=3)
    i.line((45, 22), (36, 31), w=3)


def subnet(i):  # one network, split in parts
    i.shape(*cut(24, 10, 48, 26, 5))
    i.line((36, 27), (36, 37), w=2)
    i.line((17, 46), (17, 37), (55, 37), (55, 46), w=2)
    i.shape(*cut(8, 46, 27, 62, 5), c=0)
    i.shape(*cut(45, 46, 64, 62, 5), c=1)
    i.box(33, 16, 6, 4)
    i.box(14, 52, 6, 4)
    i.box(51, 52, 6, 4, c=1)


def cron(i):  # a prompt and a clock
    i.shape(*cut(8, 12, 60, 54))
    i.line((17, 23), (25, 31), (17, 39), w=3)
    i.line((29, 41), (38, 41), w=3)
    i.ring(52, 50, 12, 3, c=1, glass=True)
    i.line((52, 50), (52, 43), w=2, c=1)
    i.line((52, 50), (57, 50), w=2, c=1)


ICONS = [(clock, YELLOW, CYAN), (weather, WHITE, YELLOW), (radio, CYAN, MAGENTA), (notes, CORAL, CYAN), (board, MAGENTA, CYAN), (settings, "B9C4E6", CYAN), (battery, GREEN, YELLOW), (system, CYAN, MAGENTA),
         (hopper, YELLOW, MAGENTA), (worm, GREEN, MAGENTA), (breaker, CYAN, MAGENTA), (solitaire, MAGENTA, CYAN), (mines, RED, YELLOW), (merge, VIOLET, CYAN), (drop, "8C7CFF", CYAN), (drive, MAGENTA, CYAN),
         (raid, CYAN, MAGENTA), (echo_pads, ORANGE, VIOLET), (code, GREEN, YELLOW), (rally, CYAN, MAGENTA), (trails, MAGENTA, CYAN), (quick, YELLOW, MAGENTA), (four, GREEN, YELLOW), (checkers, CYAN, MAGENTA),
         (dots, YELLOW, CYAN), (reversi, ORANGE, WHITE), (puck, CYAN, MAGENTA), (tip, YELLOW, GREEN), (discount, GREEN, YELLOW), (calc, CYAN, MAGENTA), (pays, MAGENTA, YELLOW), (dice, ORANGE, YELLOW),
         (scores, VIOLET, YELLOW), (light, WHITE, YELLOW), (meter, GREEN, RED), (tuner, YELLOW, CYAN), (scape, BLUE, CYAN), (password, MAGENTA, CYAN), (convert, CYAN, VIOLET), (wifi, CYAN, MAGENTA),
         (bluetooth, VIOLET, CYAN), (tracker, ORANGE, CYAN), (attack, RED, YELLOW), (network, GREEN, CYAN), (sudoku, CYAN, YELLOW), (pixels, MAGENTA, CYAN), (circuit, GREEN, CYAN), (blackout, YELLOW, VIOLET),
         (timer, YELLOW, MAGENTA), (stopwatch, CYAN, YELLOW), (focus, MAGENTA, CYAN), (workout, ORANGE, YELLOW), (countdown, VIOLET, YELLOW), (breathe, "4CFFD8", BLUE), (house, CYAN, YELLOW), (capture, YELLOW, CYAN),
         (subnet, CYAN, MAGENTA), (cron, GREEN, YELLOW)]


# ---- The bottom bar: 28x20, lines of two dots ----
class Small:
    def __init__(self):
        self.im = Image.new("L", (28 * S, 20 * S))
        self.d = ImageDraw.Draw(self.im)

    def line(self, *p, w=2, k=255):
        self.d.line([(x * S, y * S) for x, y in p], k, w * S, joint="curve")

    def box(self, x, y, w, h, k=255):
        self.d.rectangle([x * S, y * S, (x + w) * S - 1, (y + h) * S - 1], k)

    def dot(self, x, y, r, k=255):
        self.d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S - 1, (y + r) * S - 1], k)

    def arc(self, x, y, r, a, b, w=2):
        self.d.arc([(x - r) * S, (y - r) * S, (x + r) * S - 1, (y + r) * S - 1], a, b, 255, w * S)

    def frame(self, x, y, w, h):
        self.box(x, y, w, h)
        self.box(x + 2, y + 2, w - 4, h - 4, 70)

    def done(self):
        return np.asarray(self.im.resize((28, 20), Image.Resampling.BOX), "uint8").tobytes()


def bar_home(s):
    s.frame(3, 9, 8, 10)
    s.frame(10, 2, 9, 17)
    s.frame(18, 7, 7, 12)
    for x, y in ((13, 6), (13, 10), (13, 14), (21, 11), (6, 13)):
        s.box(x, y, 3 if x == 13 else 2, 2)
    s.box(1, 18, 26, 2)


def bar_apps(s):
    for x in (5, 15):
        for y in (1, 11):
            s.frame(x, y, 8, 8)
    s.box(15, 1, 8, 8)


def bar_games(s):
    p = [(7, 4), (21, 4), (25, 9), (26, 16), (22, 17), (18, 13), (10, 13), (6, 17), (2, 16), (3, 9)]
    s.d.polygon([(x * S, y * S) for x, y in p], 70)
    s.line(*p, p[0], p[1])
    s.box(7, 8, 5, 1)
    s.box(9, 6, 1, 5)
    s.dot(18, 9.5, 1.3)
    s.dot(21, 7.5, 1.3)


def bar_tools(s):
    for x, y in ((6, 12), (14, 6), (22, 10)):
        s.box(x - 1, 1, 2, 18, 150)
        s.box(x - 3, y - 2, 6, 5)


def bar_signals(s):
    s.dot(14, 9, 2.6)
    s.line((14, 11), (10, 19))
    s.line((14, 11), (18, 19))
    for r in (6, 10):
        s.arc(14, 9, r, 140, 220)
        s.arc(14, 9, r, -40, 40)


def main():
    made = []
    for draw, a, b in ICONS:
        i = Icon(a, b)
        draw(i)
        made.append(i.done())
    out = bytearray()
    for color, alpha in made:
        c = np.round(color * [31 / 255, 63 / 255, 31 / 255]).astype("uint16")
        out += (c[..., 0] << 11 | c[..., 1] << 5 | c[..., 2]).astype("<u2").tobytes() + np.round(alpha * 255).astype("uint8").tobytes()
    for draw in (bar_home, bar_apps, bar_games, bar_tools, bar_signals):
        s = Small()
        draw(s)
        out += s.done()
    (pathlib.Path(__file__).parents[2] / "art" / "icons.bin").write_bytes(out)
    print(len(made), "icons,", len(out), "bytes")
    if len(sys.argv) > 1:
        sheet = np.zeros((-(-len(made) // 8) * 80, 8 * 80, 3))
        sheet[:] = rgb("0A0C1A")
        for k, (color, alpha) in enumerate(made):
            y, x = k // 8 * 80 + 4, k % 8 * 80 + 4
            sheet[y:y + N, x:x + N] += (color - sheet[y:y + N, x:x + N]) * alpha[..., None]
        Image.fromarray(sheet.astype("uint8")).resize((1280, sheet.shape[0] * 2), Image.Resampling.NEAREST).save(sys.argv[1])


if __name__ == "__main__":
    main()
