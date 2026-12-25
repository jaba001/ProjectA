from math import sin

import BazaarOasis as oasis
import CrimsonAbbey as abbey
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Singapore_Canal/Meshes/SM_"
STONE_WALLS = [PACK + "Wall4x2_" + name for name in ("04", "02", "Window_03")]
WOOD_WALLS = [PACK + "Wall4x2_" + name for name in ("01", "05", "06", "Window_01", "Window_02")]
UPPER_WALLS = [PACK + "Wall4x2_" + name for name in ("03", "Simple_03", "Window_01")]
POST = PACK + "Column_05"
DOOR = PACK + "Door1_01"
ROUND_DOOR = PACK + "BigDoor_01"
HIP = [PACK + "Roof_01_Corner", PACK + "Roof_02_Corner"]
SLOPE = [PACK + "Roof_01_Straight", PACK + "Roof_02_Straight"]
SKIRT = [PACK + f"SmallRoof_0{i}" for i in (1, 2)]
AWNING = [PACK + "Stand_01", PACK + "Stand_02"]
QUAY = PACK + "WallCanal2x2_01"
BASE = [PACK + f"WallBase1x2_0{i}" for i in (1, 2, 3)]
RAIL = PACK + "Fence_01"
RAIL_POST = PACK + "Fence_01_Column_01"
PLANKS = [PACK + f"PlanksBig_0{i}" for i in (1, 2, 3)]
BLUE_LANTERN = PACK + "Lantern_01"
PAPER_LANTERN = PACK + "Lantern_02"
CRATE = PACK + "Crate_01"
BARREL = PACK + "Barrel_01"
CART = PACK + "Wheelcart_01"
TORO = PACK + "Toro_01"
LION = PACK + "LionStatue_01"
BANNER = PACK + "Banner_01"
BRIDGE = "/Game/Asian_town/Assets/Bridge/SM_bridge_02"
BOATS = ["/Game/Asian_town/Assets/Boat/SM_boat", "/Game/Asian_town/Assets/Boat/SM_boat_02"]
TREE = "/Game/Asian_town/Assets/tree/SM_tree_02"
ROCK = "/Game/AncientTempleRuins/Environment/Rock/Rock01/SM_Rock01"
MIST = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Blue dusk over the canal, broken by warm lantern pools.
# 운하 위 푸른 어스름을 따뜻한 등불이 군데군데 밝힌다.
LOOK = {"sky": (5.2, (190, 206, 246), (0.38, 0.48, 0.66), -44, -52), "exposure": 0.80, "saturation": 0.92}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [BARREL, "/Game/Asian_town/Assets/Vases/SM_stone_jar"]
SHOP_LIGHTS = ((548, 62, 196, 40, 412, (255, 190, 122)), (300, -150, 236, 20, 420, (255, 196, 140)))
CANAL = (-430, -130, 603, 3203)
WATER = -92

# Wall set, wall height, roof style and canopy of each slot; the last entry is the inn.
# 슬롯마다 벽 종류·높이·지붕·차양을 정하며 마지막은 여관이다.
FRONTS = ((STONE_WALLS, 356, 0, "skirt"), (WOOD_WALLS, 330, 1, "cloth"), (WOOD_WALLS, 402, 0, "skirt"), (STONE_WALLS, 342, 1, "skirt"), (WOOD_WALLS, 344, 0, "cloth"), (STONE_WALLS, 408, 1, "skirt"), (WOOD_WALLS, 360, 0, "cloth"), (STONE_WALLS, 420, 1, "skirt"))
HALF_WIDTH = 246


def half(slot):
    return (303 if slot == 7 else 438, 304, (FRONTS[slot][1] + 214) / 2)


