from itertools import pairwise
from math import cos, pi, sin, tau

import TownArchitecture as kit
from TownArchitecture import R, arch, band, block, connect, face, lathe, polar, rod, solid, window

# Surface, border, accent, shop wall, roof and luminous glass. The same enamel is used on both sides of the gate.
# 포장·테두리·상감·상점 벽·지붕·발광 유리 순서이며 성문 안팎에 같은 색을 쓴다.
PAINT = {
    "Clockwork": ("slate", "copper", "gold", "plaster", "patina", "aether"),
    "TurtleShell": ("oak", "beam", "turquoise", "cream", "sea", "amber"),
    "WorldTree": ("bark", "moss", "reed", "bark", "fern", "honey"),
    "PopupBook": ("paper", "wine", "ink", "paper", "ruby", "honey"),
    "ThiefAlley": ("ash", "beam", "copper", "slate", "wine", "ember"),
    "Abyss": ("obsidian", "slate", "amethyst", "iron", "aubergine", "lilac"),
    "Capital": ("cream", "stone", "gold", "ivory", "sapphire", "amber"),
    "Colosseum": ("sand", "sienna", "wine", "stone", "ruby", "amber"),
    "Circus": ("oak", "wine", "reed", "cream", "plum", "honey"),
    "Sanctuary": ("ivory", "slate", "gold", "ivory", "sea", "aether"),
    "MageTower": ("indigo", "iron", "gold", "slate", "iris", "lilac"),
}


def pigments():
    kit.PALETTE.update({
        "patina": ("367b76", 0.42, 0.46), "turquoise": ("56aaa1", 0.21, 0.49), "kelp": ("306451", 0.08, 0.66),
        "fern": ("779539", 0, 0.71), "bark": ("875335", 0, 0.8), "paper": ("e5c585", 0, 0.82), "ink": ("384764", 0, 0.74),
        "obsidian": ("332b44", 0.32, 0.44), "aubergine": ("492550", 0.14, 0.61), "amethyst": ("9059c0", 0.33, 0.46),
        "ivory": ("e4d5b7", 0, 0.71), "sapphire": ("284a82", 0.3, 0.54), "sand": ("bf8a52", 0, 0.89), "plum": ("942f5c", 0.08, 0.65),
        "iris": ("563882", 0.22, 0.55), "ember": ("f03926", 0, 0.5, 0.76), "honey": ("ffc454", 0, 0.52, 0.54),
    })


def orb(mat, x, y, z, a, b, c, n=14):
    circles = []
    for i in range(9):
        u = (i - 4) * pi / 8
        r = max(0.01, cos(u))
        circles.append([(x + a * r * cos(j * tau / n), y + b * r * sin(j * tau / n), z + c * sin(u)) for j in range(n)])
    for low, high in pairwise(circles):
        connect(low, high, mat, start=0.91, end=1.08)
    face(circles[0][::-1], mat)
    face(circles[-1], mat)


def frame(x, y, z, radius, width, mat, n=32):
    for i in range(n):
        a, b = tau * i / n, tau * (i + 1) / n
        rod(mat, (x, y + radius * cos(a), z + radius * sin(a)), (x, y + radius * cos(b), z + radius * sin(b)), width, n=6)


def column(x, y, z, h, r, mat, trim="gold"):
    lathe(mat, x, y, [(z + h * t, w * r) for t, w in [(0, 1.5), (0.1, 1.5), (0.16, 1), (0.8, 0.87), (0.91, 1.48), (1, 1.48)]], 12)
    for t in (0.12, 0.86):
        k = z + h * t
        lathe(trim, x, y, [(k, r * 1.32), (k + h * 0.026, r * 1.32)], 12)


def jewel(mat, x, y, z, r, h):
    lathe(mat, x, y, [(z - h, 0.3), (z - h * 0.18, r), (z + h * 0.28, r * 0.78), (z + h, 0.3)], 6)


def pennant(x, y, z, r, color):
    rod("brass", (x, y, z), (x, y, z + 2.6 * r), r * 0.048)
    for j in range(5):
        a, b = j / 5, (j + 1) / 5
        u, v = z + 2.5 * r, z + 1.55 * r
        edge = []
        for t, k in [(a, u), (a, v), (b, v), (b, u)]:
            edge.append((x + 0.23 * r * sin(5 * t), y + r * t * 1.61, k + 0.18 * r * sin(4 * t) + (t * t * 0.43 * r if k == v else 0)))
        face(edge, color)
        face(edge[::-1], color)
        rod("gold", edge[1], edge[2], 2)


