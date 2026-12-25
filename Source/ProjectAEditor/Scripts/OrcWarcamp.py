from math import exp, sin

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/ModularLostRuinKit/Models/"
STONE = PACK + "Structure/SM_"
ROCK = PACK + "Nature/Rocks/SM_"
PLANT = PACK + "Nature/Foliage/SM_Fol_"
WALL = STONE + "Rock_Wall_6X1_2"
DOOR = STONE + "Rock_Door_Arc_1X6"
PIER = STONE + "Rock_Wall_1X1_Tall"
TOWER = STONE + "Rock_Wall_4X4_Cyl"
DECK = STONE + "Wood_Plate_4X2"
FRAME = STONE + "Wood_Structure_2X2"
FENCE = STONE + "Wood_Fence_2X1"
CAGE = STONE + "Wood_Cage_2X2"
SPIKES = L.DMV + "/SM_Skeleton_Skull_01"
BOULDERS = [ROCK + f"Medium_Rock_{i}" for i in range(1, 7)]
MESAS = [ROCK + f"Plate_Rock_{i}" for i in range(1, 5)]
CLIFFS = [ROCK + f"Wall_Rock_Set_{i}" for i in (1, 2, 3, 4, 7)]
SCRUB = [PLANT + name for name in ("Grass_Hay_Set1", "Grass_Hay_Set2", "Grass_Hay_Set3", "Stick_1", "Bush_2")]
TREES = [PLANT + name for name in ("TreeB_1", "TreeB_2", "TreeA_2")]
FLAG = L.DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"

# Low red sun over a dusty canyon.
# 먼지 낀 협곡에 낮은 붉은 해가 비친다.
LOOK = {"sky": (8.6, (255, 232, 208), (0.62, 0.66, 0.76), -42, -58), "exposure": 0.78, "saturation": 0.80}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [PACK + "Props/SM_Barrel", PACK + "Props/SM_WoodenBox1"]
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 188, 120)), (300, -150, 236, 14, 420, (255, 210, 164)))

# Shape and wall height of each slot; the last entry is the inn.
# 슬롯마다 형태와 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("deck", 330), ("tower", 316), ("cage", 322), ("deck", 344), ("tower", 326), ("cage", 312), ("deck", 336), ("deck", 322))
CROWNS = {"deck": 214, "tower": 318, "cage": 260}


def half(slot):
    style, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[style]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (172 if inn else 212), 250
    b.around(WALL, 0, 0, -26, depth, width, 604, (height + 26) / 270, 1.1, 40, (1, 2, 3))
    b.part(DOOR, depth - 48, 0, -26, (0.98, 1.0, (height + 26) / 321), -90)
    for i in (-1, 1):
        for s in (-1, 1):
            b.part(PIER, i * (depth - 34), s * (width - 26), -30, (0.86, 0.86, (height + 74) / 384), 90 * (i + s))
    for s in (-1, 1):
        b.part(DECK, 0, s * width / 2, height - 14, ((depth * 2 + 40) / 198, (width + 20) / 404, 1.3))
    if style == "deck":
        # A scavenged watch platform stands on the roof.
        # 주워 온 목재로 지붕 위에 망루를 세운다.
        b.part(FRAME, -46, 92 if slot % 2 else -92, height + 8, (1.12, 1.12, 0.84), 7 * slot)
    elif style == "tower":
        b.part(TOWER, -66, 86 if slot % 4 else -86, height - 40, (0.66, 0.66, 0.84), 40 * slot)
    else:
        b.part(CAGE, -60, 96, height + 8, (0.9, 0.9, 0.66), 90)
        b.part(PACK + "Props/SM_WoodenBox1", 60, -112, height + 8, (1.0, 1.0, 1.0), 24)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "Props/SM_Large_Bowl", 246, -222, -16, (1.0, 1.0, 1.1))
        x, y = d.t.offset(*location, 246, -222)
        d.t.fx(FIRE, x, y, 74, 0.62)
        return b.actors
    # Rough planks on heavy posts shade the counter.
    # 굵은 기둥에 거친 판자를 얹어 계산대를 가린다.
    b.part(STONE + "Wood_Structure_4X2", 344, 0, 268, (0.66, 2.55, 1.4), 0)
    for s in (-1, 1):
        b.part(STONE + "Wood_Structure_1X2", 424, s * 236, -20, (1.0, 1.15, 1.13), 90 + 90 * s)
        b.part(FLAG, depth + 14, s * 206, 64, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, DOOR, DECK])


