from math import exp, sin

import CastleKeep as castle
import CrimsonAbbey as abbey
import OrcWarcamp as ruins
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/DragonCave/Meshes/SM_"
DRAGON = PACK + "DragonPose04"
WALLS = (PACK + "StoneWall02", PACK + "StoneWall03")
CORNER = PACK + "LargePillar01"
SLAB = PACK + "BridgeFloor01"
POST = PACK + "BridgeRailDetail01"
TRIM = PACK + "BridgeDetail03"
ARCH = PACK + "BridgeArc02"
RIBS = PACK + "Skeleton02"
LIMBS = [PACK + f"Skeleton0{i}" for i in (3, 4, 6)]
HOARD = [PACK + f"TreasurePile0{i}" for i in (2, 3, 4)]
SPIRES = [PACK + f"InfernoRock0{i}" for i in (1, 2, 3, 4)]
STONES = [PACK + f"InfernoRock0{i}" for i in (5, 6, 7)]
CRAGS = [PACK + f"CaveRock0{i}" for i in (1, 2, 3, 4)]
TREES = [PACK + f"DeadTree0{i}" for i in (1, 2, 3)]
COFFIN = PACK + "CoffinStone01"
PAVING = abbey.FLAGS
FIRE = ruins.FIRE
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Ash light with a warm edge over pale bone and stone.
# 잿빛 하늘 아래 창백한 뼈와 돌에 따뜻한 빛이 닿는다.
LOOK = {"sky": (7.6, (255, 226, 200), (0.60, 0.57, 0.56), -44, -56), "exposure": 0.72, "saturation": 0.86}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = ruins.COUNTER
CRATES = [PACK + "Vase01", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((548, 62, 196, 32, 412, (255, 190, 128)), (300, -150, 236, 16, 420, (255, 206, 160)))

# Roof trophy and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕 전리품과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("ribs", 322), ("rubble", 336), ("spire", 316), ("ribs", 340), ("spire", 328), ("rubble", 318), ("ribs", 332), ("rubble", 326))
CROWNS = {"ribs": 262, "rubble": 190, "spire": 276}


def half(slot):
    style, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[style]) / 2)


def courses(b, forward, side, angle, length, height, seed):
    # Rough stone panels keep their scale by repeating along the wall.
    # 거친 돌벽은 늘리지 않고 이어 붙여 돌 크기를 유지한다.
    count = max(1, round(length / 200))
    for i in range(count):
        step = (i + 0.5) * length / count - length / 2
        place = (forward, side + step) if angle % 180 else (forward + step, side)
        b.part(WALLS[(i + seed) % 2], *place, -26, (length / count / 200, 1.1, (height + 26) / 404), angle + 180 * ((i + seed) % 2))


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (172 if inn else 212), 250
    for s in (-1, 1):
        courses(b, 0, s * (width - 34), 0, 2 * depth - 60, height, slot + (s > 0))
    courses(b, -depth + 34, 0, 90, 2 * width - 60, height, slot)
    b.part(ruins.DOOR, depth - 48, 0, -26, (0.98, 1.0, (height + 26) / 321), -90)
    for i in (-1, 1):
        for s in (-1, 1):
            b.part(CORNER, i * (depth - 28), s * (width - 26), -30, (0.20, 0.46, (height + 62) / 657))
    b.part(SLAB, 0, 0, height - 6, ((2 * depth + 40) / 800, (2 * width + 34) / 856, 1.0))
    for i in (-1, 1):
        b.part(TRIM, i * (depth + 4), 0, height + 4, (1, (2 * width + 40) / 694, 0.66))
    if style == "ribs":
        b.part(RIBS, -20, 0, height + 22, (8.4, 9.6, 5.0), 180)
    elif style == "rubble":
        b.part(LIMBS[slot % 3], -30, 0, height + 26, (3.4, 3.4, 3.0), 90, roll=86)
        b.part(CRAGS[slot % 4], -70, 110 if slot % 4 == 1 else -110, height + 6, (0.42, 0.42, 0.44), 60 * slot)
    else:
        for i, (x, y, scale) in enumerate(((-70, -96, 0.66), (-54, 104, 0.74), (40, 20, 0.52))):
            b.part(SPIRES[(slot + i) % 4], x, y, height + 14, (scale, scale, scale * 0.95), 70 * i)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "CoffinStone01", 238, -196, -14, (0.7, 1, 1), 90)
        b.part(HOARD[0], 238, -196, 18, (0.62, 0.62, 1), 90)
        return b.actors
    # A stone slab on carved posts shelters the counter.
    # 조각 기둥 위에 석판을 얹어 계산대를 가린다.
    b.part(SLAB, 336, 0, 272, (250 / 800, (2 * width + 30) / 856, 0.7))
    for s in (-1, 1):
        b.part(POST, 420, s * 232, -16, (0.44, 0.34, 0.40))
        b.part(ruins.FLAG, depth + 14, s * 206, 64, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [*WALLS, CORNER, SLAB])


