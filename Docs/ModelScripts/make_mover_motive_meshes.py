# 動く壁・床の「動く理由」を見せる演出用モデル（歯車・送風機・風の筋）を作る。
#
#   python Docs/ModelScripts/make_mover_motive_meshes.py
#
# 出力先: Asset/Model/MyGame/オブジェクト/動く仕掛け/
#   MoverFx_Gear.gltf        歯車（回転軸 +Y、歯先の半径 1、歯の厚み 0.28、軸は ±0.21、歯 16 枚）
#   MoverFx_Fan.gltf         送風機の羽根（回転軸 +Y、外枠の半径 1）
#   MoverFx_WindStreak.gltf  風の筋（+Y へ 0〜1 の長さ、最大幅 1）
# 使う側（sys_MoverMotiveFx）は、この大きさを前提に拡大して置く。
import json
import math
import os
import struct

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(ROOT, "Asset", "Model", "MyGame", "オブジェクト", "動く仕掛け")


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(a):
    l = math.sqrt(dot(a, a))
    return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-9 else (0.0, 1.0, 0.0)


class Prim:
    """面ごとに頂点を分けた（フラットシェーディングの）三角形の集まり。"""

    def __init__(self, material):
        self.material = material
        self.pos = []
        self.nrm = []
        self.idx = []

    def tri(self, a, b, c, outward):
        n = norm(cross(sub(b, a), sub(c, a)))
        # 指定した外向きと逆なら巻き順を入れ替える（表面を外へ向ける）。
        if dot(n, outward) < 0.0:
            b, c = c, b
            n = (-n[0], -n[1], -n[2])
        base = len(self.pos)
        self.pos += [a, b, c]
        self.nrm += [n, n, n]
        self.idx += [base, base + 1, base + 2]

    def quad(self, a, b, c, d, outward):
        self.tri(a, b, c, outward)
        self.tri(a, c, d, outward)

    def two_sided_quad(self, a, b, c, d, normal):
        self.quad(a, b, c, d, normal)
        self.quad(a, b, c, d, (-normal[0], -normal[1], -normal[2]))


def ring_extrude(prim, inner, outer, h):
    """内側の輪と外側の輪（同じ点数）の間を、上下 ±h で押し出す。"""
    n = len(outer)
    for i in range(n):
        j = (i + 1) % n
        ia, ib = inner[i], inner[j]
        oa, ob = outer[i], outer[j]
        top = lambda p: (p[0], h, p[1])
        bot = lambda p: (p[0], -h, p[1])
        prim.quad(top(ia), top(ib), top(ob), top(oa), (0, 1, 0))
        prim.quad(bot(ia), bot(ib), bot(ob), bot(oa), (0, -1, 0))
        # 外周の側面
        mid = ((oa[0] + ob[0]) * 0.5, (oa[1] + ob[1]) * 0.5)
        edge = (ob[0] - oa[0], ob[1] - oa[1])
        out = (edge[1], 0.0, -edge[0])
        if out[0] * mid[0] + out[2] * mid[1] < 0:
            out = (-out[0], 0.0, -out[2])
        prim.quad(top(oa), top(ob), bot(ob), bot(oa), out)
        # 内周の側面（中心へ向ける）
        imid = ((ia[0] + ib[0]) * 0.5, (ia[1] + ib[1]) * 0.5)
        prim.quad(top(ia), top(ib), bot(ib), bot(ia), (-imid[0], 0.0, -imid[1]))


def cylinder(prim, r, h, seg, y0=0.0):
    pts = [(math.cos(2 * math.pi * i / seg) * r, math.sin(2 * math.pi * i / seg) * r) for i in range(seg)]
    for i in range(seg):
        a, b = pts[i], pts[(i + 1) % seg]
        prim.quad((a[0], y0 + h, a[1]), (b[0], y0 + h, b[1]), (b[0], y0 - h, b[1]), (a[0], y0 - h, a[1]),
                  ((a[0] + b[0]) * 0.5, 0.0, (a[1] + b[1]) * 0.5))
        prim.tri((0, y0 + h, 0), (a[0], y0 + h, a[1]), (b[0], y0 + h, b[1]), (0, 1, 0))
        prim.tri((0, y0 - h, 0), (a[0], y0 - h, a[1]), (b[0], y0 - h, b[1]), (0, -1, 0))


