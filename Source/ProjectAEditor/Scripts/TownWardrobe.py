from itertools import pairwise
from math import cos, sin, tau

import TownArchitecture as kit
from TownArchitecture import connect, face, lathe, rod


# The origin sits above the brow. Local X faces the customer and Z follows the hat crown.
# 이마 위를 원점으로 삼고 손님 쪽을 로컬 X축, 모자 윗면을 Z축으로 둔다.
def circlet(mat, z, radius, width, height, n=24, y_ratio=0.9):
    def ring(r, h):
        return [(r * cos(i * tau / n), r * y_ratio * sin(i * tau / n), h) for i in range(n)]

    rims = [ring(radius - width, z), ring(radius, z), ring(radius, z + height), ring(radius - width, z + height)]
    for i in range(4):
        connect(rims[i - 1], rims[i], mat, start=0.91, end=1)


def velvet(mat, rows, n=24):
    rings = [[(x + r * cos(tau * i / n), r * 0.9 * sin(tau * i / n), z) for i in range(n)] for z, r, x in rows]
    for lower, upper in pairwise(rings):
        connect(lower, upper, mat, start=0.87, end=1.06)
    face(rings[-1], mat)


def clasp(x, y, z, gem, size=3):
    for i, (r, mat) in enumerate([(size, "brass"), (size * 0.79, "gold"), (size * 0.59, gem)]):
        rod(mat, (x - 1, y, z), (x + 0.4 * (i + 1), y, z), r, n=6)


def plume(mat):
    for j in range(7):
        x, y, z = 1 - j * 1.83, 9.5 + j * 1.29, 3 + 3.3 * j - 0.16 * j**2
        r = 0.4 + 2.58 * sin(tau * j / 13)
        rod(mat, (x, y, z), (x - 2.3, y + 1.9, z + 3.4 - 0.3 * j), r, r * 0.46, n=6)
    rod("gold", (2, 9, 1), (-10, 18, 17), 0.46, 0.18)


def petals(x, y, z):
    for i in range(5):
        a = tau * i / 5
        rod("blush", (x, y, z), (x, y + 3.6 * cos(a), z + 3.6 * sin(a)), 0.8, 1.68, 6)
    rod("amber", (x, y, z), (x + 1.9, y, z), 1.1, n=6)


def harvest(mat, band, mode):
    if mode == "Reed":
        velvet(mat, [(-2.1, 26, 0), (0, 26, 0), (11, 10, 0), (15, 2, 0)])
        for i in range(20):
            a = tau * i / 20
            rod("brass", (2 * cos(a), 1.8 * sin(a), 15), (26 * cos(a), 23.4 * sin(a), 0), 0.28, n=5)
        circlet(band, -2.2, 26.3, 1.2, 1.7)
        return
    velvet(mat, [(-0.6, 23, 0), (0.6, 23, 0), (1.5, 12, 0), (10, 11.6, 0), (13, 9, 0)])
    circlet("gold", -0.7, 23.2, 0.76, 1.2)
    circlet(band, 1.2, 12.3, 1, 4)
    for i in range(3):
        circlet("brass", 0.8 + 0.17 * i, 21 - i * 2.7, 0.49, 0.39)
    if mode == "Bloom":
        petals(11, 6, 4)
        petals(8, 10, 6)
    else:
        for j in range(3):
            rod("reed", (5, 10, 3), (2 - 4 * j, 16, 12 + 2 * j), 0.61, 1.42, 5)


def mushroom(mat):
    lathe("cream", 0, 0, [(-0.5, 12), (1.8, 23), (4, 22)], 32)
    lathe(mat, 0, 0, [(1.6, 23.6), (4.1, 23.2), (11, 18), (16.1, 10), (17, 3)], 32)
    for count, r, z, size in [(9, 20.4, 7, 2.77), (6, 15, 13, 2.3), (3, 7, 16.4, 1.91)]:
        for i in range(count):
            a = (i + 0.33) * tau / count + z * 0.41
            rod("cream", ((r - 1.9) * cos(a), (r - 1.9) * sin(a), z - 2), ((r + 1.1) * cos(a), (r + 1.1) * sin(a), z + 0.81), size, size * 0.82)