def hollow(x, y):
    # A bowl of ash rises to a ledge where the dragon lies.
    # 잿빛 분지가 용이 누운 바위턱으로 이어진다.
    far = pieces.outside(x, y, 2260, 3420)
    ledge = 260 * exp(-(((x - 5000) / 1700) ** 2 + (y / 2400) ** 2))
    return -18 + 4 * sin(x / 143) * sin(y / 181) + pieces.smooth(60, 1000, far) * (110 * sin(x / 610) * sin(y / 520) + ledge) + 900 * pieces.smooth(3300, 6800, far)


def ash(x, y):
    road = exp(-((y - 60 * sin(x / 640)) / 320) ** 2) * (1 if x > 1600 else 0)
    return min(1, max(0, 0.36 + 0.8 * road + 0.34 * sin(x / 251 + 1.2 * sin(y / 317)) + 0.12 * sin(x / 89) * sin(y / 107)))


def prepare():
    material = pieces.surface("MI_DragonHollow", "Rock_Near_01", "Dirt_Near_01", (0.62, 0.56, 0.52), (0.50, 0.45, 0.43))
    pieces.heightfield("DragonHollow", hollow, ash, material)


def gateway(d):
    # Two half arches of the pack's great bridge meet over the road.
    # 팩의 대교 반쪽 아치 두 개가 길 위에서 맞닿는다.
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    for s in (-1, 1):
        b.pivot(ARCH, 0, 0, 700, (0.42, 0.66, 0.60), 180 if s < 0 else 0)
        b.part(RIBS, 20, s * 330, 716, (9.0, 9.0, 6.0), 180)
    b.part(SLAB, 0, 0, 690, (0.42, 1.12, 1.6))
    b.part(SPIRES[0], 0, 0, 706, (1.1, 1.1, 0.9), 30)
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    rng = d.rng
    for s in (-1, 1):
        for i in range(5):
            b.part(CRAGS[i % 4], 2010 + 40 * (i % 2), s * (760 + i * 560), -90, (1.25, 1.5, 0.92 + 0.12 * (i % 3)), 70 * i)
        for i in range(8):
            b.part(CRAGS[(i + 1) % 4], 1700 - i * 500, s * 3330, -110, (1.35, 1.1, 0.72 + 0.14 * (i % 3)), 90 * i + rng.randint(-14, 14))
        for i in range(5):
            b.part(STONES[i % 3], -1930, s * (700 + i * 560), -20, (3.4, 3.4, 2.4), 60 * i)
        b.part(SPIRES[0], 1980, s * 3300, -80, (2.4, 2.4, 2.0), 40)


