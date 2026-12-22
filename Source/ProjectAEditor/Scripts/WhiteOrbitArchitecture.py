from math import cos, pi, sin, tau

import TownArchitecture as kit
from TownArchitecture import band, block, connect, face, lathe, rod, save


# Local +X faces the customer. All heights are measured from the finished deck in centimetres.
# 로컬 +X가 손님을 향하고 높이는 완성된 데크 바닥 기준 센티미터다.
COATS = {
    "porcelain": ("f8faf9", 0.06, 0.27), "ceramic": ("c5d6e2", 0.15, 0.36), "gasket": ("142335", 0.31, 0.33), "titanium": ("71879b", 0.58, 0.32),
    "visor": ("154463", 0.28, 0.14, 0.09), "solar": ("1f7594", 0.34, 0.21, 0.15), "signal": ("ff6524", 0.1, 0.27, 0.2), "iceLED": ("68f9ff", 0.07, 0.18, 1),
    "aqua": ("00cbe9", 0.1, 0.21, 0.79), "runway": ("405870", 0.21, 0.39), "grove": ("1e4d50", 0.05, 0.85), "sunLED": ("ffac3e", 0.08, 0.2, 1),
}


def shell(mat, x, y, z, depth, width, height, radius, bevel=0):
    def outline(trim, level):
        row = []
        for i, (u, v) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
            cx, cy = x + u * (depth / 2 - radius), y + v * (width / 2 - radius)
            for j in range(7):
                a = (i + j / 6) * pi / 2
                row.append((cx + (radius - trim) * cos(a), cy + (radius - trim) * sin(a), z + level))
        return row

    low, top = outline(0, bevel), outline(0, height - bevel)
    connect(low, top, mat, start=0.84)
    if bevel:
        bottom, cap = outline(bevel, 0), outline(bevel, height)
        connect(bottom, low, mat, start=0.68, end=0.9)
        connect(top, cap, mat, start=1.08, end=1.15)
        low, top = bottom, cap
    face(low[::-1], mat, 0.63)
    face(top, mat)


def impeller(x, y, z, size):
    lathe("titanium", x, y, [(z, size), (z + 13, size), (z + 19, size * 0.93)], 32)
    lathe("gasket", x, y, [(z + 18, size * 0.84), (z + 22, size * 0.84)], 32)
    for i in range(12):
        a = i * tau / 12
        block("titanium", x + cos(a) * size * 0.49, y + sin(a) * size * 0.49, z + 22, size * 0.6, size * 0.12, 4, angle=a + 0.32)
    lathe("ceramic", x, y, [(z + 21, size * 0.26), (z + 31, size * 0.21)], 16)


def kiosk():
    shell("gasket", 0, 0, -15, 640, 904, 75, 138, 12)
    shell("ceramic", 0, 0, 42, 660, 920, 61, 149, 14)
    shell("visor", 0, 0, 101, 622, 887, 246, 148)
    shell("aqua", 0, 0, 319, 637, 900, 10, 150)
    shell("gasket", 12, 0, 332, 714, 945, 57, 150, 13)
    shell("porcelain", 12, 0, 376, 754, 982, 98, 147, 29)
    shell("titanium", -12, 0, 472, 571, 825, 6, 91)
    shell("porcelain", -12, 0, 477, 559, 813, 12, 88, 4)
    for s in (-1, 1):
        shell("porcelain", 38, 390 * s, 53, 491, 147, 318, 72, 19)
        shell("ceramic", -216, 334 * s, 48, 182, 175, 324, 75, 18)
        block("gasket", 298, 341 * s, 82, 38, 61, 262, 7)
        block("iceLED", 319, 343 * s, 116, 7, 15, 186)
        for y in (180, 272):
            block("titanium", 311, s * y, 103, 12, 10, 212)
        block("aqua", 370, s * 241, 348, 4, 184, 12)
        block("signal", 390, s * 273, 407, 3, 87, 36)
        for j in range(6):
            block("runway", -194 + j * 29, s * 303, 489, 16, 114, 4)
        for j in range(3):
            block("titanium", 201, s * (257 + j * 27), 489, 85, 14, 4, angle=-0.26 * s)
    for side in (-1, 1):
        block("gasket", 314, side * 73, 0, 19, 145, 302, 4)
        block("ceramic", 326, side * 73, 6, 11, 134, 286, 3)
        block("visor", 332, side * 73, 121, 6, 131, 118, 2)
        block("iceLED", 336, side * 15, 94, 3, 6, 92)
    block("sunLED", 335, 0, 275, 5, 118, 7)


