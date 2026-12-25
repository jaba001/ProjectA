from math import exp, sin

import BazaarOasis as oasis
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/TemplesOfCambodia/Environment/"
WILD = "/Game/TemplesOfCambodia/Foliage/"


def part(name):
    # Each mesh sits in a folder named after its set, such as TempleWall_02.
    # 메시마다 TempleWall_02처럼 묶음 이름과 같은 폴더에 들어 있다.
    group = name.split("_")
    return f"{PACK}{group[0]}_{group[1]}/sm_{name}"


def plant(name):
    group = name.replace("BushGroup", "Bush").split("_")
    return f"{WILD}{group[0]}_{group[1]}/sm_{name}"


DOORWAY = part("TempleEntrance_01_02")
FLANK = part("TempleEntrance_01_05")
WALLS = (part("TempleWall_02_03"), part("TempleEntrance_01_04"))
PLINTH = part("TempleWall_01_02")
ROOF = part("TempleRoof_01_01")
FACES = (part("Sculpture_03_02"), part("Sculpture_03_08"))
COLUMN = part("Column_01_02")
PILLAR = part("TempleColumn_01_01")
LINTEL = part("Relief_01_01")
SLAB = part("Pedestal_01_01")
RELIEF = [part(f"ReliefWall_01_0{i}") for i in (1, 2, 3)]
FLOORS = [part(name) for name in ("StoneFloor_01_01", "StoneFloor_01_02", "StoneFloor_01_03_damaged", "StoneFloor_01_04_damaged")]
LIONS = (part("Sculpture_02_01"), part("Sculpture_02_02"))
GUARDS = [part(f"Sculpture_04_0{i}") for i in (1, 2, 3, 4)]
ELEPHANTS = (part("Sculpture_05_01"), part("Sculpture_05_02"))
JARS = [part(f"Pottery_01_{i}") for i in ("03", "04", "06", "07")]
ROCKS = [part(name) for name in ("Rock_01_01", "Rock_04_01", "Rock_05_01", "BigRock_01_03")]
CLIFFS = [part(name) for name in ("BigRock_01_01", "BigRock_02_01", "BigRock_03_01")]
TREES = [plant(name) for name in ("Tree_01_01", "Tree_02_01", "Tree_03_01")]
SAPLINGS = [plant(name) for name in ("TreeSmall_01_01", "TreeSmall_01_02", "TreeSmall_01_03")]
FERNS = [plant(name) for name in ("Fern_01_01", "Fern_01_02", "Bush_01_02", "BushGroup_01_01", "Grass_01_02")]
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
BRAZIER = "/Game/ModularLostRuinKit/Models/Props/SM_Large_Bowl"

# Pale moonlight fills the jungle temple and braziers warm the shop fronts.
# 옅은 달빛이 밀림 사원을 채우고 화로가 상점 앞을 데운다.
LOOK = {"sky": (5.4, (196, 214, 255), (0.36, 0.50, 0.74), -42, -54), "exposure": 0.78, "saturation": 0.96}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [JARS[3], JARS[1]]
SHOP_LIGHTS = ((548, 62, 196, 40, 412, (255, 194, 130)), (300, -150, 236, 18, 420, (170, 200, 255)))
WATER = -112

# Wall height, wall set, roof stretch and whether a carved face crowns the shop; the last entry is the inn.
# 슬롯마다 벽 높이·벽 종류·지붕 배율·얼굴 조각 유무를 정하며 마지막은 여관이다.
FRONTS = ((352, 0, 0.42, True), (344, 1, 0.50, False), (360, 0, 0.46, False), (348, 1, 0.40, True), (356, 1, 0.48, False), (350, 0, 0.42, True), (346, 0, 0.52, False), (352, 1, 0.46, False))