def hip_roof(b, x0, x1, width, base, kind, eave=38, rise=0.94):
    # Four upturned corners close the roof; straight tiles fill the ridge between them.
    # 끝이 들린 모서리 네 개로 지붕을 덮고 용마루 사이는 곧은 기와로 채운다.
    center, run = (x0 + x1) / 2, (x1 - x0) / 2 + eave
    ridge = width + eave - run
    for sx in (-1, 1):
        for s in (-1, 1):
            yaw = {(-1, 1): 0, (1, 1): -90, (1, -1): 180, (-1, -1): 90}[sx, s]
            b.part(HIP[kind], center + sx * run / 2, s * (ridge + run / 2), base, (run / 214, run / 214, rise), yaw)
        if ridge > 6:
            count = max(1, round(2 * ridge / 220))
            for i in range(count):
                b.part(SLOPE[kind], center + sx * run / 2, -ridge + (2 * i + 1) * ridge / count, base, ((2 * ridge / count + 2) / 200, run / 214, rise), -90 * sx)


def shell(b, x0, x1, width, base, tall, walls, seed=0, back=True):
    depth = x1 - x0
    lift = tall / 400
    columns = max(2, round(2 * width / 240))
    rows = max(2, round(depth / 230))
    for i in range(columns):
        y = -width + (2 * i + 1) * width / columns
        for x, yaw in ((x1, -90), (x0, 90))[:1 + back]:
            b.part(walls[(i + seed + (yaw > 0)) % len(walls)], x, y, base, (2 * width / columns / 200, 1, lift), yaw)
    for s in (-1, 1):
        for i in range(rows):
            b.part(walls[(i * 2 + seed + (s > 0)) % len(walls)], x0 + (i + 0.5) * depth / rows, s * width, base, (depth / rows / 200, 1, lift), 0 if s > 0 else 180)
        for x in (x0, x1):
            b.part(POST, x, s * width, base - 4, (0.95, 0.95, (tall + 8) / 400))


def facade(d, slot, location, group):
    walls, tall, kind, canopy = FRONTS[slot]
    b = pieces.Builder(d, location, group)
    inn = slot == 7
    x0, x1 = (-196, 170) if inn else (-212, 188)
    shell(b, x0, x1, HALF_WIDTH, -16, tall + 16, walls, slot)
    hip_roof(b, x0, x1, HALF_WIDTH, tall - 12, kind)
    b.part(DOOR, x1 + 14, -66 if inn else -58, -10, (0.86, 1.2, 0.98), -90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PAPER_LANTERN, 214, -196, 232, (0.9, 0.9, 0.9))
        b.part(BARREL, 236, -236, -12, (0.9, 0.9, 0.9))
        return b.actors
    if canopy == "cloth":
        b.part(AWNING[slot % 2], 314, 0, -14, (1.20, 0.82, 0.96), 90)
    else:
        for i in range(3):
            b.part(SKIRT[(slot + i) % 2], 312, (i - 1) * 176, 252, (0.89, 2.55, 1.5), -90)
        for s in (-1, 1):
            b.part(POST, 412, s * 254, -14, (0.62, 0.62, 0.68))
    for s in (-1, 1):
        b.part(PAPER_LANTERN if s > 0 else BLUE_LANTERN, 400, s * 222, 168, (0.78, 0.78, 0.78))
        b.part(BANNER, x1 + 24, s * 214, 64, (0.62, 0.62, 0.66), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [DOOR, POST, HIP[FRONTS[slot][2]]])


def bed(x, y):
    # The mesh drops under the canals; quay walls hide the slope.
    # 운하 자리는 지형을 낮추고 석축으로 비탈을 가린다.
    x0, x1, y0, y1 = CANAL
    if x0 - 40 < x < x1 + 40 and y0 - 40 < abs(y) < y1 + 60:
        return -230
    far = pieces.outside(x, y, 2900, 4300)
    return -36 + 3 * sin(x / 170) * sin(y / 150) + pieces.smooth(200, 3000, far) * 760


def grime(x, y):
    return min(1, max(0, 0.52 + 0.3 * sin(x / 233 + sin(y / 311)) + 0.16 * sin(x / 91) * sin(y / 107)))


