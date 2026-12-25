from math import exp, sin

import CastleKeep as castle
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Abandoned_Cathedral/Assets/"


def mesh(folder, name):
    return PACK + folder + "/Static_Mesh/SM_" + name


FRAME = mesh("door_frame_1", "door_frame_1_")
DOORS = (mesh("door_1", "door_1_A"), mesh("door_1", "door_1_B"))
WALLS = (mesh("wall_5", "wall_5"), mesh("wall_9", "wall_9"), mesh("wall_3", "wall_3"))
BACK = mesh("wall_10_11_12", "wall_10")
FLAGS = mesh("floor_1", "floor_1")
RAIL = mesh("handrail_1-5", "handrail_1")
RAIL_BROKEN = mesh("handrail_1-5", "handrail_2")
RAIL_POST = mesh("handrail_1-5", "handrail_5")
PILLAR = mesh("tower_decors", "tower_decors_2")
SPIRE = mesh("tower_decors", "tower_decors_3")
STATUES = [mesh("Statue", f"statue_{i}") for i in range(1, 5)]
TOMBS = [mesh("tomb", f"tomb_{i}") for i in (1, 2, 3, 4, 5, 6, 7, 8)]
CANDLES = [mesh("Candle", f"Candle_{i}") for i in (2, 3, 6)]
CAGE = mesh("skeleton", "skeleton_1")
FOLIAGE = "/Game/Abandoned_Cathedral/Foliage/Nanite_Foliage/"
TREES = [FOLIAGE + f"Dead_tree_1-3/Static_Mesh/SM_Dead_Tree_0{i}" for i in (1, 2, 3)]
GRASS = [FOLIAGE + f"Grass_1-3/Static_Mesh/SM_grass_0{i}" for i in (1, 2, 3)]
ROCKS = castle.ROCKS
FLAG = castle.FLAG
BRAZIER = "/Game/ModularLostRuinKit/Models/Props/SM_Large_Bowl"
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# A red moon rims the black stonework while candles warm the shop fronts.
# 붉은 달빛이 검은 석조물의 윤곽을 비추고 촛불이 상점 앞을 데운다.
LOOK = {"sky": (5.6, (255, 176, 156), (0.50, 0.42, 0.52), -36, -52), "exposure": 0.68, "saturation": 0.90}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((548, 62, 196, 40, 412, (255, 178, 116)), (300, -150, 236, 20, 420, (255, 122, 104)))

# Wall height and roof of each slot; the last entry is the inn.
# 슬롯마다 벽 높이와 지붕을 정하며 마지막은 여관이다.
FRONTS = ((430, "gable"), (412, "parapet"), (420, "lantern"), (440, "parapet"), (416, "gable"), (424, "lantern"), (410, "gable"), (418, "gable"))
ROOFS = {"gable": 214, "parapet": 170, "lantern": 330}


def slates():
    # Dark slate and stone children of the castle materials suit the abbey.
    # 성채 재질의 자식 인스턴스를 어두운 석판·석재 색으로 낮춰 수도원에 쓴다.
    source = castle.PACK.replace("/Meshes/", "/Materials/")
    stone = {f"Layer_0{i}_BC_Coloration": (0.20, 0.18, 0.19, 1) for i in (0, 1, 2, 4)}
    return {
        "MI_CF_01_Wood_Shingle_01": L.tint_instance("MI_CrimsonSlate", source + "MI_CF_01_Wood_Shingle_01", {"Base_Color_Tint": (0.24, 0.27, 0.36, 1)}),
        "MI_CF_01_Stone_Wall": L.tint_instance("MI_CrimsonGable", source + "MI_CF_01_Stone_Floor_01", stone),
        "MI_CF_01_Stone_Floor_01": L.tint_instance("MI_CrimsonGable", source + "MI_CF_01_Stone_Floor_01", stone),
    }

