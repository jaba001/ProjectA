from math import exp, sin

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/AncientTempleRuins/Environment/"
BUILD = PACK + "Construction/"
GREEN = PACK + "Foliage/"
WALL = BUILD + "Wall/SM_Wall_01_Linear_256_256_01_B"
PLAIN = BUILD + "Wall/SM_Wall_01_Linear_256_256_02"
PORTAL = BUILD + "Wall/SM_Wall_01_Open_192_256_01_C"
SHRINE = BUILD + "Wall/SM_Wall_01_Open_192_256_01_B"
BLOCK = BUILD + "Wall/SM_Wall_01_Linear_512_512_01_A"
LEAF = BUILD + "Door/SM_Door_01_A"
CROWN = BUILD + "Buildings/SM_Roof_Custom_01"
VAULT = BUILD + "Buildings/SM_Facade_Custom_01"
BARREL = BUILD + "Ceil/SM_Roof_01_Linear_128_256_A"
SLOPE = BUILD + "Ceil/SM_Roof_02_Linear_256_512_01_A"
SLAB = BUILD + "Floor/SM_Floor_03_Linear_512_512_01_A"
STEP = BUILD + "Floor/SM_Floor_04_CornerO_256_256_01"
DISC = BUILD + "Floor/SM_Floor_Engraved_800_800_01_A"
CURB = BUILD + "Floor/SM_FloorTrim_01_Linear_256_64_01_A"
COLUMN = BUILD + "Pillar/SM_Pillar_01_128_128_512_01"
POST = BUILD + "Pillar/SM_Pillar_01_64_64_256_D"
PLINTH = BUILD + "Pillar/SM_PillarBase_01_128_192_01"
PEDESTAL = BUILD + "Pillar/SM_PillarBase_01_128_96_01_A"
STAIRS = BUILD + "Stair/SM_Stairs_02_Linear_800_500_01"
HEAD = PACK + "Prop/StoneHead/SM_StoneHead_01_A"
POTS = [PACK + f"Prop/Pots/SM_Pot_0{i}_A" for i in (1, 2, 3, 4)]
ROCKS = [PACK + "Rock/Rock01/SM_Rock01", PACK + "Rock/Rockwall_01/SM_RockWall_01"]
TREES = [GREEN + f"Ceiba_Tree_01/SM_Ceiba_Tree_01_{i}" for i in "ABC"]
PALMS = [GREEN + f"Palm_Giant_01/SM_PalmGiant_01_{i}" for i in "ABCD"]
FERNS = [GREEN + f"Fern_01/SM_Fern_01_{i}" for i in "ABCDE"] + [GREEN + "Heliconia_01/SM_Heliconia_01"] + [GREEN + f"Monstera_01/SM_Monstera_01_Cluster_0{i}" for i in (1, 2, 3)]
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
BOWL = "/Game/ModularLostRuinKit/Models/Props/SM_Large_Bowl"
FLAG = L.DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02"

# Clear jungle sun over warm carved stone.
# 맑은 밀림의 햇빛이 조각된 돌을 따뜻하게 비춘다.
LOOK = {"sky": (8.6, (255, 236, 208), (0.62, 0.72, 0.74), -46, -56), "exposure": 0.76, "saturation": 0.92}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = POTS
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 204, 148)), (300, -150, 236, 14, 420, (255, 224, 188)))

# Crown and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕 형태와 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("pyramid", 392), ("vault", 404), ("altar", 388), ("pyramid", 410), ("vault", 396), ("altar", 400), ("pyramid", 398), ("vault", 392))
CROWNS = {"pyramid": 276, "vault": 170, "altar": 230}


def half(slot):
    crown, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[crown]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    crown, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 210), 250
    tall = (height + 14) / 392
    # Doorways are cut for giants, so each one fills its whole shop front.
    # 거인에게 맞춘 문이라 상점 정면을 가득 채운다.
    b.part(PORTAL, depth - 62, 0, -14, (2 * width / 522, 0.62, (height + 14) / 524), -90)
    b.part(BLOCK, depth - 118, 0, -14, (0.72, 0.4, (height + 4) / 512), 90)
    for s in (-1, 1):
        b.part(LEAF, depth - 88, s * 70, -10, (0.80, 0.7, (height - 74) / 518), -90)
        for i in (-1, 1):
            b.part(WALL, i * depth / 2, s * (width - 48), -14, (depth / 278, 0.66, tall), 0 if s > 0 else 180)
    for s in (-1, 1):
        b.part(WALL, -depth + 42, s * width / 2, -14, (width / 278, 0.62, tall), 90)
    b.part(SLAB, 0, 0, height - 12, ((2 * depth + 26) / 512, (2 * width + 22) / 512, 0.5))
    if crown == "pyramid":
        b.part(CROWN, -8, 0, height + 18, ((2 * depth - 6) / 844, (2 * width - 14) / 502, 0.50))
    elif crown == "vault":
        for s in (-1, 1):
            for i in (-1, 1):
                b.part(BARREL, i * (depth - 14) / 2, s * (width - 14) / 2, height + 18, (depth / 266, (width - 8) / 154, 1.34), 0 if s > 0 else 180)
        b.part(CURB, 0, 0, height + 136, ((2 * depth - 10) / 264, 0.9, 0.42))
    else:
        b.part(STEP, 0, 0, height + 16, ((2 * depth - 40) / 260, (2 * width - 60) / 260, 0.9))
        b.part(PLINTH, -40, 0, height + 78, (1.4, 1.4, 0.72))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(POTS[1], 240, -222, -12, (1.3, 1.3, 1.3))
        return b.actors
    # A mossy tile canopy rests on carved posts over the counter.
    # 조각 기둥 위의 이끼 낀 기와 처마가 계산대를 가린다.
    b.part(SLOPE, 330, 0, 292, ((2 * width + 34) / 416, 252 / 284, 0.36), -90)
    for s in (-1, 1):
        b.part(POST, 428, s * (width - 16), -14, (0.86, 0.86, 1.19))
        b.part(FLAG, depth + 20, s * 206, 74, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [PORTAL, WALL, SLAB] + ([] if slot == 7 else [SLOPE]))


