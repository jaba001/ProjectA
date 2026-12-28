import itertools
import json
import math
import random
import struct
from math import cos, pi, sin, tau
from pathlib import Path

# Centimetres, Z up. Build closed trim, masonry, roofs and inlays with painted edges and recessed joints.
# 센티미터 단위로 Z축을 위로 두고 테두리·석재·지붕·상감의 모서리와 줄눈까지 모델링한다.
WORK = Path(__file__).resolve().parents[3] / "Saved/Atelier"
PALETTE = {
    "iron": ("38363a", 0.46, 0.56),
    "coal": ("28262b", 0.14, 0.79),
    "brass": ("bd874c", 0.59, 0.42),
    "gold": ("e3b76a", 0.57, 0.38),
    "cream": ("cfb58d", 0, 0.75),
    "ash": ("85837f", 0, 0.86),
    "stone": ("a39a8a", 0, 0.8),
    "slate": ("57606b", 0.09, 0.71),
    "oak": ("72412a", 0, 0.67),
    "beam": ("442a21", 0, 0.8),
    "umber": ("915f38", 0, 0.69),
    "plaster": ("caa97d", 0, 0.82),
    "ruby": ("922f2c", 0.08, 0.6),
    "wine": ("662637", 0.09, 0.63),
    "sea": ("256167", 0.15, 0.59),
    "indigo": ("364460", 0.11, 0.62),
    "moss": ("4e6039", 0, 0.74),
    "copper": ("995330", 0.28, 0.51),
    "snow": ("c1d1d6", 0, 0.8),
    "jade": ("49897e", 0.24, 0.45),
    "amber": ("ffad50", 0, 0.3, 0.94),
    "light": ("ffe2a2", 0, 0.3, 1),
    "aether": ("55b6ca", 0.19, 0.31, 0.6),
    "lilac": ("ad79cf", 0.23, 0.3, 0.45),
    "circuit": ("45ecf8", 0.12, 0.28, 0.72),
    "optic": ("ff398b", 0.08, 0.23, 0.85),
    "bone": ("ceba97", 0, 0.74),
    "sienna": ("ae663f", 0, 0.78),
    "reed": ("d9a451", 0, 0.75),
    "leaf": ("6c7433", 0, 0.81),
}
R = random.Random()
VERTS = []
INDICES = []


def sub(p, q):
    return tuple(a - b for a, b in zip(p, q))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(v):
    length = math.hypot(*v)
    return tuple(a / length for a in v) if length else (0, 0, 0)


def face(points, mat, value=1, gradient=None):
    x, y, z = unit(cross(sub(points[1], points[0]), sub(points[2], points[0])))
    if not any((x, y, z)):
        return
    color, metal, rough, *glow = PALETTE[mat]
    channels = [(n / 255) ** 2.2 for n in bytes.fromhex(color)]
    index = len(VERTS)
    axis = max(range(3), key=lambda i: abs((x, y, z)[i]))
    for i, (a, b, c) in enumerate(points):
        shade = value * (gradient[i] if gradient else 1)
        u, v = ((b, c), (a, c), (a, b))[axis]
        rgba = [min(1, n * shade) for n in channels] + (glow or [0])
        VERTS.append((a / 100, c / 100, b / 100, x, z, y, u / 132, v / 132, *rgba, metal, rough))
        if i >= 2:
            INDICES.extend((index, index + i, index + i - 1))


def connect(base, rim, mat, shade=1, start=0.69, end=1):
    for i in range(len(base)):
        face([base[i - 1], base[i], rim[i], rim[i - 1]], mat, shade, (start, start, end, end))


def solid(base, rim, mat, shade=1):
    face(base[::-1], mat, shade * 0.68)
    connect(base, rim, mat, shade)
    face(rim, mat, shade)


def block(mat, x, y, z, w, d, h, bevel=0, shade=1, angle=0):
    def corners(a, b, c):
        return [(x + i * a * cos(angle) - j * b * sin(angle), y + i * a * sin(angle) + j * b * cos(angle), z + c) for i, j in [(-1, -1), (1, -1), (1, 1), (-1, 1)]]

    low = corners(w / 2, d / 2, 0)
    top = corners(w / 2, d / 2, h - bevel)
    if not bevel:
        solid(low, top, mat, shade)
        return
    cap = corners(w / 2 - bevel, d / 2 - bevel, h)
    face(low[::-1], mat, shade * 0.5)
    connect(low, top, mat, shade)
    connect(top, cap, mat, shade * 1.32, 1, 1)
    face(cap, mat, shade)


