from math import cos, radians, sin

import unreal

import CrimsonAbbey as abbey
import TownSetPieces as pieces
import TownThemeLib as L

ROOTS = ("/Game/Dungeon_Modular_V1", "/Game/DeepElderCaves/Meshes")
FOUND = {}


def part(name):
    # The pack sorts its meshes into many folders, so look each one up by name once.
    # 팩의 메시가 여러 폴더에 나뉘어 있어 이름으로 한 번만 찾는다.
    if not FOUND:
        for root in ROOTS:
            for path in L.ASSETS.list_assets(root, recursive=True):
                path = path.split(".")[0]
                FOUND.setdefault((root, path.rsplit("/", 1)[1]), path)
    return L.require(FOUND.get((ROOTS[0], "SM_" + name)), name)


def skull(index):
    part("Wall_Stone_01_Sml")
    return L.require(FOUND.get((ROOTS[1], f"SM_Skeleton_Skull_0{index}")), "skull")


TREES = abbey.TREES
ROCKS = abbey.ROCKS
GRASS = abbey.GRASS
TOMBS = abbey.TOMBS
CANDLES = abbey.CANDLES
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
FOG = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"

# Pale overcast light flattens the stone while braziers mark the open crypts.
# 창백한 흐린 빛 아래 화로가 문을 연 납골당을 표시한다.
LOOK = {"sky": (6.4, (232, 230, 210), (0.52, 0.56, 0.54), -42, -56), "exposure": 0.92, "saturation": 0.74}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = abbey.COUNTER
CRATES = abbey.CRATES
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 190, 122)), (300, -150, 236, 20, 420, (255, 206, 152)))

# Wall height and crown of each slot; the last entry is the inn.
# 슬롯마다 벽 높이와 지붕을 정하며 마지막은 여관이다.
FRONTS = (("vault", 362), ("terrace", 384), ("vault", 350), ("tomb", 370), ("terrace", 372), ("vault", 366), ("tomb", 358), ("vault", 356))
CROWNS = {"vault": 172, "terrace": 126, "tomb": 150}


def half(slot):
    crown, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[crown]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    crown, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 208), 250
    tall = (height + 14) / 400
    slab, wall = part("Floor_Flagstone_01"), part("Wall_Stone_01_Sml")
    # Burial niches line both flanks and a timber door fills the arch.
    # 양 옆면에는 유골 벽감이 있고 아치에는 나무 문을 단다.
    b.part(part("Wall_Doorway_Smooth_01"), depth, 0, -14, (1, 2 * width / 400, tall), 0)
    b.part(part("Door_01"), depth - 12, 0, -10, (1, 1.62, 1.0), 0)
    b.part(part("Doorway_Smooth_01"), depth + 6, 0, -14, (0.8, 1.16, 0.96), 0)
    b.part(wall, -depth, 0, -14, (1, 2 * width / 400, tall), 180)
    for s in (-1, 1):
        b.part(part("Wall_Stone_Crypt_01_Sml"), 0, s * (width - 54), -14, (1, 2 * depth / 400, tall), 90 * s)
        b.part(part("Skeleton_Pose_0" + ("1" if s > 0 else "2")), -20, s * (width - 48), 34, (1, 1, 1), 0)
        b.part(skull(1 + (slot + (s > 0)) % 4), 60, s * (width - 44), height * 0.52, (1.4, 1.4, 1.4), 90 * s)
        for i in (-1, 1):
            b.part(part("Pillar_01_4H"), i * (depth - 6), s * (width - 6), -14, (0.52, 0.52, (height + 20) / 400))
        b.part(part("WallSconce_01"), depth + 4, s * 176, 164, (1, 1, 1), -90)
    b.part(slab, 0, 0, height - 8, ((2 * depth + 40) / 400, (2 * width + 40) / 400, 1.4))
    if crown == "vault":
        # A skull watches from the open end of the barrel vault.
        # 반원 지붕의 열린 끝에서 해골이 내려다본다.
        b.part(part("Ceiling_Arch_Brick_01_1Way_Sml"), 0, 0, height + 10, ((2 * depth - 20) / 400, (2 * width - 20) / 354, 0.86))
        b.part(wall, depth - 70, 0, height + 6, (1, 1.0, 0.34), 0)
        b.part(skull(1 + slot % 2), depth - 34, 0, height + 12, (5.2, 5.2, 5.2), 90)
    elif crown == "terrace":
        for s in (-1, 1):
            b.part(part("Railing_Stone_01"), 0, s * (width + 4), height + 14, ((2 * depth + 10) / 400, 1, 0.76), 0)
            b.part(part("Railing_Stone_01"), s * (depth + 4), 0, height + 14, ((2 * width + 10) / 400, 1, 0.76), 90)
            for i in (-1, 1):
                b.part(part("Railing_Stone_01_Post"), i * (depth + 4), s * (width + 4), height + 12, (0.9, 0.9, 0.68))
        b.part(part("StoneCoffin_01"), -30, 0, height + 14, (1.3, 1.3, 1.1), 90)
    else:
        b.part(part("Pillar_01_Base"), -20, 0, height + 10, (2.0, 2.6, 1.0))
        b.part(part("StoneCoffin_01"), -20, 0, height + 54, (1.5, 1.4, 1.3), 0)
        b.part(part("Skeleton_Pose_03"), 60, -96, height + 14, (1.1, 1.1, 1.1), 0)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(CANDLES[1], 236, -210, -12, (2.2, 2.2, 2.2))
        return b.actors
    # A stone canopy on square piers covers the counter.
    # 각진 돌기둥이 받치는 석조 처마가 계산대를 덮는다.
    b.part(slab, 326, 0, 256, (0.62, 1.32, 1.3))
    b.part(part("Trim_Smooth_01_Med"), 440, 0, 238, (0.7, 1.33, 1.2))
    for s in (-1, 1):
        b.part(part("Pillar_02"), 424, s * 236, -14, (0.62, 0.62, 0.70))
        b.part(CANDLES[(slot + (s > 0)) % 3], 276, s * 208, -12, (1.9, 1.9, 1.9))
        b.part(skull(1 + (slot * 2 + (s > 0)) % 4), 424, s * 176, 284, (1.7, 1.7, 1.7), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [part("Wall_Doorway_Smooth_01"), part("Wall_Stone_Crypt_01_Sml")])


