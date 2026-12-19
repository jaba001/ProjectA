from itertools import pairwise
from math import cos, sin, tau

from TownArchitecture import PALETTE, R, WORK, arch, block, face, lathe, rod, save, solid, wheel, window


def slope(origin, across, down, mat, rows, tiles):
    # Stagger the course joints and cap each roof edge with its own timber.
    # 기와 이음매가 번갈아 오도록 놓고 지붕 양 끝은 각각 목재로 마감한다.
    def point(u, v):
        return tuple(a + b * u + c * v for a, b, c in zip(origin, across, down))

    for j in range(rows):
        bounds = [0, *[(i + 0.5 * (j % 2)) / tiles for i in range(1 - j % 2, tiles)], 1]
        for left, right in pairwise(bounds):
            tile = [point(u, v) for v, u in [(j / rows, left), (j / rows, right - 0.002), ((j + 1.08) / rows, right - 0.002), ((j + 1.08) / rows, left)]]
            if across[0] * down[1] < across[1] * down[0]:
                tile = tile[1::-1] + tile[:1:-1]
            solid([(x, y, z - 12) for x, y, z in tile], [(x, y, z + d) for (x, y, z), d in zip(tile, (0, 0, 5, 5))], mat, R.uniform(0.72, 1.2))
    for side in (0, 1):
        rod("beam", point(side, 0), point(side, 1.03), 13, n=6)
    rod("copper", point(0, 1), point(1, 1), 11)


def lodge():
    block("plaster", 0, 0, 0, 284, 502, 247)
    for z, h, mat in [(0, 40, "slate"), (40, 11, "stone"), (51, 12, "beam"), (208, 20, "oak"), (228, 20, "beam")]:
        block(mat, 0, 0, z, 307, 527, h, 3)
    for y in (-247, -93, 93, 247):
        block("beam", 144, y, 41, 26, 22, 211, 2)
        block("brass", 144, y, 56, 30, 26, 12, 2)
    for side in (-1, 1):
        y = side * 170
        window(150, y, 90, 75)
        for offset in (-1, 1):
            block("sea", 156, y + offset * 54, 84, 16, 16, 115, 2)
        block("oak", 165, y, 60, 40, 124, 25, 4)
        for i in range(-3, 4):
            p = (171, y + i * 15, 80)
            rod("leaf", p, (191, p[1] + i * 3, 105), 12, 4, 5)
            rod("ruby" if i % 2 else "reed", (185, p[1], 96), (195, p[1], 96), 8, n=5)
        for x in (-128, 0, 128):
            block("beam", x, side * 253, 32, 19, 20, 219)
        gable = [(-155, 235), (155, 235), (0, 415)][::-side]
        solid([(x, side * 245, z) for x, z in gable], [(x, side * 260, z) for x, z in gable], "oak")
        slope((0, -294, 425), (0, 588, 0), (side * 194, 0, -188), "tile", 7, 12)
        rod("beam", (197, side * 246, 224), (197, side * 135, 312), 10, n=6)
        slope((21, 0, 438), (185, 0, 0), (0, side * 156, -158), "wine", 5, 5)
    rod("copper", (0, -314, 426), (0, 314, 426), 16)
    rod("gold", (0, 0, 440), (218, 0, 440), 9)
    front = [(-139, 222), (139, 222), (139, 282), (0, 423), (-139, 282)]
    solid([(52, y, z) for y, z in front], [(189, y, z) for y, z in front], "cream")
    block("beam", 189, 0, 235, 23, 307, 30, 4)
    for r, x, mat in [(66, 196, "beam"), (54, 199, "gold"), (48, 201, "indigo"), (37, 203, "amber")]:
        rod(mat, (185, 0, 329), (x, 0, 329), r, n=24)
    rod("indigo", (202, -14, 341), (205, -14, 341), 32, n=24)
    rod("light", (205, -19, 341), (208, -19, 341), 11, n=4)
    arch(154, 0, 155, 65, 21, 30, "beam", 9)
    for i in range(-4, 5):
        block("oak", 151, i * 14, 0, 12, 13, 155 + (65**2 - (14 * i) ** 2) ** 0.5, 2, R.uniform(0.8, 1.2))
    for h in (51, 148):
        block("iron", 159, 0, h, 10, 128, 10, 2)
    wheel("brass", 166, 35, 113, 11, 3, 12)
    for i in range(9):
        block("ash" if i % 2 else "stone", -47, -199, 274 + i * 24, 67, 62, 24, 2)
    block("beam", -47, -199, 487, 85, 84, 16, 3)
    block("copper", -47, -199, 503, 74, 75, 11, 3)