def rod(mat, p, q, radius, end=None, n=8, shade=1):
    axis = unit(sub(q, p))
    s = unit(cross(axis, (0, 1, 0) if abs(axis[2]) > 0.9 else (0, 0, 1)))
    t = cross(axis, s)

    def circle(origin, r):
        return [tuple(o + r * (a * cos(i * tau / n) + b * sin(i * tau / n)) for o, a, b in zip(origin, s, t)) for i in range(n)]

    solid(circle(p, radius), circle(q, radius if end is None else end), mat, shade)


def lathe(mat, x, y, profile, n=16, shade=1):
    rows = [[(x + r * cos(tau * i / n), y + r * sin(tau * i / n), z) for i in range(n)] for z, r in profile]
    face(rows[0][::-1], mat, shade * 0.5)
    for a, b in itertools.pairwise(rows):
        connect(a, b, mat, shade, 0.8, 1.12)
    face(rows[-1], mat, shade)


def wheel(mat, x, y, z, radius, width, n=24):
    for i in range(n):
        a, b = tau * i / n, tau * (i + 1) / n
        rod(mat, (x, y + radius * cos(a), z + radius * sin(a)), (x, y + radius * cos(b), z + radius * sin(b)), width, n=6)


def save(name):
    name = "SM_" + name
    binary = bytearray()
    views, attrs = [], []
    for start, count in [(0, 3), (3, 3), (6, 2), (8, 4), (12, 2), (14, 1)]:
        offset = len(binary)
        if start == 14:
            binary.extend(struct.pack(f"<{len(INDICES)}I", *INDICES))
            attrs.append({"bufferView": len(views), "componentType": 5125, "count": len(INDICES), "type": "SCALAR"})
        else:
            pack = struct.Struct(f"<{count}f").pack
            for v in VERTS:
                binary.extend(pack(*v[start : start + count]))
            attrs.append({"bufferView": len(views), "componentType": 5126, "count": len(VERTS), "type": "VEC" + str(count)})
        views.append({"buffer": 0, "byteLength": len(binary) - offset, "byteOffset": offset})
    axes = list(zip(*VERTS))[:3]
    attrs[0].update(min=list(map(min, axes)), max=list(map(max, axes)))
    primitive = {"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2, "COLOR_0": 3, "TEXCOORD_1": 4}, "indices": 5, "material": 0}
    doc = {"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": name}], "meshes": [{"name": name, "primitives": [primitive]}]}
    doc.update(buffers=[{"byteLength": len(binary)}], bufferViews=views, accessors=attrs, materials=[{"name": "M_Armory"}])
    header = json.dumps(doc).encode()
    header += b" " * (-len(header) % 4)
    with (WORK / (name + ".glb")).open("wb") as stream:
        stream.write(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(binary), len(header), b"JSON"))
        stream.write(header)
        stream.write(struct.pack("<I4s", len(binary), b"BIN\0"))
        stream.write(binary)
    VERTS.clear()
    INDICES.clear()
    return name


def paving(mat, scale):
    for row in range(12):
        x = -550 + 100 * row
        offset = row % 2 * 75
        for col in range(8):
            y = -525 + 150 * col + offset
            block(mat, x, y, -46, 99, 149, 46, 3, R.uniform(0.69, 1.13) * scale)
    block("coal", 0, 0, -60, 1200, 1200, 51)


def polar(r, a, z):
    return (r * cos(a), r * sin(a), z)


def band(inner, outer, z, mat, pieces=64, shift=0, joint=0.001, relief=0, factor=1):
    for i in range(pieces):
        a, b = tau * (i + shift) / pieces + joint, tau * (i + 1 + shift) / pieces - joint
        corners = [(inner, a), (outer, a), (outer, b), (inner, b)]
        low = [polar(r, angle, z - 12) for r, angle in corners]
        rim = [polar(r, angle, z - relief) for r, angle in corners]
        shade = factor * R.uniform(0.79, 1.13)
        connect(low, rim, mat, shade)
        if relief:
            cap = [polar(r + (relief if r == inner else -relief), angle + (0.002 if angle == a else -0.002), z) for r, angle in corners]
            connect(rim, cap, mat, shade * 1.42, 1, 1)
            rim = cap
        face(rim, mat, shade)