def gear(x, y, z, r, count):
    frame(x, y, z, r * 0.81, r * 0.117, "copper", count * 2)
    frame(x + r * 0.1, y, z, r * 0.82, r * 0.023, "gold", count * 2)
    for i in range(count):
        a = tau * i / count
        tip = [(y + k * r * cos(a + t / count), z + k * r * sin(a + t / count)) for k, t in [(0.83, -1.8), (1, -1.25), (1, 1.25), (0.83, 1.8)]]
        solid([(x - r * 0.075, u, v) for u, v in tip], [(x + r * 0.075, u, v) for u, v in tip], "brass")
        if not i % 3:
            rod("brass", (x, y, z), (x, y + r * 0.8 * cos(a), z + r * 0.8 * sin(a)), r * 0.068, n=6)
    rod("copper", (x - r * 0.13, y, z), (x + r * 0.13, y, z), r * 0.23)
    rod("gold", (x, y, z), (x + r * 0.16, y, z), r * 0.14)


def dial(x, y, z, r):
    rod("indigo", (x - 25, y, z), (x, y, z), r, n=48)
    frame(x, y, z, r, 0.08 * r, "brass")
    frame(x, y, z, r * 0.73, 0.02 * r, "gold")
    for i in range(60):
        a = tau * i / 60
        major = i % 5 == 0
        v = 0.76 if major else 0.88
        rod("honey" if major else "gold", (x, y + r * v * cos(a), z + r * v * sin(a)), (x, y + r * 0.95 * cos(a), z + r * 0.95 * sin(a)), r * (0.029 if major else 0.01), n=5)
    for a, length in [(0.79, 0.82), (2.55, 0.58)]:
        rod("light", (x + 8, y, z), (x + 8, y + length * r * cos(a), z + length * r * sin(a)), r * 0.053, r * 0.014)
    rod("gold", (x + 7, y, z), (x + 22, y, z), r * 0.093)


def glass(x, y, z, r):
    rod("indigo", (x - 10, y, z), (x, y, z), r, n=36)
    frame(x, y, z, r, 0.075 * r, "brass")
    for i in range(12):
        a = tau * i / 12
        outline = [(x + 2, y + r * k * cos(a + t), z + r * k * sin(a + t)) for k, t in [(0.18, 0), (0.63, -0.224), (0.94, 0), (0.63, 0.224)]]
        face(outline, ("aether", "lilac", "honey")[i % 3])
        rod("gold", outline[1], outline[2], 0.023 * r, n=5)
        rod("gold", outline[3], outline[2], 0.023 * r, n=5)
    rod("light", (x, y, z), (x + 12, y, z), r * 0.14, n=12)


def silk(x, y, z, r, h, mat, second):
    for j in range(16):
        a, b = tau * j / 16, tau * (j + 1) / 16
        for (k, t), (l, f) in pairwise([(1, 0), (0.88, 0.23), (0.52, 0.45), (0.2, 0.78), (0.05, 1)]):
            corners = [(x + r * m * cos(u), y + r * m * sin(u), z + h * v) for m, v, u in [(k, t, a), (k, t, b), (l, f, b), (l, f, a)]]
            face(corners, mat if j % 2 == 0 else second)
            if not j % 2:
                rod("brass", corners[0], corners[-1], r * 0.012)
        px, py = x + r * cos(a), y + r * sin(a)
        rod("gold", (px, py, z), (x + r * cos(b), y + r * sin(b), z), r * 0.02)
        orb("honey", px, py, z - 8, r * 0.034, r * 0.034, r * 0.047, 6)
    pennant(x, y, z + h - 20, r * 0.24, mat)


def leaf(start, end, width, mat):
    x, y, z = start
    u, v, h = end
    length = max(1, ((x - u) ** 2 + (y - v) ** 2) ** 0.5)
    b = ((x + u) / 2, (y + v) / 2, (z + h) / 2 + width * 0.55)
    for s in (-1, 1):
        p = (b[0] + (y - v) / length * width * s, b[1] + (u - x) / length * width * s, b[2] - width * 0.65)
        for pts in [[start, b, p], [b, end, p]]:
            face(pts, mat, 1 + s * 0.15)
            face(pts[::-1], mat, 0.74)
    rod("reed", start, b, width * 0.036, n=5)
    rod("reed", b, end, width * 0.036, n=5)