def yard(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(ruins.PACK + "Props/SM_Large_Bowl", x, s * y, 0, height=124, z=-16, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 98, 1.1)
            d.light(x, s * y, 210, 60, 640, (255, 154, 80))
        # Hoards and stone coffins lie between the shop rows.
        # 상점 줄 사이에 보물 더미와 석관을 둔다.
        for i, y in enumerate((1520, 1990, 2460)):
            d.place(COFFIN, 90, s * y, 90 * i + 12, 1.5, z=-18, folder="Hoard")
            d.place(HOARD[i], 90, s * y, 60 * i, 1.35, z=14, folder="Hoard")
        d.light(90, s * 1990, 170, 40, 700, (255, 206, 120))
        for i, (x, y, yaw) in enumerate(((-1660, 1250, 30), (-1640, 2300, 200), (1640, 1560, 110))):
            d.place(RIBS, x, s * y, yaw, 7.0, z=-70, roll=74, folder="Bones")
            d.place(LIMBS[i], x + 60, s * (y + 260), yaw + 40, 3.0, z=-16, roll=88, folder="Bones")
        for x, y in ((1760, 1050), (1730, 2960), (-1720, 2980)):
            d.place(TREES[(x + y) % 3], x, s * y, x % 360, height=560, z=-26, folder="DeadTrees")
        for i in range(18):
            x, y = (rng.randint(-1820, 1780), s * rng.randint(2960, 3140)) if i < 12 else (rng.randint(-1850, -1700), s * rng.randint(380, 2900))
            d.place(PACK + "StoneDebris01_" if i % 3 == 0 else STONES[i % 3], x, y, rng.randrange(360), rng.uniform(0.8, 1.5), z=-26, folder="Rubble")


def lair(d):
    rng = d.rng
    # The petrified dragon looms over the road beyond the gate.
    # 문 너머 길 위로 돌이 된 용이 내려다본다.
    d.place(DRAGON, 5050, 0, 90, 0.15, z=hollow(5050, 0) - 160, folder="Dragon")
    d.place(DRAGON, 2950, -1750, 60, 0.07, z=hollow(2950, -1750) - 120, folder="Dragon")
    d.light(3900, 0, hollow(3900, 0) + 360, 90, 2300, (255, 150, 92))
    pieces.restyle_horizon(d, TREES, CRAGS + SPIRES, ((SPIRES[0], 1500), (SPIRES[1], 1200), (SPIRES[3], 1700)), hollow, lambda x, y: (x, y))
    for s in (-1, 1):
        for i, (x, y, yaw, scale) in enumerate(((2750, 2850, 20, 9.0), (3500, 1350, 150, 11.0))):
            d.place(RIBS, x, s * y, yaw * s, 1.8 * scale, z=hollow(x, y) - 190, roll=70 * s, folder="Bones")
            d.place(LIMBS[i], x + 420, s * (y + 260), 70 * i + 30, scale, z=hollow(x, y) - 20, roll=87, folder="Bones")
        for i in range(5):
            x = 2350 + i * 420
            d.place(PACK + ("StoneworksPillar02" if i % 2 else "LargePillar01"), x, s * 470, 90 * i, 0.72, z=hollow(x, 470) - 50, folder="Colonnade")
        for i in range(40):
            x, y = (rng.randint(2400, 4400), s * rng.randint(620, 3300)) if i < 22 else (rng.randint(-2400, 3900), s * rng.randint(3560, 4500))
            z = hollow(x, y)
            if i % 4 == 0:
                d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(420, 760), z=z - 20, folder="DeadTrees")
            else:
                d.place((SPIRES + CRAGS)[i % 8], x, y, rng.randrange(360), height=rng.randint(170, 620), z=z - 60, folder="Rocks")
        d.t.fx(SMOKE, 2900, s * 1200, hollow(2900, 1200) + 20, 2.4)


def compose(d):
    d.t.ground(L.ground_instance("MI_DragonHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.50, 0.45, 0.42), 900, 0.86, 0.95), 60000, -210)
    d.place("DragonHollow", 0, 0, 0, folder="Ground")
    # Sunken slabs mark the lanes and broken flagstones scatter over the ash between them.
    # 반쯤 묻힌 석판으로 길을 내고 그 사이 잿빛 땅에는 깨진 판석을 흩는다.
    rng = d.rng
    for i in range(-4, 4):
        d.place(PAVING, i * 606 + 60, 0, 90 * (i % 4), stretch=(1.51, 1.51, 1), z=-24 - i % 2, folder="Masonry")
    for x in (640, -1290):
        for s in (-1, 1):
            for j in range(1, 5):
                d.place(PAVING, x, s * j * 602, 90 * ((j + s) % 4), stretch=(1.3, 1.5, 1), z=-26 - j % 2, folder="Masonry")
    for i in range(54):
        x, y = rng.randint(-2100, 1850), rng.choice((-1, 1)) * rng.randint(380, 3050)
        size = rng.uniform(1.6, 3.2)
        d.place(PACK + "StoneFloor01", x, y, rng.randrange(360), stretch=(size, size, 1.6), z=-22, folder="Masonry")
    for i in range(5):
        x = 2360 + i * 560
        d.place(PAVING, x, 40 * sin(i), 90 * (i % 4), stretch=(1.5, 1.5, 1), z=hollow(x, 0) - 6, folder="Road")
    d.place(castle.PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(1.15, 1.15, 1), z=-14, folder="Inlay", swap=abbey.slates())
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 6, "Inlay")
    rampart(d)
    yard(d)
    lair(d)