def valley(x, y):
    # A jungle basin climbs to the giants' stair.
    # 밀림 분지가 거인의 계단까지 오른다.
    far = pieces.outside(x, y, 2220, 3420)
    return -30 + 4 * sin(x / 170) * sin(y / 190) + pieces.smooth(80, 1200, far) * (120 * sin(x / 620 + 0.5) * sin(y / 540) + 60) + 1100 * pieces.smooth(3000, 6800, far)


def trodden(x, y):
    road = exp(-((y - 60 * sin(x / 760)) / 340) ** 2) * (1 if x > 1600 else 0)
    return min(1, max(0, 0.34 + road + 0.36 * sin(x / 263 + sin(y / 307)) + 0.14 * sin(x / 97) * sin(y / 113)))


def prepare():
    material = pieces.surface("MI_GiantValley", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.70, 0.42), (0.78, 0.64, 0.50))
    pieces.heightfield("GiantValley", valley, trodden, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(PORTAL, 0, 0, -20, (1.62, 1.0, 1.24), -90)
    b.part(CROWN, 0, 0, 618, (0.36, 1.72, 0.56), 0)
    for s in (-1, 1):
        b.part(COLUMN, 40, s * 470, -20, (1.3, 1.3, 1.42))
    return b.actors


def rampart(d):
    # Colossal wall blocks alternate with niches holding carved panels.
    # 거대한 벽돌과 조각 벽감이 번갈아 광장을 두른다.
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(4):
            y = s * (820 + i * 690)
            b.part(SHRINE, 2010, y, -20, (1.06, 0.9, 1.0), -90)
            b.part(COLUMN, 2000, y + s * 345, -20, (1.12, 1.12, 1.14))
            b.part(CURB, 2010, y, 480, (2.1, 1.4, 1.0), 90)
        for i in range(9):
            b.part(PLAIN, 1700 - i * 440, s * 3230, -24, (1.56, 1.3, 0.62 if i % 3 else 0.86), 0 if s > 0 else 180)
            b.part(PEDESTAL, 1920 - i * 440, s * 3230, -20, (0.86, 0.86, 1.86))
        for i in range(5):
            b.part(CURB, -1900, s * (720 + i * 520), -20, (1.9, 1.3, 1.5), 90)
        b.part(HEAD, 2160, s * 3260, -60, (0.62, 0.62, 0.62), -90)


def yard(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(PEDESTAL, x, s * y, 0, 0.8, z=-16, folder="Braziers")
            d.place(BOWL, x, s * y, 0, height=70, z=60, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 118, 0.9)
            d.light(x, s * y, 226, 52, 640, (255, 170, 96))
        # Colossal stone faces rest between the shop rows.
        # 상점 줄 사이에 거대한 돌 얼굴을 둔다.
        d.place(DISC, 90, s * 1560, 0, 0.72, z=-26, folder="Sentinels")
        d.place(HEAD, 90, s * 1560, -90, 0.30, z=-14, folder="Sentinels")
        d.place(HEAD, -1690, s * 1500, -90, 0.26, z=-24, folder="Sentinels")
        for x, y, i in ((90, 2160, 0), (60, 2250, 1), (150, 2230, 2), (-1650, 2300, 3), (1500, 800, 1), (1700, 1560, 2)):
            d.place(POTS[i], x, s * y, 40 * i, 1.5, z=-16, folder="Pottery")
        for x, y in ((1690, 1120), (1690, 2900), (-1690, 2860), (100, 2720)):
            d.place(PALMS[(x + y) % 4], x, s * y, x % 360, height=460, z=-26, folder="Trees")
        for i in range(34):
            x, y = (rng.randint(-1820, 1780), s * rng.randint(2960, 3120)) if i < 22 else (rng.randint(-1850, -1720), s * rng.randint(400, 2900))
            d.place(rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(60, 130), z=-24, folder="Undergrowth")


def temple(d):
    # A stepped temple with a colossal head waits at the end of the road.
    # 길 끝에는 거대한 석상 머리를 얹은 계단식 신전이 있다.
    rng = d.rng
    x0 = 4700
    base = valley(3500, 0) - 60
    for level, (size, tall) in enumerate(((2600, 520), (1900, 460), (1240, 420))):
        z = base + (0, 500, 940)[level]
        for face in range(4):
            sign, across = (1 if face < 2 else -1), face % 2 == 0
            for i in range(4):
                step = (i - 1.5) * size / 4
                x, y = (x0 - sign * size / 2, step) if across else (x0 + step, sign * size / 2)
                d.place(WALL, x, y, (90, 0, -90, 180)[face], stretch=(size / 4 / 278, 1.8, tall / 392), z=z, folder="Temple")
        d.place(SLAB, x0, 0, 0, stretch=(size / 512, size / 512, 1), z=z + tall - 40, folder="Temple")
    d.place(HEAD, x0, 0, -90, 0.92, z=base + 1330, folder="Temple")
    for i in range(3):
        d.place(STAIRS, x0 - 1300 - 420 + i * 420, 0, 90, stretch=(1.0, 1.0, 1.0), z=base + i * 214, folder="Temple")
    for s in (-1, 1):
        for i in range(4):
            x = 2450 + i * 330
            d.place(COLUMN, x, s * 480, 0, (1.4, 1.1)[i % 2], z=valley(x, s * 480) - 40, folder="Avenue")
        for x, y, yaw in ((2950, 1500, 170), (3300, 2700, 200)):
            d.place(CROWN, x, s * y, yaw + 90, 1.5, z=valley(x, s * y) + 330, folder="Shrines")
            d.place(BLOCK, x - 60, s * y, 90, stretch=(1.5, 9.0, 0.78), z=valley(x, s * y) - 60, folder="Shrines")
            d.place(PORTAL, x - 380, s * y, 90, stretch=(1.1, 0.7, 0.78), z=valley(x, s * y) - 50, folder="Shrines")
        for i in range(34):
            x, y = (rng.randint(2400, 4000), s * rng.randint(640, 3300)) if i < 14 else (rng.randint(-2300, 4400), s * rng.randint(3560, 4500))
            path = TREES[i % 3] if i % 3 == 0 else PALMS[i % 4]
            d.place(path, x, y, rng.randrange(360), height=rng.randint(1000, 1500) if i % 3 == 0 else rng.randint(460, 820), z=valley(x, y) - 30, folder="Trees")
        for i in range(12):
            x, y = (rng.randint(2400, 3900), s * rng.randint(620, 3300)) if i < 6 else (rng.randint(-2200, 3900), s * rng.randint(3600, 4500))
            d.place(ROCKS[i % 2], x, y, rng.randrange(360), height=rng.randint(180, 420), z=valley(x, y) - 60, folder="Rocks")
        for i in range(40):
            x, y = rng.randint(2300, 3900), s * rng.randint(330, 3300)
            d.place(rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(90, 190), z=valley(x, y) - 10, folder="Undergrowth")
    pieces.restyle_horizon(d, TREES, ROCKS, ((HEAD, 1700), (CROWN, 900), (HEAD, 1300)), valley, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_GiantHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.50, 0.56, 0.34), 900, 0.86, 0.95), 60000, -200)
    d.place("GiantValley", 0, 0, 0, folder="Ground")
    # Great slabs with uneven gaps leave grass showing between them.
    # 큰 석판을 어긋나게 깔아 틈으로 풀이 보인다.
    for i in range(-3, 4):
        for j in range(-5, 6):
            y = j * 540 + (270 if i % 2 else 0)
            if abs(y) > 2720 or abs(y) > 2200 and (i + j) % 3 == 0:
                continue
            d.place(SLAB, i * 540 + 90, y, 90 * ((i * 3 + j) % 4), stretch=(1.02, 1.02, 0.6), z=-50 - (i * i + j) % 3 * 1.5, folder="Masonry")
    # Fret-carved tiles line both sides of the processional road.
    # 번개무늬를 새긴 석판이 행렬 길 양쪽을 잇는다.
    for s in (-1, 1):
        for i in range(13):
            d.place(STEP, -1560 + i * 264, s * 372, 90 * (i % 4), stretch=(1, 1, 0.3), z=-27, folder="Masonry")
    for i in range(3):
        d.place(SLAB, 2360 + i * 540, 40 * sin(i), 90 * i, stretch=(1, 1, 0.6), z=valley(2360 + i * 540, 0) - 26, folder="Road")
    d.place(DISC, 0, 0, 0, stretch=(1.1, 1.1, 0.5), z=-14, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 3, "Inlay")
    rampart(d)
    yard(d)
    temple(d)