def box(prim, center, ax, ay, az):
    """center を中心に、半分の長さ込みの3軸 ax/ay/az で張る箱。"""
    c = center
    def p(sx, sy, sz):
        return (c[0] + ax[0] * sx + ay[0] * sy + az[0] * sz,
                c[1] + ax[1] * sx + ay[1] * sy + az[1] * sz,
                c[2] + ax[2] * sx + ay[2] * sy + az[2] * sz)
    for axis, (u, v) in ((ax, (ay, az)), (ay, (az, ax)), (az, (ax, ay))):
        for s in (1, -1):
            # 面の4隅は、その面の法線軸を s で固定して残り2軸を回す。
            def q(a, b):
                return (c[0] + axis[0] * s + u[0] * a + v[0] * b,
                        c[1] + axis[1] * s + u[1] * a + v[1] * b,
                        c[2] + axis[2] * s + u[2] * a + v[2] * b)
            prim.quad(q(-1, -1), q(1, -1), q(1, 1), q(-1, 1), (axis[0] * s, axis[1] * s, axis[2] * s))


def annulus(prim, inner_r, outer_r, h, seg, y0=0.0):
    """内径 inner_r・外径 outer_r の輪を、y0 を中心に上下 ±h で押し出す（穴の内側の面も張る）。"""
    outer = [(math.cos(2 * math.pi * i / seg) * outer_r, math.sin(2 * math.pi * i / seg) * outer_r) for i in range(seg)]
    inner = [(math.cos(2 * math.pi * i / seg) * inner_r, math.sin(2 * math.pi * i / seg) * inner_r) for i in range(seg)]
    if y0 == 0.0:
        ring_extrude(prim, inner, outer, h)
        return
    tmp = Prim(prim.material)
    ring_extrude(tmp, inner, outer, h)
    for p_, n_ in zip(tmp.pos, tmp.nrm):
        prim.pos.append((p_[0], p_[1] + y0, p_[2]))
        prim.nrm.append(n_)
    base = len(prim.idx)
    prim.idx += [i + base for i in tmp.idx]


GEAR_TEETH = 16  # sys_MoverMotiveFx.cpp の kGearTeeth と合わせる