def portal(x, trim, accent):
    block("beam", x, 0, 0, 36, 192, 188)
    rod("beam", (x - 10, 0, 186), (x + 16, 0, 186), 94, n=18)
    for i in range(-4, 5):
        y = 19 * i
        block("oak", x + 21, y, 9, 9, 18, 175 + (84 ** 2 - y ** 2) ** 0.5, 2, 0.75 + 0.09 * (i % 3))
    arch(x + 17, 0, 187, 87, 24, 32, trim)
    for s in (-1, 1):
        block(trim, x + 14, s * 99, 0, 36, 24, 188, 3)
        block(accent, x + 16, s * 99, 167, 41, 32, 17, 2)
        for h in (48, 154):
            block("iron", x + 28, s * 54, h, 8, 66, 13, 2)
            rod("brass", (x + 31, s * 26, h + 6), (x + 35, s * 26, h + 6), 4)
        orb(accent, x + 30, s * 15, 111, 9, 8, 9, 8)


def shop(key):
    _, trim, accent, wall, roof, glass_mat = PAINT[key]
    if key not in ("ThiefAlley", "Clockwork", "TurtleShell"):
        portal({"WorldTree": 296, "Circus": 294, "PopupBook": 232}.get(key, 244), trim, accent)
    if key == "WorldTree":
        lathe("bark", 0, 0, [(-15, 332), (90, 285), (379, 248), (526, 279)], 12)
        for j in range(11):
            a = tau * j / 11
            if j:
                rod("beam", polar(320, a, 0), polar(244, a, 491), 61, 29)
            leaf((0, 0, 779), polar(392, a, 444 + j % 3 * 26), 126, ("fern", "moss", "kelp")[j % 3])
        for s in (-1, 1):
            window(207, s * 119, 349, 73, "honey")
        orb("honey", 0, 0, 746, 45, 45, 66)
        return
    if key == "Circus":
        lathe("plum", 0, 0, [(-4, 300), (415, 300)], 16)
        for j in range(8):
            a = tau * j / 8
            rod("gold", polar(296, a, 0), polar(296, a, 433), 13)
        silk(0, 0, 411, 376, 347, "ruby", "cream")
        return
    if key == "PopupBook":
        for x in (217, -217):
            block("paper", x, 0, 0, 26, 550, 535, 4)
            for s in (-1, 1):
                solid([(x - 10, y, z) for y, z in [(0, 532), (s * 276, 532), (0, 788)]], [(x + 10, y, z) for y, z in [(0, 532), (s * 276, 532), (0, 788)]], "paper")
                window(x + 14, s * 119, 365, 83)
        for s in (-1, 1):
            block("paper", 0, 269 * s, 0, 421, 12, 527)
            rod("ink", (238, s * 268, 0), (238, s * 268, 533), 9)
            rod("wine", (246, s * 298, 514), (246, 0, 791), 20, n=5)
            points = [(-248, 0, 791), (248, 0, 791), (248, s * 299, 514), (-248, s * 299, 514)]
            face(points[::s], "ruby")
            face(points[::-s], "ruby")
        glass(240, 0, 597, 73)
        return
    if key in ("ThiefAlley", "Clockwork", "TurtleShell"):
        kit.hall("Guild", roof, wall, 574 if key == "ThiefAlley" else 507, 310 if key != "TurtleShell" else 187)
        if key == "Clockwork":
            gear(311, 0, 638, 116, 15)
        elif key == "ThiefAlley":
            for s in (-1, 1):
                rod("iron", (245, 225 * s, 528), (352, 225 * s, 528), 7)
                orb("ember", 343, 225 * s, 462, 32, 32, 47)
        else:
            frame(298, 0, 581, 62, 13, "cream")
        return
    block(wall, 0, 0, 0, 475, 536, 538, 11)
    for h in (12, 304, 509):
        block(trim, 0, 0, h, 515, 560, 34, 5)
        block(accent, 0, 0, h + 30, 522, 566, 8)
    for s in (-1, 1):
        column(247, 225 * s, 0, 520, 34, wall, accent)
        for x in (-201, 201):
            block(trim, x, 268 * s, 10, 36, 31, 498, 3)
        window(246, 110 * s, 364, 86, glass_mat)
    if key == "Colosseum":
        block("sand", 0, 0, 536, 511, 556, 39, 6)
        for s in (-1, 1):
            pennant(186, s * 171, 558, 79, "ruby")
        arch(261, 0, 336, 163, 44, 43, "cream")
    elif key == "Abyss":
        for j in range(7):
            jewel("aubergine" if j % 2 else "obsidian", R.uniform(-140, 140), 68 * (j - 3), 527, 99, R.uniform(165, 389))
        jewel("lilac", 191, 0, 650, 53, 127)
    else:
        kit.spire(539, 363, 366 if key == "Capital" else 492, roof, "Dome" if key == "Capital" else "Abbey")
        if key == "Sanctuary":
            glass(263, 0, 487, 89)
        if key == "MageTower":
            jewel("lilac", 0, 0, 1152, 43, 90)


