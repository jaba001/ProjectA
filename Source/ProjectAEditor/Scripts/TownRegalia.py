from math import cos, sin, tau

import TownArchitecture as kit
from TownArchitecture import rod, solid
from TownCraft import gear, jewel, leaf, orb, pigments
from TownWardrobe import circlet, clasp, diadem, mantle, plume, robe, velvet, workcap


def headdress(name):
    if name == "Horologist":
        velvet("patina", [(0, 19, 0), (1.5, 19, 0), (1.8, 12, 0), (19, 14, 0)])
        circlet("brass", 1, 13.6, 2, 4)
        circlet("gold", 18, 14.3, 2, 1.5)
        gear(13, 0, 10, 8, 12)
    elif name == "Laurel":
        circlet("moss", -1, 12, 2, 3)
        for j in range(14):
            a = j * tau / 14
            leaf((11 * cos(a), 10 * sin(a), 1), (17 * cos(a + 0.68), 15 * sin(a + 0.68), 9 + j % 2 * 3), 3.3, "fern" if j % 2 else "kelp")
        clasp(13, 0, 2, "honey")
    elif name == "Folio":
        vertices = [(-14, -16, 0), (-14, 16, 0), (-14, 0, 21)]
        solid(vertices, [(14, y, z) for _, y, z in vertices], "paper")
        for s in (-1, 1):
            flap = [(14, 0, 1), (14, 16 * s, 1), (14, 16 * s, 14)]
            solid(flap, [(15, y, z) for _, y, z in flap], "wine")
            rod("ink", (15, 0, 21), (15, 17 * s, 0), 0.66)
        clasp(15, 0, 4, "ruby")
    elif name == "Rook":
        workcap("coal", "Plume")
        for s in (-1, 1):
            rod("iron", (9, 8 * s, 1), (13, 14 * s, 13), 5, 0.5)
            rod("wine", (12, 7 * s, -1), (14, 1 * s, -3), 2)
    elif name == "Oracle":
        diadem("obsidian", "amethyst", "Thorn")
        for i in range(7):
            y = (i - 3) * 3
            rod("brass", (13, y, 1), (14, y, -9 + abs(y) / 2), 0.31)
            jewel("lilac", 14, y, -9 + abs(y) / 2, 0.79, 1.53)
    elif name == "Regent":
        velvet("wine", [(0, 13, 0), (10, 14, 0), (14, 8, 0), (16, 2, 0)])
        circlet("gold", -1, 14, 2.4, 5.2)
        for j in range(8):
            a = j * tau / 8
            rod("gold", (14 * cos(a), 12 * sin(a), 3), (0, 0, 17), 1.2)
            orb("ruby", 14 * cos(a), 12.5 * sin(a), 1.5, 1.75, 1.7, 1.86, 6)
        jewel("honey", 0, 0, 19, 3, 5)
    elif name == "Champion":
        velvet("brass", [(-2, 13, 0), (4, 13, 0), (10, 9, 0), (12, 2, 0)])
        for i in range(15):
            a = i * tau / 31 + 0.26
            rod("ruby", (11 * cos(a), 0, 10 * sin(a)), (25 * cos(a), 0, 27 * sin(a) - 3), 1.68, 3.46)
        for s in (-1, 1):
            rod("gold", (1, 10 * s, 2), (5, 11 * s, -14), 4, 2.4, 6)
        clasp(13, 0, 1, "amber")
    elif name == "Jester":
        velvet("plum", [(0, 13, 0), (7, 11, 0), (11, 5, 0)])
        for i, mat in enumerate(("ruby", "indigo", "reed")):
            a = (i + 0.47) * tau / 3
            p = (12 * cos(a), 15 * sin(a), 19)
            q = (19 * cos(a), 25 * sin(a), 9)
            rod(mat, (0, 0, 2), p, 8, 4.1)
            rod(mat, p, q, 4.6, 0.69)
            orb("honey", *q, 2.73, 2.73, 2.73, 8)
        circlet("gold", 0, 13.5, 1, 2)
    elif name == "Pontiff":
        velvet("ivory", [(0, 12, 0), (17, 13, 0), (29, 1, 0)])
        circlet("gold", -0.5, 12.63, 1.8, 3)
        rod("gold", (13, 0, 0), (14, 0, 17), 1.6)
        rod("gold", (14, 0, 17), (0, 0, 29), 1.6)
        clasp(14, 0, 10, "aether", 4.5)
    elif name == "Astral":
        velvet("iris", [(0, 24, 0), (1.7, 24, 0), (2, 14, 0), (16, 11, 0), (26, 2, 0)])
        for j in range(3):
            circlet("gold", 3 + 6 * j, 14 - j * 0.98, 2, 1.25)
        jewel("lilac", 0, 0, 34, 5, 9)
        clasp(14, 0, 7, "aether")
    elif name == "Ringmaster":
        velvet("coal", [(0, 19, 0), (1, 19, 0), (2, 12, 0), (20, 15, 0)])
        circlet("ruby", 3, 13.38, 2, 5)
        circlet("gold", 8, 13.75, 1.5, 1)
        plume("ruby")
        clasp(13, 0, 5, "honey")
    else:
        raise KeyError(name)


def generate():
    kit.WORK.mkdir(exist_ok=True, parents=True)
    pigments()
    result = []
    for name in ("Horologist", "Laurel", "Folio", "Rook", "Oracle", "Regent", "Champion", "Jester", "Pontiff", "Astral", "Ringmaster"):
        headdress(name)
        result.append(kit.save("Hat" + name))
    for name, cloth, lining, gem in [("Royal", "sapphire", "wine", "ruby"), ("Chapel", "ivory", "sea", "aether"), ("Void", "aubergine", "obsidian", "lilac"), ("Leaf", "paper", "wine", "honey")]:
        robe(cloth, lining, gem)
        result.append(kit.save("Robe" + name))
        mantle(cloth, gem)
        result.append(kit.save("Mantle" + name))
    return result
