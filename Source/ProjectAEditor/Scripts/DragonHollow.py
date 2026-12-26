from math import exp, sin

import CrimsonAbbey as abbey
import OrcWarcamp as ruins
import TownSetPieces as pieces
import TownThemeLib as L

CAVE = "/Game/DragonCave/Meshes/SM_"
TEMPLE = "/Game/Dragon_Rise/Meshes/SM_"
WALLS = (CAVE + "StoneWall02", CAVE + "StoneWall03")
SLAB = CAVE + "BridgeFloor01"
POST = CAVE + "BridgeRailDetail01"
RIBS = CAVE + "Skeleton02"
HOARD = [CAVE + f"TreasurePile0{i}" for i in (2, 3, 4)]
SPIRES = [CAVE + f"InfernoRock0{i}" for i in (1, 2, 3, 4)]
STONES = [CAVE + f"InfernoRock0{i}" for i in (5, 6, 7)]
TREES = [CAVE + f"DeadTree0{i}" for i in (1, 2, 3)]
PLATFORM = TEMPLE + "Ceiling"
PILLAR = TEMPLE + "Pillar_00"
FIRE = ruins.FIRE
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"
EMBER = (255, 132, 62)

# A low red sun gilds the shrine while braziers burn along the processional way.
# 낮게 걸린 붉은 해가 신전의 금장식을 비추고 참배로를 따라 화로가 탄다.
LOOK = {"sky": (6.2, (255, 206, 160), (0.52, 0.42, 0.40), -34, -48), "exposure": 0.66, "saturation": 0.92}
OVERVIEW = ((-5160, 0, 4080), (640, 0, 760), 60)
COUNTER = ruins.COUNTER
CRATES = [CAVE + "Vase01", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((548, 62, 196, 36, 412, (255, 190, 128)), (300, -150, 236, 18, 420, EMBER))

# The way climbs from the court to the altar terrace and on to the throne. Two shops stand on the terrace.
# 참배로는 마당에서 제단으로, 다시 왕좌로 올라간다. 상점 두 채는 제단 위에 선다.
TERRACE = 120
THRONE = 290
LAYOUT = ([(2090, -1210, 170), (700, -2160, 140), (-690, -2380, 158), (-820, -1170, 173), (2090, 1210, 190), (700, 2160, 220), (-690, 2380, 202)], (-930, 1170))
LIFTS = {0: TERRACE, 4: TERRACE, "exit": TERRACE}
EXIT = (2330, 0, 180)

# Hall type of each slot and the height of its click volume; the last entry is the inn.
# 슬롯마다 신전 건물 종류와 선택 영역 높이를 정하며 마지막은 여관이다.
FRONTS = (("hall", 640), ("arch", 690), ("apse", 620), ("vault", 650), ("vault", 650), ("apse", 620), ("arch", 690), ("hall", 640))


def half(slot):
    return (303 if slot == 7 else 438, 306, FRONTS[slot][1] / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style = FRONTS[slot][0]
    inn = slot == 7
    front = 196 if inn else 610
    if style == "hall":
        # An open hall with two arches shelters the host.
        # 아치 두 개가 이어진 열린 전각이 주인을 덮는다.
        b.part(TEMPLE + "Wall_Side", front - 309, 0, -20, (0.115, 0.128, 0.115))
    elif style == "arch":
        b.part(TEMPLE + "Walkway_Gate", 300, 0, -20, (0.70, 0.26, 0.172))
        for s in (-1, 1):
            b.part(TEMPLE + "Pillar_W_Statue01", 420, s * 292, -20, (0.42, 0.42, 0.30))
    elif style == "apse":
        b.part(TEMPLE + "Combined_Walls", 96, 0, -20, (0.115, 0.104, 0.110), 180)
        b.part(SLAB, 344, 0, 282, (0.30, 0.62, 0.7))
        for s in (-1, 1):
            b.part(POST, 420, s * 236, -16, (0.44, 0.34, 0.42))
    else:
        for i in (-1, 1):
            for s in (-1, 1):
                b.part(PILLAR, 300 + i * 232, s * 240, -20, (0.15, 0.13, 0.071))
        b.part(TEMPLE + "Roof_02", 300, 0, 300, (0.165, 0.175, 0.165))
    if style != "apse":
        # Rough cave stone closes the back of every open hall.
        # 열린 전각 뒤쪽은 거친 동굴 돌벽으로 막는다.
        for i in (-1, 1):
            b.part(WALLS[(slot + i) % 2], front - 560 if style == "hall" else 40, i * 128, -26, (1.3, 1.1, 1.02), 90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(HOARD[0], 226, -206, -14, (0.7, 0.7, 1), 90)
        return b.actors
    for s in (-1, 1):
        b.part(HOARD[(slot + (s > 0)) % 3], 226, s * 226, -14, (0.62, 0.62, 0.9), 70 * s)
        b.part(ruins.FLAG, 96, s * 150, 74, (0.82, 0.82, 0.62), 0)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    body = {"hall": "Wall_Side", "arch": "Walkway_Gate", "apse": "Combined_Walls", "vault": "Roof_02"}[FRONTS[slot][0]]
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [TEMPLE + body])


def hollow(x, y):
    # A bowl of ash rises to a ledge behind the throne.
    # 잿빛 분지가 왕좌 뒤 바위턱으로 이어진다.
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
    # The pack's tall arch frames the throne beyond it.
    # 팩의 높은 아치가 그 너머 왕좌를 액자처럼 두른다.
    b = pieces.Builder(d, EXIT, "Waygate")
    b.part(TEMPLE + "Walkway_Gate", 0, 0, -14, (0.32, 0.36, 0.185))
    for s in (-1, 1):
        b.part(TEMPLE + "Pillar_W_Statue01", 60, s * 470, -14, (0.7, 0.7, 0.36))
    return b.actors


def block(d, x, y, depth, width, low, high, folder="Terrace"):
    # The pack's framed ceiling panel makes solid steps and platforms.
    # 테두리가 있는 천장 판을 계단과 단상으로 쓴다.
    d.place(PLATFORM, x, y, 0, stretch=(depth / 2590, width / 2590, (high - low) / 221), z=low, folder=folder)


def stairs(d, x, width, low, high, count, tread=84):
    for i in range(count):
        block(d, x - (count - i - 0.5) * tread, 0, tread + 6, width + (count - i) * 70, low, low + (high - low) * (i + 1) / (count + 1))


def brazier(d, x, y, z=0):
    d.place(ruins.PACK + "Props/SM_Large_Bowl", x, y, 0, height=124, z=z - 16, folder="Braziers")
    d.t.fx(FIRE, x, y, z + 98, 1.1)
    d.light(x, y, z + 210, 60, 700, EMBER)


def sanctum(d):
    # Three levels: court, altar terrace and throne.
    # 마당, 제단, 왕좌의 세 단으로 이어진다.
    for y in (-1700, 0, 1700):
        block(d, 2300, y, 1700, 1704, -40, TERRACE)
    stairs(d, 1450, 1100, -40, TERRACE, 3)
    block(d, 3560, 0, 960, 2300, -40, THRONE)
    stairs(d, 3080, 1300, TERRACE - 10, THRONE, 4, 72)
    d.place(TEMPLE + "ThroneChair", 3440, 0, 90, 1.25, z=THRONE - 4, folder="Throne")
    d.place(TEMPLE + "Throne_02", 4020, 0, 180, 0.50, z=THRONE - 60, folder="Throne")
    d.place(TEMPLE + "Dragons", 3760, 0, 180, 0.60, z=THRONE + 120, folder="Throne")
    d.light(3300, 0, THRONE + 420, 120, 1700, (255, 190, 110))
    for s in (-1, 1):
        brazier(d, 1640, s * 640, TERRACE)
        brazier(d, 3230, s * 820, THRONE)
        for x in (2900, 3900):
            d.place(PILLAR, x, s * 1500, 0, stretch=(0.34, 0.34, 0.36), z=-30, folder="Throne")
        # Curved arcades embrace the throne from both sides.
        # 굽은 회랑이 양쪽에서 왕좌를 감싼다.
        d.place(TEMPLE + "Walkway_Bend", 3950, s * 2700, 180 if s > 0 else 270, 0.78, z=-40, folder="Arcade")
        for i in range(7):
            d.place(TEMPLE + ("Railing_01"), 1462, s * (760 + 312 * i), 90, z=TERRACE - 4, folder="Terrace")


def court(d):
    rng = d.rng
    for s in (-1, 1):
        # Arcades close both long sides of the court.
        # 마당의 긴 두 변을 회랑으로 두른다.
        for i in range(6):
            d.place(TEMPLE + ("Walkway_001" if i % 2 else "Walkway_002"), 1040 - 640 * i, s * 3180, 0, 0.56, z=-30, folder="Arcade")
        for x, y in ((1140, 620), (-420, 1080), (-1500, 560)):
            brazier(d, x, s * y)
        for x in (420, -1040, -1900):
            d.place(TEMPLE + "Lamp_01", x, s * 560, 90, 0.8, z=-14, folder="Lamps")
        for i, (x, y) in enumerate(((80, 1560), (-1560, 1730), (1240, 1420))):
            d.place(HOARD[i], x, s * y, 60 * i, 1.5, z=-16, folder="Hoard")
        d.place(RIBS, -1760, s * 2520, 40 * s, 7.0, z=-70, roll=74, folder="Bones")
        for i in range(16):
            x, y = rng.randint(-2100, 1300), s * rng.randint(2820, 2960)
            d.place(STONES[i % 3], x, y, rng.randrange(360), rng.uniform(0.8, 1.5), z=-26, folder="Rubble")


def wilds(d):
    rng = d.rng
    pieces.restyle_horizon(d, TREES, SPIRES + STONES, ((SPIRES[0], 1500), (SPIRES[1], 1200), (SPIRES[3], 1700)), hollow, lambda x, y: (x, y))
    for s in (-1, 1):
        for i in range(46):
            x, y = (rng.randint(5200, 7400), s * rng.randint(0, 5200)) if i < 24 else (rng.randint(-2400, 4600), s * rng.randint(3900, 5600))
            z = hollow(x, y)
            if i % 4 == 0:
                d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(420, 760), z=z - 20, folder="DeadTrees")
            else:
                d.place(SPIRES[i % 4], x, y, rng.randrange(360), height=rng.randint(320, 1150), z=z - 90, folder="Rocks")
        d.t.fx(SMOKE, 3000, s * 3300, hollow(3000, 3300) + 20, 2.4)


def compose(d):
    d.t.ground(L.ground_instance("MI_DragonHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.50, 0.45, 0.42), 900, 0.86, 0.95), 60000, -210)
    d.place("DragonHollow", 0, 0, 0, folder="Ground")
    # Flagstones cover the court, the way in and the lanes to the side halls.
    # 마당과 진입로, 옆 전각으로 가는 길에 판석을 깐다.
    for i in range(-6, 4):
        for j in range(-4, 5):
            x, y = i * 402 + 100, j * 402
            if abs(j) <= 2 or -1450 < x < 900:
                d.place(abbey.FLAGS, x, y, 90 * ((i * 3 + j) % 4), stretch=(1.004, 1.004, 1), z=-24 - (i * i + j) % 2, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 6, "Inlay")
    sanctum(d)
    court(d)
    wilds(d)