def compass(field, trim, gem, count):
    rod("coal", (0, 0, -90), (0, 0, -7), 965, n=96)
    rod(field, (0, 0, -10), (0, 0, -2), 317, n=96)
    for i in range(6):
        band(310 + 80 * i, 389 + 80 * i, -1, field, 20 + i * 4, i * 0.41, 0.001, 2)
    for r, w, mat in [(290, 17, trim), (308, 5, "gold"), (663, 6, "brass"), (783, 7, "gold"), (790, 77, trim), (867, 9, "brass"), (877, 61, field), (940, 21, "iron")]:
        band(r, r + w, 0.1, mat, 80, joint=0.0004, relief=2 if w > 25 else 0)
    for radius, n, size in [(829, count * 6, 28), (260, count * 3, 16)]:
        for i in range(n):
            a = tau * i / n
            span = 0.8 * pi / n
            face([polar(r, a + angle, 0.75) for r, angle in [(radius - size, 0), (radius, -span), (radius + size, 0), (radius, span)]], "gold" if i % 3 == 0 else field)
    for i in range(count * 2):
        a = tau * i / (count * 2)
        length = 284 if i % 2 == 0 else 194
        for sign, mat in [(-1, "brass"), (1, "cream")]:
            verts = [polar(27, a, 0.9), polar(100, a + sign * 2.2 / count, 0.9), polar(length, a, 0.9)]
            face(verts[::-sign], mat)
        if i % 2 == 0:
            for j in range(3):
                for sign in (-1, 1):
                    verts = [polar(720 + j * 18, a + angle * sign, 1.1) for angle in [0]]
                    verts += [polar(711 + j * 18, a, 1.1), polar(713 + j * 18, a + sign * 0.12, 1.1), polar(721 + j * 18, a + sign * 0.12, 1.1)]
                    face(verts[::-sign], "brass" if not j else trim)
    rod("gold", (0, 0, -3), (0, 0, 1.4), 60, n=count)
    rod(gem, (0, 0, -2), (0, 0, 1.8), 46, n=count)


def lantern(x, y, z, glow="amber"):
    lathe("iron", x, y, [(z, 24), (z + 9, 30), (z + 23, 24), (z + 81, 26), (z + 99, 30), (z + 119, 5)], 6)
    lathe(glow, x, y, [(z + 21, 25), (z + 82, 29)], 6)
    for i in range(6):
        a = i * tau / 6
        rod("brass", (x + 25 * cos(a), y + 25 * sin(a), z + 18), (x + 29 * cos(a), y + 29 * sin(a), z + 86), 3, n=5)
    for h in (13, 84):
        lathe("gold", x, y, [(z + h, 31), (z + h + 4, 31)], 6)


def bollard():
    lathe("slate", 0, 0, [(0, 78), (28, 78), (38, 63), (48, 57), (126, 48), (140, 61), (153, 61), (163, 48)], 8)
    for z, r in ((32, 68), (55, 58), (120, 54), (148, 64)):
        lathe("brass", 0, 0, [(z, r), (z + 6, r)], 8)
    lantern(0, 0, 162)