def half(slot):
    height, _, rise, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + 546 * rise) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    height, kind, rise, face = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 200), 250
    tall = (height + 16) / 280
    b.around(WALLS[kind], 0, 0, -16, depth, width, 383, tall, 0.9, 34, (1, 2, 3))
    # The carved doorway keeps its own width and short flanking walls finish the front.
    # 조각 문은 원래 폭을 지키고 양옆은 짧은 벽으로 마감한다.
    b.part(DOORWAY, depth - 34, 0, -16, (1.02, 0.92, (height + 40) / 381), -90)
    b.part(RELIEF[1], depth - 66, 0, -16, (0.95, 1, 1.12), -90)
    for s in (-1, 1):
        b.part(FLANK, depth - 34, s * 192, -16, (0.55, 0.9, tall), -90)
    b.part(ROOF, 0, 0, height - 14, ((2 * depth + 44) / 477, (2 * width + 40) / 598, rise), 180)
    if face:
        b.part(FACES[slot % 2], depth + 14, 0, height + 6, (0.92, 0.8, 0.62), -90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LIONS[0], 236, -222, -12, (0.9, 0.9, 0.9), -90)
        return b.actors
    # Two temple columns carry a carved lintel and a stone canopy over the counter.
    # 사원 기둥 두 개가 조각 들보와 돌 처마를 받쳐 계산대를 덮는다.
    b.part(SLAB, 312, 0, 334, (228 / 123, 548 / 201, 0.5))
    for s in (-1, 1):
        b.part(COLUMN, 392, s * 238, -12, (0.86, 0.86, 0.85))
        b.part(LINTEL, 392, s * 127, 268, (1.0, 0.8, 0.92), -90)
        b.part(LINTEL, 296, s * 238, 268, (0.8, 0.8, 0.92), 90 - 90 * s + 90)
        b.part(JARS[(slot + (s > 0)) % 4], depth + 40, s * 206, -14, (0.9, 0.9, 0.9))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [DOORWAY, ROOF] + ([] if slot == 7 else [COLUMN, SLAB]))


def basin(x, y):
    # A moat rings the temple square and jungle mounds rise behind it.
    # 해자가 사원 광장을 두르고 그 뒤로 밀림 언덕이 솟는다.
    far = pieces.outside(x, y, 2120, 3420)
    moat = pieces.smooth(40, 260, far) * (1 - pieces.smooth(980, 1340, far))
    island = pieces.smooth(1900, 1500, abs(y)) * pieces.smooth(3150, 3500, x)
    rise = pieces.smooth(1100, 5200, far)
    return -36 + 5 * sin(x / 160) * sin(y / 180) - 190 * moat * (1 - island) + rise * (70 * sin(x / 480 + 0.5) * sin(y / 520) + 480 * rise)


def silt(x, y):
    low = pieces.smooth(-50, -100, basin(x, y))
    return min(1, max(0, 0.34 + low + 0.30 * sin(x / 243 + sin(y / 287)) + 0.12 * sin(x / 91) * sin(y / 107)))


