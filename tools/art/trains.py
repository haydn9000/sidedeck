"""Draws the wagons of the city's trains and puts them behind the other parts in art/sprites.bin.
Needs Pillow and numpy. Run from the project folder: python tools/art/trains.py [SHEET.png]"""
import random
import struct
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

K = 8  # drawn this much larger, then made small: smooth edges
FILE = "art/sprites.bin"


class Car:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * K, h * K))
        self.light = Image.new("RGB", (w * K, h * K))  # what shines, for the glow around it
        self.r = random.Random(w * 100 + h)

    def shape(self, draw):
        m = Image.new("L", self.im.size)
        draw(ImageDraw.Draw(m))
        return m

    def body(self, draw, stops):
        """A shape with light falling on it from above. stops: (height 0..1, color)"""
        m = self.shape(draw)
        x0, y0, x1, y1 = m.getbbox()
        rows = np.linspace(0, 1, y1 - y0)
        col = np.stack([np.interp(rows, [s[0] for s in stops], [s[1][c] for s in stops]) for c in range(3)], 1)
        g = np.zeros((self.h * K, self.w * K, 3), np.uint8)
        g[y0:y1] = col[:, None]
        self.im.paste(Image.fromarray(g), (0, 0), m)
        return m

    def rect(self, x, y, w, h, c, r=0):
        ImageDraw.Draw(self.im).rounded_rectangle([x * K, y * K, (x + w) * K - 1, (y + h) * K - 1], r * K, c + (255,))

    def lamp(self, x, y, w, h, c, r=0):
        self.rect(x, y, w, h, c, r)
        ImageDraw.Draw(self.light).rounded_rectangle([x * K, y * K, (x + w) * K - 1, (y + h) * K - 1], r * K, c)

    def windows(self, x, y, n, w, h, gap, c=(255, 226, 160), people=.5):
        for i in range(n):
            a = x + i * (w + gap)
            on = self.r.random() > .12
            self.rect(a - .4, y - .4, w + .8, h + .8, (10, 12, 26), .6)
            (self.lamp if on else self.rect)(a, y, w, h, c if on else (40, 44, 70), .5)
            if on and self.r.random() < people:  # someone sits there
                p = a + w * (.25 + .4 * self.r.random())
                d = ImageDraw.Draw(self.im)
                d.ellipse([(p - 1) * K, (y + h - 3.8) * K, (p + 1) * K, (y + h - 1.8) * K], (50, 30, 40, 255))
                self.rect(p - 1.5, y + h - 1.9, 3, 1.9, (50, 30, 40))

    def wheels(self, *at, r=2.1):
        d = ImageDraw.Draw(self.im)
        y = self.h - r
        for x in at:
            d.ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], (14, 15, 26, 255))
            d.ellipse([(x - r * .55) * K, (y - r * .55) * K, (x + r * .55) * K, (y + r * .55) * K], (96, 102, 130, 255))

    def done(self):
        size = (self.w, self.h)
        im = self.im.resize(size, Image.LANCZOS)
        glow = self.light.filter(ImageFilter.GaussianBlur(1.1 * K)).resize(size, Image.LANCZOS)
        rgb = ImageChops.add(im.convert("RGB"), glow.point(lambda v: v * .45))
        # what is nearly solid becomes solid: crisp on the panel
        a = im.getchannel("A").point(lambda v: 0 if v < 40 else 255 if v > 215 else v)
        return np.asarray(rgb).copy(), np.asarray(a).copy()


def steel(c, top=1.7, low=.35):
    def f(k):
        return tuple(min(255, int(v * k + (k > 1) * 24)) for v in c)

    return [(0, f(top)), (.16, f(1.15)), (.55, c), (.8, f(.6)), (1, f(low))]


