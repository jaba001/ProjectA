from math import cos, hypot, radians, sin

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Arena/Meshes/SM_"
WALL = PACK + "Wall01"
RING = PACK + "Wall02"
STANDS = PACK + "Seats04"
TIERS = PACK + "Seats02"
CLOTHS = [PACK + f"FabricCover0{i}" for i in (1, 2, 3, 4)]
TILES = PACK + "RoofStoneMerged01"
SLAB = PACK + "Roof01"
DOOR = PACK + "Door02"
ARCH = PACK + "Door01Frame01"
LEAF = PACK + "Door01"
PALACE = PACK + "MainBuilding01"
RED_COLUMN = PACK + "RoundColumn04"
GREEN_COLUMN = PACK + "Pillar06"
BROKEN = [PACK + "Pillar08", PACK + "Pillar09"]
CAPITAL = PACK + "RoundColumn02"
EAGLE = PACK + "Statue01"
WINGED = PACK + "Statue02"
STONES = [PACK + "GroundStones01", PACK + "GroundStones02"]
RAIL = PACK + "Fence01"
PEDESTAL = PACK + "Fence02"
LANTERN = PACK + "Lantern03"
FLAGPOLE = PACK + "FlagPole01"
BLOCKS = [PACK + f"LargeBlock0{i}" for i in (1, 2, 3, 4)]
MEDAL = [PACK + "Ornament04", PACK + "Ornament01"]
BARRIER = [PACK + "WoodPlate01", PACK + "WoodPlate02"]
RACKS = ["/Game/Asian_town/Assets/support_weapons/sm_support_weapons_" + i for i in ("02", "04", "06", "08", "10")]
JARS = ["/Game/City_of_Brass_Props/Meshes/" + name for name in ("Barrel1", "Simple_Pot_Fat", "Simple_Pot_Tall")]
BRAZIER = "/Game/ModularLostRuinKit/Models/Props/SM_Large_Bowl"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
FLAG = L.DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02"
PALMS = [f"/Game/AncientTempleRuins/Environment/Foliage/Palm_Giant_01/SM_PalmGiant_01_{i}" for i in "ABCD"]

# High noon sun beats down on pale sand and stone.
# 한낮의 햇볕이 밝은 모래와 돌 위로 내리쬔다.
LOOK = {"sky": (8.8, (255, 236, 206), (0.62, 0.68, 0.76), -50, -54), "exposure": 0.66, "saturation": 0.94}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = JARS
SHOP_LIGHTS = ((548, 62, 196, 28, 412, (255, 206, 150)), (300, -150, 236, 14, 420, (255, 222, 190)))
CENTER = 60

# Crown and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕 형태와 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("tile", 404), ("eagle", 376), ("tile", 388), ("medal", 410), ("tile", 396), ("eagle", 384), ("medal", 392), ("tile", 412))
CROWNS = {"tile": 66, "eagle": 226, "medal": 196}
HALF_WIDTH = 250