def smithy():
    # An open firebox under a riveted flue and a stepped brick chimney.
    # 리벳을 박은 연통과 층층이 쌓은 벽돌 굴뚝 아래에 불이 보이는 화덕을 둔다.
    block("iron", 29, 0, 0, 344, 421, 312)
    for side in (-1, 1):
        for i in range(6):
            for j in range(4):
                block("slate", -105 + j * 90, side * 210, i * 53, 89, 22, 52, 3, R.uniform(0.65, 1.13))
        block("beam", 212, side * 211, 0, 41, 38, 322, 4)
        for z in (25, 218, 282):
            block("brass", 212, side * 211, z, 49, 44, 15, 2)
        for i in range(4):
            block("ash", 213, side * 137, i * 47, 41, 95, 46, 4, R.uniform(0.56, 0.87))
    slope((-178, -251, 440), (0, 502, 0), (419, 0, -111), "slate", 8, 10)
    for y in (-216, 216):
        block("oak", -114, y, 281, 41, 32, 130, 2)
        rod("beam", (-126, y, 406), (187, y, 302), 20, n=6)
    block("copper", -179, 0, 424, 28, 536, 28, 3)
    block("coal", 223, 0, 14, 23, 224, 105)
    rod("coal", (211, 0, 111), (235, 0, 111), 112, n=24)
    arch(234, 0, 111, 113, 33, 49, "ash")
    block("iron", 217, 0, 230, 60, 389, 71, 7)
    for y in range(-96, 97, 24):
        h = R.uniform(80, 106)
        rod("emberRed", (240, y, 52), (244, y - 8, h), 22, 12, 5)
        rod("amber", (250, y, 52), (252, y + 7, h * 0.81), 17, 8, 6)
        rod("coal", (243, y, h - 13), (244, y - 8, h + 4), 16, 7, 5)
    block("coal", 241, 0, 0, 90, 225, 53, 8)
    for i in range(-5, 6):
        rod("amber" if i % 2 else "emberRed", (247, i * 18, 48), (247, i * 18, R.randint(61, 74)), 14, 6, 5)
    for z in (60, 84):
        block("iron", 269, 0, z, 13, 202, 10, 2)
    x, y = 81, 164
    for i in range(8):
        r = 97 - i * 5
        lathe("brick", x, y, [(300 + i * 39, r), (337 + i * 39, r - 3), (339 + i * 39, r - 6)], 8, 0.78 + 0.07 * (i % 3))
    for z, r in [(405, 95), (520, 81), (604, 81)]:
        lathe("iron", x, y, [(z, r), (z + 21, r), (z + 26, r - 5)], 8)
        lathe("copper", x, y, [(z + 7, r + 2), (z + 12, r + 2)], 8)
    lathe("coal", x, y, [(625, 68), (642, 74), (642, 49), (632, 49)], 8)
    lathe("emberRed", x, y, [(632, 48), (635, 48)], 8)
    for i in range(8):
        a = i * tau / 8
        rod("iron", (x + 63 * cos(a), y + 63 * sin(a), 640), (x + 66 * cos(a), y + 66 * sin(a), 686), 6, n=5)
    lathe("iron", x, y, [(684, 87), (699, 86), (713, 41), (713, 33), (690, 32)], 8)
    lathe("brass", x, y, [(686, 88), (692, 88)], 8)