def engine():  # the front of the freight train looks to the right, as all do
    c = Car(74, 32)
    c.body(lambda d: d.polygon([(2 * K, 27 * K), (2 * K, 9 * K), (44 * K, 9 * K), (48 * K, 4 * K), (62 * K, 4 * K), (67 * K, 13 * K), (72 * K, 17 * K), (73 * K, 27 * K)], 255), steel((176, 92, 30)))
    for i in range(7):  # cooling ribs
        c.rect(6 + i * 4.6, 12, 2.6, 8, (50, 26, 22)), c.rect(6 + i * 4.6, 12, 2.6, .8, (230, 150, 80))
    c.lamp(51, 7, 10.5, 5.5, (150, 235, 255), 1)
    c.rect(55.5, 7, .9, 5.5, (30, 24, 36))
    for i in range(9):  # warning stripes
        c.im.paste((250, 205, 20, 255), (0, 0), ImageChops.multiply(c.shape(lambda d: d.polygon([((4 + i * 8) * K, 24.5 * K), ((8 + i * 8) * K, 24.5 * K), ((6 + i * 8) * K, 27 * K), ((2 + i * 8) * K, 27 * K)], 255)), c.im.getchannel("A")))
    c.rect(10, 4.5, 5, 5, (60, 48, 60)), c.rect(20, 5.5, 8, 4, (74, 58, 68)), c.lamp(11, 4, 3, .9, (255, 110, 40))
    c.lamp(69, 19, 3, 2.6, (255, 250, 210), 1)
    c.lamp(2, 21.6, 68, .7, (255, 120, 40))
    c.wheels(9, 15, 24, 48, 57, 64, r=2.6)
    return c.done()


def box(color, sign):
    c = Car(62, 28)
    c.rect(1, 22.5, 60, 2.4, (40, 42, 62))
    c.body(lambda d: d.rectangle([2 * K, 3 * K, 60 * K - 1, 22.5 * K], 255), steel(color, 1.5, .5))
    for i in range(19):
        c.rect(3.2 + i * 3, 4.6, 1.2, 16.4, tuple(int(v * .62) for v in color)), c.rect(4.4 + i * 3, 4.6, .5, 16.4, tuple(min(255, int(v * 1.35)) for v in color))
    for x in (2, 58.6):
        c.rect(x, 3, 1.4, 19.5, tuple(int(v * .5) for v in color))
    c.rect(20, 8, 22, 9, (14, 14, 30), 1)
    if sign == 0:  # an arrow of light
        for i in range(3):
            c.lamp(23 + i * 6, 11.6, 3.6, 1.8, (0, 229, 255))
    elif sign == 1:
        for i in range(4):
            c.lamp(23 + i * 4.4, 15.5 - i * 1.6, 2.6, 1 + i * 1.6, (255, 60, 150))
    else:
        c.lamp(24, 10, 5, 5, (252, 238, 10), 2.5), c.lamp(31, 11, 8, 1, (252, 238, 10)), c.lamp(31, 13.4, 5, 1, (252, 238, 10))
    c.wheels(8, 14, 48, 54)
    return c.done()


def tank():
    c = Car(60, 28)
    c.rect(1, 22, 58, 2.6, (40, 42, 62))
    c.body(lambda d: d.rounded_rectangle([3 * K, 4 * K, 57 * K, 22 * K], 8 * K, 255), steel((96, 108, 140), 2, .3))
    c.rect(12, 8.6, 36, 7.6, (12, 20, 24), 3)
    m = c.shape(lambda d: d.rounded_rectangle([13 * K, 9.4 * K, 47 * K, 15.4 * K], 2.6 * K, 255))
    c.im.paste((40, 220, 110, 255), (0, 0), m), c.light.paste((40, 220, 110), (0, 0), m)
    for i in range(12):
        x, y, r = 15 + c.r.random() * 30, 10.4 + c.r.random() * 3.6, .35 + c.r.random() * .5
        c.rect(x, y, r * 2, r * 2, (190, 255, 200), r)
    for x in (10, 29, 49):
        c.rect(x, 3.6, 1.6, 18.6, (52, 58, 84))
    c.rect(26, 1.6, 8, 2.8, (110, 120, 150), 1)
    c.wheels(8, 14, 46, 52)
    return c.done()