def prepare():
    material = pieces.surface("MI_MoonJungle", "Grass_Near_01", "Dirt_Near_01", (0.42, 0.52, 0.36), (0.46, 0.44, 0.38))
    pieces.heightfield("MoonJungle", basin, silt, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(part("TempleEntrance_01_02"), 0, 0, -20, (1.55, 1.3, 1.5), -90)
    for s in (-1, 1):
        b.part(FLANK, 0, s * 330, -20, (1.0, 1.2, 1.45), -90)
        b.part(LIONS[s > 0], 150, s * 300, -14, (1.25, 1.25, 1.25), -90)
    b.part(FACES[0], 30, 0, 540, (1.3, 1.2, 1.15), -90)
    return b.actors


def enclosure(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(5):
            b.part((WALLS[0], RELIEF[0], WALLS[1])[i % 3], 2000, s * (650 + i * 560), -20, (1.4 if i % 3 != 1 else 1.5, 1.1 if i % 3 != 1 else 3, 0.92), 90)
            b.part(PILLAR, 1990, s * (930 + i * 560), -20, (0.95, 0.95, 0.84))
        for i in range(7):
            b.part(PLINTH, 1660 - i * 560, s * 3160, -20, (1.46, 0.9, 1.05), 0)
            b.part(COLUMN, 1940 - i * 560, s * 3160, -20, (1.2, 1.2, 0.62))
        for i in range(5):
            b.part(PLINTH, -1940, s * (760 + i * 540), -20, (1.4, 0.9, 0.7), 90)
        b.part(ROOF, 2010, s * 3230, 210, (0.92, 0.74, 0.62))
        b.part(PILLAR, 2010, s * 3230, -20, (2.8, 2.8, 0.66))


def court(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1480, 500)):
            d.place(BRAZIER, x, s * y, 0, height=104, z=-14, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 84, 1.1)
            d.light(x, s * y, 196, 62, 640, (255, 176, 104))
        for path, x, y, yaw, tall in (
            (ELEPHANTS[s > 0], 90, 1600, 90, 262), (GUARDS[0], 90, 2140, 180, 226), (GUARDS[2], 90, 2560, 180, 226), (GUARDS[1], -1640, 1020, 180, 232), (LIONS[0], -1640, 420, 90, 190),
        ):
            d.place(SLAB, x, s * y, 0, stretch=(1.35, 1.1, 1.2), z=-16, folder="Sentinels")
            d.place(path, x, s * y, yaw * s if yaw == 90 else yaw, height=tall, z=26, folder="Sentinels")
        for x, y in ((1760, 1100), (1730, 2920), (-1740, 2900), (60, 2960), (60, 1180)):
            d.place(SAPLINGS[(x + y) % 3], x, s * y, x % 360, height=560 if abs(x) > 500 else 400, z=-24, folder="Trees")
            d.place(ROCKS[(x + y) % 3], x + 80, s * (y - 50), y % 360, size=150, z=-22, folder="Rocks")
        for i in range(30):
            x, y = (rng.randint(-1840, 1820), s * rng.randint(2900, 3060)) if i < 18 else (rng.randint(-1860, -1700), s * rng.randint(320, 2900))
            d.place(rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(44, 92), z=-24, folder="Undergrowth")


def prasat(d, x, y, scale, base):
    # A sanctuary tower: four carved doorways under a stepped stone spire.
    # 네 방향 조각 문 위에 계단식 석탑을 얹은 성소다.
    b = pieces.Builder(d, (x, y, 180), "Temple")
    for angle, forward, side in ((-90, 210, 0), (0, 0, 210), (90, -210, 0), (180, 0, -210)):
        b.part(DOORWAY, forward * scale, side * scale, base, (1.62 * scale, scale, scale), angle)
    b.part(ROOF, 0, 0, base + 300 * scale, (1.12 * scale, 0.9 * scale, 0.9 * scale))
    b.part(ROOF, 0, 0, base + 560 * scale, (0.74 * scale, 0.6 * scale, 0.95 * scale), 90)
    for angle, forward, side in ((-90, 190, 0), (0, 0, 190), (180, 0, -190)):
        b.part(FACES[0], forward * scale, side * scale, base + 400 * scale, (1.1 * scale, scale, 0.9 * scale), angle)


def mount(d):
    # Three stepped terraces carry five towers over the moat.
    # 해자 건너 세 단 기단 위에 탑 다섯 기를 세운다.
    x0 = 4700
    b = pieces.Builder(d, (x0, 0, 180), "Temple")
    top = -60
    for depth, width, tall in ((1120, 1500, 330), (800, 1100, 300), (470, 700, 280)):
        for face, across in ((-90, True), (0, False), (180, False)):
            length = 2 * (width if across else depth)
            count = max(2, round(length / 580))
            step = length / count
            for i in range(count):
                along = -length / 2 + step * (i + 0.5)
                forward, side = (depth, along) if across else (along, width if face == 0 else -width)
                b.part(part("TempleWall_02_01"), forward, side, top, (step / 580, 1.1, (tall + 20) / 282), face)
        columns, rows = round(2 * depth / 520), round(2 * width / 520)
        for i in range(columns):
            for j in range(rows):
                b.part(FLOORS[(i + j) % 2], -depth + 2 * depth * (i + 0.5) / columns, -width + 2 * width * (j + 0.5) / rows, top + tall - 34, (2 * depth / columns / 250, 2 * width / rows / 250, 1))
        b.part(part("Stairs_01_04"), depth + 130, 0, top, (1.1, 1.0, (tall + 10) / 101))
        top += tall
        if depth == 1120:
            for s in (-1, 1):
                prasat(d, x0 - 900, s * 1260, 0.8, top)
        if depth == 800:
            for s in (-1, 1):
                prasat(d, x0 - 600, s * 880, 0.9, top)
    prasat(d, x0, 0, 1.75, top)
    d.light(x0 - 1500, 0, 700, 90, 2600, (150, 186, 255))


def jungle(d):
    rng = d.rng
    pieces.restyle_horizon(d, TREES, CLIFFS, ((ROOF, 700), (part("TempleColumn_01_04"), 900), (FACES[1], 620)), basin, lambda x, y: (x, y))
    for i in range(6):
        for j in (-1, 1):
            d.place(FLOORS[(i + j) % 4], 2230 + i * 380, j * 190, 90 * (i % 4), stretch=(1.52, 1.52, 1.4), z=-58, folder="Causeway")
        for s in (-1, 1):
            d.place(part("StairsSculpture_01_02"), 2230 + i * 380, s * 400, 90, stretch=(2.0, 1.52, 3.0), z=-24, folder="Causeway")
    for s in (-1, 1):
        for i in range(44):
            x, y = (rng.randint(3300, 6200), s * rng.randint(1850, 4500)) if i < 24 else (rng.randint(-2700, 3200), s * rng.randint(4500, 5400))
            z = basin(x, y)
            if z < WATER + 30:
                continue
            if i % 3 == 2:
                d.place(rng.choice(CLIFFS), x, y, rng.randrange(360), height=rng.randint(240, 420), z=z - 50, folder="Rocks")
            else:
                d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(980, 1500), z=z - 30, folder="Trees")
        for i in range(22):
            x, y = (rng.randint(2190, 2330), s * rng.randint(480, 3300)) if i < 10 else (rng.randint(-1900, 2100), s * rng.randint(3470, 3580))
            d.place(rng.choice(FERNS + ROCKS[:2]), x, y, rng.randrange(360), height=rng.randint(70, 130), z=basin(x, y) - 14, folder="Undergrowth")


def compose(d):
    d.t.ground(L.ground_instance("MI_MoonHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.26, 0.34, 0.28), 900, 0.86, 0.95), 60000, -260)
    d.place("MoonJungle", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_MoonMoat", oasis.LAKE_SURFACE, {"Water_MainColor": (0.010, 0.040, 0.070, 1), "Water_ShoreColor": (0.05, 0.13, 0.17, 1)}, {"Water_Metallic": 0.1, "Water_Roughness": 0.05})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # Worn sandstone blocks pave the square; grass takes over toward the edges.
    # 닳은 사암 판석으로 광장을 깔고 가장자리는 풀이 덮게 둔다.
    for i in range(-4, 5):
        for j in range(-7, 8):
            edge = abs(i) == 4 or abs(j) == 7
            if edge and (i * 5 + j * 3) % 3 == 0:
                continue
            index = (i * 7 + j * 3) % (4 if edge else 2)
            d.place(FLOORS[index], i * 402, j * 402, 90 * ((i * 3 + j) % 4), stretch=(1.61, 1.61, 1), z=-37 - (i + j) % 2, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 4, "Inlay")
    enclosure(d)
    court(d)
    mount(d)
    jungle(d)
