from itertools import pairwise
from math import cos, pi, sin, tau

import TownArchitecture as kit
from TownArchitecture import R, arch, band, block, connect, face, lathe, polar, rod, solid, window

# Surface, border, accent, shop wall and roof. The same enamel is used on both sides of the gate.
# 포장·테두리·상감·상점 벽·지붕 순서이며 성문 안팎에 같은 색을 쓴다.
PAINT = {
    "TurtleShell": ("oak", "beam", "turquoise", "cream", "sea"),
    "WorldTree": ("bark", "moss", "reed", "bark", "fern"),
    "PopupBook": ("paper", "wine", "ink", "paper", "ruby"),
}
SEALS = ("Clockwork", "TurtleShell", "WorldTree", "PopupBook", "ThiefAlley", "Abyss", "Capital", "Colosseum", "Circus", "Sanctuary", "MageTower")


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
    _, trim, accent, wall, roof = PAINT[key]
    if key != "TurtleShell":
        portal(296 if key == "WorldTree" else 232, trim, accent)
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
    kit.hall("Guild", roof, wall, 507, 187)
    frame(298, 0, 581, 62, 13, "cream")


def entrance(mat, trim, radius=229, h=374):
    for s in (-1, 1):
        column(0, s * (radius + 53), 0, h, 63, mat, trim)
    arch(0, 0, h, radius, 110, 174, mat, 17)
    arch(94, 0, h, radius + 9, 17, 19, trim, 21)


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


def rose(n, start, outer, width, mat, turn=0, z=0.7):
    for j in range(n):
        a = j * tau / n + turn
        mid = (start + outer) / 2
        face([polar(start, a, z), polar(mid, a - width, z), polar(outer, a, z), polar(mid, a + width, z)], mat)


def pavement(key):
    # Keep all inlays below the deployment surface and reserve the centre for the town seal.
    # 모든 상감은 시작 배치면 아래에 두고 중앙은 마을 문장 자리로 비운다.
    floor, trim, accent, _, _ = PAINT[key]
    rod(trim, (0, 0, -73), (0, 0, -6), 978, n=96)
    if key == "TurtleShell":
        for j in range(-12, 13):
            for i in range(-12, 13):
                x, y = i * 93, (j + (i % 2) * 0.5) * 81
                if x * x + y * y > 894 ** 2:
                    continue
                lathe(floor, x, y, [(-10, 60), (-2, 59), (0, 54)], 6, R.uniform(0.77, 1.2))
    elif key == "PopupBook":
        lathe(floor, 0, 0, [(-11, 902), (0, 902)], 96)
        for i in range(-7, 8):
            block("bark", 84 * i, 0, 0.05, 2, 2 * (751 ** 2 - (i * 84) ** 2) ** 0.5, 0.18)
        block("wine", 0, -467, 0.26, 1132, 5, 0.09)
    else:
        for i in range(9):
            band(i * 98 + 1, (i + 1) * 98, 0, floor, 12 + i * 6, (i % 2) * 0.5, 0.001, 1.7)
    band(852, 975, 0.42, trim, 60, relief=2)
    for r in (139, 836, 937, 966):
        band(r, r + 8, 0.58, accent, 96, joint=0)
    if key == "WorldTree":
        for i in range(12):
            a = i * tau / 12
            for j in range(7):
                r = 140 + 90 * j
                rod("reed", polar(r, a + j * 0.052, 0.3), polar(r + 90, a + (j + 1) * 0.052, 0.3), 1.9)
                if j > 1:
                    rose(1, r, r + 123, 0.05, "moss", a + j * 0.052 - 0.07)
    else:
        rose(24, 720, 844, 0.072, trim)
    rose(36, 859, 932, 0.057, accent, z=1.57)


def generate():
    import TownEmblems

    kit.WORK.mkdir(exist_ok=True, parents=True)
    pigments()
    models = []
    for key in PAINT:
        R.seed(key)
        pavement(key)
        models.append(kit.save("Plaza" + key))
        shop(key)
        models.append(kit.save("House" + key))
    for key in SEALS:
        TownEmblems.engrave(key, kit)
        models.append(kit.save("Seal" + key))
    landmarks = {
        "Cog": lambda: gear(0, 0, 0, 423, 21), "SeaTurtle": turtle, "Carapace": shell,
        "Bower": bower, "Folio": book, "Cutout": paper_castle,
    }
    for name, build in landmarks.items():
        R.seed(name)
        build()
        models.append(kit.save(name))
    return models