def prepare():
    material = pieces.surface("MI_ThiefMud", "Dirt_Near_01", "Rock_Near_01", (0.36, 0.35, 0.34), (0.34, 0.36, 0.40))
    pieces.heightfield("ThiefMud", bed, grime, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    # An unlocked round vault door marks the way out through the city wall.
    # 열린 둥근 철문이 성벽을 지나는 출구를 나타낸다.
    for s in (-1, 1):
        for n in range(2):
            b.part(PACK + "WallBase2x2_01", -10, s * 318, -20 + n * 206, (1.05, 1.5, 1.0), -90)
            b.part(PACK + "WallBase2x2_01", 6, s * 318, -20 + n * 206, (1.05, 1.5, 1.0), 90)
        b.part(PAPER_LANTERN, 122, s * 212, 250, (1.3, 1.3, 1.3))
        b.part(LION, 250, s * 330, -14, (0.52, 0.52, 0.52), -90)
    b.part(PACK + "BigWood_01", 60, -240, 388, (1.5, 1.6, 1.03), roll=90)
    hip_roof(b, -130, 130, 400, 408, 1, 44, 0.8)
    b.part(ROUND_DOOR, -120, -384, 2, (0.92, 1.4, 0.92), 62)
    return b.actors


def tenement(d, x, y, yaw, depth, width, storeys, seed, folder="Tenements"):
    b = pieces.Builder(d, (x, y, yaw), folder)
    kind = seed % 2
    for n in range(storeys):
        inset = 26 * n
        shell(b, -depth / 2 + inset, depth / 2 - inset, width - inset, n * 372 - 30, 384, (STONE_WALLS + WOOD_WALLS[:2]) if n == 0 else UPPER_WALLS, seed + n, yaw < 0)
        if n:
            for i in range(round(width / 95)):
                count = round(width / 95)
                b.part(SKIRT[(i + seed) % 2], depth / 2 - inset + 54, -width + (2 * i + 1) * width / count, n * 372 - 34, (2 * width / count / 200, 1.4, 1.3), -90)
    hip_roof(b, -depth / 2 + 26 * (storeys - 1), depth / 2 - 26 * (storeys - 1), width - 26 * (storeys - 1), storeys * 372 - 26, kind, 60, 1.25)
    return b


def canals(d):
    b = pieces.Builder(d, (0, 0, 0), "Canal")
    x0, x1, y0, y1 = CANAL
    for s in (-1, 1):
        for i in range(13):
            y = s * (y0 + 100 + i * 200)
            b.part(QUAY, x1 + 60, y, -214, (1, 1, 1), 90)
            b.part(QUAY, x0 - 60, y, -214, (1, 1, 1), -90)
        for y, yaw in ((s * (y0 - 60), 0 if s > 0 else 180), (s * (y1 + 60), 180 if s > 0 else 0)):
            b.part(QUAY, (x0 + x1) / 2, y, -214, (1.5, 1, 1), yaw)
        for i in range(12):
            y = s * (y0 + 110 + i * 208)
            if abs(abs(y) - 1510) < 190:
                continue
            b.part(RAIL, x1 + 22, y, -14, (1, 1, 0.86), 90)
            b.part(RAIL, x0 - 22, y, -14, (1, 1, 0.86), 90)
        b.part(BRIDGE, (x0 + x1) / 2, s * 1510, -26, (0.44, 0.62, 0.34))
        d.place(BOATS[s > 0], (x0 + x1) / 2 + 20, s * 1060, 90, 0.27, z=WATER - 16, folder="Canal")
        d.place(BOATS[s < 0], (x0 + x1) / 2 - 16, s * 2300, 84, 0.30, z=WATER - 18, folder="Canal")
        for y in (820, 1820, 2700):
            d.light((x0 + x1) / 2, s * y, 40, 16, 520, (120, 176, 255))
        d.t.fx(MIST, (x0 + x1) / 2, s * 1900, WATER + 6, 1.2)
    water = L.tint_instance("MI_ThiefCanal", oasis.LAKE_SURFACE, {"Water_MainColor": (0.012, 0.040, 0.044, 1), "Water_ShoreColor": (0.04, 0.09, 0.09, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.05})
    for s in (-1, 1):
        d.place(oasis.NATURE + "Water/SM_Water_Plane_01", (x0 + x1) / 2, s * (y0 + y1) / 2, 0, size=2660, z=WATER, folder="Canal", shadow=False).static_mesh_component.set_material(0, water)


def alley(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Lanterns")
    for s in (-1, 1):
        for x, y in ((520, 480), (1480, 500), (-600, 690), (-1360, 500), (480, 1510), (-1380, 1540), (1560, 2560), (430, 2560)):
            d.place(POST, x, s * y, 0, 0.72, z=-20, folder="Lanterns")
            b.part(RAIL_POST, x, s * y - s * 34, 214, (0.7, 0.7, 0.8), roll=90 * s)
            b.part(PAPER_LANTERN if (x + y) % 40 else BLUE_LANTERN, x, s * (y - 62), 138, (0.95, 0.95, 0.95))
            d.light(x, s * (y - 70), 150, 44, 640, (255, 182, 108))
        # Smuggled goods pile up beside the quays under torn awnings.
        # 찢어진 천막 아래 선착장마다 밀수품을 쌓아 둔다.
        d.place(AWNING[s > 0], 260, s * 1040, 0, 0.72, z=-14, folder="Contraband")
        d.place(AWNING[s < 0], 270, s * 2140, 90, 0.80, z=-14, folder="Contraband")
        for x, y in ((250, 1040), (280, 2130), (1690, 1520), (-1700, 2560), (1700, 2700)):
            for n in range(5):
                d.place((CRATE, CRATE, BARREL)[n % 3], x + rng.randint(-105, 105), s * y + rng.randint(-105, 105), rng.randrange(360), rng.uniform(0.72, 0.98), z=-14, folder="Contraband")
            d.place(CRATE, x, s * y, rng.randrange(360), 0.66, z=42, folder="Contraband")
        d.place(CART, -1660, s * 1180, 70 * s, 1.0, z=-14, folder="Contraband")
        d.place(TORO, 200, s * 1660, 0, 1.4, z=-14, folder="Contraband")
        d.place(TREE, 160, s * 2790, 90 * s, height=620, z=-30, folder="Contraband")
        for i in range(7):
            d.place(PLANKS[i % 3], rng.randint(-1800, 1700), s * rng.randint(420, 2900), rng.randrange(360), rng.uniform(0.7, 1.0), z=-14, folder="Contraband")


def skyline(d):
    for s in (-1, 1):
        for i, (y, storeys) in enumerate(((790, 2), (1560, 3), (2330, 2), (3080, 3))):
            tenement(d, 2280 + 60 * (i % 2), s * y, 180, 460, 356, storeys, i + (s > 0))
        for i, x in enumerate((-1500, -760, 80, 860, 1610)):
            tenement(d, x, s * (3620 + 50 * (i % 2)), 90 * -s, 460, 350, 2 + (i % 2), i + 3)
        for i, (x, y) in enumerate(((3300, 520), (3400, 1500), (3350, 2600), (4300, 900), (4400, 2200))):
            tenement(d, x, s * y, 180, 620, 440, 3 + i % 2, i + 5, "Skyline")
    pieces.restyle_horizon(d, [TREE], [ROCK], ((LION, 700), (TORO, 900), (LION, 560)), bed, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_ThiefHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.26, 0.26, 0.27), 900, 0.86, 0.95), 60000, -260)
    d.place("ThiefMud", 0, 0, 0, folder="Ground")
    # Worn flagstones cover both banks and leave the canals open.
    # 닳은 판석이 양쪽 기슭을 덮고 운하 자리는 비워 둔다.
    for column, x in enumerate((-1837, -1435, -1033, -631, 71, 473, 875, 1277, 1679)):
        for j in range(-8, 9):
            if abs(j) > 6 and (column + j) % 2:
                continue
            d.place(abbey.FLAGS, x, j * 402, 90 * ((column * 3 + j) % 4), stretch=(1.01, 1.01, 1), z=-26 - (column + j) % 2, folder="Masonry")
    for j in (-1, 0, 1):
        d.place(abbey.FLAGS, -280, j * 402, 0, stretch=(0.76, 1.01, 1), z=-27, folder="Masonry")
    for x in (2081, 2483, 2885):
        d.place(abbey.FLAGS, x, 0, 0, stretch=(1.01, 1.01, 1), z=-26, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 1.2, "Inlay")
    canals(d)
    alley(d)
    skyline(d)