def make_gear():
    """機械らしい歯車。回転軸 +Y、歯先の半径 1、歯の厚み 0.28（±0.14）。

    外側から: 歯（膨らんだ歯面の台形） → リム → 6本のスポーク → 金色のハブ（ボルト付き） → 鋼の軸。
    本体の側面に厚みの大半を埋めて付ける（sys_MoverMotiveFx の kGearFaceOut）。
    側面から出る部分が Player と重ならないよう、ハブ・ボルト・軸の出っ張りは小さくしてある。
    """
    body = Prim(0)
    accent = Prim(1)
    steel = Prim(2)
    teeth = GEAR_TEETH
    tip_r, root_r, rim_inner_r, h = 1.0, 0.84, 0.70, 0.14
    d = tip_r - root_r
    # 1枚の歯の輪郭（歯の間隔に対する角度の割合, 半径）。歯面は外へ少し膨らませて、本物の歯車らしくする。
    profile = [(0.00, root_r), (0.14, root_r), (0.20, root_r + 0.38 * d), (0.255, root_r + 0.78 * d),
               (0.31, tip_r), (0.53, tip_r), (0.585, root_r + 0.78 * d), (0.64, root_r + 0.38 * d), (0.70, root_r)]
    outer, inner = [], []
    for t in range(teeth):
        for f, r in profile:
            a = 2 * math.pi * (t + f) / teeth
            outer.append((math.cos(a) * r, math.sin(a) * r))
            inner.append((math.cos(a) * rim_inner_r, math.sin(a) * rim_inner_r))
    ring_extrude(body, inner, outer, h)

    # スポーク6本（リムより薄い）。
    spokes = 6
    hub_r = 0.27
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        dv = (math.cos(a), 0.0, math.sin(a))
        tv = (-math.sin(a), 0.0, math.cos(a))
        r0, r1 = hub_r - 0.02, rim_inner_r + 0.02
        mid_r = (r0 + r1) * 0.5
        half_len = (r1 - r0) * 0.5
        box(body, (dv[0] * mid_r, 0.0, dv[2] * mid_r),
            (dv[0] * half_len, 0.0, dv[2] * half_len), (0.0, 0.085, 0.0), (tv[0] * 0.07, 0.0, tv[2] * 0.07))

    # ハブ（光る金色）。軸穴付きで、リムより少し厚い。
    annulus(accent, 0.11, hub_r, 0.165, 32)
    # ハブのボルト6個（上下両面）。
    for k in range(6):
        a = 2 * math.pi * (k + 0.5) / 6
        cx, cz = math.cos(a) * 0.19, math.sin(a) * 0.19
        for sgn in (1, -1):
            bolt = Prim(2)
            cylinder(bolt, 0.034, 0.014, 6, y0=sgn * (0.165 + 0.012))
            for p_, n_ in zip(bolt.pos, bolt.nrm):
                steel.pos.append((p_[0] + cx, p_[1], p_[2] + cz))
                steel.nrm.append(n_)
            base = len(steel.idx)
            steel.idx += [i + base for i in bolt.idx]

    # 鋼の軸。軸穴に通して両側へ出す。
    cylinder(steel, 0.11, 0.21, 20)
    # 軸の先の留め輪。
    for sgn in (1, -1):
        annulus(steel, 0.11, 0.15, 0.02, 20, y0=sgn * 0.19)

    # 回っている向きが読み取れるよう、リムの1か所に光る目印を付ける。
    box(accent, (0.0, 0.0, (rim_inner_r + root_r) * 0.5), (0.05, 0.0, 0.0), (0.0, h + 0.012, 0.0), (0.0, 0.0, (root_r - rim_inner_r) * 0.42))

    return [body, accent, steel], [
        {"name": "MF_Bronze", "pbrMetallicRoughness": {"baseColorFactor": [0.66, 0.43, 0.18, 1.0], "metallicFactor": 0.8, "roughnessFactor": 0.35},
         "emissiveFactor": [0.12, 0.065, 0.015]},
        {"name": "MF_GearGlow", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 0.74, 0.28, 1.0], "metallicFactor": 0.2, "roughnessFactor": 0.3},
         "emissiveFactor": [1.6, 0.95, 0.25]},
        {"name": "MF_Steel", "pbrMetallicRoughness": {"baseColorFactor": [0.42, 0.44, 0.48, 1.0], "metallicFactor": 0.9, "roughnessFactor": 0.32},
         "emissiveFactor": [0.03, 0.03, 0.035]},
    ]