def smithy_porch():
    for y in (-205, 205):
        block("beam", 390, y, 0, 24, 24, 279, 3)
        for z in (0, 187, 240):
            block("iron", 390, y, z, 35, 35, 27, 3)
            block("brass", 390, y, z + 7, 37, 37, 7, 2)
        rod("oak", (390, y, 178), (272, y, 292), 15, n=6)
        rod("oak", (390, y, 193), (450, y, 256), 12, n=6)
    slope((209, -236, 342), (0, 472, 0), (251, 0, -70), "iron", 4, 7)
    for y in range(-225, 226, 75):
        rod("copper", (209, y, 350), (467, y, 277), 7, n=6)
    block("beam", 450, 0, 235, 26, 472, 38, 4)
    for y in range(-216, 217, 36):
        rod("brass", (460, y, 255), (468, y, 255), 6, n=6)
    # The smith's anvil is opposite the weapon rack, clear of the counter.
    # 무기 거치대 반대편에 계산대와 떨어지게 모루를 놓는다.
    x, y = 504, -221
    lathe("oak", x, y, [(0, 55), (64, 49), (75, 48)], 10)
    for h in (10, 54):
        lathe("iron", x, y, [(h, 56), (h + 10, 55)], 10)
    for z, w, h in [(75, 93, 15), (90, 56, 29), (119, 113, 19)]:
        block("slate", x, y, z, 63, w, h, 5)
    rod("ash", (x, y - 53, 123), (x, y - 111, 135), 17, 1)
    rod("oak", (x, y - 38, 157), (x + 18, y + 59, 145), 7)
    block("iron", x, y - 32, 138, 61, 28, 34, 4)

    for i in range(-1, 2):
        y = 238 + i * 43
        z = 180 - abs(i) * 22
        rod("snow", (476, y, 16), (476, y, z), 8, 14, 4)
        rod("brass", (476, y - 20, z), (476, y + 20, z), 5)
        rod("oak", (476, y, z), (476, y, z + 36), 6)
        rod("gold", (476, y, z + 33), (476, y, z + 42), 9, 5)
    for direction in (-1, 1):
        def blade(u, v):
            return (344 - u + v, direction * (1.27 * u + 0.8 * v), 327 + 0.28 * (u - v) + direction * 9)

        for s, mat in [(-1, "snow"), (1, "ash")]:
            face([blade(u, v) for u, v in [(-48, 0), (-48, s * 12), (56, s * 12), (84, 0)]][::direction * s], mat)
        rod("gold", blade(-47, -33), blade(-47, 33), 7)
        rod("oak", blade(-48, 0), blade(-83, 0), 8)
        rod("gold", blade(-83, 0), blade(-88, 0), 13)


def flask(x, y, z, scale, liquid):
    def glass(mat, rows):
        lathe(mat, x, y, [(z + h * scale, r * scale) for h, r in rows], 12)

    glass("brass", [(0, 12), (3, 15), (6, 15)])
    glass(liquid, [(5, 13), (10, 19), (22, 20), (30, 16)])
    glass("glass", [(30, 16), (40, 7), (52, 7)])
    glass("gold", [(50, 9), (55, 9), (56, 7)])
    glass("oak", [(55, 6), (62, 7)])
    rod("light", (x + 16 * scale, y + 10 * scale, z + 19 * scale), (x + 14 * scale, y + 9 * scale, z + 28 * scale), 1.7 * scale, n=5)


def alchemist():
    # A swept cone with overlapping violet shingles and a copper still.
    # 보랏빛 기와를 겹친 휘어진 원뿔 지붕과 구리 증류기.
    lathe("sea", 57, 23, [(0, 193), (48, 208), (286, 201), (325, 216)], 12)
    for h in (8, 51, 277, 310):
        lathe("brass" if h == 277 else "beam", 57, 23, [(h, 217), (h + 17, 217), (h + 24, 209)], 12)
    for i in range(12):
        a = tau * i / 12
        rod("oak", (57 + 200 * cos(a), 23 + 200 * sin(a), 11), (57 + 200 * cos(a), 23 + 200 * sin(a), 319), 13, n=6)
    for y in (-140, 0, 140):
        block("beam", 229, y, 12, 69, 129, 249, 6)
        for z in (44, 112, 180):
            block("umber", 263, y, z, 65, 130, 9, 2)
            for j in (-1, 0, 1):
                flask(272, y + j * 39, z + 9, R.uniform(0.63, 0.91), R.choice(("elixir", "lilac", "aether", "rose", "amber")))
    rows = [(319, 286, 30), (356, 224, 39), (402, 171, 50), (448, 132, 70), (497, 94, 91), (544, 68, 121), (582, 41, 165), (599, 12, 224)]
    for i, ((z, r, y), (h, radius, cy)) in enumerate(pairwise(rows)):
        lathe("gold" if i in (0, 4, 6) else "plumTile", 37, y, [(z - 12, r - 5), (z, r + 2), (z + 6, r)], 20)
        for j in range(20):
            a = (j + 0.5 * (i % 2)) * tau / 20
            arc = [a, a + tau / 20]
            base = [(37 + r * cos(t), y + r * sin(t), z) for t in arc]
            rim = [(37 + (radius - 8) * cos(t), cy + (radius - 8) * sin(t), h + 4) for t in arc]
            face(base + rim[::-1], "plumTile" if i % 2 == 0 else "iris", R.uniform(0.8, 1.2), (0.62, 0.62, 1, 1))
            if j % 4 == 0:
                rod("brass", base[0], rim[0], 4, n=5)
    lathe("gold", 37, 224, [(578, 9), (597, 24), (612, 22), (630, 3)], 8)
    rod("gold", (37, 226, 591), (37, 260, 565), 5)
    lathe("aether", 37, 261, [(490, 1), (531, 21), (564, 4)], 6)
    x, y = 135, -174
    lathe("copper", x, y, [(0, 79), (38, 86), (225, 67), (320, 96), (360, 98)], 12)
    flask(x, y, 340, 4.45, "elixir")
    for h, r in [(280, 86), (319, 99), (363, 89), (467, 83), (550, 37)]:
        lathe("gold", x, y, [(h, r), (h + 9, r)], 12)
    pipe = [(x, y, 567), (x + 64, y, 567), (257, y, 507), (257, y, 413), (311, y, 373), (311, y, 308)]
    for a, b in pairwise(pipe):
        rod("copper", a, b, 10)
    for h in range(420, 510, 19):
        lathe("gold", 257, y, [(h, 19), (h + 10, 19)], 10)