def entrance(mat, trim, radius=229, h=374):
    for s in (-1, 1):
        column(0, s * (radius + 53), 0, h, 63, mat, trim)
    arch(0, 0, h, radius, 110, 174, mat, 17)
    arch(94, 0, h, radius + 9, 17, 19, trim, 21)


def clock_tower():
    entrance("slate", "gold")
    for s in (-1, 1):
        block("beam", -79, s * 328, 0, 287, 210, 926, 22)
        for j in range(4):
            x = -15 - 54 * j
            rod("copper", (x, s * 462, 0), (x, s * 462, 791 + j * 73), 23)
        for z in (142, 672, 897):
            block("brass", -90, s * 327, z, 315, 265, 36, 7)
    block("patina", -81, 0, 682, 310, 783, 372, 22)
    for s in (-1, 1):
        lathe("patina", -101, s * 346, [(923, 131), (1006, 114), (1164, 42), (1241, 6)], 8)
        jewel("honey", -101, s * 346, 1224, 21, 42)
    rod("brass", (45, 0, 860), (176, 0, 860), 287, n=48)
    dial(191, 0, 860, 291)


def turtle():
    for m, x, z, a, b, c in [("kelp", -126, 33, 534, 402, 598), ("turquoise", 91, 526, 589, 491, 460), ("cream", 143, 373, 539, 469, 264)]:
        orb(m, x, 0, z, a, b, c, 24)
    for s in (-1, 1):
        for mat, x, y, z, d in [("kelp", 482, 303, 621, 142), ("cream", 521, 324, 627, 118), ("iron", 561, 351, 636, 91), ("light", 633, 368, 668, 24)]:
            orb(mat, x, s * y, z, d, d, d)
        orb("beam", 674, s * 85, 522, 19, 28, 18)
        for i in range(4):
            a = i * pi / 6
            orb("moss", 322 * cos(a), s * 252, 877 + 44 * sin(a), 108, 82, 41)
    points = [(686 - 0.00136 * y * y, y, 374 + y * y * 0.00054) for y in range(-345, 346, 23)]
    for p, q in pairwise(points):
        rod("beam", p, q, 12)
    lathe("gold", 0, 0, [(941, 178), (965, 182), (975, 157)], 16)
    jewel("aether", 0, 0, 1034, 57, 88)


def shell():
    for z, r, mat in [(-480, 1.06, "cream"), (-370, 1.06, "kelp"), (-159, 1, "brass"), (-63, 0.99, "kelp")]:
        edge = [(r * 2560 * cos(tau * i / 24), r * 3160 * sin(tau * i / 24), z) for i in range(24)]
        solid([(x, y, z - 266) for x, y, _ in edge], edge, mat)
    for i in range(24):
        a = tau * i / 24
        block("moss" if i % 2 else "sea", 2517 * cos(a), 3086 * sin(a), -150, 354, 603, 130, 41, angle=a)
    for s in (-1, 1):
        for t in (-1, 1):
            orb("kelp", 1257 * t, s * 3033, -633, 659, 1138, 289, 12)


    for i in range(-12, 13):
        for j in range(-14, 15):
            x, y = 193 * i, (j + 0.5 * (i % 2)) * 223
            if (x / 2473) ** 2 + (y / 3030) ** 2 > 1:
                continue
            mat = ("moss", "kelp", "sea", "kelp")[(i + j * 3) % 4]
            lathe(mat, x, y, [(-81, 127), (-32, 127), (-10, 111)], 6, R.uniform(0.78, 1.2))
            if (i * 2 + j) % 5 == 0:
                lathe("brass", x, y, [(-11, 60), (-9, 62)], 6)
                lathe(mat, x, y, [(-9, 52), (-8, 53)], 6)


def arbor():
    lathe("beam", 0, 0, [(-50, 738), (166, 617), (604, 451), (1013, 423), (1307, 541), (1976, 370)], 16)
    for i in range(17):
        a = tau * i / 17
        if i == 0:
            continue
        pts = [polar(r, a + u, z) for r, u, z in [(1358, 0.18, -65), (803, 0.1, 126), (487, 0, 493), (368, 0.14, 984), (663, 0.3, 1380), (1227, 0.32, 1747)]]
        for j, (p, q) in enumerate(pairwise(pts)):
            rod(("bark", "oak", "umber")[i % 3], p, q, (68, 203, 145, 128, 97)[j], (208, 166, 142, 102, 53)[j])
            if i % 2 == 1:
                rod("honey", (p[0] * 1.2, p[1] * 1.2, p[2]), (q[0] * 1.2, q[1] * 1.2, q[2]), 9, n=6)
        x, y, z = pts[-1]
        orb(("fern", "moss", "kelp")[i % 3], x, y, z + R.uniform(-140, 180), 613, 523, 346, 10)
        for j in range(3):
            orb("honey", x, y + j * 69, 1192 + (i + j) % 5 * 78, 21, 21, 35, 6)
        if i in (2, 3, 14, 15):
            orb("moss" if i % 2 else "fern", x, y * 1.18, 1211, 418, 518, 254)
            for j in range(9):
                a = j * tau / 9
                u, v = x + 283 * cos(a), y * 1.18 + 315 * sin(a)
                rod("kelp", (u, v, 1221), (u, v, 801 + j * 24), 13, 5)
                orb("honey", u, v, 786 + j * 24, 17, 17, 27, 6)
    orb("moss", 0, 0, 2134, 1337, 1383, 657)