def half(slot):
    crown, tall = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (tall + CROWNS[crown]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    crown, tall = FRONTS[slot]
    inn = slot == 7
    x0, x1 = (-190, 176) if inn else (-214, 192)
    middle, depth = (x0 + x1) / 2, x1 - x0
    lift = (tall + 14) / 720
    # Painted panels and lattice parapets repeat the arena wall at shop scale.
    # 붉은 벽판과 격자 난간으로 경기장 벽을 상점 크기에 맞춘다.
    for x, yaw in ((x1, -90), (x0, 90)):
        b.part(WALL, x, 0, -14, (2 * HALF_WIDTH / 1800, 1.0, lift), yaw)
    for s in (-1, 1):
        b.part(WALL, middle, s * HALF_WIDTH, -14, (depth / 1800, 1.0, lift), 0 if s > 0 else 180)
        for x in (x0, x1):
            b.part(PEDESTAL, x, s * HALF_WIDTH, -14, (1.0, 1.0, (tall + 30) / 112))
    b.part(DOOR, x1 + 32, -30 if inn else 0, -12, (0.88, 1.0, 0.72), -90)
    if crown == "tile":
        for sign in (-1, 1):
            b.part(TILES, middle + sign * depth / 4, 0, tall - 88, ((2 * HALF_WIDTH - 8) / 1200, (depth / 2 + 4) / 398, 0.33), -90 * sign)
    else:
        b.part(SLAB, middle, 0, tall - 24, ((depth + 34) / 886, (2 * HALF_WIDTH + 34) / 2002, 0.13))
        if crown == "eagle":
            b.part(CAPITAL, middle + 40, 0, tall + 26, (1.7, 1.7, 0.72))
            b.part(EAGLE, middle + 40, 0, tall + 76, (1.45, 1.45, 1.45), -90)
        else:
            b.part(MEDAL[0], middle + 60, 0, tall + 32, (1.24, 1.24, 1.24), 90, roll=-62)
            for s in (-1, 1):
                b.part(PEDESTAL, middle + 90, s * 180, tall + 26, (1.0, 1.0, 0.8))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(JARS[1], 240, -226, -12, (0.8, 0.8, 0.8))
        return b.actors
    b.part(CLOTHS[slot % 4], 316, 0, 258, (0.90, 0.78, 0.42), 180)
    for s in (-1, 1):
        b.part(GREEN_COLUMN if slot % 2 else RED_COLUMN, 432, s * 262, -14, (0.42, 0.42, 0.70) if slot % 2 else (0.86, 0.86, 0.70))
        b.part(FLAG, x1 + 14, s * 206, 70, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, DOOR, TILES if FRONTS[slot][0] == "tile" else SLAB])


def dunes(x, y):
    far = max(0, hypot(x - CENTER, y) - 2600)
    return -24 + 5 * sin(x / 240 + sin(y / 330)) + pieces.smooth(2600, 7000, far) * (260 + 140 * sin(x / 900) * sin(y / 1100))


def raked(x, y):
    # Trampled earth circles the centre and follows the main lanes.
    # 다져진 흙이 가운데를 돌고 주된 통로를 따라 이어진다.
    ring = abs(hypot(x - CENTER, y) - 1500)
    return min(1, max(0, 0.18 + 0.5 * (1 - pieces.smooth(140, 460, min(ring, abs(y)))) + 0.2 * sin(x / 187 + 1.3 * sin(y / 241))))


