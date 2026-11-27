"""Generates per-gimmick 2D effect textures in the same style as the existing Fx2D_* set:
white face with a soft top-to-bottom shade, a dark outline, and an optional glossy highlight.
Color is multiplied at draw time, so everything is drawn white/grey.
Usage: python -I gen_fx.py <output_dir> [preview.png]
"""
import math
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageChops

SS = 4  # supersampling


def new_mask(size):
    return Image.new("L", (size * SS, size * SS), 0)


def P(size, pts):
    """Convert normalized (0..1) points to supersampled pixel coords."""
    s = size * SS
    return [(x * s, y * s) for x, y in pts]


def stylize(mask, size, outline=0.045, highlight=None, details=None, shade=0.18, soft_inner=None):
    """mask: L image (supersampled) of the face. Returns RGBA at `size`."""
    s = size * SS
    ow = max(1, int(round(outline * s)))
    outer = mask.filter(ImageFilter.MaxFilter(ow * 2 + 1)) if ow > 0 else mask
    # Smooth the outline edge a bit.
    outer = outer.filter(ImageFilter.GaussianBlur(SS * 0.6))
    face = mask.filter(ImageFilter.GaussianBlur(SS * 0.5))

    # Face color: vertical gradient (top bright, bottom slightly grey).
    grad = Image.linear_gradient("L").resize((s, s))
    face_col = grad.point(lambda v: int(255 - shade * 255 * (v / 255.0)))
    if soft_inner is not None:
        face_col = ImageChops.multiply(face_col, soft_inner)

    rgb = Image.new("L", (s, s), 34)  # outline color
    rgb.paste(face_col, (0, 0), face)

    if details is not None:
        # details: L mask of dark lines drawn on the face
        d = details.filter(ImageFilter.GaussianBlur(SS * 0.5))
        dark = Image.new("L", (s, s), 60)
        rgb.paste(dark, (0, 0), ImageChops.multiply(d, face))

    if highlight is not None:
        hl = new_mask(size)
        x0, y0, x1, y1 = highlight
        ImageDraw.Draw(hl).ellipse((x0 * s, y0 * s, x1 * s, y1 * s), fill=200)
        hl = hl.filter(ImageFilter.GaussianBlur(SS * 2.5))
        hl = ImageChops.multiply(hl, face)
        white = Image.new("L", (s, s), 255)
        rgb.paste(white, (0, 0), hl)

    img = Image.merge("RGBA", (rgb, rgb, rgb, outer))
    return img.resize((size, size), Image.LANCZOS)


def stroke_mask(size, draw_fn):
    m = new_mask(size)
    draw_fn(ImageDraw.Draw(m), size * SS)
    return m


# ---------------------------------------------------------------- key
def key_icon(size=128):
    def f(d, s):
        # ring head
        d.ellipse((0.10 * s, 0.10 * s, 0.48 * s, 0.48 * s), fill=255)
        # shaft (diagonal) as polygon
        w = 0.075
        a = (0.38, 0.38)
        b = (0.86, 0.86)
        nx, ny = (w / math.sqrt(2), -w / math.sqrt(2))
        d.polygon([((a[0] + nx) * s, (a[1] + ny) * s), ((b[0] + nx) * s, (b[1] + ny) * s),
                   ((b[0] - nx) * s, (b[1] - ny) * s), ((a[0] - nx) * s, (a[1] - ny) * s)], fill=255)
        # teeth: perpendicular blocks near the tip
        for t, ln in ((0.80, 0.14), (0.66, 0.10)):
            cx, cy = 0.38 + (0.86 - 0.38) * t, 0.38 + (0.86 - 0.38) * t
            px, py = (0.7071, -0.7071)
            tw = 0.045
            dx, dy = (0.7071 * tw, 0.7071 * tw)
            pts = [(cx - dx, cy - dy), (cx + dx, cy + dy),
                   (cx + dx + px * ln, cy + dy + py * ln), (cx - dx + px * ln, cy - dy + py * ln)]
            d.polygon([(x * s, y * s) for x, y in pts], fill=255)
        # hole in the head
        d.ellipse((0.20 * s, 0.20 * s, 0.38 * s, 0.38 * s), fill=0)
    m = stroke_mask(size, f)
    return stylize(m, size, highlight=(0.14, 0.12, 0.30, 0.22))


