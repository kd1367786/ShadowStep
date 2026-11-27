"""Gimmick VFX textures, v2 ("soft light" style).

Light textures (drawn additively in game): white RGB, brightness carried by alpha.
A thin hot core plus a soft halo, no outlines, so they read as light rather than stickers.
Solid textures (drawn with normal alpha): clean shading, thin darker rim inside the shape, small sheen.
Color is multiplied at draw time.

Usage: python -I gen_vfx2.py <output_dir> [preview.png]
"""
import math
import random
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops

SS = 4


def canvas(size):
    return Image.new("L", (size * SS, size * SS), 0)


def px(size, pts):
    s = size * SS
    return [(x * s, y * s) for x, y in pts]


def blur(img, r):
    return img.filter(ImageFilter.GaussianBlur(r)) if r > 0 else img


def screen(a, b):
    return ImageChops.screen(a, b)


def erode(mask, width_px):
    """Shrink a mask by about width_px (blur + high threshold). Avoids PIL rank filters."""
    r = max(1.0, width_px * 0.6)
    return mask.filter(ImageFilter.GaussianBlur(r)).point(lambda v: 255 if v > 245 else 0)


def dilate(mask, width_px):
    r = max(1.0, width_px * 0.6)
    return mask.filter(ImageFilter.GaussianBlur(r)).point(lambda v: 255 if v > 10 else 0)


def scale(img, k):
    return img.point(lambda v: min(255, int(v * k)))


def finish_light(alpha, size):
    a = alpha.resize((size, size), Image.LANCZOS)
    white = Image.new("L", (size, size), 255)
    return Image.merge("RGBA", (white, white, white, a))


def light(core, size, core_blur=0.006, halo_blur=0.06, halo_gain=0.55, wide_blur=0.0, wide_gain=0.0):
    s = size * SS
    c = blur(core, core_blur * s)
    h = scale(blur(core, halo_blur * s), halo_gain * 2.2)
    a = screen(c, h)
    if wide_blur > 0:
        a = screen(a, scale(blur(core, wide_blur * s), wide_gain * 3.0))
    return finish_light(a, size)


def tapered_line(d, size, p0, p1, w0, w1, fill=255):
    """Line from p0 (width w0) to p1 (width w1), normalized coordinates."""
    (x0, y0), (x1, y1) = p0, p1
    dx, dy = x1 - x0, y1 - y0
    ln = math.hypot(dx, dy) or 1.0
    nx, ny = -dy / ln, dx / ln
    pts = [(x0 + nx * w0 / 2, y0 + ny * w0 / 2), (x1 + nx * w1 / 2, y1 + ny * w1 / 2),
           (x1 - nx * w1 / 2, y1 - ny * w1 / 2), (x0 - nx * w0 / 2, y0 - ny * w0 / 2)]
    d.polygon(px(size, pts), fill=fill)


def star_rays(d, size, n, r_len, w, cx=0.5, cy=0.5, offset=0.0, fill=255):
    for k in range(n):
        a = offset + 2 * math.pi * k / n
        tapered_line(d, size, (cx, cy), (cx + math.cos(a) * r_len, cy + math.sin(a) * r_len), w, 0.0, fill)


