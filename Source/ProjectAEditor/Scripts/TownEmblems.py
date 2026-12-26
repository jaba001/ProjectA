import itertools
from math import cos, sin, tau


# Local heraldry in front view. Convert the raised engraving to a horizontal disc facing the combat camera.
# 문장 도안은 정면 기준이며 전투 카메라를 향하는 수평 원판에 양각으로 올린다.
def engrave(key, mesh):
    ink = "gold"
    line = "cream"
    dark = "iron"
    layer = 0

    def polygon(points, mat=ink):
        nonlocal layer
        layer += 0.006
        area = sum(points[i - 1][0] * p[1] - points[i - 1][1] * p[0] for i, p in enumerate(points))
        mesh.face([(-y, x, layer) for x, y in points[:: 1 if area > 0 else -1]], mat)

    def disk(x, y, r, mat=ink, n=24):
        polygon([(x + r * cos(i * tau / n), y + r * sin(i * tau / n)) for i in range(n)], mat)

    def path(points, w=6, mat=ink):
        for (x, y), (u, v) in itertools.pairwise(points):
            length = ((u - x) ** 2 + (v - y) ** 2) ** 0.5
            a, b = w * (v - y) / length, w * (x - u) / length
            polygon([(x + a, y + b), (u + a, v + b), (u - a, v - b), (x - a, y - b)], mat)
        for x, y in points:
            disk(x, y, w, mat, 8)

    def diamond(x, y, w, h, mat=ink):
        polygon([(x - w, y), (x, y - h), (x + w, y), (x, y + h)], mat)

    def arc(r, start, end, x=0, y=0, w=6, mat=ink):
        path([(x + r * cos(tau * (start + (end - start) * i / 16)), y + r * sin(tau * (start + (end - start) * i / 16))) for i in range(17)], w, mat)

    def wave(y):
        path([(-67, y), (-45, y - 10), (-22, y), (0, y - 10), (22, y), (45, y - 10), (67, y)], 4, line)

    disk(0, 0, 118, "brass", 48)
    disk(0, 0, 113, dark, 48)
    disk(0, 0, 104, "brass", 48)
    disk(0, 0, 101, dark, 48)
    if key == "WheatField":
        path([(0, -42), (0, 81)], 4)
        diamond(0, -61, 14, 26)
        for s in (-1, 1):
            for i in range(4):
                y = i * 28 - 28
                polygon([(s * 6, y + 12), (s * 16, y - 13), (s * 48, y - 25), (s * 40, y - 2)])
    elif key == "HotSpring":
        wave(38)
        wave(60)
        for x in (-43, 0, 43):
            path([(x + 10, 10), (x - 4, -11), (x + 6, -34), (x, -57)], 6)
    elif key == "Lava":
        for s in (-1, 1):
            polygon([(0, -87), (s * 57, -9), (s * 49, 35), (0, 80)])
        diamond(0, 21, 32, 51, dark)
        diamond(0, 37, 17, 29, "amber")
    elif key == "KnightFortress":
        polygon([(-64, -58), (0, -73), (64, -58), (51, 27), (0, 82), (-51, 27)])
        polygon([(-49, -46), (0, -59), (49, -46), (38, 23), (0, 62), (-38, 23)], "wine")
        path([(0, -38), (0, 40)], 7, line)
        path([(-30, -12), (30, -12)], 7, line)
    elif key == "MagicSchool":
        for s in (-1, 1):
            polygon([(s * 5, -18), (s * 72, -48), (s * 72, 32), (s * 5, 64)])
            for y in (0, 23):
                path([(s * 17, y), (s * 59, y - 18)], 4, dark)
        diamond(0, -55, 15, 28, "aether")
    elif key in ("Moonlight", "Witch", "Vampire"):
        if key == "Moonlight":
            disk(-9, 0, 75, line)
            disk(18, -21, 64, dark)
            diamond(44, -5, 19, 33, "aether")
        if key == "Vampire":
            for s in (-1, 1):
                polygon([(0, 0), (s * 48, -43), (s * 82, -46), (s * 51, 26), (0, 54)], "ruby")
                disk(s * 36, 49, 25, dark)
                polygon([(s * 3, 0), (s * 19, -39), (s * 19, 0)])
                path([(s * 5, 0), (s * 49, -40), (s * 81, -46)], 4)
            diamond(0, 15, 15, 55)
        if key == "Witch":
            polygon([(-71, 42), (61, 42), (4, -81), (-25, -52)])
            path([(-74, 44), (73, 44)], 8, line)
            path([(-43, 20), (42, 20)], 9, dark)
            diamond(1, 18, 15, 20, "lilac")
    elif key in ("Skeleton", "DragonBones"):
        disk(0, -14, 58, line)
        polygon([(-34, 10), (34, 10), (27, 64), (-27, 64)], line)
        for s in (-1, 1):
            disk(23 * s, -13, 15, dark)
            path([(s * 10, 47), (s * 10, 68)], 3, dark)
            if key == "DragonBones":
                polygon([(38 * s, -42), (66 * s, -64), (56 * s, -11)], ink)
                polygon([(40 * s, 4), (78 * s, -14), (35 * s, 38)], ink)
        diamond(0, 15, 8, 12, dark)
    elif key == "Spider":
        disk(0, 17, 34, "ruby")
        disk(0, -26, 19)
        for s in (-1, 1):
            for j in range(4):
                path([(s * 12, -17 + j * 13), (s * 51, -45 + 30 * j), (s * (56 if j in (0, 3) else 86), -68 + j * 45)], 4)
    elif key in ("Crystal", "Glacier", "SaltLake"):
        if key == "Crystal":
            diamond(0, 0, 53, 85, "lilac")
            diamond(0, 0, 32, 68, dark)
            diamond(0, 0, 19, 44, line)
        if key == "Glacier":
            for i in range(6):
                a = tau * i / 6
                path([(0, 0), (80 * cos(a), 80 * sin(a))], 5, line)
                for s in (-1, 1):
                    path([(36 * cos(a), 36 * sin(a)), (70 * cos(a + s * 0.35), 70 * sin(a + s * 0.35))], 4, "aether")
        if key == "SaltLake":
            for s in (-1, 1):
                diamond(41 * s, -6, 16, 27, line)
            diamond(0, -27, 21, 54, "aether")
            wave(48)
    elif key == "SkyIsland":
        for s in (-1, 1):
            for i in range(3):
                polygon([(s * 16, 32 * i - 15), (s * (74 - 9 * i), 18 * i - 56), (s * (66 - 14 * i), 25 * i - 20), (s * 16, 32 * i + 5)], line)
        diamond(0, 2, 17, 79, "aether")
    elif key == "Mushroom":
        disk(0, 0, 72, "ruby")
        polygon([(-79, 7), (79, 7), (66, 79), (-66, 79)], dark)
        path([(-72, 4), (72, 4)], 6)
        polygon([(-14, 9), (14, 9), (27, 66), (-27, 66)], line)
        for x, y in [(-42, -16), (0, -44), (35, -24)]:
            disk(x, y, 10, line)
    elif key in ("CherryBlossom", "Bamboo"):
        if key == "CherryBlossom":
            for i in range(5):
                a = tau * i / 5
                disk(49 * sin(a), -49 * cos(a), 30, "ruby")
                disk(49 * sin(a), -49 * cos(a), 18, line)
            disk(0, 0, 21)
        else:
            for i in range(-1, 2):
                path([(-10 + i * 12, 24 + i * 53), (0 + i * 12, -20 + i * 53)], 8, "jade")
            for s in (-1, 1):
                polygon([(s * 5, 0), (s * 37, -37), (s * 73, -39), (s * 48, -14)])
    elif key in ("DesertOasis", "WaterCity", "PirateHarbor"):
        if key == "DesertOasis":
            disk(0, -20, 37, "amber")
            for i in range(7):
                a = tau * i / 12
                path([(49 * cos(a), -20 - 49 * sin(a)), (64 * cos(a), -20 - 64 * sin(a))], 4)
        elif key == "WaterCity":
            polygon([(-61, 7), (65, 7), (38, 28), (-40, 28)])
            polygon([(-48, -7), (1, -73), (1, -7)], line)
            polygon([(12, -7), (12, -61), (43, -7)], "sea")
        else:
            arc(19, 0, 1, 0, -55)
            path([(0, -35), (0, 29)], 7)
            path([(-36, -22), (36, -22)], 5)
            arc(58, 0.04, 0.46, 0, -27)
        wave(53)
    elif key == "Cat":
        for s in (-1, 1):
            disk(22 * s, -47, 17)
            disk(59 * s, -16, 15)
            disk(23 * s, 37, 26, line)
        disk(0, 21, 31, line)
    elif key in ("Caravan", "GoblinJunk", "DwarfMine"):
        if key == "DwarfMine":
            for s in (-1, 1):
                path([(s * 49, 57), (-s * 44, -54)], 8, "umber")
                path([(s * 6, -74), (s * 40, -44), (s * 62, -4)], 9, line)
        else:
            n = 8 if key == "Caravan" else 11
            for i in range(n):
                a = tau * i / n
                path([(0, 0), (82 * cos(a), 82 * sin(a))], 5 if n == 8 else 12)
            disk(0, 0, 70)
            disk(0, 0, 58, dark)
            if n == 8:
                for i in range(8):
                    path([(0, 0), (62 * cos(tau * i / 8), 62 * sin(tau * i / 8))], 4, line)
            disk(0, 0, 26)
    elif key == "TreasureChest":
        polygon([(-74, -23), (-45, -56), (45, -56), (74, -23), (0, 69)])
        path([(-68, -21), (68, -21)], 4, dark)
        path([(-29, -54), (0, 64), (29, -54)], 4, dark)
    elif key == "OrcTribe":
        for s in (-1, 1):
            polygon([(s * 18, 58), (s * 61, 33), (s * 72, -18), (s * 54, -61), (s * 41, 3), (s * 16, 20)], line)
        diamond(0, -18, 22, 60, "ruby")
    elif key == "Giant":
        polygon([(-51, -32), (-14, -63), (24, -26), (19, 64), (-42, 64)])
        for i in range(4):
            disk(14 + i * 13, -50 + 13 * i, 10)
    elif key == "Festival":
        for i in range(12):
            a = tau * i / 12
            path([(28 * cos(a), 28 * sin(a)), (63 * cos(a), 63 * sin(a))], 4, "ruby" if i % 2 else ink)
            disk(79 * cos(a), 79 * sin(a), 6, line)
        disk(0, 0, 19, "amber")
    elif key == "Clockwork":
        arc(74, 0, 1, w=5)
        path([(-42, -27), (0, 0), (41, -53)], 7, line)
        for i in range(12):
            disk(84 * cos(tau * i / 12), 84 * sin(tau * i / 12), 6)
    elif key == "TurtleShell":
        disk(0, -64, 18)
        for s in (-1, 1):
            for t in (-1, 1):
                diamond(60 * s, 41 * t, 17, 24)
        disk(0, 6, 51, ink, 6)
        disk(0, 6, 38, dark, 6)
        disk(0, 6, 24, "sea", 6)
    elif key == "WorldTree":
        path([(0, -23), (0, 51)], 10)
        for s in (-1, 1):
            path([(0, 26), (37 * s, -15), (58 * s, -25)], 6)
            path([(0, 39), (44 * s, 67)], 6)
            diamond(46 * s, -39, 21, 28, "fern")
        diamond(0, -48, 22, 42)
    elif key == "PopupBook":
        for s in (-1, 1):
            polygon([(s * 4, -34), (s * 68, -61), (s * 68, 35), (s * 4, 57)], line)
            path([(0, 71), (79 * s, 43), (79 * s, -35)], 4)
            for j in range(3):
                path([(18 * s, j * 20 - 21), (55 * s, j * 20 - 35)], 3, dark)
    elif key == "ThiefAlley":
        disk(0, -21, 56)
        disk(0, -21, 31, dark)
        polygon([(-12, -8), (12, -8), (27, 68), (-27, 68)], dark)
        path([(-43, 58), (-66, 0), (0, -83), (66, 0), (43, 58)], 5, "copper")
    elif key == "Abyss":
        for s in (-1, 1):
            path([(-78, 0), (-42, 34 * s), (0, 51 * s), (42, s * 34), (78, 0)])
        diamond(0, 0, 26, 43, "lilac")
        diamond(0, 0, 9, 29, dark)
    elif key == "Capital":
        for i in range(5):
            x = 31 * (i - 2)
            polygon([(x * 0.65 - 16, 22), (x, -66 + (i % 2) * 34), (x * 0.65 + 16, 22)])
            disk(x, -66 + (i % 2) * 34, 7, line)
        path([(-53, 38), (53, 38)], 9)
        diamond(0, 25, 13, 24, "ruby")
    elif key == "Colosseum":
        arc(76, 0.5, 1, y=5, w=9)
        path([(-77, 47), (-77, 3), (77, 3), (77, 47)], 7)
        for x in (-29, 29):
            path([(x, 2), (x, 47)], 8)
        path([(-62, 56), (62, 56)], 5)
    elif key == "Circus":
        for i in range(8):
            a = i * tau / 8
            polygon([(0, 0), (37 * cos(a - 0.41), 37 * sin(a - 0.41)), (86 * cos(a), 86 * sin(a)), (37 * cos(a + 0.41), 37 * sin(a + 0.41))], ink if i % 2 else line)
        disk(0, 0, 21, "ruby")
    elif key == "Sanctuary":
        arc(30, 0, 1, y=-32, w=6)
        diamond(0, 24, 14, 52, line)
        for s in (-1, 1):
            for j in range(3):
                path([(23 * s, 9 + j * 16), (s * (81 - j * 14), -26 + j * 32)], 6)
    elif key == "MageTower":
        diamond(0, -51, 19, 36, "lilac")
        for s in (-1, 1):
            path([(s * 47, -14), (s * 25, 13), (s * 37, 59)], 7)
        path([(-48, 62), (48, 62)])
        path([(-41, -10), (41, -10)])
    elif key == "Cyberpunk":
        for s in (-1, 1):
            path([(0, 48 * s), (0, 80 * s)], 4, "circuit")
            disk(0, 80 * s, 9, "circuit", 8)
            path([(49 * s, 0), (81 * s, 0)], 4, "circuit")
            disk(81 * s, 0, 9, "circuit", 8)
            for t in (-1, 1):
                path([(36 * s, 25 * t), (54 * s, 25 * t), (70 * s, 41 * t)], 4, "circuit")
                disk(70 * s, 41 * t, 9, "circuit", 8)
        disk(0, 0, 58, "circuit", 8)
        disk(0, 0, 46, dark, 8)
        disk(0, 0, 32, "optic")
        disk(0, 0, 15, "coal")
        disk(11, 12, 8, "snow")
    elif key == "WhiteOrbit":
        disk(0, 0, 48, line)
        disk(0, 0, 41, "optic")
        disk(-13, 15, 11, "snow")
        path([(79 * cos(a) - 12 * sin(a), 35 * cos(a) + 29 * sin(a)) for a in (tau * i / 40 for i in range(41))], 5)
        diamond(41, 63, 10, 19, line)
        disk(-73, -43, 10, line)
    elif key == "Atlantis":
        path([(0, -70), (0, 80)], 6)
        path([(-42, -44), (-42, -16), (-22, 2), (22, 2), (42, -16), (42, -44)], 6)
        for x, y in ((-42, -58), (0, -78), (42, -58)):
            diamond(x, y, 11, 18, line)
        wave(44)
        wave(62)
    elif key == "Outlaw":
        points = [(82 * sin(tau * i / 10) * (1 if i % 2 == 0 else 0.42), -82 * cos(tau * i / 10) * (1 if i % 2 == 0 else 0.42)) for i in range(10)]
        for i in range(0, 10, 2):
            polygon([(0, 0), points[i - 1], points[i]])
            polygon([(0, 0), points[i], points[i + 1]])
            disk(points[i][0], points[i][1], 9, line)
        disk(0, 0, 23, dark)
        disk(0, 0, 16, line)
    elif key == "Steam":
        polygon([(-74, 62), (74, 62), (74, 18), (-74, 18)])
        for x, top in ((-50, -34), (-8, -62), (34, -20)):
            polygon([(x - 13, 18), (x + 13, 18), (x + 9, top), (x - 9, top)], line)
            path([(x, top - 12), (x + 16, top - 22), (x + 34, top - 18)], 6, "ash")
        for x in (-44, 0, 44):
            diamond(x, 41, 12, 13, "amber")
    else:
        raise KeyError(key)