def sorcerer(mat, band, gem):
    velvet(mat, [(0, 11, 0), (-1.4, 26, 0), (0.14, 26, 0), (2, 13, 0), (11, 11.3, -1), (22, 6.9, -3), (30, 4, -8), (34, 2.7, -16), (32, 0.5, -23)])
    circlet("gold", -1.55, 26.28, 0.81, 1)
    circlet(band, 1.6, 13.3, 2.7, 4.6)
    circlet("brass", 6, 13.4, 1.5, 0.9)
    clasp(13.6, 0, 4.3, gem, 4.1)
    for i in range(8):
        a = tau * i / 8
        rod("gold", (9 * cos(a) - 1.5, 8 * sin(a), 14), (11.3 * cos(a) - 1.5, 10 * sin(a), 14), 1.43, n=4)
    rod("brass", (-22, 0, 32), (-22, 0, 27), 0.35)
    lathe(gem, -22, 0, [(23, 0.01), (25, 1.53), (27, 0.2)], 6)


def captain(mat):
    velvet(mat, [(0, 11, 0), (7, 12, 0), (13, 8, 0)])
    rows = []
    for j in range(4):
        row = []
        for i in range(36):
            a = tau * i / 36
            ridge = cos(3 * a)
            r = [10, 24 + 5 * ridge, 20 + 7 * ridge, 20 + 7 * ridge][j]
            z = [-0.4, 0, 8 - 4 * ridge, 9.6 - 4 * ridge][j]
            row.append((r * cos(a), r * sin(a), z))
        rows.append(row)
    for i, m in enumerate([mat, mat, "gold"]):
        connect(rows[i], rows[i + 1], m)
        connect(rows[i + 1], rows[i], m)
    clasp(27.6, 0, 3, "jade")
    plume("cream")


def workcap(mat, mode):
    velvet(mat, [(-0.7, 12, 0), (6, 12, 0), (10, 9.8, 0), (12, 5, 0)])
    circlet("beam", -0.9, 12.8, 1.3, 3.8)
    if mode == "Lamp":
        circlet("brass", -1.3, 14.4, 3, 1.4)
        clasp(13.1, 0, 4.2, "light", 5.1)
        for i in range(8):
            a = i * tau / 8
            rod("brass", (12 * cos(a), 10.8 * sin(a), 2), (5 * cos(a), 4.5 * sin(a), 12), 0.58)
    elif mode == "Lenses":
        for s in (-1, 1):
            for x, r, m in [(13, 4.67, "brass"), (14.5, 3.96, "coal"), (15, 3.33, "jade")]:
                rod(m, (7, 5 * s, 2), (x, 5 * s, 2), r, n=12)
            rod("aether", (15, 5 * s, 3), (15.2, 5 * s, 3), 0.97)
    elif mode == "Frost":
        for i in range(18):
            a = tau * i / 18
            x, y = 11 * cos(a), 9.8 * sin(a)
            rod("snow", (x, y, -1.2), (x, y, 4 + sin(5 * a)), 3.2, 2.7)
        clasp(14.1, 0, 1.8, "aether")
    elif mode == "Wrap":
        for i in range(4):
            circlet("cream" if i % 2 else mat, -1 + i * 3.3, 14.3 - 0.27 * i**2, 3, 3.6)
        clasp(14.5, 0, 3.6, "jade", 4.5)
    else:
        circlet(mat, 3.1, 14, 4, 6)
        clasp(12.8, 0, 1.7, "amber")
        plume("reed")


def diadem(mat, gem, style):
    circlet(mat, -0.5, 11.94, 1.9, 4.19)
    circlet("gold", -0.96, 12.13, 1.82, 0.95)
    for i in range(12):
        a = i * tau / 12
        h = 8 if i % 2 else 15
        r = 14.3 if style != "Thorn" else 17.6
        x, y = cos(a), 0.9 * sin(a)
        rod(mat, (11 * x, 11 * y, 2), (r * x, r * y, h), 2.7, 0.35, 5)
        if not i % 2:
            rod(gem, (r * x, r * y, h - 3), (r * x, r * y, h + 0.7), 1.4, 0.32, 5)
    clasp(12.1, 0, 2, gem, 3.4)


def mantle(mat, gem):
    # The upper cape flares over the shoulders. Its hem leaves the wrists and merchandise free.
    # 어깨를 감싸는 짧은 망토의 단은 손목과 진열품에 닿지 않게 자른다.
    rings = []
    for x, y, h, drop in [(11, 11, 16, 2), (15, 16, 12, 3), (21, 29, 5, 5), (24, 33, -8, 11), (24.4, 33.4, -9, 11), (24.9, 33.8, -12, 11)]:
        points = []
        for i in range(36):
            a = tau * i / 36
            fold = 1 + 0.037 * cos(a * 12)
            points.append((x * cos(a) * fold, y * sin(a) * fold, h - drop * abs(cos(a)) ** 4))
        rings.append(points)
    for i, (lower, upper) in enumerate(pairwise(rings)):
        connect(upper, lower, "gold" if i in (0, 3) else mat)
    for s in (-1, 1):
        rod("brass", (23, s * 11, 1), (26, 0, -11), 1.0, n=6)
    clasp(26, 0, -10, gem, 4)