def keyhole(size=128):
    def f(d, s):
        d.ellipse((0.18 * s, 0.06 * s, 0.82 * s, 0.70 * s), fill=255)
        d.polygon(P(size, [(0.36, 0.50), (0.64, 0.50), (0.78, 0.94), (0.22, 0.94)]), fill=255)
    m = stroke_mask(size, f)
    # inner glow hole: a smaller keyhole drawn darker as detail
    det = stroke_mask(size, lambda d, s: (
        d.ellipse((0.40 * s, 0.26 * s, 0.60 * s, 0.46 * s), fill=255),
        d.polygon(P(size, [(0.46, 0.42), (0.54, 0.42), (0.59, 0.72), (0.41, 0.72)]), fill=255)))
    return stylize(m, size, highlight=(0.28, 0.12, 0.55, 0.26), details=det)


def gem(size=128):
    top, mid, bot = 0.10, 0.36, 0.92
    outline = [(0.30, top), (0.70, top), (0.92, mid), (0.50, bot), (0.08, mid)]
    m = stroke_mask(size, lambda d, s: d.polygon(P(size, outline), fill=255))

    def facets(d, s):
        lw = int(0.018 * s)
        for a, b in [((0.08, mid), (0.92, mid)), ((0.30, top), (0.38, mid)), ((0.70, top), (0.62, mid)),
                     ((0.38, mid), (0.50, bot)), ((0.62, mid), (0.50, bot)), ((0.50, top), (0.38, mid)), ((0.50, top), (0.62, mid))]:
            d.line(P(size, [a, b]), fill=255, width=lw)
    return stylize(m, size, details=stroke_mask(size, facets), highlight=(0.28, 0.12, 0.46, 0.30), shade=0.30)


# ---------------------------------------------------------------- chain
def chain_link(size=128, broken=False):
    def f(d, s):
        lw = int(0.15 * s)
        box = (0.20 * s, 0.08 * s, 0.80 * s, 0.92 * s)
        d.rounded_rectangle(box, radius=0.30 * s, outline=255, width=lw)
        if broken:
            # cut a jagged gap on the right side
            d.polygon(P(size, [(0.62, 0.40), (0.95, 0.34), (0.95, 0.62), (0.62, 0.56), (0.74, 0.48)]), fill=0)
    m = stroke_mask(size, f)
    return stylize(m, size, highlight=(0.26, 0.12, 0.44, 0.30), shade=0.35)


def metal_shard(size=128):
    pts = [(0.50, 0.04), (0.78, 0.40), (0.62, 0.96), (0.30, 0.70), (0.26, 0.30)]
    m = stroke_mask(size, lambda d, s: d.polygon(P(size, pts), fill=255))
    det = stroke_mask(size, lambda d, s: d.line(P(size, [(0.50, 0.04), (0.46, 0.62), (0.62, 0.96)]), fill=255, width=int(0.02 * s)))
    return stylize(m, size, details=det, shade=0.40)


def spark(size=128):
    # long thin lens with a bright core, drawn horizontally (aligned to velocity)
    pts = []
    for i in range(41):
        t = i / 40.0
        x = 0.02 + 0.96 * t
        y = 0.5 - 0.11 * math.sin(math.pi * t) ** 0.7 * (1.0 - 0.6 * t)
        pts.append((x, y))
    for i in range(40, -1, -1):
        t = i / 40.0
        x = 0.02 + 0.96 * t
        y = 0.5 + 0.11 * math.sin(math.pi * t) ** 0.7 * (1.0 - 0.6 * t)
        pts.append((x, y))
    m = stroke_mask(size, lambda d, s: d.polygon(P(size, pts), fill=255))
    return stylize(m, size, outline=0.028, shade=0.0)