def make_fan():
    frame = Prim(0)
    blade = Prim(1)
    hub = Prim(2)
    seg = 40
    outer = [(math.cos(2 * math.pi * i / seg), math.sin(2 * math.pi * i / seg)) for i in range(seg)]
    inner = [(x * 0.88, y * 0.88) for x, y in outer]
    ring_extrude(frame, inner, outer, 0.12)
    blades = 5
    pitch = math.radians(32.0)
    for k in range(blades):
        phi = 2 * math.pi * k / blades
        rows = []
        for r, w in ((0.18, 0.26), (0.50, 0.40), (0.84, 0.34)):
            c = (math.cos(phi) * r, 0.0, math.sin(phi) * r)
            t = (-math.sin(phi), 0.0, math.cos(phi))
            # 根元ほど強くねじる（プロペラらしい形）。
            p = pitch * (1.25 - 0.5 * r)
            chord = (t[0] * math.cos(p), math.sin(p), t[2] * math.cos(p))
            rows.append(((c[0] - chord[0] * w * 0.5, c[1] - chord[1] * w * 0.5, c[2] - chord[2] * w * 0.5),
                         (c[0] + chord[0] * w * 0.5, c[1] + chord[1] * w * 0.5, c[2] + chord[2] * w * 0.5)))
        for i in range(len(rows) - 1):
            a0, a1 = rows[i]
            b0, b1 = rows[i + 1]
            n = norm(cross(sub(a1, a0), sub(b0, a0)))
            blade.two_sided_quad(a0, a1, b1, b0, n)
    cylinder(hub, 0.20, 0.10, 20)
    return [frame, blade, hub], [
        {"name": "MF_FanFrame", "pbrMetallicRoughness": {"baseColorFactor": [0.22, 0.24, 0.27, 1.0], "metallicFactor": 0.8, "roughnessFactor": 0.4}},
        {"name": "MF_FanBlade", "pbrMetallicRoughness": {"baseColorFactor": [0.86, 0.93, 0.97, 1.0], "metallicFactor": 0.1, "roughnessFactor": 0.45},
         "emissiveFactor": [0.18, 0.42, 0.52]},
        {"name": "MF_FanHub", "pbrMetallicRoughness": {"baseColorFactor": [0.6, 0.95, 1.0, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.3},
         "emissiveFactor": [0.55, 1.5, 1.9]},
    ]


def make_streak():
    prim = Prim(0)
    ys = [0.0, 0.2, 0.5, 0.8, 1.0]
    ws = [0.0, 0.7, 1.0, 0.55, 0.0]
    for axis in ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0)):
        normal = (axis[2], 0.0, -axis[0])
        for i in range(len(ys) - 1):
            w0, w1 = ws[i] * 0.5, ws[i + 1] * 0.5
            a = (-axis[0] * w0, ys[i], -axis[2] * w0)
            b = (axis[0] * w0, ys[i], axis[2] * w0)
            c = (axis[0] * w1, ys[i + 1], axis[2] * w1)
            d = (-axis[0] * w1, ys[i + 1], -axis[2] * w1)
            if w0 < 1e-6:
                prim.tri(a, c, d, normal)
                prim.tri(a, c, d, (-normal[0], 0.0, -normal[2]))
            elif w1 < 1e-6:
                prim.tri(a, b, c, normal)
                prim.tri(a, b, c, (-normal[0], 0.0, -normal[2]))
            else:
                prim.two_sided_quad(a, b, c, d, normal)
    return [prim], [
        {"name": "MF_Wind", "pbrMetallicRoughness": {"baseColorFactor": [0.75, 0.95, 1.0, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.4},
         "emissiveFactor": [0.9, 1.9, 2.3]},
    ]


def write_gltf(name, prims, materials):
    blob = bytearray()
    views, accessors, primitives = [], [], []
    for prim in prims:
        def add_view(data, target):
            while len(blob) % 4:
                blob.append(0)
            off = len(blob)
            blob.extend(data)
            views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target})
            return len(views) - 1
        pos_bytes = b"".join(struct.pack("<3f", *p) for p in prim.pos)
        nrm_bytes = b"".join(struct.pack("<3f", *n) for n in prim.nrm)
        idx_bytes = b"".join(struct.pack("<I", i) for i in prim.idx)
        pv = add_view(pos_bytes, 34962)
        nv = add_view(nrm_bytes, 34962)
        iv = add_view(idx_bytes, 34963)
        mins = [min(p[k] for p in prim.pos) for k in range(3)]
        maxs = [max(p[k] for p in prim.pos) for k in range(3)]
        accessors.append({"bufferView": pv, "componentType": 5126, "count": len(prim.pos), "type": "VEC3", "min": mins, "max": maxs})
        accessors.append({"bufferView": nv, "componentType": 5126, "count": len(prim.nrm), "type": "VEC3"})
        accessors.append({"bufferView": iv, "componentType": 5125, "count": len(prim.idx), "type": "SCALAR"})
        base = len(accessors) - 3
        primitives.append({"attributes": {"POSITION": base, "NORMAL": base + 1}, "indices": base + 2, "material": prim.material})
    gltf = {
        "asset": {"version": "2.0", "generator": "make_mover_motive_meshes.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"name": name, "primitives": primitives}],
        "materials": materials,
        "buffers": [{"uri": name + ".bin", "byteLength": len(blob)}],
        "bufferViews": views,
        "accessors": accessors,
    }
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(os.path.join(OUT_DIR, name + ".bin"), "wb") as f:
        f.write(blob)
    with open(os.path.join(OUT_DIR, name + ".gltf"), "w", encoding="utf-8") as f:
        json.dump(gltf, f, indent=1, ensure_ascii=False)
    print(name, sum(len(p.idx) for p in prims) // 3, "tris")


if __name__ == "__main__":
    write_gltf("MoverFx_Gear", *make_gear())
    write_gltf("MoverFx_Fan", *make_fan())
    write_gltf("MoverFx_WindStreak", *make_streak())