def suite():
    shell("gasket", 0, 0, 0, 524, 739, 62, 171, 14)
    shell("porcelain", 0, 0, 44, 596, 842, 86, 186, 24)
    shell("visor", 0, 0, 127, 554, 789, 161, 171)
    shell("solar", 0, 0, 244, 559, 794, 32, 174)
    shell("gasket", 0, 0, 282, 577, 815, 46, 180, 11)
    shell("porcelain", 0, 0, 313, 611, 863, 82, 187, 24)
    for s in (-1, 1):
        for i in range(-2, 3):
            block("titanium", s * 279, 98 * i, 127, 11, 9, 158)
        shell("porcelain", -55, s * 375, 114, 219, 83, 175, 39, 14)
        impeller(-71, s * 181, 395, 102)
    block("sunLED", 299, 0, 75, 3, 243, 12)


# Sloped, text-free wayfinding icons can be read from the overview as well as from the street.
# 경사진 그림 간판은 글자 없이도 전경과 거리에서 업종을 구별할 수 있다.
ICONS = {
    "Weapon": [[(-54, -57), (37, 37)], [(-49, -3), (0, -50)], [(-19, -21), (26, 47), (56, 55), (49, 24), (-19, -21)]],
    "Helmet": [[(-49, -41), (-54, 10), (-40, 38), (0, 55), (40, 38), (54, 10), (49, -41), (20, -54), (20, -7), (40, 4), (-40, 4), (-20, -7), (-20, -54), (-49, -41)]],
    "Accessory": [[(-60, 13), (-32, 45), (32, 45), (60, 13), (0, -52), (-60, 13), (60, 13)], [(-29, 41), (-17, 13), (0, -49), (17, 13), (29, 41)]],
    "Armor": [[(-49, 41), (0, 55), (49, 41), (44, -14), (27, -39), (0, -56), (-27, -39), (-44, -14), (-49, 41)], [(0, 44), (0, -42)]],
    "Potion": [[(-28, 52), (28, 52)], [(-18, 51), (-18, 14), (-48, -30), (-36, -52), (36, -52), (48, -30), (18, 14), (18, 51)], [(-33, -17), (33, -17)]],
    "Gloves": [[(-27, -54), (-50, -17), (-54, 5), (-27, -6), (-28, 40), (-7, 40), (-7, 6)], [(-7, 40), (-7, 55), (14, 55), (14, 9)], [(14, 41), (37, 41), (41, -19), (25, -54), (-27, -54)]],
    "Boots": [[(-54, -49), (-54, -26), (-12, -8), (-22, 48), (39, 48), (43, -49), (-54, -49)], [(-15, 24), (33, 24)], [(-49, -27), (39, -27)]],
    "Inn": [[(-59, 39), (-59, -46)], [(-59, -20), (57, -20), (57, -44)], [(-59, 5), (54, 5), (57, -20)], [(-5, 8), (-5, 32), (40, 32), (53, 8)], [(-38, 24), (-25, 24)]],
}


def sign(name):
    def point(u, v, d):
        return (0.8 * d - 0.6 * v, u, 0.6 * d + 0.8 * v)

    hue = "sunLED" if name in ("Weapon", "Gloves", "Inn") else "iceLED"
    rod("porcelain", point(0, 0, -44), point(0, 0, 0), 114, n=32)
    rod("gasket", point(0, 0, 0), point(0, 0, 9), 106, n=32)
    rod(hue, point(0, 0, 9), point(0, 0, 12), 94, n=40)
    rod("gasket", point(0, 0, 12), point(0, 0, 16), 88, n=40)
    for line in ICONS[name]:
        for a, b in zip(line, line[1:]):
            rod(hue, point(*a, 19), point(*b, 19), 8, n=8)
        for p in line:
            rod(hue, point(*p, 17), point(*p, 25), 8, n=8)