# ---------------------------------------------------------------- unlock zone
def magic_circle(size=256):
    s = size * SS

    def ring(d, r, w):
        d.ellipse(((0.5 - r) * s, (0.5 - r) * s, (0.5 + r) * s, (0.5 + r) * s), outline=255, width=int(w * s))

    def f(d, _):
        ring(d, 0.47, 0.028)
        ring(d, 0.40, 0.014)
        ring(d, 0.22, 0.016)
        # 16 ticks between the outer rings
        for k in range(16):
            a = 2 * math.pi * k / 16
            r0, r1 = (0.405, 0.455) if k % 2 == 0 else (0.415, 0.44)
            d.line([(0.5 + math.cos(a) * r0) * s, (0.5 + math.sin(a) * r0) * s,
                    (0.5 + math.cos(a) * r1) * s, (0.5 + math.sin(a) * r1) * s], fill=255, width=int(0.014 * s))
        # hexagram
        for off in (0.0, math.pi / 3):
            tri = [(0.5 + math.cos(off + 2 * math.pi * k / 3 - math.pi / 2) * 0.39,
                    0.5 + math.sin(off + 2 * math.pi * k / 3 - math.pi / 2) * 0.39) for k in range(3)]
            d.line(P(size, tri + [tri[0]]), fill=255, width=int(0.013 * s), joint="curve")
        # small dots on the 6 star tips
        for k in range(6):
            a = 2 * math.pi * k / 6 - math.pi / 2
            cx, cy = 0.5 + math.cos(a) * 0.39, 0.5 + math.sin(a) * 0.39
            d.ellipse(((cx - 0.022) * s, (cy - 0.022) * s, (cx + 0.022) * s, (cy + 0.022) * s), fill=255)
    m = stroke_mask(size, f)
    return stylize(m, size, outline=0.012, shade=0.0)


RUNES = [
    [[(0.30, 0.10), (0.30, 0.90)], [(0.30, 0.25), (0.70, 0.45)], [(0.30, 0.50), (0.70, 0.70)]],
    [[(0.50, 0.08), (0.50, 0.92)], [(0.22, 0.30), (0.50, 0.55), (0.78, 0.30)], [(0.30, 0.78), (0.70, 0.78)]],
    [[(0.25, 0.15), (0.75, 0.85)], [(0.75, 0.15), (0.25, 0.85)], [(0.25, 0.50), (0.75, 0.50)]],
]


def rune(idx, size=128):
    def f(d, s):
        for stroke in RUNES[idx]:
            d.line(P(size, stroke), fill=255, width=int(0.11 * s), joint="curve")
            for x, y in (stroke[0], stroke[-1]):
                r = 0.055
                d.ellipse(((x - r) * s, (y - r) * s, (x + r) * s, (y + r) * s), fill=255)
    m = stroke_mask(size, f)
    return stylize(m, size, outline=0.04, shade=0.12)


# ---------------------------------------------------------------- solar
def sun(size=128):
    def f(d, s):
        n = 12
        pts = []
        for k in range(n * 2):
            a = math.pi * k / n - math.pi / 2
            # wavy flame tips: alternate long and short, slightly curved by offsetting angle
            r = 0.47 if k % 2 == 0 else 0.30
            if k % 4 == 2:
                r = 0.41
            pts.append((0.5 + math.cos(a + 0.08) * r, 0.5 + math.sin(a + 0.08) * r))
        d.polygon(P(size, pts), fill=255)
    m = stroke_mask(size, f)
    disc = stroke_mask(size, lambda d, s: d.ellipse((0.27 * s, 0.27 * s, 0.73 * s, 0.73 * s), outline=255, width=int(0.025 * s)))
    return stylize(m, size, details=disc, highlight=(0.34, 0.30, 0.52, 0.44))


def flare_hex(size=128):
    hexpts = [(0.5 + math.cos(math.pi / 3 * k) * 0.44, 0.5 + math.sin(math.pi / 3 * k) * 0.44) for k in range(6)]
    m = stroke_mask(size, lambda d, s: d.polygon(P(size, hexpts), fill=255))
    # Lens ghost: translucent middle, solid rim. Use a radial falloff multiplied into the face.
    s = size * SS
    radial = Image.radial_gradient("L").resize((s, s))  # 0 at center -> 255 at edge
    soft = radial.point(lambda v: int(110 + 145 * min(1.0, (v / 255.0) / 0.62) ** 3))
    img = stylize(m, size, outline=0.03, shade=0.0)
    # alpha: rim stays opaque, center becomes ~45%
    a = img.getchannel("A")
    soft_small = soft.resize((size, size), Image.LANCZOS)
    a = ImageChops.multiply(a, soft_small)
    img.putalpha(a)
    return img