def canyon(x, y):
    far = pieces.outside(x, y, 2260, 3420)
    climb = pieces.smooth(500, 3600, far)
    steps = climb * 700 + 90 * sin(climb * 14)
    return -34 + (steps + 180 * sin(x / 1240) * sin(y / 990)) * pieces.smooth(0, 1200, far) + 9 * sin(x / 151) * sin(y / 173)


def dust(x, y):
    lanes = min(abs(y), abs(x - 640) * 0.8, abs(x + 1290) * 0.8)
    return min(1, 0.9 * (1 - pieces.smooth(120, 560, lanes)) + 0.3 + 0.3 * sin(x / 223 + 1.3 * sin(y / 311)))


def prepare():
    material = pieces.surface("MI_OrcCanyon", "Rock_Near_01", "Dirt_Near_01", (0.88, 0.60, 0.44), (0.90, 0.66, 0.50))
    pieces.heightfield("OrcCanyon", canyon, dust, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(STONE + "Rock_Arc_1X5", 0, 0, -30, (1.42, 1.9, 1.9), -90)
    for s in (-1, 1):
        b.part(FLAG, 120, s * 330, 70, (1.4, 1.4, 1.2), 0)
        b.part(SPIKES, 96, s * 190, 560, (5.0, 5.0, 5.0), 0)
    return b.actors


def palisade(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        b.part(TOWER, 1910, s * 560, -30, (0.86, 0.86, 1.24), 60 * s)
        b.part(FRAME, 1910, s * 560, 470, (1.5, 1.5, 0.9), 12 * s)
        b.part(TOWER, 1960, s * 3260, -30, (1.05, 1.05, 1.1), 20 * s)
        for i in range(6):
            b.part(FENCE, 1980, s * (860 + i * 392), -30, (1.95, 2.2, 1.55 + 0.14 * (i % 3)), 90 + 4 * (i % 3 - 1))
        for i in range(9):
            b.part(FENCE, 1660 - i * 398, s * 3320, -30, (1.95, 2.0, 0.9 + 0.1 * (i % 3)), 90 - 90 * s + 4 * (i % 3 - 1))
        for i in range(5):
            b.part(STONE + ("Rock_Wall_6X1", "Broken_Wall_6X1")[i % 2], -1930, s * (640 + i * 590), -30, (0.98, 1.1, (0.9, 0.5)[i % 2]), 90)


def camp(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(PACK + "Props/SM_Large_Bowl", x, s * y, 0, height=132, z=-16, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 104, 1.1)
            d.light(x, s * y, 215, 66, 660, (255, 158, 74))
        # War spoils and cages crowd the great fire between the shop rows.
        # 상점 줄 사이 큰 모닥불 둘레에 전리품과 우리를 둔다.
        d.place(PACK + "Props/Debris/SM_Wood_Pile_2X2", 90, s * 1560, 30 * s, height=64, z=-20, folder="Camp")
        d.t.fx(FIRE, 90, s * 1560, 4, 1.5)
        d.light(90, s * 1560, 150, 84, 760, (255, 148, 66))
        for name, x, y, yaw, tall in (
            ("Props/SM_Cannon", 90, 2060, 90, 150), ("Props/SM_WoodenBox1", 60, 2480, 14, 118), ("Props/SM_Barrel", 150, 2570, 0, 112), ("Structure/SM_Wood_Cage_2X2", -1640, 1480, 30, 380), ("Props/Debris/SM_Wood_Pile_2X2", -1640, 2230, 20, 70),
            ("Props/SM_Broken_Cage", 1690, 1530, 60, 96), ("Props/SM_Barrel", 1710, 2560, 0, 112), ("Nature/Rocks/SM_Relic_Rock_1", 1560, 900, 180, 420), ("Nature/Rocks/SM_Relic_Rock_4", -1650, 1010, 0, 360),
        ):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-20, folder="Stores")
        d.place(L.WEAPONS + "/Props/Interior/SM_Weapon_rack_1", -60, s * 1830, 90 * s, height=214, z=-16, folder="Stores")
        for i in range(30):
            x, y = (rng.randint(-1840, 1800), s * rng.randint(3020, 3270)) if i < 18 else (rng.randint(-1880, -1720), s * rng.randint(330, 3150))
            d.place(rng.choice(SCRUB), x, y, rng.randrange(360), height=rng.randint(34, 92), z=-26, folder="Undergrowth")


def badlands(d):
    rng = d.rng
    pieces.restyle_horizon(d, MESAS, BOULDERS, ((PACK + "Structure/Compositions/SM_Composition_4X4", 1500), (PACK + "Structure/Compositions/SM_Composition_4X5", 1100), (TOWER, 1000)), canyon, lambda x, y: (x, y))
    for s in (-1, 1):
        for i, (x, y, yaw, scale) in enumerate(((3300, 2050, 90, 1.0), (4900, 1100, 100, 1.5), (4700, 3500, 60, 1.35), (1400, 4700, 90 - 90 * s, 1.0), (-1500, 4650, 90 - 90 * s, 0.9))):
            d.place(CLIFFS[i % 5], x, s * y, yaw, scale, z=canyon(x, y) - 190, folder="Cliffs")
        for x, y, name, scale in ((2950, 1050, "4X5", 1.1), (3050, 3050, "3X5", 1.2), (4050, 1700, "4X4", 1.05)):
            d.place(PACK + "Structure/Compositions/SM_Composition_" + name, x, s * y, 180, scale, z=canyon(x, y) - 30, folder="Ruins")
        for i in range(28):
            x, y = (rng.randint(2450, 4600), s * rng.randint(420, 3300)) if i < 12 else (rng.randint(-2600, 4000), s * rng.randint(3560, 4500))
            path = (MESAS + BOULDERS)[i % 10]
            d.place(path, x, y, rng.randrange(360), height=rng.randint(130, 460), z=canyon(x, y) - 50, folder="Rocks")
        for i in range(16):
            x, y = rng.randint(-2300, 4000), s * rng.randint(3560, 4400)
            d.place(TREES[i % 3] if i % 4 == 0 else rng.choice(SCRUB), x, y, rng.randrange(360), height=rng.randint(320, 520) if i % 4 == 0 else rng.randint(60, 130), z=canyon(x, y) - 14, folder="Undergrowth")


def compose(d):
    d.t.ground(L.ground_instance("MI_OrcHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.80, 0.58, 0.44), 900, 0.86, 0.95), 60000, -190)
    d.place("OrcCanyon", 0, 0, 0, folder="Ground")
    # Broken slabs cover the busiest ground and leave the edges to bare earth.
    # 사람이 많이 다니는 곳만 깨진 돌판으로 덮고 가장자리는 흙으로 남긴다.
    for i in range(-3, 4):
        for j in range(-5, 6):
            if abs(j) < 5 or (i + j) % 2:
                d.place(STONE + "Block_Floor_6X6", i * 606, j * 602, 90 * ((i * 3 + j) % 4), stretch=(1, 1, 0.8), z=-34 - (i * i + j) % 3 * 2, folder="Masonry")
    for i in range(5):
        for s in (-1, 1):
            x = s * (2420 + i * 420)
            d.place(STONE + "Block_Floor_4X2", x, 40 * sin(i), 90 * (i % 2), stretch=(1.6, 1.6, 0.8), z=canyon(x, 0) - 14, folder="Road")
    d.place(STONE + "Symbolic_Structure_4X4", 0, 0, 0, stretch=(1.4, 1.4, 0.3), z=-20, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    palisade(d)
    camp(d)
    badlands(d)
