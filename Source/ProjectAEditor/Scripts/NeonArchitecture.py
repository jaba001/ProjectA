from math import cos, sin, tau

import TownArchitecture as kit
from TownArchitecture import R, band, block, face, lathe, rod, save, wheel


# A steel night market suspended above the residential towers. All dimensions are in centimetres.
# 주거 타워 위에 놓인 강철 야시장이다. 모든 치수는 센티미터 단위다.
SHOPS = ("Forge", "Vault", "Jewel", "Armory", "Lab", "Hands", "Boots", "Hotel")
COLORS = ("amber", "circuit", "optic", "arctic", "mint", "optic", "circuit", "sunset")


def tower(index):
    glow = ("circuit", "optic", "arctic")[index]
    width = 612 - 56 * index
    block("midnight", 0, 0, 0, width, width, 2700, 16)
    for side in (-1, 1):
        for i in range(3):
            block("steel", side * (width / 2 + 7), (i - 1) * 195, 0, 18, 29, 2630, 4)
        block(glow, side * (width / 2 + 18), -195, 1590, 12, 13, 967)
        block("steel", 0, side * (width / 2 + 6), 0, 29, 16, 2680, 4)
        for level in range(21):
            z = 346 + 108 * level
            for j in range(-3, 4):
                mat = R.choice(["glass", "glass", glow, "light", "arctic", "glass"])
                block(mat, side * (width / 2 + 2), 62 * j, z, 5, 40, 52, shade=R.uniform(0.27, 0.72))
                block(mat, 62 * j, side * (width / 2 + 2), z, 40, 5, 52, shade=R.uniform(0.21, 0.60))
    for level in range(5):
        block("steel", 0, 0, 502 * level + 476, width + 47, width + 47, 57, 10)
    block(glow, 0, 0, 2618, width + 7, width + 7, 14)
    block("midnight", 0, 0, 2700, width * 0.72, width * 0.8, 162, 19)
    for i in range(index + 1):
        p = (35, i * 85 - 95)
        h = 2980 + R.randint(30, 255)
        rod("steel", (*p, 2862), (*p, h), 10, 4)
        rod("optic", (*p, h), (*p, h + 21), 9)


def portal():
    for s in (-1, 1):
        y = s * 300
        block("midnight", 0, y, 0, 254, 184, 615, 24)
        block("steel", 0, y, 0, 277, 210, 126, 15)
        block("steel", 0, y, 571, 262, 193, 66, 12)
        block("midnight", 0, y, 625, 176, 124, 108, 12)
        for i in range(2):
            block("circuit", 129, y + 54 * (-1) ** i, 115, 7, 12, 419)
            block("steel", 0, y + 49 * (-1) ** i, 711, 18, 12, 105 - i * 48)
        for i in range(5):
            block("amber", 131, y, 173 + i * 28, 9, 63, 9)
        for z in (366, 509):
            rod("brass", (23, y, z), (12, s * 139, z + (430 - z) * 0.33), 18)
        for i in range(17):
            a, b = ((i + 1.5) * tau / 40, (i + 2.5) * tau / 40)
            rod("circuit", (18, s * 161 * sin(a), 436 + 161 * cos(a)), (18, s * 161 * sin(b), 436 + 161 * cos(b)), 12)
    block("steel", 0, 0, 0, 340, 608, 19, 5)
    for x in (126, 58, -10):
        block("circuit", x, 0, 19, 12, 390, 2)
    a, b, c, d, e, f = (-55, 646), (78, 409), (10, 409), (55, 226), (-78, 467), (-10, 467)
    for triangle in ((a, b, f), (f, b, c), (f, c, e), (e, c, d)):
        points = [(44, y, z) for y, z in triangle]
        face(points, "amber")
        face(points[::-1], "amber")


def podium():
    lathe("midnight", 0, 0, [(-60, 925), (-3, 925)], 96)
    for i, mat in enumerate(("steel", "glass", "midnight", "steel", "glass")):
        band(112 + 127 * i, 238 + 127 * i, -1, mat, 8 + 8 * i, 0.5, relief=1)
    for r, w, mat in [(169, 8, "circuit"), (640, 6, "circuit"), (747, 24, "brass"), (772, 77, "midnight"), (853, 11, "circuit"), (865, 54, "steel")]:
        band(r, r + w, 0, mat, 64, joint=0.001)
    band(795, 816, 0.5, "circuit", 32, joint=0.018)
    for i in range(16):
        theta = i * tau / 16
        for r, length in ((380, 178), (556, 64)):
            block("brass", r * cos(theta), r * sin(theta), -1, length, 11, 1.8, angle=theta)