def moon(size=128):
    def f(d, s):
        d.ellipse((0.10 * s, 0.10 * s, 0.86 * s, 0.86 * s), fill=255)
        d.ellipse((0.32 * s, 0.02 * s, 1.02 * s, 0.72 * s), fill=0)
    m = stroke_mask(size, f)
    return stylize(m, size, highlight=(0.14, 0.24, 0.30, 0.46))


# ---------------------------------------------------------------- tree
def sprout(size=128):
    def f(d, s):
        d.line(P(size, [(0.50, 0.95), (0.50, 0.52)]), fill=255, width=int(0.07 * s))
        # two leaves as rotated ellipses (polygons)
        for side in (-1, 1):
            pts = []
            for i in range(60):
                t = 2 * math.pi * i / 60
                x, y = math.cos(t) * 0.22, math.sin(t) * 0.10
                ang = side * 0.55
                rx = x * math.cos(ang) - y * math.sin(ang)
                ry = x * math.sin(ang) + y * math.cos(ang)
                pts.append((0.50 + side * 0.20 + rx, 0.40 + ry))
            d.polygon(P(size, pts), fill=255)
    m = stroke_mask(size, f)
    det = stroke_mask(size, lambda d, s: (
        d.line(P(size, [(0.50, 0.50), (0.31, 0.32)]), fill=255, width=int(0.016 * s)),
        d.line(P(size, [(0.50, 0.50), (0.69, 0.32)]), fill=255, width=int(0.016 * s))))
    return stylize(m, size, details=det, shade=0.22)


def petal(size=128):
    # Cherry-blossom petal: two rounded lobes on top with a notch, tapering to a point at the bottom.
    def f(d, s):
        d.ellipse((0.14 * s, 0.10 * s, 0.56 * s, 0.56 * s), fill=255)
        d.ellipse((0.44 * s, 0.10 * s, 0.86 * s, 0.56 * s), fill=255)
        d.polygon(P(size, [(0.16, 0.40), (0.84, 0.40), (0.50, 0.94)]), fill=255)
        d.polygon(P(size, [(0.42, 0.04), (0.58, 0.04), (0.50, 0.22)]), fill=0)
    m = stroke_mask(size, f)
    m = m.filter(ImageFilter.GaussianBlur(SS * 2)).point(lambda v: 255 if v > 120 else 0)
    det = stroke_mask(size, lambda d, s: d.line(P(size, [(0.50, 0.30), (0.50, 0.80)]), fill=255, width=int(0.014 * s)))
    return stylize(m, size, details=det, highlight=(0.24, 0.20, 0.44, 0.40))


def seed(size=128):
    def f(d, s):
        cx, cy = 0.5, 0.40
        for k in range(14):
            a = 2 * math.pi * k / 14
            ex, ey = cx + math.cos(a) * 0.36, cy + math.sin(a) * 0.30
            d.line(P(size, [(cx, cy), (ex, ey)]), fill=255, width=int(0.022 * s))
            d.ellipse(((ex - 0.03) * s, (ey - 0.03) * s, (ex + 0.03) * s, (ey + 0.03) * s), fill=255)
        d.line(P(size, [(cx, cy), (0.5, 0.95)]), fill=255, width=int(0.03 * s))
        d.ellipse(((cx - 0.06) * s, (cy - 0.06) * s, (cx + 0.06) * s, (cy + 0.06) * s), fill=255)
    m = stroke_mask(size, f)
    return stylize(m, size, outline=0.03, shade=0.1)