def reactor():
    c = Car(66, 33)
    c.rect(1, 27, 64, 2.6, (44, 40, 70))
    c.body(lambda d: d.polygon([(3 * K, 27 * K), (6 * K, 16 * K), (17 * K, 13 * K), (49 * K, 13 * K), (60 * K, 16 * K), (63 * K, 27 * K)], 255), steel((74, 66, 116), 1.8, .4))
    c.body(lambda d: d.ellipse([20 * K, 3 * K, 46 * K, 29 * K], 255), steel((86, 78, 130), 2, .35))
    for r, col in ((10, (40, 14, 80)), (8.6, (150, 40, 255)), (6.2, (210, 120, 255)), (3.4, (255, 235, 255))):
        m = c.shape(lambda d: d.ellipse([(33 - r) * K, (16 - r) * K, (33 + r) * K, (16 + r) * K], 255))
        c.im.paste(col + (255,), (0, 0), m)
        if r < 10:
            c.light.paste(tuple(v // 2 for v in col), (0, 0), m)
    for a in range(4):  # the cage around it
        x = 23.6 + a * 6.2
        c.rect(x, 6 + abs(a - 1.5) * 1.6, .9, 20 - abs(a - 1.5) * 3.2, (34, 30, 60))
    for x in (8, 53):
        c.lamp(x, 20, 6, 1.2, (255, 60, 150)), c.lamp(x, 22.6, 4, 1.2, (0, 229, 255))
    c.wheels(9, 15, 24, 43, 52, 58)
    return c.done()


def bullet(nose):
    c = Car(92 if nose else 70, 21)
    if nose:
        c.body(lambda d: d.polygon([(0, 18 * K), (0, 2 * K), (48 * K, 2 * K), (62 * K, 4 * K), (76 * K, 9 * K), (88 * K, 14.5 * K), (91.5 * K, 17 * K), (90 * K, 18.6 * K), (0, 19 * K)], 255), steel((186, 192, 220), 1.4, .3))
        c.im.paste((16, 20, 46, 255), (0, 0), c.shape(lambda d: d.polygon([(56 * K, 5.4 * K), (62 * K, 5.6 * K), (74 * K, 10 * K), (62 * K, 10.4 * K)], 255)))
        c.lamp(84, 14.6, 5, 1.5, (240, 255, 255), .7)
    else:
        c.body(lambda d: d.rectangle([0, 2 * K, 70 * K, 19 * K], 255), steel((186, 192, 220), 1.4, .3))
    end = 50 if nose else 66
    c.rect(3, 5.4, end - 3, 4.6, (12, 14, 34), 1.6)
    c.lamp(4.4, 6.4, end - 6, 2.4, (170, 236, 255), 1)
    for x in range(12, end - 4, 9):
        c.rect(x, 6.2, .8, 3, (12, 14, 34))
    c.lamp(0, 12.6, 80 if nose else 70, 1.1, (255, 46, 136))
    c.lamp(0, 18.8, 84 if nose else 70, 1, (0, 200, 255))
    return c.done()


def decker(nose):
    c = Car(80 if nose else 72, 36)
    green = (24, 112, 108)
    if nose:
        c.body(lambda d: d.polygon([(1 * K, 31 * K), (1 * K, 3 * K), (62 * K, 3 * K), (72 * K, 7 * K), (78 * K, 20 * K), (79 * K, 31 * K)], 255), steel(green))
    else:
        c.body(lambda d: d.rounded_rectangle([1 * K, 3 * K, 71 * K, 31 * K], 2 * K, 255), steel(green))
    c.windows(5, 6.6, 7 if nose else 8, 6.4, 6.6, 1.8)
    c.windows(5, 18.6, 7 if nose else 8, 6.4, 6.2, 1.8, (255, 190, 120))
    c.lamp(1, 15.4, 74 if nose else 70, .9, (252, 238, 10))
    if nose:
        c.im.paste((150, 235, 255, 255), (0, 0), c.shape(lambda d: d.polygon([(66 * K, 8 * K), (70.5 * K, 9.4 * K), (74.6 * K, 19 * K), (66 * K, 19 * K)], 255)))
        c.lamp(75, 23.6, 3, 2.4, (255, 250, 210), 1)
    c.rect(20, 1, 18, 2.4, (50, 70, 84), .8)
    c.wheels(10, 17, 54, 61, r=2.6)
    return c.done()


def tram():
    c = Car(60, 34)
    c.rect(28, 0, .9, 5, (120, 126, 150)), c.rect(22, 0, 13, .9, (120, 126, 150))
    c.body(lambda d: d.rounded_rectangle([5 * K, 4 * K, 55 * K, 9 * K], 3 * K, 255), steel((120, 34, 48)))
    c.body(lambda d: d.rounded_rectangle([3 * K, 8 * K, 57 * K, 29 * K], 3 * K, 255), steel((168, 40, 58)))
    c.windows(7, 10.6, 5, 7.4, 7.6, 2.1, (255, 208, 120), .7)
    c.rect(3, 20.6, 54, 1, (244, 206, 130)), c.rect(3, 26.4, 54, .8, (244, 206, 130))
    for i in range(6):
        c.lamp(8 + i * 8.6, 4.6, 1.5, 1.8, (255, 120, 60) if i % 2 else (255, 214, 110), .7)  # paper lanterns
    c.lamp(54, 22.6, 2.8, 2.8, (255, 246, 200), 1.4)
    c.wheels(16, 24, 38, 46)
    return c.done()


def cart():
    c = Car(34, 25)
    c.body(lambda d: d.rectangle([2 * K, 17 * K, 32 * K, 21 * K], 255), steel((230, 170, 20)))
    c.body(lambda d: d.polygon([(18 * K, 17 * K), (18 * K, 8 * K), (27 * K, 8 * K), (30 * K, 17 * K)], 255), steel((190, 130, 24)))
    c.lamp(20.4, 10, 6, 4.4, (150, 235, 255), .6)
    c.lamp(21.6, 5.4, 3, 2.6, (255, 130, 20), 1)
    d = ImageDraw.Draw(c.im)
    for a, b in (((6, 17), (4, 9)), ((4, 9), (12, 4))):
        d.line([a[0] * K, a[1] * K, b[0] * K, b[1] * K], (150, 156, 180, 255), int(1.7 * K))  # its arm
    c.rect(11, 3, 3.4, 4, (90, 96, 120), .6), c.lamp(12, 6.6, 1.4, 1.4, (120, 220, 255), .6)
    c.lamp(30, 17.6, 2, 2, (255, 250, 210), 1)
    c.wheels(8, 26)
    return c.done()


def read():
    d, p, out = open(FILE, "rb").read(), 0, []
    while p < len(d):
        w, h = struct.unpack_from("<HH", d, p)
        n = w * h
        c = np.frombuffer(d, "<u2", n, p + 4).reshape(h, w)
        out.append((c.copy(), np.frombuffer(d, np.uint8, n, p + 4 + n * 2).reshape(h, w).copy()))
        p += (4 + n * 3 + 3) // 4 * 4
    return out


def pack(rgb, a):
    q = rgb.astype(np.uint16)
    return ((q[..., 0] >> 3) << 11 | (q[..., 1] >> 2) << 5 | q[..., 2] >> 3) * (a > 0), a


parts = read()
old, rest = parts[:8], parts[21:]
middle = parts[8]
cars = [pack(*p) for p in (engine(), box((36, 84, 150), 0), box((150, 44, 62), 1), box((60, 66, 84), 2), tank(), reactor(), bullet(True), bullet(False), decker(True), decker(False), tram(), cart())]
everything = old + [middle] + cars + rest
with open(FILE, "wb") as f:
    for c, a in everything:
        raw = struct.pack("<HH", c.shape[1], c.shape[0]) + c.astype("<u2").tobytes() + a.tobytes()
        f.write(raw + bytes(-len(raw) % 4))
if len(sys.argv) > 1:
    sheet, x, y = Image.new("RGB", (330, 150), (44, 26, 70)), 4, 4
    for c, a in [old[6]] + everything[8:21]:
        rgb = np.stack([(c >> 11) << 3, (c >> 5 & 63) << 2, (c & 31) << 3], 2).astype(np.uint8)
        if x + c.shape[1] > 326:
            x, y = 4, y + 37
        sheet.paste(Image.fromarray(rgb), (x, y + 34 - c.shape[0]), Image.fromarray(a))
        x += c.shape[1] + 4
    sheet.resize((1320, 600), Image.NEAREST).save(sys.argv[1])