def prepare():
    material = pieces.surface("MI_ColosseumSand", "Sand_Near_01", "Dirt_Near_01", (0.80, 0.78, 0.74), (0.66, 0.58, 0.50))
    pieces.heightfield("ColosseumSand", dunes, raked, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(ARCH, 0, 0, -20, (1.42, 3.4, 1.30), -90)
    for s in (-1, 1):
        for x in (-50, 90):
            b.part(GREEN_COLUMN, x, s * 366, -20, (1.0, 1.0, 1.72))
        b.part(LEAF, 118, s * 338, -16, (1.32, 1.6, 1.24), 100 * s)
        b.part(WINGED, 20, s * 366, 738, (0.86, 0.86, 0.86), -90)
    b.part(SLAB, 20, 0, 664, (0.30, 0.46, 0.18))
    return b.actors


def coliseum(d):
    b = pieces.Builder(d, (CENTER, 0, 0), "Arena")
    # Eight arcs close the painted podium, and the stands climb behind it.
    # 곡선 조각 여덟 개로 벽을 두르고 그 뒤로 관중석을 올린다.
    for k in range(8):
        b.pivot(RING, 0, 0, -26, (1, 1, 1), 45 * k)
        b.pivot(STANDS, 0, 0, -26, (1, 1, 1), 45 * k)
    for k in range(24):
        a = radians(15 * k + 7.5)
        x, y = 3010 * cos(a), 3010 * sin(a)
        if abs(y) < 640 and x > 0:
            continue
        b.part(CAPITAL, x, y, 690, (1.2, 1.2, 0.6), 15 * k)
        b.part(EAGLE if k % 2 else PEDESTAL, x, y, 730, (1.7, 1.7, 1.7), 15 * k + 97.5)
    for k in range(16):
        a = radians(22.5 * k + 11.25)
        x, y = 4540 * cos(a), 4540 * sin(a)
        d.place(FLAGPOLE, CENTER + x, y, 22.5 * k, height=1150, z=1180, folder="Arena")
    # The champions' box stands over the exit road.
    # 출구 길 위에 우승자의 관람석을 세운다.
    b.part(PALACE, 3090, 0, -30, (0.62, 0.62, 0.56), 180)
    b.part(ARCH, 2790, 0, -20, (1.30, 2.4, 1.16), -90)
    for s in (-1, 1):
        b.part(LEAF, 2796, s * 126, -16, (1.26, 1.2, 1.12), -90)
        b.part(GREEN_COLUMN, 2720, s * 440, -20, (1.5, 1.5, 2.3))


def training(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Training")
    for s in (-1, 1):
        for x, y in ((780, 480), (-440, 800), (-1370, 510), (1470, 540), (1620, 1540)):
            d.place(PEDESTAL, x, s * y, 0, 0.92, z=-16, folder="Braziers")
            d.place(BRAZIER, x, s * y, 0, height=62, z=84, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 134, 0.85)
            d.light(x, s * y, 236, 40, 620, (255, 176, 100))
        # Fenced sparring yards hold weapon racks and timber barriers.
        # 울타리 두른 연습장에 무기 거치대와 나무 장벽을 둔다.
        for x, y, yaw in ((-80, 1530, 90), (250, 1530, 90), (85, 1330, 0), (85, 1730, 0)):
            b.part(RAIL, x, s * y, -18, (1.55 if yaw else 1.3, 1, 0.82), yaw)
        d.place(RACKS[0 if s > 0 else 1], 60, s * 1500, 90, 1.25, z=-16, folder="Training")
        d.place(RACKS[2 if s > 0 else 3], 120, s * 1600, -90, 1.25, z=-16, folder="Training")
        d.place(BARRIER[s > 0], -1660, s * 1120, 20 * s, 1.0, z=-14, folder="Training")
        d.place(BARRIER[s < 0], -1560, s * 1890, 80, 1.0, z=-14, folder="Training")
        d.place(TIERS, 120, s * 2380, 0 if s < 0 else 180, 1.2, z=-20, folder="Training")
        d.place(WINGED, -1640, s * 1500, 0, 1.0, z=66, folder="Statues")
        d.place(PEDESTAL, -1640, s * 1500, 0, stretch=(3.0, 3.0, 0.78), z=-18, folder="Statues")
        for i, (x, y) in enumerate(((120, 2080), (1640, 2180), (1900, 1300), (-1180, 2560), (720, 2660))):
            d.place(BROKEN[i % 2], x, s * y, 37 * i, 1.0, z=-24, folder="Ruins")
            d.place(BLOCKS[(i + (s > 0)) % 4], x + 150, s * y + 60, rng.randrange(360), size=rng.randint(120, 190), z=-26, folder="Ruins")


def compose(d):
    d.t.ground(L.ground_instance("MI_ColosseumHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.72, 0.66, 0.58), 900, 0.86, 0.95), 60000, -200)
    d.place("ColosseumSand", 0, 0, 0, folder="Ground")
    # Broad stones cross the sand from gate to gate.
    # 넓은 돌길이 모래를 가로질러 문과 문을 잇는다.
    for i in range(-3, 5):
        d.place(STONES[i % 2], i * 620 + 30, 0, 90 * (i % 4), stretch=(0.62, 0.62, 0.4), z=-46, folder="Masonry")
    for s in (-1, 1):
        for i in range(1, 5):
            for x in (640, -1290):
                d.place(STONES[(i + (x > 0)) % 2], x, s * i * 560, 90 * (i % 4), stretch=(0.56, 0.56, 0.36), z=-44, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 2.4, "Inlay")
    coliseum(d)
    training(d)
    pieces.restyle_horizon(d, PALMS, BLOCKS, ((WINGED, 700), (FLAGPOLE, 1500), (WINGED, 560)), dunes, lambda x, y: (x * max(1, 5600 / max(1, hypot(x, y))), y * max(1, 5600 / max(1, hypot(x, y)))))