def counter():
    shell("gasket", 0, 0, 0, 238, 96, 15, 35, 5)
    shell("ceramic", 0, 0, 12, 221, 86, 59, 28, 6)
    shell("gasket", 0, 0, 69, 249, 105, 24, 32, 7)
    shell("porcelain", 0, 0, 90, 259, 113, 11, 32, 4)
    for s in (-1, 1):
        block("iceLED", 0, 53 * s, 78, 184, 2, 6)
        block("visor", 0, 44 * s, 25, 102, 4, 33, 1)
        for j in range(3):
            block("aqua", j * 18 - 18, 47 * s, 32, 8, 2, 17, angle=0.08)


def dock():
    shell("gasket", 0, 0, -14, 1010, 1120, 22, 211, 5)
    shell("ceramic", 0, 0, 6, 992, 1105, 16, 202, 5)
    shell("porcelain", 0, 0, 20, 938, 1051, 9, 186, 4)
    for s in (-1, 1):
        block("solar", 0, 537 * s, 22, 523, 16, 2)
        block("gasket", 426, s * 254, 29, 20, 250, 2)
        block("sunLED", 426, s * 252, 31, 11, 179, 1)


def causeway():
    block("gasket", 0, 0, -78, 700, 1050, 67)
    for i in (-1, 0, 1):
        block("runway", 0, i * 270, -20, 698, 267, 20, 3)
    for s in (-1, 1):
        block("porcelain", 0, s * 472, -15, 699, 104, 22, 5)
        block("aqua", 0, s * 415, -13, 698, 12, 14)
        block("ceramic", 0, s * 352, 0, 700, 12, 1)
        for j in range(4):
            block("gasket", -292 + j * 43, s * 475, 7, 17, 58, 2, angle=0.32 * s)
        block("signal", 207, s * 313, 0, 165, 18, 1)
        for j in (0, 1):
            block("porcelain", 5 + j * 72, s * 52, 0, 23, 119, 1.2, angle=-s * 0.46)

def ring_segment(mat, x, radius, width, depth, start, end, steps):
    def profile(a):
        return [(x + dx, r * cos(a), r * sin(a)) for dx, r in [(-depth / 2, radius), (depth / 2, radius), (depth / 2, radius + width), (-depth / 2, radius + width)]]

    previous = profile(start)
    face(previous[::-1], mat)
    for j in range(1, steps + 1):
        current = profile(start + j * (end - start) / steps)
        connect(previous, current, mat, start=1)
        previous = current
    face(previous, mat)


def portal():
    for x, r, w, d, mat in [(0, 339, 112, 133, "gasket"), (0, 319, 22, 141, "aqua"), (73, 338, 19, 15, "titanium"), (-65, 449, 31, 57, "ceramic")]:
        ring_segment(mat, x, r, w, d, 0, tau, 96)
    for i in range(16):
        a = i * tau / 16
        mat = "signal" if i in (1, 6) else "porcelain"
        ring_segment(mat, 24, 390, 102, 135, a + 0.013, a + pi / 8 - 0.013, 5)
        ring_segment("ceramic", 86, 374, 96, 24, a + 0.047, a + 0.346, 5)
        ring_segment("iceLED", 100, 389, 11, 5, a + 0.077, a + 0.314, 4)
        for offset in (0.08, 0.32):
            y, z = 438 * cos(a + offset), 438 * sin(a + offset)
            rod("titanium", (98, y, z), (103, y, z), 11)
    for s in (-1, 1):
        shell("gasket", 0, s * 419, -451, 400, 262, 140, 66, 17)
        shell("porcelain", 0, s * 419, -355, 348, 218, 303, 52, 27)
        block("visor", 176, s * 419, -316, 7, 99, 211)
        for j in range(4):
            block("sunLED", 181, s * 419, -276 + j * 28, 7, 71, 14)
        for x in (-131, 131):
            rod("titanium", (x, s * 446, -77), (x, s * 418, 59), 24, n=16)
            rod("gasket", (x, s * 418, 59), (0, s * 418, 59), 42, n=16)


def spin_track():
    for i in range(3):
        a = i * tau / 3
        ring_segment("titanium", 0, 284, 17, 54, a, a + 1.77, 26)
        ring_segment("iceLED", 28, 286, 13, 8, a + 0.06, a + 1.71, 26)
        for j in range(3):
            b = a + 1.79 + 0.11 * j
            ring_segment("sunLED", 0, 281, 25, 49, b, b + 0.054, 2)