def dry_leaf(size=128):
    # jagged, curled leaf with a bite taken out
    pts = []
    n = 26
    for i in range(n):
        t = 2 * math.pi * i / n
        r = 0.40 * (1.0 + (0.18 if i % 2 == 0 else -0.05))
        pts.append((0.5 + math.cos(t) * r * 0.70, 0.5 + math.sin(t) * r))
    m = stroke_mask(size, lambda d, s: (
        d.polygon(P(size, pts), fill=255),
        d.ellipse((0.66 * s, 0.30 * s, 0.94 * s, 0.56 * s), fill=0)))
    det = stroke_mask(size, lambda d, s: (
        d.line(P(size, [(0.50, 0.10), (0.48, 0.92)]), fill=255, width=int(0.02 * s)),
        d.line(P(size, [(0.49, 0.40), (0.30, 0.28)]), fill=255, width=int(0.014 * s)),
        d.line(P(size, [(0.49, 0.60), (0.30, 0.50)]), fill=255, width=int(0.014 * s)),
        d.line(P(size, [(0.49, 0.70), (0.66, 0.62)]), fill=255, width=int(0.014 * s))))
    return stylize(m, size, details=det, shade=0.35)


# ---------------------------------------------------------------- goal
def star5(size=128):
    pts = []
    for k in range(10):
        a = math.pi * k / 5 - math.pi / 2
        r = 0.46 if k % 2 == 0 else 0.20
        pts.append((0.5 + math.cos(a) * r, 0.53 + math.sin(a) * r))
    m = stroke_mask(size, lambda d, s: d.polygon(P(size, pts), fill=255))
    m = m.filter(ImageFilter.GaussianBlur(SS * 2)).point(lambda v: 255 if v > 110 else 0)  # rounded tips
    return stylize(m, size, highlight=(0.36, 0.26, 0.54, 0.44))


def confetti(size=128):
    m = stroke_mask(size, lambda d, s: d.rounded_rectangle((0.30 * s, 0.10 * s, 0.70 * s, 0.90 * s), radius=0.05 * s, fill=255))
    det = stroke_mask(size, lambda d, s: d.line(P(size, [(0.30, 0.50), (0.70, 0.50)]), fill=255, width=int(0.012 * s)))
    return stylize(m, size, details=det, shade=0.3)


def streamer(size=128):
    def f(d, s):
        pts = [(0.5 + 0.22 * math.sin(3.2 * math.pi * t), 0.06 + 0.88 * t) for t in [i / 60 for i in range(61)]]
        d.line(P(size, pts), fill=255, width=int(0.10 * s), joint="curve")
    m = stroke_mask(size, f)
    return stylize(m, size, outline=0.035, shade=0.25)


TEXTURES = {
    "Fx2D_KeyIcon": key_icon,
    "Fx2D_Keyhole": keyhole,
    "Fx2D_Gem": gem,
    "Fx2D_ChainLink": lambda: chain_link(broken=False),
    "Fx2D_ChainBroken": lambda: chain_link(broken=True),
    "Fx2D_MetalShard": metal_shard,
    "Fx2D_Spark": spark,
    "Fx2D_MagicCircle": magic_circle,
    "Fx2D_Rune0": lambda: rune(0),
    "Fx2D_Rune1": lambda: rune(1),
    "Fx2D_Rune2": lambda: rune(2),
    "Fx2D_Sun": sun,
    "Fx2D_FlareHex": flare_hex,
    "Fx2D_Moon": moon,
    "Fx2D_Sprout": sprout,
    "Fx2D_Petal": petal,
    "Fx2D_Seed": seed,
    "Fx2D_DryLeaf": dry_leaf,
    "Fx2D_Star": star5,
    "Fx2D_Confetti": confetti,
    "Fx2D_Streamer": streamer,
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
        cell = 128
        cols = 7
        rows = (len(imgs) + cols - 1) // cols
        sheet = Image.new("RGBA", (cell * cols, cell * rows), (60, 90, 140, 255))
        for i, (_, img) in enumerate(imgs):
            im = img.resize((cell, cell), Image.LANCZOS) if img.size[0] != cell else img
            sheet.alpha_composite(im, ((i % cols) * cell, (i // cols) * cell))
        sheet.save(preview)
    print("wrote", len(imgs))


if __name__ == "__main__":
    main()