def arch(x, y, z, radius, width, depth, mat, n=13):
    for i in range(n):
        a, b = pi * i / n + 0.005, pi * (i + 1) / n - 0.005
        outer = radius + width * (1.23 if i == n // 2 else 1)
        row = [(y + r * cos(t), z + r * sin(t)) for r, t in [(radius, a), (outer, a), (outer, b), (radius, b)]]
        solid([(x - depth / 2, u, v) for u, v in row], [(x + depth / 2, u, v) for u, v in row], mat, R.uniform(0.76, 1.12))


def window(x, y, z, h, glass="amber"):
    for offset, r, mat in [(0, 48, "beam"), (5, 38, glass)]:
        block(mat, x + offset, y, z, 12, 2 * r, h)
        rod(mat, (x + offset - 5, y, z + h), (x + offset + 5, y, z + h), r, n=16)
    for dy in (-13, 13):
        block("iron", x + 13, y + dy, z, 5, 6, h + 36)
    for dz in (h * 0.48, h):
        block("iron", x + 13, y, z + dz, 6, 76, 6)
    block("brass", x + 4, y, z - 10, 28, 111, 12, 3)
    arch(x + 8, y, z + h, 40, 14, 17, "stone", 7)


def gate(mat, crown):
    for sign in (-1, 1):
        y = sign * 280
        for z, w, h in [(0, 210, 58), (58, 184, 22), (80, 160, 339), (419, 190, 27), (446, 210, 24)]:
            block(mat, 0, y, z, w + 35, w, h, 6)
        for j in range(4):
            block("slate", 0, y, 80 + j * 82, 198, 164, 12, 3)
        block(crown, 109, y, 141, 8, 98, 241)
        for dy in (-43, 43):
            block("gold", 115, y + dy, 141, 6, 5, 242)
        wheel("brass", 121, y, 306, 30, 5, 8)
        rod("gold", (122, y, 186), (122, y, 350), 4)
        lantern(135, y, 61)
        lathe(mat, 0, y, [(467, 119), (514, 115), (558, 82), (576, 84)], 8)
        lathe(crown, 0, y, [(575, 112), (600, 111), (669, 47), (804, 4)], 8)
        lathe("gold", 0, y, [(666, 53), (680, 51), (777, 10), (798, 18), (833, 2)], 8)
    arch(0, 0, 384, 200, 99, 188, mat)
    arch(95, 0, 384, 203, 15, 14, "brass")
    arch(97, 0, 384, 278, 12, 12, "gold")
    rod("iron", (103, 0, 638), (132, 0, 638), 78, n=8)
    wheel("gold", 136, 0, 638, 67, 8, 8)
    rod("amber", (131, 0, 638), (149, 0, 638), 43, n=4)
    for i in range(-2, 3):
        lathe("brass", 0, i * 58, [(654, 19), (710, 27), (807 - abs(i) * 35, 1)], 6)


# Layer individual slates over a timber gable. The projecting eaves shade the shop's upper lights.
# 목조 박공지붕에 기와를 겹치고 처마가 위층 창문에 그늘을 드리우게 한다.
def gable(z, rise, mat, plaster):
    triangle = [(-287, z), (287, z), (0, z + rise)]
    solid([(-235, y, h) for y, h in triangle], [(235, y, h) for y, h in triangle], plaster)
    for s in (-1, 1):
        for row in range(9):
            u = row / 9
            v = (row + 1.16) / 9
            for j in range(10):
                a, b = -279 + j * 56, -224 + j * 56
                top = [(i, s * (318 * (1 - t)), z + t * rise + 18) for i, t in [(a, u), (b, u), (b, v), (a, v)]][::-s]
                solid([(x, y, h - 23) for x, y, h in top], top, mat, R.uniform(0.66, 1.15))
        for x in (-275, 274):
            rod("beam", (x, 0, z + rise + 22), (x, s * 331, z - 5), 22, n=6)
            rod("brass", (x + 17, 0, z + rise + 26), (x + 17, s * 327, z), 6, n=5)
        rod("beam", (-287, s * 316, z), (291, s * 316, z), 23)
        rod("oak", (245, s * 205, z), (245, 0, z + rise - 12), 15, n=5)
    rod("copper", (-296, 0, z + rise + 23), (309, 0, z + rise + 23), 24)
    block("beam", 245, 0, z, 23, 22, rise)
    rod("iron", (254, 0, z + rise * 0.39), (269, 0, z + rise * 0.39), 65, n=12)
    wheel("brass", 274, 0, z + rise * 0.39, 62, 7, 12)
    rod("amber", (268, 0, z + rise * 0.39), (275, 0, z + rise * 0.39), 43, n=8)
    for angle in range(4):
        a = angle * pi / 4
        rod("beam", (277, 42 * cos(a), z + rise * 0.39 + 42 * sin(a)), (277, -42 * cos(a), z + rise * 0.39 - 42 * sin(a)), 4)
    block("stone", -127, 148, z + rise * 0.47, 89, 78, 264, 5)
    block("slate", -127, 148, z + rise * 0.47 + 250, 114, 98, 33, 5)


def spire(z, r, h, mat, shape):
    if shape == "Dome":
        profile = [(0, 0.94), (0.12, 1), (0.32, 0.98), (0.55, 0.82), (0.74, 0.58), (0.86, 0.31), (0.97, 0.11)]
    else:
        profile = [(0, 1), (0.08, 0.99), (0.14, 0.77), (0.21, 0.74), (0.42, 0.48), (0.46, 0.49), (0.89, 0.1)]
    vertices = [(z + u * h, v * r) for u, v in profile]
    lathe(mat, 0, 0, vertices, 16)
    for i in range(8):
        a = (i + 0.5) * tau / 8
        points = [(w * cos(a), w * sin(a), k) for k, w in vertices]
        for p, q in itertools.pairwise(points):
            rod("brass", p, q, 5, n=5)
    lathe("gold", 0, 0, [(z, 1.01 * r), (z + 9, 1.01 * r)], 16)
    tip = z + h * profile[-1][0]
    lathe("brass", 0, 0, [(tip - 8, 0.14 * r), (tip + 16, 0.14 * r), (tip + 40, 9), (tip + 63, 23), (tip + 81, 13), (tip + 132, 1)], 8)


def hall(style, mat, wall, z, rise):
    fortress = style in ("Bastion", "Vault")
    beam = "slate" if fortress else "beam"
    block(wall, 0, 0, 0, 470, 551, z)
    for h, w, t in [(0, 44, 47), (49, 20, 14), (301, 36, 34), (z - 30, 44, 35)]:
        block(beam, 0, 0, h, 470 + w, 551 + w, t, 4)
    for side in (-1, 1):
        for i in range(5):
            for j in range(3):
                block("stone" if fortress else "ash", 244, side * (236 - j * 72), i * 54, 26, 70, 52, 3, R.uniform(0.68, 1.06))
        for x in (-227, 227):
            block(beam, x, side * 271, 18, 43, 42, z)
        for x in (-155, 0, 155):
            block(beam, x, side * 278, 47, 22, 14, z - 52)
            rod(beam, (x, side * 281, 332), (x + side * 95, side * 281, z - 18), 12, n=5)
        for y in (89, 201):
            window(249, side * y, 370, z - 455, "amber")
        block(beam, 245, side * 147, 330, 23, 19, z - 331)
    block("coal", 239, 0, 9, 14, 181, 194)
    rod("coal", (230, 0, 196), (248, 0, 196), 92, n=16)
    for k in range(-4, 5):
        block("oak", 250, k * 18, 9, 11, 16, 184 + math.sqrt(82**2 - (18 * k) ** 2), 2, R.uniform(0.72, 1.06))
    arch(253, 0, 196, 91, 29, 32, "stone", 9)
    for s in (-1, 1):
        block("stone", 253, 105 * s, 6, 32, 29, 191, 4)
    if style in ("Hearth", "Guild", "Inn"):
        gable(z, rise, mat, wall)
    elif style == "Bastion":
        for i in range(5):
            for sign in (-1, 1):
                block(wall, sign * 217, (i - 2) * 121, z, 70, 75, 95, 7)
                if i in (1, 2, 3):
                    block(wall, (i - 2) * 111, sign * 246, z, 72, 68, 92, 7)
        block("slate", 0, 0, z, 470, 546, 20)
    else:
        lathe(beam, 0, 0, [(z, 301), (z + 66, 298)], 8)
        spire(z + 53, 362, rise, mat, style)


def canopy(mat, striped):
    for i in range(9):
        fabric = "cream" if striped and i % 2 else mat
        for j in range(5):

            def panel(t, s, i=i):
                return (246 + t * 218, (i - 4.5 + s) * 57, 334 - 134 * t + 60 * t * t - 6 * sin(s * pi))

            for part in (0, 0.5):
                top = [panel((j + a) / 5, part + b * 0.5) for a, b in [(0, 0), (1, 0), (1, 1), (0, 1)]]
                solid([(x, y, z - 4) for x, y, z in top], top, fabric)
        y = (i - 4) * 57
        hem = [(y - 28, 260), (y - 28, 227), (y, 208), (y + 28, 227), (y + 28, 260)]
        solid([(462, a, b) for a, b in hem], [(466, a, b) for a, b in hem], fabric)
        for sign in (-1, 1):
            rod("gold", (467, y, 209), (467, y + sign * 28, 228), 3, n=5)
    for s in (-1, 1):
        y = s * 255
        rod("oak", (449, y, 0), (449, y, 271), 9)
        rod("brass", (237, y, 335), (465, y, 260), 7)
        lantern(425, y, 139)
    rod("gold", (466, -261, 261), (466, 261, 261), 5)


HALLS = {
    "Hearth": ("ruby", "plaster", 500, 290),
    "Guild": ("sea", "cream", 569, 367),
    "Inn": ("copper", "plaster", 520, 250),
    "Bastion": ("slate", "ash", 602, 0),
    "Vault": ("copper", "ash", 528, 263),
    "Dome": ("jade", "cream", 510, 332),
}


def sail():
    for z, r, mat in [(0, 166, "beam"), (83, 203, "oak"), (118, 211, "brass"), (128, 213, "beam")]:
        for j in range(-3, 4):
            a = j * 170
            block(mat, 0, a, z, r * (1 - (abs(j) / 4) ** 2) * 2, 179, 88 if not z else 35, 6)
    for y, h in [(-266, 778), (129, 1100), (417, 646)]:
        rod("oak", (0, y, 140), (0, y, h), 20, 11)
        for s in (-1, 1):
            rod("beam", (0, y, h - 64), (s * 154, y - 155, 150), 4)
        for k in range(2):
            z = h * (0.92 - 0.275 * k)
            r = h * (0.14 + 0.027 * k)
            rod("beam", (0, y - r, z), (0, y + r, z), 10)
            for j in range(7):

                def p(u, v, y=y, r=r, z=z, h=h):
                    return (8 + sin(u * pi) * 78, y + v * r * (1 + 0.11 * u), z - h * 0.23 * u)

                top = [p(t, v) for t, v in [(j / 7, -1), (j / 7, 1), ((j + 1) / 7, 1), ((j + 1) / 7, -1)]]
                solid(top, [(x - 4, a, b) for x, a, b in top], "cream" if j not in (1, 6) else "wine")
        block("ruby", 0, y + 57, h - 60, 8, 117, 48)


def garden():
    for i in range(96):
        x, y = R.uniform(-132, 132), R.uniform(-64, 64)
        h = R.uniform(24, 78)
        angle = R.uniform(0, tau)
        a, b = cos(angle), sin(angle)
        mat = R.choice(["moss", "leaf", "moss"])
        rod(mat, (x, y, 0), (x + 14 * a, y + 14 * b, h * 0.6), 4, 11, 4)
        rod(mat, (x + 14 * a, y + 14 * b, h * 0.6), (x + 44 * a, y + 44 * b, h), 11, 0.5, 4)
        if i % 3 == 0:
            rod("moss", (x, y, 0), (x + 4, y, h + 35), 1.7, n=4)
            for j in range(3):
                rod("cream" if i % 2 else "sienna", (x + 4, y, h + 22 + j * 7), (x + 3, y, h + 35 + j * 7), 8, 3, 6)


def basin():
    lathe("slate", 0, 0, [(-136, 348), (0, 348), (17, 361), (44, 351)], 40)
    lathe("sea", 0, 0, [(44, 350), (47, 350)], 48)
    for i in range(28):
        a = tau * i / 28
        block("ash", 355 * cos(a), 355 * sin(a), 0, 62, 79, 74, 7, R.uniform(0.72, 1.12), a)
    for r in (301, 317, 322):
        band(r, r + 2, 48, "jade", 48)
    lathe("aether", 0, 0, [(47, 292), (48, 292)], 48, 0.46)


def deck():
    for row in range(24):
        x = 50 * row - 575
        split = R.randint(248, 849)
        for a, b in [(0, split), (split, 1200)]:
            block(R.choice(["oak", "umber", "oak"]), x, (b + a) / 2 - 600, -43, 49, b - a - 1, 43, 1.7, R.uniform(0.67, 1.19))
            for y in (a - 589, b - 611):
                rod("iron", (x, y, -3), (x, y, 1), 3, n=5)
    block("beam", 0, 0, -85, 1200, 1200, 34)


def bridge():
    for s in (-1, 1):
        for j in range(5):
            y = s * 211
            x = j * 290 - 580
            lathe("oak", x, y, [(-226, 26), (126, 26), (146, 20)], 8)
            for z in (38, 114):
                lathe("brass", x, y, [(z, 27), (z + 9, 27)], 8)
            if j % 2 == 0:
                lantern(x, y, 147)
            if j:
                for k in range(6):

                    def link(t, x=x, y=y):
                        return (x - 290 + t * 290, y, 102 - 36 * sin(pi * t))

                    rod("brass", link(k / 6), link((k + 1) / 6), 4, n=5)
        block("beam", 0, s * 213, -89, 1200, 41, 78, 7)
    for i in range(24):
        block("umber", 50 * i - 575, 0, -37, 48, 471, 37, 3, R.uniform(0.59, 1.08))


def extra(models):
    import sys

    from TownEmblems import engrave

    for name, func in [
        ("Sail", sail),
        ("Garden", garden),
    ]:
        func()
        models.append(save(name))
    for key in [
        "WheatField",
        "HotSpring",
        "Lava",
        "KnightFortress",
        "MagicSchool",
        "Moonlight",
        "Vampire",
        "Witch",
        "Skeleton",
        "Spider",
        "Crystal",
        "SkyIsland",
        "Glacier",
        "Mushroom",
        "CherryBlossom",
        "Bamboo",
        "DesertOasis",
        "SaltLake",
        "PirateHarbor",
        "WaterCity",
        "Festival",
        "Caravan",
        "Giant",
        "TreasureChest",
        "Cat",
        "DwarfMine",
        "DragonBones",
        "OrcTribe",
        "GoblinJunk",
        "Cyberpunk",
    ]:
        engrave(key, sys.modules[__name__])
        models.append(save("Seal" + key))


def columns():
    for i in range(4):
        for j in range(5):
            h = R.uniform(366, 873) * (1.0 - i * 0.14)
            x, y = i * 142 - 198, j * 163 + (i % 2) * 81 - 368
            r = R.uniform(90, 100)
            mat = R.choice(["iron", "coal", "slate"])
            lathe(mat, x, y, [(0, r), (h * 0.44, r), (h * 0.48, r * 0.9), (h * 0.52, r), (h - 10, r), (h, r * 0.89)], 6, R.uniform(0.65, 1.08))
            if (i + j) % 3 == 0:
                lathe("copper", x, y, [(h * 0.45, r), (h * 0.5, r)], 6)


def parapet():
    block("slate", 0, 0, -109, 598, 89, 143, 5)
    block("stone", 0, 0, 29, 601, 102, 22, 5)
    for i in range(7):
        x = (i - 3) * 88
        block("ash", x, 0, 51, 51, 52, 77, 5)
        block("brass", x, 0, 116, 57, 60, 11, 3)
    block("slate", 0, 0, 126, 602, 87, 22, 5)
    block("brass", 0, 0, 148, 605, 62, 6, 2)


def merchant_desk():
    # The stall helper aligns its long edge to local X. The customer approaches from negative Y.
    # 가판대의 긴 면은 로컬 X축과 맞추고 손님 쪽인 음의 Y 방향에 장식을 놓는다.
    block("beam", 0, 0, 7, 243, 81, 72, 4)
    for i in range(-6, 7):
        block("oak", 18 * i, -41, 15, 17, 7, 58, 1, 0.89 + 0.12 * sin(i))
    for z, mat, h in [(0, "beam", 11), (10, "brass", 4), (68, "brass", 4), (72, "oak", 8), (80, "umber", 7)]:
        block(mat, 0, 0, z, 258, 94, h, 1)
    for s in (-1, 1):
        block("beam", s * 116, -43, 0, 14, 9, 82, 2)
        for z in (10, 67):
            block("gold", s * 116, -49, z, 19, 5, 11, 1)
        for x in (59, 93):
            rod("brass", (s * x, -41, 41), (s * x, -47, 41), 12, 9, 4)
    for w, z, mat in [(78, 86, "gold"), (71, 87, "wine")]:
        block(mat, 0, -1, z, w, 96, 1)
        block(mat, 0, -49 - (z - 86), 18, w, 1, z - 17)
    for r, mat, y in [(23, "gold", -52), (17, "wine", -53), (9, "brass", -54)]:
        rod(mat, (0, -50, 51), (0, y, 51), r, n=4)


def merchant_sign(slot, color):
    # Raised guild signs stay legible over the canvas without fonts or runtime UI.
    # 글꼴이나 런타임 UI 없이 천막 위에서 읽을 수 있도록 업종 표지를 양각으로 새긴다.
    for r, x, mat in [(66, 471, "beam"), (62, 474, "brass"), (57, 476, color), (52, 478, "gold"), (49, 481, "iron")]:
        rod(mat, (444, 0, 297), (x, 0, 297), r, n=12)

    def stroke(points, width=4, mat="light"):
        for (y, h), (v, k) in itertools.pairwise(points):
            rod(mat, (486, y, 297 + h), (486, v, 297 + k), width, n=6)
        for y, h in points:
            rod(mat, (483, y, 297 + h), (489, y, 297 + h), width, n=8)

    if slot == "Weapon":
        stroke([(-24, -24), (24, 24)], 5)
        stroke([(-27, 0), (0, -27)], 4, "gold")
        stroke([(-25, -25), (-23, -23)], 8, "gold")
    elif slot == "Helmet":
        stroke([(-22, -19), (-22, 11), (-12, 24), (12, 24), (22, 11), (22, -19)])
        stroke([(-22, 7), (22, 7)])
        stroke([(0, 7), (0, -23)], 5, "gold")
    elif slot == "Accessory":
        stroke([(-29, 7), (-16, 22), (16, 22), (29, 7), (0, -24), (-29, 7), (29, 7)], 3)
        stroke([(0, 22), (-10, 7), (0, -24), (10, 7), (0, 22)], 2, "gold")
    elif slot == "Armor":
        stroke([(-25, 20), (0, 27), (25, 20), (21, -11), (0, -29), (-21, -11), (-25, 20)])
        stroke([(0, 22), (0, -23)], 5, "gold")
    elif slot == "Guild":
        # A posted notice with an exclamation mark.
        # 느낌표를 찍은 의뢰서 문양이다.
        stroke([(-21, 28), (21, 28), (21, -28), (-21, -28), (-21, 28)])
        stroke([(-27, 28), (27, 28)], 6)
        stroke([(0, 16), (0, -5)], 5, "gold")
        stroke([(0, -17), (0, -18)], 5, "gold")
    elif slot == "Gloves":
        stroke([(-13, -28), (-13, -14), (-25, 3), (-21, 8), (-11, 2), (-11, 19)], 4)
        for y, h in [(-1, 28), (9, 23), (19, 15)]:
            stroke([(y, -6), (y, h)], 4)
        stroke([(-12, -14), (15, -14), (15, -26), (-12, -26)], 3, "gold")
    else:
        stroke([(-23, 24), (3, 24), (3, -3), (24, -11), (24, -21), (-19, -21), (-19, 21)])
        stroke([(-16, 12), (2, 12)], 3, "gold")


def inn_sign():
    # A freestanding sign keeps the luminous bed and crescent visible beside the inn entrance.
    # 여관 입구 옆에 독립형 간판을 세우고 침대와 초승달 문양을 밝게 새긴다.
    lathe("slate", 0, 0, [(0, 31), (10, 31), (17, 24), (34, 20)], 8)
    lathe("oak", 0, 0, [(23, 11), (86, 9), (213, 9)], 8)
    for h in (30, 72, 211):
        lathe("brass", 0, 0, [(h, 13), (h + 8, 13), (h + 11, 10)], 8)
    lathe("gold", 0, 0, [(220, 7), (233, 13), (251, 1)], 6)
    for depth, radius, mat in [(8, 70, "beam"), (13, 66, "brass"), (16, 61, "wine"), (19, 54, "indigo")]:
        rod(mat, (-8, 0, 147), (depth, 0, 147), radius, n=16)
    wheel("gold", 19, 0, 147, 54, 3, 16)
    for y, height in [(-33, 47), (33, 30)]:
        block("light", 22, y, 116, 7, 7, height, 1)
    block("gold", 22, 0, 125, 7, 65, 7, 1)
    block("light", 22, 10, 132, 7, 41, 15, 2)
    block("light", 22, -20, 132, 7, 16, 9, 2)
    rod("amber", (18, 2, 174), (23, 2, 174), 16, n=20)
    rod("indigo", (22, 9, 180), (24, 9, 180), 14, n=20)
    for y, z in [(-21, 175), (24, 161)]:
        rod("light", (18, y, z), (23, y, z), 5, n=4)


def generate():
    WORK.mkdir(exist_ok=True, parents=True)
    R.seed(7301)
    models = []
    for name, values in HALLS.items():
        hall(name, *values)
        models.append(save(name))
    compass("ash", "moss", "jade", 9)
    models.append(save("CourtThorn"))
    paving("stone", 0.84)
    models.append(save("PavingStone"))
    for mat in ("wine", "sea", "indigo", "moss", "ruby", "copper"):
        canopy(mat, mat in ("copper", "sea", "ruby"))
        models.append(save("Awning" + mat.title()))
    gate("stone", "sea")
    models.append(save("GateStone"))
    bollard()
    models.append(save("Beacon"))
    extra(models)
    places = [("Bath", basin), ("Pier", deck), ("Bridge", bridge)]
    for name, maker in places:
        maker()
        models.append(save(name))
    for name, maker in [("Basalt", columns), ("Parapet", parapet)]:
        maker()
        models.append(save(name))
    merchant_desk()
    models.append(save("Counter"))
    inn_sign()
    models.append(save("SignInn"))
    for slot, color in [("Weapon", "wine"), ("Helmet", "indigo"), ("Accessory", "sea"), ("Armor", "copper"), ("Guild", "moss"), ("Gloves", "ruby"), ("Boots", "indigo")]:
        merchant_sign(slot, color)
        models.append(save("Sign" + slot))
    return models


if __name__ == "__main__":
    print(generate())