def plaza():
    lathe("gasket", 0, 0, [(-60, 703), (9, 703)], 96)
    for r, width, z, mat, n in [(680, 22, 16, "porcelain", 72), (651, 17, 14, "aqua", 96), (559, 79, 18, "ceramic", 40), (226, 323, 14, "porcelain", 24), (193, 23, 20, "solar", 64)]:
        band(r, r + width, z, mat, n, joint=0.002, relief=2)
    for i in range(40):
        a = i * tau / 40 + pi / 40
        block("signal" if i % 5 == 0 else "runway", 598 * cos(a), 598 * sin(a), 18, 50, 21, 2, angle=a)
    lathe("runway", 0, 0, [(7, 196), (37, 180), (47, 142), (92, 142)], 64)
    lathe("iceLED", 0, 0, [(49, 145), (65, 145)], 64)
    lathe("porcelain", 0, 0, [(77, 143), (108, 180), (135, 180), (143, 171)], 64)
    lathe("gasket", 0, 0, [(141, 148), (147, 148)], 64)
    band(120, 139, 151, "aqua", 48, joint=0.007)


def orrery():
    lathe("solar", 0, 0, [(142 * sin(a * pi / 32), 142 * cos(a * pi / 32)) for a in range(-15, 16)], 48)
    for i in range(-5, 6):
        a = i * pi / 12
        z, r = 142 * sin(a), 142 * cos(a)
        lathe("aqua", 0, 0, [(z - 1.5, r + 2), (z + 1.5, r + 2)], 48)
    for i in range(8):
        a = i * tau / 8
        line = [(143 * cos(b) * cos(a), 143 * cos(b) * sin(a), 143 * sin(b)) for b in (j * pi / 24 for j in range(-12, 13))]
        for p, q in zip(line, line[1:]):
            rod("aqua", p, q, 2, n=5)
    for r, slope, mat, size in [(218, 0.48, "iceLED", 6), (231, 0.48, "titanium", 4), (179, -0.93, "sunLED", 4)]:
        orbit = [(r * cos(a), r * sin(a) * cos(slope), r * sin(a) * sin(slope)) for a in (i * tau / 72 for i in range(72))]
        for i, p in enumerate(orbit):
            rod(mat, orbit[i - 1], p, size)
        x, y, z = orbit[14]
        lathe(mat, x, y, [(z - 16, 8), (z, 18), (z + 16, 8)], 12)


def garden():
    lathe("gasket", 0, 0, [(-30, 167), (39, 182)], 48)
    lathe("porcelain", 0, 0, [(19, 174), (42, 198), (75, 198), (84, 190)], 48)
    lathe("grove", 0, 0, [(82, 157), (87, 157)], 48)
    band(159, 167, 86, "titanium", 48)


def tower():
    lathe("titanium", 0, 0, [(0, 355), (2865, 355)], 40)
    for j in range(6):
        z = 480 * j
        lathe("porcelain", 0, 0, [(z, 375), (z + 40, 438), (z + 144, 438), (z + 166, 396)], 48)
        lathe("visor", 0, 0, [(z + 160, 393), (z + 324, 393), (z + 470, 370), (z + 481, 370)], 48)
        lathe("solar", 0, 0, [(z + 302, 396), (z + 323, 396)], 48)
        for i in range(16):
            a = tau * i / 16
            block("ceramic", 389 * cos(a), 389 * sin(a), z + 151, 35, 12, 338, angle=a)
    for i in range(3):
        a = tau * i / 3
        x, y = 428 * cos(a), 428 * sin(a)
        rod("ceramic", (x, y, 30), (x, y, 2980), 80, 63)
        rod("aqua", (1.15 * x, 1.15 * y, 1500), (1.15 * x, 1.15 * y, 2888), 14)
    lathe("porcelain", 0, 0, [(2878, 406), (2935, 432), (2984, 432), (3040, 332)], 48)
    lathe("gasket", 0, 0, [(3039, 261), (3108, 261)], 40)
    impeller(0, 0, 3108, 236)
    for y in (-52, 45):
        rod("titanium", (278, y, 3036), (278, y, 3490 + y * 2), 14, 6)