def bower():
    entrance("bark", "reed", 206, 302)
    for i in range(9):
        a = pi * i / 8
        y, z = cos(a), sin(a)
        leaf((0, 271 * y, 313 + 269 * z), (90, 581 * y, 322 + 636 * z), 101, "moss" if i % 2 else "fern")
    jewel("honey", 144, 0, 631, 59, 102)


def book():
    block("wine", 0, 0, -171, 4610, 6418, 80, 17)
    block("gold", 0, 0, -98, 4588, 6395, 19, 6)
    for s in (-1, 1):
        for i in range(6):
            block("paper", 0, s * 1564, -83 + 12 * i, 4483 - i * 16, 3090 - 12 * i, 13, 3, 0.69 + i * 0.062)
        for y in (161, 2938):
            block("wine", 0, s * y, -10, 4129, 14, 1)
        for x in (-2063, 2063):
            block("wine", x, s * 1552, -10, 13, 2771, 1)
        for j in range(39):
            x = j * 99 - 1878
            block("bark", x, 2600 * s, -11, 13, R.randint(301, 524), 3)
    block("ruby", -1387, 137, -10, 2294, 171, 3, 0)
    block("brass", -2465, 137, -7, 61, 167, 4)


def paper_castle():
    for y, h in [(0, 901), (-400, 669), (400, 669), (754, 513), (-754, 513)]:
        x = -abs(y) * 0.24
        block("paper", x, y, 0, 58, 350, h, 6)
        block("wine", x, y, h - 22, 66, 383, 28)
        roof = [(y - 233, h), (y + 233, h), (y, h + 332)]
        solid([(x - 24, u, v) for u, v in roof], [(x + 24, u, v) for u, v in roof], "ruby" if y else "ink")
        pennant(x, y, h + 320, 77, "ruby")
        for s in (-1, 1):
            window(x + 33, y + 68 * s, h - 211, 91)
            block("ink", x + 31, y + 166 * s, 0, 5, 11, h)
    arch(76, 0, 381, 156, 35, 37, "wine")
    block("ink", 51, 0, 0, 43, 310, 386)


def smugglers():
    for s in (-1, 1):
        x, y = -149, 476 * s
        block("slate", x, y, 0, 413, 453, 798, 17)
        for j in range(3):
            block("beam", x, y, 270 * j, 474, 491, 31)
            for k in (-1, 1):
                window(63, y + k * 99, 270 * j + 70, 113, "ember")
        for k in (-1, 1):
            block("beam", 65, y + 211 * k, 0, 42, 42, 820)
        block("wine", x, y, 784, 509, 524, 89, 32)
        block("slate", x, y, 831, 299, 383, 153, 56)
        block("beam", 197, y, 73, 34, 31, 549)
        rod("oak", (205, y, 122), (88, s * 157, 442), 18)
    prev = None
    for j in range(25):
        y = (j - 12) * 41
        block("bark", 123, y, 429, 213, 39, 23, 4, R.uniform(0.65, 1.25))
        if not j % 3:
            block("beam", 219, y, 432, 18, 18, 119)
        z = 759 + 0.00061 * y * y
        if prev:
            rod("iron", prev, (90, y, z), 5)
        prev = (90, y, z)
        if j % 4 == 2:
            orb("ember", 92, y, z - 63, 37, 37, 54)
            rod("gold", (93, y, z), (93, y, z - 14), 9)
    block("oak", 219, 0, 541, 29, 1020, 22)


def chain():
    for j in range(12):
        steps = []
        for i in range(17):
            x = 129 * j + 96 * cos(i * pi / 8)
            v = 45 * sin(i * pi / 8)
            steps.append((x, v, 0) if j % 2 else (x, 0, v))
        for a, b in pairwise(steps):
            rod("iron" if j % 3 else "brass", a, b, 14, n=6)


