"""The courier: a small 3D model, drawn from the front to the side in steps, for a turn that is really round.
Puts the views behind the other parts in art/sprites.bin. Needs Pillow and numpy.
Run from the project folder: python tools/art/courier.py [SHEET.png]"""
import struct
import sys

import numpy as np
from PIL import Image

FILE = "art/sprites.bin"
FIRST = 21  # its place in the file
VIEWS, TURN = 9, 80  # that many views from the front to this many degrees
SCALE, FINE = .142, 6  # dots per unit of the model; drawn this much larger, then made small

YELLOW, PINK, SKIN = (1, .80, .05), (1, .25, .50), (1, .84, .70)
GLASS = (.012, .016, .035)


def length(*v):
    return np.sqrt(sum(a * a for a in v))


def cone(x, y, z, a, b, ra, rb):
    """A cone from a to b with round ends."""
    d = np.subtract(b, a)
    t = np.clip(((x - a[0]) * d[0] + (y - a[1]) * d[1] + (z - a[2]) * d[2]) / (d @ d), 0, 1)
    return length(x - a[0] - d[0] * t, y - a[1] - d[1] * t, z - a[2] - d[2] * t) - (ra + (rb - ra) * t)


def join(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def opening(x, y):  # 1 on the edge of the face
    return length(x / 112, (y + 6) / 86)


# Every part: how far a point is from it, and its color there. y goes up, z to the viewer
def head(x, y, z):
    ball = (length(x / 155, y / 133, z / 150) - 1) * 135
    ball = ball - np.where(z > 0, 7 * np.exp(-((opening(x, y) - 1.1) / .075) ** 2), 0)  # the rim around the face
    ears = cone(abs(x), y, z * 1.25, (92, 92, -4), (122, 152, -4), 50, 13)
    return np.minimum(join(ball, ears, 16), 99)


def head_color(x, y, z):
    q = opening(x, y)
    front = z > 0
    ex, ey = abs(x) - 112, y - 124
    inner = (z > 8) & (ey > -26) & (ey < 24) & (abs(ex - ey * .36) < (26 - ey) * .55) & (q > 1.3)
    return np.select([(front & (q < 1.02))[..., None], (front & (q < 1.2))[..., None], inner[..., None]], [np.array(GLASS), np.array(PINK), np.array(PINK)], np.array(YELLOW))


def coat(x, y, z):  # the hem is at 0, the neck at 160
    r = 116 - 52 * np.clip(y / 165, 0, 1) ** .85
    side = (length(x, z * 1.1) - r) * .85
    body = np.maximum(side, np.maximum(-y, y - 165) - 0) - 5
    hem = length(np.maximum(abs(length(x, z * 1.1) - 114), 0), y - 3) - 9
    seam = 2.5 * np.exp(-(x / 4) ** 2) * (z > 0)
    body = np.minimum(body, hem) + seam
    return np.minimum(body, buttons(x, y, z))


def buttons(x, y, z):
    return np.minimum(length(x, y - 122, (z - 82) * 1.4) - 15, length(x, y - 56, (z - 101) * 1.4) - 15)


def coat_color(x, y, z):
    return np.where((buttons(x, y, z) < 1.5)[..., None], np.array(PINK), np.array(YELLOW))


def arm(x, y, z):  # hangs down from its shoulder at 0
    sleeve = np.maximum(cone(x, y, z, (0, -12, 0), (0, -84, 0), 23, 37), -y - 88)
    return np.minimum(sleeve, length(x, y + 98, z) - 22)


def arm_color(x, y, z):
    return np.where((y < -89)[..., None], np.array(SKIN), np.array(YELLOW))


def boot(x, y, z):  # stands on 0
    shaft = np.maximum(cone(x, y, z, (0, 20, -4), (0, 70, -4), 32, 31), y - 72)
    toe = (length(x / 36, (y - 20) / 30, (z - 18) / 48) - 1) * 30
    edge = length(np.maximum(length(x, z + 4) - 32, 0), y - 66) - 8
    return np.maximum(np.minimum(join(shaft, toe, 12), edge), -y)


def boot_color(x, y, z):
    return np.where((y < 9)[..., None], np.array(PINK) * .55, np.array(PINK))


def render(shape, color, box, degrees):
    """Looks at a part turned to the right. box: left, right, bottom, top"""
    x0, x1, y0, y1 = box
    w, h = round((x1 - x0) * SCALE), round((y1 - y0) * SCALE)
    px, py = np.meshgrid(x0 + (np.arange(w * FINE) + .5) / FINE / SCALE, y1 - (np.arange(h * FINE) + .5) / FINE / SCALE)
    c, s = np.cos(np.radians(degrees)), np.sin(np.radians(degrees))

    def field(x, y, z):
        return shape(x * c - z * s, y, x * s + z * c)

    pz = np.full_like(px, 230.0)
    for _ in range(90):
        pz -= np.clip(field(px, py, pz), -20, 40) * .8
    solid = (abs(field(px, py, pz)) < 1.2) & (pz > -230)
    e = 1.2
    n = np.stack([field(px + e, py, pz) - field(px - e, py, pz), field(px, py + e, pz) - field(px, py - e, pz), field(px, py, pz + e) - field(px, py, pz - e)], -1)
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    base = color(px * c - pz * s, py, px * s + pz * c)
    glass = base.max(-1) < .1

    def lit(*d):
        d = np.array(d, float)
        return n @ (d / np.linalg.norm(d))

    key, half = np.clip(lit(-.25, .8, .75), 0, 1), np.clip(lit(-.15, .5, 1), 0, 1)
    shade = (.34 + .16 * n[..., 1] + .72 * key)[..., None]
    # Darker where parts come close to each other
    near = np.clip(.62 + field(px + n[..., 0] * 16, py + n[..., 1] * 16, pz + n[..., 2] * 16) / 16 * .4, .6, 1)[..., None]
    dark = 1 - np.clip(shade * near, 0, 1)
    rgb = base * (shade * near + .10) * (1 - dark * np.array((0, .22, 0)))  # shadows on yellow turn orange, not green
    rgb += np.where(glass, .30, .42)[..., None] * (half ** 38)[..., None]                               # a lamp shines in it
    edge = np.clip(1 - n[..., 2], 0, 1) ** 3
    rgb += edge[..., None] * (np.clip(n[..., :1] * .5 + .5, 0, 1) * (.10, .34, .42) + np.clip(.5 - n[..., :1] * .5, 0, 1) * (.40, .08, .30)) * .55  # neon from both sides
    rgb += (glass * np.clip(n[..., 1], 0, 1) ** 1.5 * .16)[..., None] * np.array((.6, .7, 1))           # the sky in the glass
    rgb = np.clip(rgb, 0, 1) ** (1 / 1.35)
    a = solid.astype(float)

    def small(v):
        return v.reshape(h, FINE, w, FINE, -1).mean((1, 3))

    alpha = small(a[..., None])
    out = small(rgb * a[..., None]) / np.maximum(alpha, 1e-3)
    # Color runs on a little past the edge, so no dark fringe appears when it is drawn turned
    for _ in range(2):
        full = alpha[..., 0] > .02
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            q, m = np.roll(out, (dy, dx), (0, 1)), np.roll(full, (dy, dx), (0, 1))
            out = np.where((~full & m)[..., None], q, out)
            full = full | m
    return np.clip(out, 0, 1), alpha[..., 0]


def pack(rgb, a):
    h, w = a.shape
    v = (rgb * (31, 63, 31) + .5).astype(np.uint16)
    r = struct.pack("<HH", w, h) + (v[..., 0] << 11 | v[..., 1] << 5 | v[..., 2]).astype("<u2").tobytes() + (a * 255 + .5).astype(np.uint8).tobytes()
    return r + bytes(-len(r) % 4)


def main():
    data, parts, p = open(FILE, "rb").read(), [], 0
    while p < len(data):
        w, h = struct.unpack_from("<HH", data, p)
        n = (4 + w * h * 3 + 3) // 4 * 4
        parts.append(data[p:p + n])
        p += n
    angles = [i * TURN / (VIEWS - 1) for i in range(VIEWS)]
    rows = [[render(head, head_color, (-176, 176, -142, 176), a) for a in angles], [render(coat, coat_color, (-134, 134, -8, 172), a) for a in angles],
            [render(boot, boot_color, (-70, 70, 0, 84), a) for a in angles], [render(arm, arm_color, (-49, 49, -124, 14), 0)]]
    if len(sys.argv) > 1:
        z = 4
        sheet = Image.new("RGB", (VIEWS * 52 * z, 110 * z), (40, 34, 60))
        y = 0
        for row in rows:
            for i, (rgb, a) in enumerate(row):
                im = Image.fromarray((np.dstack([rgb, a]) * 255).astype(np.uint8), "RGBA").resize((a.shape[1] * z, a.shape[0] * z), 0)
                sheet.paste(im, (i * 52 * z, y), im)
            y += (row[0][1].shape[0] + 2) * z
        sheet.save(sys.argv[1])
    print([r[0][1].shape[::-1] for r in rows])
    if "--look" not in sys.argv:
        open(FILE, "wb").write(b"".join(parts[:FIRST] + [pack(*v) for r in rows for v in r]))


if __name__ == "__main__":
    main()