def half(slot):
    height, roof = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + ROOFS[roof]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, slates())
    height, roof = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 206), 250
    tall = (height + 14) / 402
    # The great west portal of the pack becomes each shop door.
    # 팩의 성당 정문을 줄여 상점마다 출입문으로 쓴다.
    scale = (height + 14) / 1022
    b.part(FRAME, depth - 40, 0, -14, (0.36, scale * 1.02, scale))
    for s, door in zip((-1, 1), DOORS):
        b.part(door, depth - 44, s * 70, -10, (0.6, 0.84, scale * 0.94))
        b.part(PILLAR, depth - 8, s * (width - 24), -14, (1, 1, (height + 44) / 442))
        b.part(WALLS[slot % 3], -10, s * (width - 26), -14, (0.42, 2 * depth / 345, tall), 90)
    b.part(BACK, -depth + 12, 0, -14, (1.2, 2 * width / 500, (height + 14) / 400))
    b.part(FLAGS, 0, 0, height - 14, ((depth + 26) / 200, (width + 22) / 200, 1.6))
    if roof == "gable":
        castle.gable_roof(b, height + 6, depth, width, 200)
        b.part(SPIRE, depth - 20, 0, height + 176, (0.34, 0.34, 0.20))
    else:
        for s in (-1, 1):
            b.part(RAIL, s * (depth + 6), 0, height, (1, 2 * width / 300, 0.72))
            b.part(RAIL, 0, s * (width + 2), height, (1, 2 * depth / 300, 0.72), 90)
            for end in (-1, 1):
                b.part(SPIRE, end * (depth + 4), s * width, height - 4, (0.52, 0.52, 0.28))
    if roof == "lantern":
        # A small bell tower stands on the rear of the flat roof.
        # 평지붕 뒤쪽에 작은 종탑을 세운다.
        b.part(mesh("tower_5", "tower_5"), -60, 0, height, (0.37, 0.37, 0.35))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(STATUES[1], 236, -222, -12, (0.86, 0.86, 0.86))
        return b.actors
    # A slate lean-to on slim posts shelters the counter.
    # 가는 기둥 위에 처마를 얹어 계산대를 가린다.
    b.part(castle.TILES, 328, 0, 276, ((2 * width + 44) / 300, 246 / 300, 0.35), -90)
    for s in (-1, 1):
        b.part(PILLAR, 430, s * (width - 4), -12, (0.52, 0.52, 0.69))
        b.part(FLAG, depth + 26, s * 206, 74, (0.82, 0.82, 0.62), 0)
        b.part(CANDLES[(slot + (s > 0)) % 3], 400, s * 206, -12, (1.5, 1.5, 1.5))
    b.part(castle.PART + "Wood_Plank_01", 430, 0, 282, ((2 * width + 40) / 299, 1.1, 3.6), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [FRAME, WALLS[slot % 3], BACK] + ([] if slot == 7 else [castle.TILES]))


def moor(x, y):
    # Grave mounds roll toward the abbey hill.
    # 무덤 언덕이 수도원 쪽으로 이어진다.
    far = pieces.outside(x, y, 2200, 3420)
    hill = 520 * exp(-(((x - 5200) / 1900) ** 2 + (y / 2300) ** 2))
    return -40 + 6 * sin(x / 170) * sin(y / 190) + pieces.smooth(60, 900, far) * (90 * sin(x / 520 + 0.6) * sin(y / 470) + hill) + 640 * pieces.smooth(3600, 7400, far)


def worn(x, y):
    road = exp(-((y - 70 * sin(x / 700)) / 300) ** 2) * (1 if x > 1600 else 0)
    return min(1, max(0, 0.42 + 0.9 * road + 0.34 * sin(x / 263 + sin(y / 307)) + 0.14 * sin(x / 97) * sin(y / 113)))


def prepare():
    material = pieces.surface("MI_CrimsonMoor", "Grass_Near_01", "Dirt_Near_01", (0.44, 0.42, 0.34), (0.42, 0.36, 0.35))
    pieces.heightfield("CrimsonMoor", moor, worn, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(FRAME, -30, 0, -20, (0.8, 0.70, 0.62))
    for s in (-1, 1):
        b.part(PILLAR, 20, s * 350, -20, (1.5, 1.5, 1.2))
        b.part(SPIRE, 20, s * 350, 500, (0.9, 0.9, 0.4))
    return b.actors


def cloister(d):
    # Broken cloister walls and railings enclose the square.
    # 무너진 회랑 벽과 난간으로 광장을 두른다.
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(4):
            wall = (mesh("arch_1-2", "arch_1_"), mesh("wall_8", "wall_8"))[i % 2]
            b.part(wall, 1990, s * (700 + i * 690), -20, (0.9, 1.36 if i % 2 == 0 else 1.9, 0.92))
            b.part(PILLAR, 1980, s * (1045 + i * 690), -20, (1.6, 1.6, 1.12))
        for i in range(9):
            b.part(RAIL_BROKEN if i % 4 == 2 else RAIL, 1740 - i * 430, s * 3150, -20, (1.7, 1.38, 1.5), 90)
            b.part(RAIL_POST, 1955 - i * 430, s * 3150, -20, (1.6, 1.6, 1.42))
        for i in range(5):
            b.part(RAIL_BROKEN if i % 2 else RAIL, -1900, s * (840 + i * 500), -20, (1.5, 1.55, 0.9))
        b.part(mesh("tower_1", "tower_1"), 2060, s * 3260, -30, (0.66, 0.66, 0.72))


def yard(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1480, 500)):
            d.place(BRAZIER, x, s * y, 0, height=104, z=-14, folder="Braziers")
            d.t.fx(castle.FIRE, x, s * y, 84, 1.15)
            d.light(x, s * y, 200, 60, 620, (255, 150, 92))
        for x, y, i in ((90, 1500, 0), (90, 2060, 1), (-1600, 1040, 2), (1500, 760, 3)):
            d.place(STATUES[i], x, s * y, 180, height=330, z=20, folder="Sentinels")
            d.place(FLAGS, x, s * y, 0, stretch=(0.42, 0.42, 3), z=-14, folder="Sentinels")
        # Graves fill the ground between the shop rows.
        # 상점 줄 사이 빈터에 묘비를 세운다.
        for i in range(8):
            d.place(TOMBS[i], (-40, 210)[i % 2] + rng.randint(-20, 20), s * (2300 + 105 * i), 180 + rng.randint(-14, 14), 1.05, z=-18, folder="Graves")
        for i in range(12):
            d.place(TOMBS[i % 8], -1740 + rng.randint(-60, 60), s * (1280 + 140 * i), rng.randint(-20, 20), 1.05, z=-18, folder="Graves")
        for x, y in ((1780, 1040), (1740, 2960), (-1720, 2960), (60, 1160)):
            d.place(TREES[(x + y) % 3], x, s * y, x % 360, height=620 if abs(x) > 500 else 420, z=-24, folder="DeadTrees")
        for i in range(22):
            x, y = (rng.randint(-1820, 1800), s * rng.randint(2920, 3080)) if i < 14 else (rng.randint(-1840, -1660), s * rng.randint(400, 2900))
            d.place(rng.choice(GRASS), x, y, rng.randrange(360), height=rng.randint(28, 54), z=-20, folder="Undergrowth")