def rift():
    for i in range(16):
        a = tau * i / 16
        y, z = 358 * cos(a), 411 + 358 * sin(a)
        rod("obsidian", (-65, y, z), (75, y, z), 93, 79, 6)
        rod("amethyst", (79, y, z), (89, y, z), 42, n=4)
        if i % 2 == 0:
            rod("lilac", (91, y, z), (108, y, z), 21, n=4)
    frame(21, 0, 411, 282, 12, "lilac")
    frame(75, 0, 411, 431, 14, "amethyst")
    for s in (-1, 1):
        for i in range(3):
            y = s * (424 + i * 103)
            jewel("obsidian", 0, y, 396, 116, 684 - 163 * i)
            jewel("amethyst", 99, y, 396, 35, 219 - 56 * i)
    jewel("lilac", 0, 0, 419, 58, 137)


def palace(holy):
    mat, roof = "ivory", "sea" if holy else "sapphire"
    entrance(mat, "gold")
    for s in (-1, 1):
        for j in range(2):
            y = s * (392 + j * 293)
            h = (1001 if holy else 804) - 232 * j
            block(mat, -74, y, 0, 351, 281, h, 32)
            for k in range(2):
                window(102, y, h - 292 * (k + 1) + 35, 147, "aether" if holy else "honey")
            for dz in (-45, -279):
                block("gold", -74, y, h + dz, 372, 309, 23, 6)
            lathe(roof, -74, y, [(h, 213), (h + 53, 209), (h + 89, 155), (h + 341, 23)], 8)
            jewel("gold", -74, y, h + 352, 31, 78)
            if not holy:
                pennant(-74, y, h + 367, 72, "wine")
            block("wine" if not holy else "sea", 111, y, 69, 9, 128, 262)
            jewel("gold", 122, y, 247, 25, 58)
    block(mat, -71, 0, 624, 285, 611, 386, 9)
    lathe(mat, 0, 0, [(992, 241), (1017, 241), (1024, 233), (1039, 233), (1047, 248), (1057, 248)])
    lathe("gold", 0, 0, [(1010, 244), (1019, 244)])
    kit.spire(1056, 247, 311, roof, "Abbey" if holy else "Dome")
    if holy:
        glass(147, 0, 822, 212)
    else:
        for i in range(7):
            y = (i - 3) * 55
            rod("gold", (122, y * 0.8, 718), (122, y, 939 - (i % 2) * 71), 32, 5, 6)
        block("brass", 123, 0, 694, 79, 348, 47, 7)
        jewel("ruby", 167, 0, 768, 29, 46)


def terrace():
    for j in range(7):
        x, z = -91 * j, j * 86
        block("sand", x, 0, -12, 101, 804, z + 99, 7)
        block("stone", x, 0, z + 68, 114, 814, 18, 3)
        for k in range(11):
            if R.random() < 0.15:
                continue
            y = k * 68 - 340 + R.uniform(-8, 8)
            rod(R.choice(["slate", "wine", "cream", "indigo", "umber", "moss"]), (x, y, z + 85), (x - 12, y, z + 153), 21, 27, 6)
            orb(R.choice(["bark", "plaster", "oak", "cream"]), x - 7, y, z + 171, 17, 17, 23, 6)
    for i in range(4):
        column(-648, (i - 1.5) * 269, 0, 838, 40, "stone")
        if i < 3:
            arch(-648, (i - 1) * 269, 839, 95, 44, 96, "cream", 11)
    block("bark", -648, 0, 968, 133, 879, 47, 8)
    pennant(-648, -215, 1005, 118, "ruby")


def midway():
    for s in (-1, 1):
        column(0, s * 382, 0, 681, 35, "ruby")
        column(-204, s * 348, 0, 668, 26, "cream")
        for k in range(7):
            orb("honey", 35, s * 382, 138 + k * 75, 11, 18, 17, 6)
        block("plum", -83, s * 499, 0, 237, 217, 641, 10)
        for j in range(5):
            block("cream", 35, s * (412 + 43 * j), 1, 8, 21, 647)
    silk(-140, 0, 650, 728, 612, "ruby", "ivory")
    frame(69, 0, 547, 128, 13, "gold")
    for i in range(10):
        a = pi / 2 + pi * i / 5
        r, v = ((114, 52) if i % 2 == 0 else (52, 114))
        face([(78, 0, 547), (78, r * cos(a), 547 + r * sin(a)), (78, v * cos(a + pi / 5), 547 + v * sin(a + pi / 5))], "honey")