def floor():
    block("midnight", 0, 0, -110, 1200, 1200, 95)
    for i in range(4):
        for j in range(4):
            x, y = 300 * i - 450, 300 * j - 450
            block("deck", x, y, -27, 298, 298, 27, 3, R.uniform(0.8, 1.12))
            for s in (-1, 1):
                block("steel", x + s * 127, y + s * 113, 0, 9, 35, 0.4)
    for s in (-1, 1):
        for j in range(5):
            block("strip", s * 575, j * 42 - 85, 0, 9, 23, 0.5)


def rail():
    block("steel", 0, 0, 0, 48, 600, 42, 6)
    block("steel", 0, 0, 111, 32, 600, 17, 4)
    block("circuit", 0, 0, 128, 10, 570, 3)
    for i in range(4):
        block("midnight", 0, i * 150 - 225, 40, 29, 20, 74)
        block("amber", 0, i * 150 - 225, 126, 24, 31, 9)


def service_pillar():
    lathe("steel", 0, 0, [(0, 71), (24, 64), (47, 40), (121, 40), (130, 52), (160, 52), (176, 25)], 8)
    for z in (27, 93, 147):
        lathe("circuit", 0, 0, [(z, 54), (z + 9, 54)], 8)
    lathe("light", 0, 0, [(169, 32), (196, 26)], 8)


def canopy():
    block("steel", 285, 0, 293, 212, 566, 35, 8)
    for sign in (-1, 1):
        block("brass", 324, sign * 251, 0, 13, 13, 295)
        block("light", 324, sign * 251, 165, 18, 18, 76)
    for i in range(7):
        block("midnight", 282, i * 77 - 231, 327, 198, 70, 11, 3)
    block("light", 391, 0, 297, 7, 508, 9)