def abbey(d):
    # A ruined cathedral front rises on the hill beyond the gate.
    # 문 너머 언덕에 무너진 대성당 정면을 세운다.
    rng = d.rng
    x0 = 4300
    base = moor(x0, 0) - 60
    d.place(FRAME, x0, 0, 180, stretch=(1.5, 1.25, 1.45), z=base, folder="Abbey")
    d.place(mesh("tower_6", "tower_6"), x0 + 160, 0, 180, 1.7, z=base + 1420, folder="Abbey")
    for s in (-1, 1):
        d.place(mesh("window_4", "window_4"), x0 + 60, s * 890, 180, stretch=(1.2, 1.0, 1.0), z=base, folder="Abbey")
        for level, name in ((0, "tower_1"), (1010, "tower_2")):
            d.place(mesh(name, name.replace("tower_2", "Tower_2")), x0 + 120, s * 1580, 0, 1.0 if level == 0 else 1.1, z=base + level, folder="Abbey")
        d.place(mesh("tower_5", "tower_5"), x0 + 120, s * 1580, 0, 1.05, z=base + 1860, folder="Abbey")
        for i in range(3):
            d.place(mesh("arch_3", "arch_3"), x0 + 700 + 560 * i, s * 1500, 90 - 90 * s, 1.7, z=moor(x0 + 700 + 560 * i, s * 1500) + 40, folder="Abbey")
            d.place(mesh("window_4", "window_4"), x0 + 700 + 560 * i, s * 1060, 90, stretch=(1, 0.8, 1), z=moor(x0 + 700 + 560 * i, s * 1060) - 40, folder="Abbey")
        d.place(mesh("Tower_4", "tower_4"), 3300, s * 2700, 0, 0.9, z=moor(3300, s * 2700) - 70, folder="Abbey")
        d.light(x0 - 500, s * 900, base + 420, 60, 1900, (255, 74, 58))
        for i in range(46):
            x, y = (rng.randint(2350, 3900), s * rng.randint(330, 3300)) if i < 30 else (rng.randint(-2200, 3400), s * rng.randint(3500, 4500))
            z = moor(x, y)
            if i % 4 == 0:
                d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(560, 900), z=z - 26, folder="DeadTrees")
            elif i % 4 == 3:
                d.place(rng.choice(GRASS), x, y, rng.randrange(360), height=rng.randint(50, 90), z=z - 10, folder="Undergrowth")
            else:
                d.place(TOMBS[i % 8], x, y, 180 + rng.randint(-25, 25), rng.uniform(1.2, 1.8), z=z - 14, folder="Graves")
        d.t.fx(SMOKE, 2700, s * 1300, moor(2700, s * 1300) + 20, 2.4)
    pieces.restyle_horizon(d, TREES, ROCKS, ((mesh("Tower_4", "tower_4"), 1100), (mesh("tower_1", "tower_1"), 1500), (mesh("tower_2", "Tower_2"), 1200)), moor, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_CrimsonHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.34, 0.30, 0.30), 900, 0.86, 0.95), 60000, -220)
    d.place("CrimsonMoor", 0, 0, 0, folder="Ground")
    # Cracked abbey flagstones cover the square and thin out at the edges.
    # 금 간 수도원 판석으로 광장을 덮고 가장자리는 드문드문 비운다.
    for i in range(-4, 5):
        for j in range(-7, 8):
            if (abs(i) == 4 or abs(j) == 7) and (i * 5 + j * 3) % 3 == 0:
                continue
            d.place(FLAGS, i * 402, j * 402, 90 * ((i * 3 + j) % 4), stretch=(1.01, 1.01, 1), z=-26 - (i + j) % 2, folder="Masonry")
    d.place(castle.PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(1.15, 1.15, 1), z=-14, folder="Inlay", swap=slates())
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 6, "Inlay")
    cloister(d)
    yard(d)
    abbey(d)