def dot(d, size, cx, cy, r, fill=255):
    s = size * SS
    d.ellipse(((cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s), fill=fill)


# ======================================================================== light
def sparkle(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    star_rays(d, size, 4, 0.47, 0.07)
    star_rays(d, size, 4, 0.22, 0.04, offset=math.pi / 4, fill=150)
    dot(d, size, 0.5, 0.5, 0.05)
    return light(m, size, halo_blur=0.05, halo_gain=0.5, wide_blur=0.14, wide_gain=0.18)


def glint(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    star_rays(d, size, 4, 0.36, 0.09)
    dot(d, size, 0.5, 0.5, 0.06)
    return light(m, size, halo_blur=0.05, halo_gain=0.55)


def soft_dot(size=128):
    m = canvas(size)
    dot(ImageDraw.Draw(m), size, 0.5, 0.5, 0.07)
    return light(m, size, core_blur=0.02, halo_blur=0.10, halo_gain=0.7)


def ring(size=128):
    m = canvas(size)
    s = size * SS
    ImageDraw.Draw(m).ellipse((0.10 * s, 0.10 * s, 0.90 * s, 0.90 * s), outline=255, width=int(0.022 * s))
    return light(m, size, halo_blur=0.035, halo_gain=0.55)


def impact(size=128):
    rnd = random.Random(7)
    m = canvas(size)
    d = ImageDraw.Draw(m)
    n = 18
    for k in range(n):
        a = 2 * math.pi * k / n + rnd.uniform(-0.08, 0.08)
        r0 = rnd.uniform(0.20, 0.28)
        r1 = rnd.uniform(0.38, 0.48)
        tapered_line(d, size, (0.5 + math.cos(a) * r0, 0.5 + math.sin(a) * r0),
                     (0.5 + math.cos(a) * r1, 0.5 + math.sin(a) * r1), 0.022, 0.0)
    return light(m, size, halo_blur=0.03, halo_gain=0.5)


def rays(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    n = 14
    for k in range(n):
        a = 2 * math.pi * k / n
        tapered_line(d, size, (0.5, 0.5), (0.5 + math.cos(a) * 0.48, 0.5 + math.sin(a) * 0.48), 0.10 if k % 2 == 0 else 0.06, 0.0,
                     fill=200 if k % 2 == 0 else 130)
    a = blur(m, 0.025 * size * SS)
    # fade the center so the rays do not form a white blob over the object
    s = size * SS
    radial = Image.radial_gradient("L").resize((s, s))
    center_cut = radial.point(lambda v: int(255 * min(1.0, (v / 255.0) / 0.35)))
    a = ImageChops.multiply(a, center_cut)
    return finish_light(scale(a, 0.85), size)


def streak(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    tapered_line(d, size, (0.04, 0.5), (0.80, 0.5), 0.0, 0.07)
    tapered_line(d, size, (0.80, 0.5), (0.96, 0.5), 0.07, 0.0)
    return light(m, size, halo_blur=0.03, halo_gain=0.5)


def glow(size=128):
    m = canvas(size)
    dot(ImageDraw.Draw(m), size, 0.5, 0.5, 0.18)
    return light(m, size, core_blur=0.10, halo_blur=0.16, halo_gain=0.6)


def twirl(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    pts = []
    for i in range(200):
        t = i / 199
        a = t * 3.2 * math.pi
        r = 0.04 + 0.42 * t
        pts.append((0.5 + math.cos(a) * r, 0.5 + math.sin(a) * r))
    for i in range(len(pts) - 1):
        w = 0.008 + 0.03 * (i / len(pts))
        tapered_line(d, size, pts[i], pts[i + 1], w, w)
    return light(m, size, halo_blur=0.03, halo_gain=0.5)


def spark(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    tapered_line(d, size, (0.02, 0.5), (0.86, 0.5), 0.0, 0.045)
    dot(d, size, 0.86, 0.5, 0.03)
    return light(m, size, halo_blur=0.025, halo_gain=0.6)


def magic_circle(size=256):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)

    def circ(r, w, fill=255):
        d.ellipse(((0.5 - r) * s, (0.5 - r) * s, (0.5 + r) * s, (0.5 + r) * s), outline=fill, width=max(1, int(w * s)))
    circ(0.47, 0.010)
    circ(0.445, 0.004, 170)
    circ(0.36, 0.006)
    circ(0.20, 0.006, 200)
    for k in range(48):
        a = 2 * math.pi * k / 48
        r0, r1 = (0.448, 0.468) if k % 4 else (0.40, 0.468)
        d.line([(0.5 + math.cos(a) * r0) * s, (0.5 + math.sin(a) * r0) * s,
                (0.5 + math.cos(a) * r1) * s, (0.5 + math.sin(a) * r1) * s], fill=200, width=max(1, int(0.004 * s)))
    for off in (0.0, math.pi / 3):
        tri = [(0.5 + math.cos(off + 2 * math.pi * k / 3 - math.pi / 2) * 0.36,
                0.5 + math.sin(off + 2 * math.pi * k / 3 - math.pi / 2) * 0.36) for k in range(3)]
        d.line(px(size, tri + [tri[0]]), fill=230, width=max(1, int(0.006 * s)))
    # small rune marks in the band between rings
    rnd = random.Random(3)
    for k in range(12):
        a = 2 * math.pi * (k + 0.5) / 12
        cx, cy = 0.5 + math.cos(a) * 0.405, 0.5 + math.sin(a) * 0.405
        for _ in range(2):
            a2 = rnd.uniform(0, math.pi)
            l = 0.016
            d.line([(cx - math.cos(a2) * l) * s, (cy - math.sin(a2) * l) * s,
                    (cx + math.cos(a2) * l) * s, (cy + math.sin(a2) * l) * s], fill=220, width=max(1, int(0.005 * s)))
    return light(m, size, core_blur=0.002, halo_blur=0.012, halo_gain=0.5, wide_blur=0.05, wide_gain=0.12)


RUNES = [
    [[(0.32, 0.12), (0.32, 0.88)], [(0.32, 0.26), (0.68, 0.44)], [(0.32, 0.50), (0.68, 0.68)]],
    [[(0.50, 0.10), (0.50, 0.90)], [(0.24, 0.30), (0.50, 0.55), (0.76, 0.30)], [(0.32, 0.78), (0.68, 0.78)]],
    [[(0.26, 0.16), (0.74, 0.84)], [(0.74, 0.16), (0.26, 0.84)], [(0.26, 0.50), (0.74, 0.50)]],
]


def rune(idx, size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    s = size * SS
    for stroke in RUNES[idx]:
        d.line(px(size, stroke), fill=255, width=int(0.035 * s), joint="curve")
    return light(m, size, halo_blur=0.05, halo_gain=0.6)


def sun(size=128):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)
    d.ellipse((0.32 * s, 0.32 * s, 0.68 * s, 0.68 * s), outline=255, width=int(0.02 * s))
    disc = canvas(size)
    ImageDraw.Draw(disc).ellipse((0.33 * s, 0.33 * s, 0.67 * s, 0.67 * s), fill=90)
    rnd = random.Random(11)
    for k in range(28):
        a = 2 * math.pi * k / 28 + rnd.uniform(-0.03, 0.03)
        r1 = 0.40 + (0.08 if k % 2 == 0 else 0.0) + rnd.uniform(-0.02, 0.02)
        tapered_line(d, size, (0.5 + math.cos(a) * 0.21, 0.5 + math.sin(a) * 0.21),
                     (0.5 + math.cos(a) * r1, 0.5 + math.sin(a) * r1), 0.018, 0.0, fill=200)
    m = screen(m, blur(disc, 0.02 * s))
    return light(m, size, halo_blur=0.05, halo_gain=0.45, wide_blur=0.14, wide_gain=0.15)


def flare_hex(size=128):
    s = size * SS
    hexpts = [(0.5 + math.cos(math.pi / 3 * k + math.pi / 6) * 0.44, 0.5 + math.sin(math.pi / 3 * k + math.pi / 6) * 0.44) for k in range(6)]
    fillm = canvas(size)
    ImageDraw.Draw(fillm).polygon(px(size, hexpts), fill=50)
    edge = canvas(size)
    ImageDraw.Draw(edge).line(px(size, hexpts + [hexpts[0]]), fill=120, width=int(0.02 * s))
    a = screen(blur(fillm, 0.01 * s), blur(edge, 0.015 * s))
    return finish_light(a, size)


def moon(size=128):
    s = size * SS
    body = canvas(size)
    d = ImageDraw.Draw(body)
    d.ellipse((0.14 * s, 0.14 * s, 0.86 * s, 0.86 * s), fill=255)
    d.ellipse((0.34 * s, 0.06 * s, 1.00 * s, 0.72 * s), fill=0)
    edge = ImageChops.subtract(dilate(body, 0.008 * s), erode(body, 0.008 * s))
    core = screen(scale(body, 0.22), edge)
    return light(core, size, halo_blur=0.06, halo_gain=0.55)


def star5(size=128):
    s = size * SS
    pts = []
    for k in range(10):
        a = math.pi * k / 5 - math.pi / 2
        r = 0.44 if k % 2 == 0 else 0.19
        pts.append((0.5 + math.cos(a) * r, 0.53 + math.sin(a) * r))
    fillm = canvas(size)
    ImageDraw.Draw(fillm).polygon(px(size, pts), fill=55)
    edge = canvas(size)
    ImageDraw.Draw(edge).line(px(size, pts + [pts[0]]), fill=255, width=int(0.02 * s), joint="curve")
    core = canvas(size)
    dot(ImageDraw.Draw(core), size, 0.5, 0.53, 0.06)
    m = screen(screen(fillm, edge), core)
    return light(m, size, halo_blur=0.05, halo_gain=0.5)


def outline_glow(size, draw_shape, fill_level=60, line_w=0.022):
    s = size * SS
    body = canvas(size)
    draw_shape(ImageDraw.Draw(body), s)
    edge = ImageChops.subtract(dilate(body, line_w * s * 0.5), erode(body, line_w * s * 0.5))
    core = screen(scale(body, fill_level / 255.0), edge)
    return core


def keyhole(size=128):
    def shape(d, s):
        d.ellipse((0.32 * s, 0.10 * s, 0.68 * s, 0.46 * s), fill=255)
        d.polygon(px(size, [(0.42, 0.36), (0.58, 0.36), (0.66, 0.90), (0.34, 0.90)]), fill=255)
    m = outline_glow(size, shape, 32)
    return light(m, size, halo_blur=0.05, halo_gain=0.55, wide_blur=0.13, wide_gain=0.12)


def key_icon(size=128):
    def shape(d, s):
        d.ellipse((0.12 * s, 0.12 * s, 0.44 * s, 0.44 * s), fill=255)
        d.ellipse((0.21 * s, 0.21 * s, 0.35 * s, 0.35 * s), fill=0)
        w = 0.07
        a, b = (0.38, 0.38), (0.86, 0.86)
        nx, ny = w / math.sqrt(2), -w / math.sqrt(2)
        d.polygon([((a[0] + nx) * s, (a[1] + ny) * s), ((b[0] + nx) * s, (b[1] + ny) * s),
                   ((b[0] - nx) * s, (b[1] - ny) * s), ((a[0] - nx) * s, (a[1] - ny) * s)], fill=255)
        for t, ln in ((0.84, 0.13), (0.68, 0.09)):
            cx, cy = 0.38 + 0.48 * t, 0.38 + 0.48 * t
            tw = 0.04
            dx, dy = 0.7071 * tw, 0.7071 * tw
            pxv, pyv = 0.7071, -0.7071
            pts = [(cx - dx, cy - dy), (cx + dx, cy + dy), (cx + dx + pxv * ln, cy + dy + pyv * ln), (cx - dx + pxv * ln, cy - dy + pyv * ln)]
            d.polygon([(x * s, y * s) for x, y in pts], fill=255)
    m = outline_glow(size, shape, 40)
    return light(m, size, halo_blur=0.04, halo_gain=0.55)


def gem(size=128):
    s = size * SS
    top, mid, bot = 0.16, 0.38, 0.88
    out = [(0.32, top), (0.68, top), (0.88, mid), (0.50, bot), (0.12, mid)]
    fillm = canvas(size)
    ImageDraw.Draw(fillm).polygon(px(size, out), fill=34)
    lines = canvas(size)
    d = ImageDraw.Draw(lines)
    d.line(px(size, out + [out[0]]), fill=255, width=int(0.018 * s), joint="curve")
    for a, b in [((0.12, mid), (0.88, mid)), ((0.32, top), (0.40, mid)), ((0.68, top), (0.60, mid)),
                 ((0.40, mid), (0.50, bot)), ((0.60, mid), (0.50, bot)), ((0.50, top), (0.40, mid)), ((0.50, top), (0.60, mid))]:
        d.line(px(size, [a, b]), fill=160, width=int(0.010 * s))
    # a glint on the upper-left facet
    star_rays(d, size, 4, 0.12, 0.03, cx=0.34, cy=0.24)
    m = screen(fillm, lines)
    return light(m, size, halo_blur=0.04, halo_gain=0.5)


# ======================================================================== solid
def solid(mask, size, shade=0.28, rim=0.020, rim_level=0.55, sheen=None, details=None, alpha_level=1.0):
    """Clean shaded piece: gradient fill, thin darker rim inside the edge, optional sheen ellipse."""
    s = size * SS
    soft = blur(mask, SS * 0.6)
    grad = Image.linear_gradient("L").resize((s, s))
    col = grad.point(lambda v: int(255 * (1.0 - shade * (v / 255.0))))
    if rim > 0:
        inner = erode(mask, rim * s)
        rim_band = ImageChops.subtract(mask, inner)
        rim_band = blur(rim_band, SS * 0.8)
        dark = col.point(lambda v: int(v * rim_level))
        col = Image.composite(dark, col, rim_band)
    if details is not None:
        dark = col.point(lambda v: int(v * 0.62))
        col = Image.composite(dark, col, blur(details, SS * 0.6))
    if sheen is not None:
        hl = canvas(size)
        x0, y0, x1, y1 = sheen
        ImageDraw.Draw(hl).ellipse((x0 * s, y0 * s, x1 * s, y1 * s), fill=170)
        hl = ImageChops.multiply(blur(hl, SS * 3), mask)
        col = ImageChops.screen(col, hl)
    a = scale(soft, alpha_level)
    img = Image.merge("RGBA", (col, col, col, a))
    return img.resize((size, size), Image.LANCZOS)


def smoke(size=128):
    s = size * SS
    rnd = random.Random(5)
    m = canvas(size)
    d = ImageDraw.Draw(m)
    for _ in range(9):
        cx, cy = rnd.uniform(0.32, 0.68), rnd.uniform(0.36, 0.66)
        r = rnd.uniform(0.14, 0.24)
        d.ellipse(((cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s), fill=255)
    a = blur(m, 0.07 * s)
    noise = Image.effect_noise((12, 12), 50).resize((s, s), Image.BICUBIC).filter(ImageFilter.GaussianBlur(0.04 * s))
    a = ImageChops.multiply(a, noise.point(lambda v: int(170 + v * 0.33)))
    a = blur(a, 0.01 * s)
    grad = Image.linear_gradient("L").resize((s, s))
    col = grad.point(lambda v: int(255 - 70 * (v / 255.0)))
    img = Image.merge("RGBA", (col, col, col, scale(a, 0.85)))
    return img.resize((size, size), Image.LANCZOS)


def leaf_shape(d, size, cx=0.5, cy=0.5, length=0.42, width=0.17, angle=-0.6):
    pts = []
    for i in range(80):
        t = 2 * math.pi * i / 80
        x = math.cos(t) * length
        y = math.sin(t) * width * (1.0 - 0.35 * math.cos(t))
        pts.append((cx + x * math.cos(angle) - y * math.sin(angle), cy + x * math.sin(angle) + y * math.cos(angle)))
    d.polygon(px(size, pts), fill=255)


def leaf(size=128):
    m = canvas(size)
    leaf_shape(ImageDraw.Draw(m), size)
    det = canvas(size)
    dd = ImageDraw.Draw(det)
    ang = -0.6
    a = (0.5 - math.cos(ang) * 0.40, 0.5 - math.sin(ang) * 0.40)
    b = (0.5 + math.cos(ang) * 0.40, 0.5 + math.sin(ang) * 0.40)
    dd.line(px(size, [a, b]), fill=255, width=int(0.012 * size * SS))
    return solid(m, size, details=det, sheen=(0.30, 0.24, 0.56, 0.42))


def sprout(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    tapered_line(d, size, (0.50, 0.96), (0.50, 0.50), 0.06, 0.04)
    leaf_shape(d, size, 0.33, 0.40, 0.20, 0.10, 0.45)
    leaf_shape(d, size, 0.67, 0.40, 0.20, 0.10, -0.45)
    return solid(m, size, shade=0.22, sheen=(0.22, 0.28, 0.44, 0.40))


def petal(size=128):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)
    d.ellipse((0.16 * s, 0.12 * s, 0.56 * s, 0.56 * s), fill=255)
    d.ellipse((0.44 * s, 0.12 * s, 0.84 * s, 0.56 * s), fill=255)
    d.polygon(px(size, [(0.18, 0.40), (0.82, 0.40), (0.50, 0.92)]), fill=255)
    d.polygon(px(size, [(0.43, 0.06), (0.57, 0.06), (0.50, 0.22)]), fill=0)
    m = blur(m, SS * 2).point(lambda v: 255 if v > 120 else 0)
    return solid(m, size, shade=0.18, rim_level=0.80, sheen=(0.24, 0.20, 0.46, 0.42), alpha_level=0.92)


def seed(size=128):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)
    cx, cy = 0.5, 0.40
    for k in range(18):
        a = 2 * math.pi * k / 18
        ex, ey = cx + math.cos(a) * 0.34, cy + math.sin(a) * 0.28
        d.line(px(size, [(cx, cy), (ex, ey)]), fill=200, width=max(1, int(0.008 * s)))
        dot(d, size, ex, ey, 0.018, 230)
    d.line(px(size, [(cx, cy), (0.5, 0.94)]), fill=230, width=int(0.014 * s))
    dot(d, size, cx, cy, 0.035)
    a = screen(blur(m, SS * 0.7), scale(blur(m, 0.03 * s), 0.6))
    white = Image.new("L", (s, s), 255)
    return Image.merge("RGBA", (white, white, white, a)).resize((size, size), Image.LANCZOS)


def dry_leaf(size=128):
    m = canvas(size)
    d = ImageDraw.Draw(m)
    pts = []
    n = 30
    rnd = random.Random(9)
    for i in range(n):
        t = 2 * math.pi * i / n
        r = 0.40 * (1.0 + (0.12 if i % 2 == 0 else -0.06) + rnd.uniform(-0.04, 0.04))
        pts.append((0.5 + math.cos(t) * r * 0.62, 0.5 + math.sin(t) * r))
    d.polygon(px(size, pts), fill=255)
    s = size * SS
    d.ellipse((0.64 * s, 0.30 * s, 0.86 * s, 0.50 * s), fill=0)
    det = canvas(size)
    dd = ImageDraw.Draw(det)
    w = int(0.010 * s)
    dd.line(px(size, [(0.50, 0.12), (0.49, 0.90)]), fill=255, width=w)
    for y, side in ((0.36, -1), (0.52, -1), (0.62, 1), (0.74, 1)):
        dd.line(px(size, [(0.495, y), (0.495 + side * 0.17, y - 0.10)]), fill=255, width=w)
    return solid(m, size, shade=0.35, details=det, rim_level=0.6)


def confetti(size=128):
    s = size * SS
    m = canvas(size)
    ImageDraw.Draw(m).rounded_rectangle((0.32 * s, 0.14 * s, 0.68 * s, 0.86 * s), radius=0.03 * s, fill=255)
    return solid(m, size, shade=0.30, rim=0.0, sheen=(0.30, 0.10, 0.70, 0.40))


def streamer(size=128):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)
    pts = [(0.5 + 0.20 * math.sin(3.0 * math.pi * t), 0.06 + 0.88 * t) for t in [i / 80 for i in range(81)]]
    d.line(px(size, pts), fill=255, width=int(0.07 * s), joint="curve")
    return solid(m, size, shade=0.25, rim=0.0)


def metal_bands(size, mask):
    """Chrome look: horizontal bright/dark bands inside the mask."""
    s = size * SS
    col = Image.new("L", (s, s))
    dcol = ImageDraw.Draw(col)
    for y in range(s):
        t = y / s
        v = 0.62 + 0.38 * math.cos(t * 2.4 * math.pi + 0.6)
        dcol.line([(0, y), (s, y)], fill=int(255 * max(0.35, min(1.0, v))))
    inner = erode(mask, 0.03 * s)
    rim = blur(ImageChops.subtract(mask, inner), SS)
    col = Image.composite(col.point(lambda v: int(v * 0.55)), col, rim)
    a = blur(mask, SS * 0.6)
    return Image.merge("RGBA", (col, col, col, a)).resize((size, size), Image.LANCZOS)


def chain_link(size=128, broken=False):
    s = size * SS
    m = canvas(size)
    d = ImageDraw.Draw(m)
    d.rounded_rectangle((0.24 * s, 0.10 * s, 0.76 * s, 0.90 * s), radius=0.26 * s, outline=255, width=int(0.12 * s))
    if broken:
        d.polygon(px(size, [(0.60, 0.42), (0.92, 0.36), (0.92, 0.60), (0.60, 0.55), (0.70, 0.49)]), fill=0)
    return metal_bands(size, m)


def metal_shard(size=128):
    s = size * SS
    pts = [(0.50, 0.06), (0.76, 0.40), (0.62, 0.94), (0.32, 0.70), (0.28, 0.30)]
    m = canvas(size)
    ImageDraw.Draw(m).polygon(px(size, pts), fill=255)
    # two facets: left darker, right brighter
    facet = canvas(size)
    ImageDraw.Draw(facet).polygon(px(size, [(0.50, 0.06), (0.46, 0.60), (0.62, 0.94), (0.76, 0.40)]), fill=255)
    col = Image.new("L", (s, s), 150)
    col.paste(235, (0, 0), facet)
    inner = erode(m, 0.025 * s)
    rim = blur(ImageChops.subtract(m, inner), SS)
    col = Image.composite(col.point(lambda v: int(v * 0.6)), col, rim)
    return Image.merge("RGBA", (col, col, col, blur(m, SS * 0.6))).resize((size, size), Image.LANCZOS)


TEXTURES = {
    # light (additive)
    "Sparkle": sparkle, "Glint": glint, "Dot": soft_dot, "Ring": ring, "Impact": impact, "Rays": rays,
    "Streak": streak, "Glow": glow, "Twirl": twirl, "Spark": spark, "MagicCircle": magic_circle,
    "Rune0": lambda: rune(0), "Rune1": lambda: rune(1), "Rune2": lambda: rune(2),
    "Sun": sun, "FlareHex": flare_hex, "Moon": moon, "Star": star5, "Keyhole": keyhole, "KeyIcon": key_icon, "Gem": gem,
    "Seed": seed,
    # solid (alpha)
    "Smoke": smoke, "Leaf": leaf, "Sprout": sprout, "Petal": petal, "DryLeaf": dry_leaf,
    "Confetti": confetti, "Streamer": streamer,
    "ChainLink": lambda: chain_link(broken=False), "ChainBroken": lambda: chain_link(broken=True), "MetalShard": metal_shard,
}


def main():
    out = sys.argv[1]
    preview = sys.argv[2] if len(sys.argv) > 2 else None
    imgs = []
    for name, fn in TEXTURES.items():
        img = fn()
        img.save(f"{out}/{name}.png")
        imgs.append((name, img))
    if preview:
        cell, cols = 128, 8
        rows = (len(imgs) + cols - 1) // cols
        sheet = Image.new("RGBA", (cell * cols, cell * rows), (38, 52, 70, 255))
        for i, (name, img) in enumerate(imgs):
            im = img.resize((cell, cell), Image.LANCZOS)
            x, y = (i % cols) * cell, (i // cols) * cell
            if i < 22:
                # preview light textures additively in a warm tint
                base = sheet.crop((x, y, x + cell, y + cell)).convert("RGB")
                a = im.getchannel("A")
                add = Image.merge("RGB", (a, a.point(lambda v: int(v * 0.85)), a.point(lambda v: int(v * 0.55))))
                sheet.paste(ImageChops.add(base, add), (x, y))
            else:
                sheet.alpha_composite(im, (x, y))
        sheet.save(preview)
    print("wrote", len(imgs))


if __name__ == "__main__":
    main()