def festoon():
    prev = (0, -439, 467)
    for s in (-1, 1):
        column(0, 439 * s, 0, 467, 13, "beam")
        jewel("honey", 0, 439 * s, 495, 16, 32)
    for i in range(1, 19):
        y = 439 * (i / 9 - 1)
        z = 353 + 114 * (y / 439) ** 2
        point = (0, y, z)
        rod("beam", prev, point, 4.1, n=5)
        if i < 18:
            rod("gold", point, (0, y, z - 22), 5)
            orb(("honey", "lilac", "amber", "aether")[i % 4], 0, y, z - 33, 14, 14, 21, 7)
        prev = point


def carousel():
    lathe("wine", 0, 0, [(0, 371), (43, 382), (68, 356)], 32)
    column(0, 0, 62, 447, 51, "ruby")
    silk(0, 0, 504, 396, 319, "plum", "cream")
    for j in range(8):
        a = j * pi / 4
        x, y, z = polar(267, a, 261 + 29 * cos(a * 3))
        rod("gold", (x, y, 67), (x, y, 506), 8)
        mat = "ivory" if j % 2 else "reed"
        front = (x - sin(a) * 68, y + cos(a) * 68, z + 64)
        rod(mat, (x + sin(a) * 51, y - cos(a) * 51, z), (x - sin(a) * 44, y + cos(a) * 44, z), 34, 31)
        rod(mat, (x, y, z), front, 28, 24)
        rod(mat, front, (front[0] - sin(a) * 37, front[1] + cos(a) * 37, z + 51), 27, 16)
        for s in (-1, 1):
            rod(mat, (x - s * sin(a) * 34, y + s * cos(a) * 34, z), (x - s * sin(a) * 66, y + s * cos(a) * 66, z - 80), 14, 9)


def orrery():
    entrance("indigo", "gold", 210, 292)
    for s in (-1, 1):
        column(0, s * 437, 0, 671, 66, "obsidian")
        jewel("lilac", 0, s * 437, 816, 76, 164)
    frame(0, 0, 902, 341, 17, "brass")
    for j in range(3):
        def point(a, j=j):
            return 166 * sin(a + j * 2), 316 * cos(a), 902 + 315 * sin(a) * (j - 1) * 0.82 + 109 * cos(a)

        for i in range(32):
            rod("gold", point(i * pi / 16), point((i + 1) * pi / 16), 7)
        orb("aether", *point(1.54 + j * 2.5), 33, 33, 33)
    jewel("lilac", 0, 0, 902, 109, 228)


def stairs():
    for j in range(37):
        a = (j - 18) * 0.147
        z = j * 40
        block("indigo", 826 * cos(a), 826 * sin(a), z, 282, 132, 36, 7, angle=a)
        block("brass", 826 * cos(a), 826 * sin(a), z + 36, 284, 131, 6, 1, angle=a)
        if not j % 4:
            rod("gold", polar(929, a, z), polar(929, a, z + 133), 9)
            orb("lilac", *polar(929, a, z + 157), 21, 21, 25, 8)
        if j:
            rod("brass", polar(929, a - 0.147, z + 93), polar(929, a, z + 133), 9)


def rose(n, start, outer, width, mat, turn=0, z=0.7):
    for j in range(n):
        a = j * tau / n + turn
        mid = (start + outer) / 2
        face([polar(start, a, z), polar(mid, a - width, z), polar(outer, a, z), polar(mid, a + width, z)], mat)