def robe(mat, lining, gem):
    # The belt follows the pelvis. A flared pleated hem clears both feet in the standing idle.
    # 허리띠는 골반을 따라가고 아래로 퍼지는 주름 단은 대기 자세의 양발을 감싼다.
    def hem(z, x, y, depth):
        row = []
        for i in range(48):
            a = tau * i / 48
            fold = 1 + depth * cos(10 * a + z * 0.007)
            row.append((x * cos(a) * fold, y * sin(a) * fold, z + 11 * depth * sin(5 * a)))
        return row

    profile = [
        (-85, 43.5, 43, 0.064), (-83, 43, 43, 0.064), (-79, 42.5, 42, 0.063), (-78.1, 42.4, 41.8, 0.063),
        (-36, 35.5, 35, 0.045), (-17, 30, 30, 0.04), (-5, 25, 25, 0.026), (10, 19, 21.5, 0.024), (16, 18.6, 20, 0.022), (36, 20, 21, 0.019),
    ]
    rows = [hem(*section) for section in profile]
    for j, (a, b) in enumerate(pairwise(rows)):
        for i in range(48):
            k = min(i, 47 - i)
            cloth = lining if k < 3 else mat
            if j in (0, 2) or k == 3:
                cloth = "gold" if j == 0 else "brass"
            face([a[i], a[(i + 1) % 48], b[(i + 1) % 48], b[i]], cloth, gradient=(0.72, 0.72, 1, 1))
    belt = [hem(z, 20, 22.6, 0) for z in (6, 7, 14, 15)]
    for i, (a, b) in enumerate(pairwise(belt)):
        connect(a, b, "beam" if i == 1 else "brass")
    clasp(20.3, 0, 10.5, gem, 5)
    for s in (-1, 1):
        peak = (39, 0, -43)
        elbow = (40.8, s * 6.2, -55)
        rod("gold", peak, elbow, 0.84, n=5)
        rod("gold", elbow, (43.4, 0, -67), 0.84, n=5)
    clasp(41, 0, -55, gem, 2.8)


def generate():
    kit.WORK.mkdir(exist_ok=True, parents=True)
    kit.PALETTE["blush"] = ("ef95a9", 0, 0.58)
    models = []
    for name, mat, band in [("Harvest", "reed", "moss"), ("Reed", "umber", "sea"), ("Bloom", "cream", "ruby")]:
        harvest(mat, band, name)
        models.append(kit.save("Hat" + name))
    for name, mat in [("Scarlet", "ruby"), ("Honey", "sienna")]:
        mushroom(mat)
        models.append(kit.save("Hat" + name))
    for name, mat, band, gem in [("Star", "indigo", "wine", "aether"), ("Briar", "moss", "beam", "jade"), ("Dusk", "coal", "wine", "lilac")]:
        sorcerer(mat, band, gem)
        models.append(kit.save("Hat" + name))
    captain("indigo")
    models.append(kit.save("HatCaptain"))
    for name, mat in [("Lamp", "slate"), ("Lenses", "copper"), ("Frost", "indigo"), ("Wrap", "sea"), ("Plume", "wine")]:
        workcap(mat, name)
        models.append(kit.save("Hat" + name))
    for name, mat, gem in [("Sun", "brass", "ruby"), ("Ice", "slate", "aether"), ("Thorn", "iron", "lilac"), ("Bone", "bone", "amber")]:
        diadem(mat, gem, name)
        models.append(kit.save("Hat" + name))
    for name, mat, gem in [("Rose", "wine", "ruby"), ("Pine", "moss", "jade"), ("Sea", "sea", "aether"), ("Night", "indigo", "lilac"), ("Ash", "slate", "amber"), ("Snow", "snow", "aether")]:
        mantle(mat, gem)
        models.append(kit.save("Mantle" + name))
    fabrics = [
        ("Star", "indigo", "wine", "lilac"), ("Moon", "slate", "snow", "aether"), ("Briar", "moss", "beam", "jade"), ("Wine", "wine", "coal", "ruby"), ("Tide", "sea", "cream", "jade"),
    ]
    for name, mat, lining, gem in fabrics:
        robe(mat, lining, gem)
        models.append(kit.save("Robe" + name))
    return models