def necropolis(x, y):
    # Graves climb the bowl around the crypt square.
    # 납골당 광장을 두른 분지 비탈까지 무덤이 이어진다.
    far = pieces.outside(x, y, 2150, 3200)
    return -34 + 5 * sin(x / 200) * sin(y / 230) + 620 * pieces.smooth(300, 4300, far) + pieces.smooth(60, 700, far) * 60 * sin(x / 510 + 0.8) * sin(y / 460)


def soil(x, y):
    return min(1, max(0, 0.5 + 0.34 * sin(x / 210 + 1.5 * sin(y / 260)) + 0.2 * sin(x / 87) * sin(y / 101)))


def prepare():
    material = pieces.surface("MI_SkeletonSoil", "Grass_Near_01", "Dirt_Near_01", (0.46, 0.46, 0.38), (0.58, 0.54, 0.50))
    pieces.heightfield("SkeletonBarrow", necropolis, soil, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(part("Doorway_Pillar_01_Lrg"), 0, 0, -30, (1.5, 1.42, 0.98), 0)
    b.part(skull(2), 30, 0, 700, (13, 13, 13), 90)
    for s in (-1, 1):
        b.part(part("Pillar_01_8H"), 0, s * 560, -30, (0.9, 0.9, 0.72))
        b.part(skull(3), 0, s * 560, 540, (5, 5, 5), 90)
        b.part(part("Skeleton_Pose_03"), 120, s * 420, -14, (1.5, 1.5, 1.5), 20 * s)
    return b.actors


def graves(d):
    rng = d.rng
    for s in (-1, 1):
        for i in range(6):
            y = 860 + 414 * i
            d.place(part("Wall_Iron_01"), 2010, s * y, 0, stretch=(1.4, 1, 0.52), z=-28, folder="Fences")
            d.place(part("Railing_Stone_01_Post"), 2010, s * (y - 207), 0, stretch=(1, 1, 1.2), z=-34, folder="Fences")
        for i in range(9):
            x = 1800 - 440 * i
            d.place(part("Wall_Iron_01"), x, s * 3140, 90, stretch=(1.4, 1, 0.52), z=-28, folder="Fences")
            d.place(part("Railing_Stone_01_Post"), x + 220, s * 3140, 0, stretch=(1, 1, 1.2), z=-34, folder="Fences")
        # An opened grave ringed with coffins fills each side court.
        # 양쪽 뜰에는 석관이 둘러싼 묘역이 있다.
        for i, (x, y, yaw) in enumerate(((-120, 1300, 0), (-120, 1560, 0), (-120, 1820, 0), (320, 1300, 180), (320, 1560, 180), (320, 1820, 180))):
            d.place(part("StoneCoffin_01"), x, s * y, yaw, 1.25, z=-18, folder="Coffins")
            if i % 2 == 0:
                d.place(part("Skeleton_Pose_0" + str(1 + i // 2)), x + 140, s * y, 90 * i, 1.15, z=-14, folder="Coffins")
        d.place(part("Pillar_01_Base"), 100, s * 1560, 0, 1.6, z=-18, folder="Coffins")
        d.place(skull(1), 100, s * 1560, 0, 9.0, z=52, folder="Coffins")
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(part("Brazier_01"), x, s * y, 0, 1.05, z=-14, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 84, 0.62)
            d.light(x, s * y, 170, 38, 640, (255, 178, 102))
        for i in range(26):
            x, y = (rng.randint(-1850, 1850), s * rng.randint(2860, 3070)) if i < 12 else ((1720, 1840)[i % 2] + rng.randint(-30, 30), s * (760 + 160 * (i - 12)))
            d.place(TOMBS[i % 8], x, y, 180 + rng.randint(-14, 14), height=rng.randint(96, 170), z=-34, folder="Graves")
        for i in range(8):
            d.place(TOMBS[(i * 3) % 8], -1720 - 90 * (i % 2), s * (780 + 250 * i), rng.randint(-14, 14), height=rng.randint(90, 150), z=-34, folder="Graves")
        for x, y in ((1660, 1540), (60, 2320), (-1640, 2500), (380, 2700)):
            d.place(part("Ruble_Pile_01"), x, s * y, rng.randrange(360), 1.5, z=-24, folder="Bones")
        for x, y, tall in ((1720, 2500, 900), (-1760, 1250, 640), (200, 2960, 760)):
            d.place(TREES[(x + y) % 3], x, s * y, rng.randrange(360), height=tall, z=-44, folder="Trees")
        d.t.fx(FOG, 1700, s * 3300, -140, 3.2)
    spots = [(x, y, necropolis(x, y) - 3, rng.randrange(360), rng.randint(24, 54)) for x, y in ((rng.randint(-2600, 3000), rng.choice((-1, 1)) * rng.randint(2900, 3900)) for _ in range(420))]
    pieces.planted(d, GRASS[0], spots, "Grass")


def catacombs(d):
    # Tiered catacomb walls close the valley and a colossal skull looms over the road.
    # 층층이 쌓인 카타콤 벽이 골짜기를 막고 거대한 해골이 길을 내려다본다.
    rng = d.rng
    crypt, slab = part("Wall_Stone_Crypt_01_Sml"), part("Floor_Flagstone_01")
    for level in range(3):
        radius = 3100 + 620 * level
        count = 9 + 2 * level
        for i in range(count):
            turn = -62 + 124 * i / (count - 1)
            if abs(turn) < 9:
                continue
            a = radians(turn)
            x, y = 300 + radius * cos(a), radius * 1.12 * sin(a)
            d.place(crypt, x, y, turn + 180, stretch=(1.5, 2.0, 1.5), z=-60 + 560 * level, folder="Catacombs")
            d.place(slab, x + 160 * cos(a), y + 160 * sin(a), turn, stretch=(1.6, 2.1, 3), z=520 + 560 * level, folder="Catacombs")
            if i % 2 == level % 2:
                d.place(part("Pillar_01_8H"), x - 90 * cos(a), y - 90 * sin(a), turn, stretch=(1.1, 1.1, 0.76), z=-60 + 560 * level, folder="Catacombs")
    d.place(skull(2), 4300, 0, 180, 84, z=120, folder="Catacombs")
    for s in (-1, 1):
        for i in range(44):
            x, y = (rng.randint(2300, 3000), s * rng.randint(420, 2200)) if i < 16 else (rng.randint(-2600, 1600), s * rng.randint(3400, 5000))
            d.place(TOMBS[i % 8], x, y, 180 + rng.randint(-20, 20), height=rng.randint(110, 240), z=necropolis(x, y) - 8, folder="Graves")
        for i in range(12):
            x, y = rng.randint(-2600, 2400), s * rng.randint(3500, 5200)
            d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(700, 1200), z=necropolis(x, y) - 40, folder="Trees")
    pieces.restyle_horizon(d, TREES, ROCKS, ((skull(1), 900), (part("Pillar_01_12H"), 1300), (skull(3), 760)), necropolis, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_SkeletonHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.46, 0.45, 0.40), 900, 0.9, 0.95), 60000, -220)
    d.place("SkeletonBarrow", 0, 0, 0, folder="Ground")
    slab = part("Floor_Flagstone_01")
    for i in range(-5, 5):
        for j in range(-1, 2):
            d.place(slab, i * 404 + 180, j * 404, 90 * ((i * 3 + j) % 4), stretch=(1.012, 1.012, 1), z=-31 - (i * i + j) % 3, folder="Masonry")
    for x in (780, 380, -1100, -1500):
        for s in (-1, 1):
            for j in range(2, 8):
                if (x + j) % 11:
                    d.place(slab, x, s * j * 404, 90 * ((j + s) % 4), stretch=(1.0, 1.012, 1), z=-33 - j % 2 * 2, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -8, "Inlay")
    graves(d)
    catacombs(d)