def manipulator():
    lathe("gasket", 0, 0, [(0, 110), (19, 110), (51, 82), (73, 82)], 32)
    lathe("signal", 0, 0, [(35, 99), (46, 94)], 32)
    lathe("porcelain", 0, 0, [(66, 96), (109, 76)], 32)
    joints = [(0, 114, 59), (-82, 324, 52), (139, 396, 41), (277, 286, 29)]
    for i, (x, z, r) in enumerate(joints):
        rod("gasket", (x, -r, z), (x, r, z), r, n=20)
        for s in (-1, 1):
            rod("ceramic", (x, s * r, z), (x, s * (r + 9), z), r * 0.81, n=20)
            rod("signal", (x, s * (r + 9), z), (x, s * (r + 13), z), r * 0.52, n=20)
            rod("titanium", (x, s * (r + 13), z), (x, s * (r + 16), z), r * 0.25)
        if not i:
            continue
        px, pz, _ = joints[i - 1]
        rod("porcelain", (px, 0, pz), (x, 0, z), r, 0.74 * r)
        for s in (-1, 1):
            y = s * (r + 2)
            rod("titanium", (px, y, pz), (x, y, z), 10)
            rod("gasket", (px, y, pz), ((px + x) / 2, y, (pz + z) / 2), 16)
    for s in (-1, 1):
        rod("signal", (277, 0, 262), (277 + s * 57, 0, 211), 16)
        rod("gasket", (277 + s * 57, 0, 211), (277 + s * 34, 0, 154), 16, 9)
    rod("iceLED", (277, 0, 261), (277, 0, 233), 17)


def collector():
    for s in (-1, 1):
        block("titanium", 0, s * 98, 0, 182, 29, 44, 5)
    for i in range(3):
        x = (i - 1) * 111
        shell("gasket", x, 0, 38, 106, 290, 35, 26, 8)
        shell("solar", x, 0, 71, 92, 270, 5, 18, 2)
        for j in range(-3, 4):
            block("ceramic", x, 34 * j, 76, 92, 3, 2)
        block("titanium", x, 0, 76, 3, 266, 2)


def console():
    # The control strip flanks the merchant without placing bright lights directly behind the head.
    # 상인 머리 뒤는 비워 두고 양옆에 조작 화면과 램프를 넣는다.
    shell("gasket", 0, 0, 0, 31, 298, 213, 14, 5)
    for s in (-1, 1):
        block("titanium", 16, s * 91, 9, 5, 4, 181)
        block("solar", 16, s * 118, 62, 6, 41, 109, 2)
        block("aqua", 16, s * 79, 58, 5, 5, 124)
        for j in range(5):
            block("iceLED", 20, s * 119, 147 - j * 7, 2, 24 - j * 3, 2)
        for j in range(3):
            block("sunLED", 20, s * (109 + j * 10), 79, 2, 5, 10)
        for j in range(4):
            block("runway", 16, s * 57, 45 + j * 8, 4, 24, 3)
    block("runway", 16, 0, 176, 4, 120, 5)


def transit_rail():
    block("gasket", 0, 0, 0, 700, 45, 37, 3)
    block("ceramic", 0, 0, 32, 700, 48, 47, 6)
    block("iceLED", 0, 0, 63, 700, 51, 9)
    for x in (-294, 294):
        block("porcelain", x, 0, 0, 68, 61, 108, 9)
        block("signal", x, 0, 107, 42, 42, 5)


def generate():
    kit.WORK.mkdir(parents=True, exist_ok=True)
    kit.PALETTE.update(COATS)
    kit.R.seed("WhiteOrbit")
    pieces = {"Kiosk": kiosk, "Suite": suite, "Dock": dock, "Road": causeway, "Gate": portal, "Track": spin_track, "Plaza": plaza, "Globe": orrery, "Garden": garden, "Tower": tower}
    pieces.update({"Counter": counter, "Arm": manipulator, "Solar": collector, "Console": console, "Rail": transit_rail})
    for name, build in pieces.items():
        build()
        yield save("Orbit" + name)
    for name in ICONS:
        sign(name)
        yield save("OrbitSign" + name)