def shop(index):
    glow = COLORS[index]
    w = 482
    h = (515, 432, 428, 450, 436, 424, 398, 462)[index]
    x = 4 if index != 7 else -118
    block("midnight", x, 0, 0, 432, w, h, 13)
    block("steel", x, 0, 0, 455, w + 30, 47, 7)
    block("glass", x + 217, 0, 48, 20, 384, h - 62)
    for s in (-1, 1):
        for mat, y, span in (("steel", 217, 53), (glow, 206, 13)):
            block(mat, x + (238 if mat == glow else 223), s * y, 32, 21, span, h - 45, 4)
        for j in range(4):
            block("steel", x + 224, 52 * s + s * j * 40, 34, 11, 6, 262)
        block("amber", x + 231, 118 * s, 231, 7, 124, 7)
        for j in range(6):
            block("steel", x - 104 + 42 * j, s * 242, 64, 27, 21, h - 94, 4)
    block("steel", x, 0, h - 25, 466, w + 22, 29, 10)
    block(glow, x, 0, h - 35, 462, w + 18, 9)
    for i in range(7):
        block("steel", x + 233, i * 56 - 168, h - 82, 8, 38, 22, 3)
    if index in (2, 4):
        lathe("steel", x, 0, [(h, 190), (h + 28, 182), (h + 50, 144)], 12)
        lathe(glow, x, 0, [(h + 50, 143), (h + 62, 136)], 12)
        lathe("glass", x, 0, [(h + 62, 136), (h + 90, 112), (h + 112, 55)], 12)
        if index == 2:
            lathe("optic", x, 0, [(h + 116, 7), (h + 198, 69), (h + 225, 38)], 6)
            lathe("light", x, 0, [(h + 192, 70), (h + 201, 70)], 6)
        else:
            for j in (-1, 1):
                lathe("steel", x - 111, 184 * j, [(h, 42), (h + 138, 42), (h + 145, 33)], 8)
                lathe("mint", x - 111, 184 * j, [(h + 33, 44), (h + 113, 44)], 8)
    else:
        block("steel", x - 44, 0, h, 281, 378, 48, 7)
        for j in range(6):
            block("glass", x - 44, 56 * j - 140, h + 48, 239, 33, 7, 2)
        for s in (-1, 1):
            block(glow, x - 44, 182 * s, h + 48, 235, 10, 4)
        if index == 0:
            for j in range(2):
                z = h + 191 - j * 58
                lathe("steel", x - 55, 121 - j * 99, [(h, 46), (z, 42)], 8)
                lathe("amber", x - 55, 121 - j * 99, [(z - 32, 44), (z - 20, 44)], 8)
        if index == 3:
            for s in (-1, 1):
                block("steel", x, s * 191, h, 360, 90, 114, 14)
                block(glow, x, s * 191, h + 114, 262, 15, 4)
        if index == 1:
            for s in (-1, 1):
                rod("steel", (x, s * 133, h + 99), (x + 45, s * 133, h + 99), 94, 84, 10)
                wheel(glow, x + 49, s * 133, h + 99, 59, 9, 10)
                rod("brass", (x + 47, s * 133, h + 99), (x + 58, s * 133, h + 99), 32, 24, 8)
        if index == 5:
            for j in range(3):
                y = (j - 1) * 124
                rod("steel", (x - 180, y, h + 132), (x + 118, y, h + 74), 52, 41, 8)
                rod(glow, (x - 83, y, h + 113), (x - 48, y, h + 106), 52, 51, 8)
                wheel(glow, x + 120, y, h + 74, 30, 7, 8)
        if index == 6:
            for s in (-1, 1):
                for j in range(3):
                    p = (x + 119 - j * 96, s * 144, h + 50)
                    q = (p[0] - 73, s * 212, h + 101 + 41 * j)
                    rod("steel", p, q, 37, 14, 4)
                    rod(glow, (p[0] + 25, p[1], p[2]), (q[0] + 11, q[1], q[2]), 12, 6, 4)
    if index == 7:
        block(glow, x - 44, 0, h + 55, 285, 382, 8, 3)
        block("steel", x - 44, 0, h + 63, 255, 350, 15, 5)
        block("steel", 134, 0, 265, 166, 471, 27, 6)
        block(glow, 218, 0, 269, 9, 441, 12)
        wheel("sunset", 122, 0, 373, 62, 9)
        for j in range(3):
            block("light", 122, 0, 350 + j * 23, 12, 65 + 20 * j, 8)
    else:
        block(glow, 374, 0, 329, 13, 531, 11)
        block("midnight", 254, 0, 345, 51, 179, 113, 6)
        for s in (-1, 1):
            block(glow, 282, 85 * s, 347, 6, 6, 100)


def transit():
    block("steel", 0, 0, 0, 264, 4700, 102, 8)
    for s in (-1, 1):
        block("circuit", s * 131, 0, 54, 12, 4690, 15)
        for i in range(4):
            block("midnight", 0, 580 * s + i * 450 * s, -773, 190, 122, 776)
    for i in range(3):
        y = i * 521 - 1540
        block("steel", 0, y, 113, 190, 506, 174, 18)
        block("optic", 0, y, 147, 194, 490, 12)
        block("midnight", 0, y, 287, 121, 315, 13, 6)
        if i == 0:
            block("glass", 0, y - 252, 195, 165, 15, 61)
            for s in (-1, 1):
                block("light", s * 59, y - 252, 153, 31, 12, 17)
        for j in range(6):
            block("light", 95, y + 74 * j - 185, 196, 8, 63, 58)


def generate():
    kit.WORK.mkdir(parents=True, exist_ok=True)
    kit.PALETTE.update({
        "midnight": ("19223d", 0.46, 0.35), "steel": ("556984", 0.53, 0.38), "glass": ("18315b", 0.19, 0.20),
        "deck": ("4a5572", 0.41, 0.27), "arctic": ("809aff", 0.1, 0.25, 0.79), "mint": ("3effb7", 0.12, 0.23, 0.78),
        "strip": ("4bacbd", 0.25, 0.4, 0.32), "sunset": ("ff6651", 0.16, 0.3, 0.86),
    })
    R.seed("Cyberpunk")
    for name, build in (("Gate", portal), ("Pad", podium), ("Deck", floor), ("Rail", rail), ("Beacon", service_pillar), ("Canopy", canopy), ("Metro", transit)):
        build()
        yield save("Neon" + name)
    for i in range(3):
        tower(i)
        yield save("NeonTower" + str(i))
    for i, name in enumerate(SHOPS):
        shop(i)
        yield save("Neon" + name)