def pavement(key):
    # Keep all inlays below the deployment surface and reserve the centre for the town seal.
    # 모든 상감은 시작 배치면 아래에 두고 중앙은 마을 문장 자리로 비운다.
    floor, trim, accent, _, roof, glass_mat = PAINT[key]
    rod(trim, (0, 0, -73), (0, 0, -6), 978, n=96)
    if key in ("TurtleShell", "Circus", "ThiefAlley"):
        for j in range(-12, 13):
            for i in range(-12, 13):
                x, y = i * 93, (j + (i % 2) * 0.5) * 81
                if x * x + y * y > 894 ** 2:
                    continue
                if key == "TurtleShell":
                    lathe(floor, x, y, [(-10, 60), (-2, 59), (0, 54)], 6, R.uniform(0.77, 1.2))
                elif key == "ThiefAlley":
                    block(floor, x, y, -12, 90, 78, 12, 4, R.uniform(0.65, 1.11))
                else:
                    block(floor, x, y, -12, 92, 80, 12, 1, R.uniform(0.83, 1.14))
    elif key in ("PopupBook", "Colosseum"):
        lathe(floor, 0, 0, [(-11, 902), (0, 902)], 96)
        if key == "PopupBook":
            for i in range(-7, 8):
                block("bark", 84 * i, 0, 0.05, 2, 2 * (751 ** 2 - (i * 84) ** 2) ** 0.5, 0.18)
            block("wine", 0, -467, 0.26, 1132, 5, 0.09)
        else:
            for i in range(580):
                x, y, _ = polar(R.uniform(156, 752), R.random() * tau, 0)
                block("sienna", x, y, 0, R.uniform(4, 19), 2, 0.3, angle=R.random() * pi)
    else:
        for i in range(9):
            band(i * 98 + 1, (i + 1) * 98, 0, floor, 12 + i * 6, (i % 2) * 0.5, 0.001, 1.7)
    band(852, 975, 0.42, trim, 60, relief=2)
    for r in (139, 836, 937, 966):
        band(r, r + 8, 0.58, accent, 96, joint=0)
    if key == "Clockwork":
        for j in range(60):
            a = j * tau / 60
            block("gold" if j % 5 else "cream", *polar(781, a, 0.41), 74 if j % 5 else 164, 8 if j % 5 else 27, 0.7, angle=a)
            block("brass", *polar(919, a, 0.75), 49, 41, 0.63, angle=a)
        for a, r in ((0.8, 633), (-1.17, 473)):
            block("brass", *polar(r / 2, a, 0.38), r, 21, 0.81, angle=a)
            rose(1, r - 79, r + 91, 0.077, "gold", a, 1.42)
        band(663, 670, 0.72, "gold", 96)
    elif key == "WorldTree":
        for i in range(12):
            a = i * tau / 12
            for j in range(7):
                r = 140 + 90 * j
                rod("reed", polar(r, a + j * 0.052, 0.3), polar(r + 90, a + (j + 1) * 0.052, 0.3), 1.9)
                if j > 1:
                    rose(1, r, r + 123, 0.05, "moss", a + j * 0.052 - 0.07)
    elif key == "Abyss":
        for i in range(18):
            a = i * tau / 18
            for j in range(4):
                r = 911 - j * 99
                u = a + (j % 2) * 0.061
                v = a + ((j + 1) % 2) * 0.061
                face([polar(r, u - 0.023, 1), polar(r - 115, v, 1), polar(r, u + 0.023, 1)][::-1], "amethyst" if j > 1 else "lilac")
    elif key == "Sanctuary":
        rose(12, 147, 689, 0.173, "stone")
        rose(12, 175, 654, 0.144, "cream", z=0.95)
        rose(12, 610, 826, 0.059, "sea", pi / 12)
    elif key == "MageTower":
        for i in range(7):
            a = i * tau / 7
            rod("brass", polar(661, a, 0.3), polar(661, a + 4 * pi / 7, 0.3), 1.85)
            rose(1, 613, 742, 0.068, "lilac", a, 1.3)
        for r in (416, 660, 703):
            band(r, r + 5, 0.75, "brass", 96)
    elif key == "Circus":
        rose(16, 151, 803, 0.045, "wine")
        rose(16, 350, 792, 0.033, "cream", pi / 16)
    elif key == "Capital":
        rose(8, 128, 618, 0.149, "gold")
        rose(8, 147, 542, 0.109, "stone", z=0.95)
        band(687, 699, 0.68, roof)
    elif key == "ThiefAlley":
        for j in range(4):
            a = pi / 2 * j + pi / 4
            for u in (-0.024, 0.024):
                block("beam", *polar(453, a + u, 0.28), 571, 8, 0.44, angle=a)
    else:
        rose(24, 720, 844, 0.072, trim)
    rose(36, 859, 932, 0.057, accent if key != "Circus" else glass_mat, z=1.57)


def generate():
    import TownEmblems

    kit.WORK.mkdir(exist_ok=True, parents=True)
    pigments()
    models = []
    for key in PAINT:
        R.seed(key)
        pavement(key)
        models.append(kit.save("Plaza" + key))
        TownEmblems.engrave(key, kit)
        models.append(kit.save("Seal" + key))
        shop(key)
        models.append(kit.save("House" + key))
    landmarks = {
        "Horologe": clock_tower, "Cog": lambda: gear(0, 0, 0, 423, 21), "SeaTurtle": turtle, "Carapace": shell,
        "ElderTree": arbor, "Bower": bower, "Folio": book, "Cutout": paper_castle, "Smugglers": smugglers, "Chain": chain,
        "Rift": rift, "Palace": lambda: palace(False), "Cathedral": lambda: palace(True), "Terrace": terrace, "Midway": midway,
        "Festoon": festoon, "Carousel": carousel, "Orrery": orrery, "Spiral": stairs,
    }
    for name, build in landmarks.items():
        R.seed(name)
        build()
        models.append(kit.save(name))
    return models