def apothecary_porch():
    for s in (-1, 1):
        rod("oak", (430, s * 215, 0), (430, s * 215, 259), 11)
        rod("brass", (430, s * 215, 234), (430, s * 215, 270), 15)
        rod("brass", (430, s * 215, 247), (430, s * 154, 247), 5)
        rod("gold", (430, s * 154, 246), (430, s * 154, 184), 2.5)
        flask(430, s * 154, 115, 1.15, "elixir" if s == 1 else "rose")
        for i in range(-2, 3):
            tip = (428 + i * 6, s * (190 + 5 * i), 151 + i**2 * 11)
            rod("leaf" if i % 2 else "jade", (430, s * 190, 247), tip, 4, 11, 5)
            rod("lilac", tip, (tip[0], tip[1], tip[2] - 19), 8, 1, 5)
    for i in range(-4, 5):
        y = i * 51
        points = [(188, y - 24, 321), (188, y + 24, 321), (440, y + 26, 257), (471, y, 225), (440, y - 26, 257)]
        crown = (366, y, 300)
        for a, b in zip(points, points[1:] + points[:1]):
            face([crown, b, a], "jade" if i % 2 else "sea")
        face(points, "sea")
        for side in (-1, 1):
            rod("gold", (440, y + side * 26, 257), (471, y, 225), 4, n=5)
        rod("brass", (188, y, 323), crown, 3, n=5)
        rod("brass", crown, (471, y, 228), 3, n=5)
    block("beam", 429, 0, 243, 16, 446, 13, 3)
    for h, r in [(0, 55), (18, 47), (81, 54)]:
        lathe("oak", 487, -239, [(h, r), (h + 17, r), (h + 21, r - 6)], 10)
    lathe("beam", 487, -239, [(0, 47), (90, 47)], 10)
    for x, y, mat, scale in [(505, -211, "rose", 1), (514, -253, "elixir", 1.1), (461, -239, "lilac", 1.54)]:
        flask(x, y, 102, scale, mat)


WORKSHOPS = {"Lodge": lodge, "Smithy": smithy, "SmithyPorch": smithy_porch, "Alchemist": alchemist, "ApothecaryPorch": apothecary_porch}


def generate():
    WORK.mkdir(exist_ok=True, parents=True)
    PALETTE.update(
        tile=("b54227", 0.05, 0.67), brick=("7e3c2c", 0, 0.75), emberRed=("ff530c", 0, 0.55, 0.97), plumTile=("542469", 0.11, 0.61), iris=("754295", 0.14, 0.54),
        glass=("68a9b5", 0.36, 0.21), elixir=("20e5b3", 0.12, 0.19, 0.67), rose=("f24985", 0.08, 0.29, 0.54),
    )
    models = []
    for name, make in WORKSHOPS.items():
        R.seed(name)
        make()
        models.append(save(name))
    return models
