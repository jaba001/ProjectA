from math import cos, exp, radians, sin

import unreal

import BazaarOasis as oasis
import TownSetPieces as pieces
import TownThemeLib as L

TENTS = "/Game/SkyTown/Meshes/SM_Tents01_"
CANOPY = TENTS + "Item04"
LEAN = TENTS + "Item06"
AWNING = TENTS + "Item10"
PAVILION = TENTS + "Item01"
GUYED = TENTS + "Item03"
PENNANTS = ["/Game/SkyTown/Meshes/SM_FlagsSky01_6m", "/Game/SkyTown/Meshes/SM_FlagsSky03_6m"]
FIREPIT = "/Game/SkyTown/Meshes/SM_FirePit01"
BRASS = "/Game/City_of_Brass_Props/Meshes/"
SCREEN = BRASS + "BedScreen"
DRAPED = [oasis.PROP + "Rug_0" + i for i in ("1d", "2e", "3e", "2d", "1e")]
RUGS = [oasis.PROP + "Rug_0" + i for i in ("1a", "2a", "3a")]
ROLLED = [oasis.PROP + "Rug_0" + i for i in ("1c", "2g", "3c")]
POTS = [BRASS + name for name in ("GardenPots01b", "GardenPots04b_Ex", "Simple_Pot_Tall", "Simple_Pot_Fat")]
LANTERN = BRASS + "Lantern_Large_Ex"
HOOKAH = BRASS + "Hookah01"
CHESTS = [BRASS + name for name in ("Chest_Variant01_Ex", "Box_Large_Closed", "Box_Long")]
BENCH = BRASS + "Simple_Bench"
STALL = BRASS + "Stall01"
CARTS = [f"/Game/Asian_town/Assets/Cart/SM_cart_0{i}" for i in (1, 2, 3, 4)]
WAGON = "/Game/Dwarven_city/Meshes/Cart/SM_Wagon"
BARROW = oasis.PROP + "WheelBarrow_01a"
POLE = "/Game/Arena/Meshes/SM_Wood05"
CLOTH = "/Game/Arena/Meshes/SM_FabricCover01"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
CLIFFS = ["/Game/ModularLostRuinKit/Models/Nature/Rocks/SM_Medium_Rock_" + i for i in "1246"]

# Golden evening light rakes across the camp.
# 금빛 저녁 햇살이 야영지를 비스듬히 비춘다.
LOOK = {"sky": (8.2, (255, 230, 200), (0.84, 0.86, 0.92), -40, -48), "exposure": 0.52, "saturation": 0.86}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (oasis.PROP + "Table_Wood_02a", 196)
CRATES = [oasis.PROP + "WoodCrate_02a", oasis.PROP + "WeaverBasket_03a", POTS[3]]
SHOP_LIGHTS = ((548, 62, 196, 36, 412, (255, 192, 124)), (300, -150, 236, 44, 460, (255, 214, 168)))

# Linen, ridge height and whether a second canopy tops the tent; the last entry is the inn.
# 슬롯마다 천·용마루 높이·위 차양 여부를 정하며 마지막은 여관이다.
FRONTS = (("01b", 392, False), ("02a", 412, True), ("01c", 400, False), ("01e", 396, True), ("02b", 398, False), ("01c", 402, True), ("01b", 394, True), ("01a", 390, False))


def linen(code):
    return {"MI_Tents01": unreal.load_asset(oasis.CLOTH + code)}


def half(slot):
    _, ridge, second = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (ridge + (150 if second else 40)) / 2)


def hang(b, path, forward, side, z, angle, wide=1.0, tall=1.0):
    # Stand a rug on edge so it reads as a woven wall.
    # 양탄자를 세워 천막의 벽으로 쓴다.
    b.part(path, forward, side, z, (wide, tall, 1), angle, roll=90)


def facade(d, slot, location, group):
    code, ridge, second = FRONTS[slot]
    b = pieces.Builder(d, location, group, linen(code))
    inn = slot == 7
    crest = 20 if inn else 60
    reach = 250 if inn else 440
    width = 1.10
    # Tall front canopy, sloping back wall, and woven rugs for sides.
    # 높은 앞 차양과 비스듬한 뒤 천, 양탄자 옆벽으로 짓는다.
    b.part(CANOPY, (crest + reach) / 2, 0, -18, ((reach - crest) / 394, width, ridge / 400), 0)
    b.part(LEAN, (crest - 232) / 2, 0, -18, ((crest + 232) / 394, width, ridge / 202), 180)
    for s in (-1, 1):
        for n in range(2):
            hang(b, RUGS[(slot + n + (s > 0)) % 3], crest - 40 - 150 * n, s * (262 - 12 * n), -14, 0, 0.84, 1.20 - 0.34 * n)
        b.part(POLE, crest + 6, s * 266, -18, (0.24, 0.24, (ridge + 34) / 520))
    for n in range(3):
        hang(b, RUGS[(slot + n) % 3], crest + 18, (n - 1) * 172, -14, 90, 0.82, 1.30)
    b.part(RUGS[(slot + 1) % 3], crest + 215 if not inn else 170, 0, -11, (1.5, 1.6, 1), 90)
    if second:
        b.part(AWNING, crest - 20, 0, ridge - 150, (1.25, 0.78, 0.98), 0)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LANTERN, 236, -226, -12, (0.72, 0.72, 0.72))
        return b.actors
    for s in (-1, 1):
        b.part(LANTERN, 392, s * 246, -14, (0.62, 0.62, 0.62))
        b.part(POTS[(slot + (s > 0)) % 4], 150, s * 214, -12, (0.7, 0.7, 0.7))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [CANOPY, LEAN, POLE])


def steppe(x, y):
    far = pieces.outside(x, y, 2200, 3300)
    return -26 + 7 * sin(x / 260 + sin(y / 340)) + pieces.smooth(100, 4800, far) * (420 + 260 * sin(x / 980 + 0.7) * sin(y / 1160))


def tracks(x, y):
    # Wheel ruts run through the camp and out along the road.
    # 수레바퀴 자국이 야영지를 지나 길을 따라 이어진다.
    lane = min(abs(y - 60 * sin(x / 700)), abs(x - 640) * 0.8, abs(x + 1290) * 0.8)
    rut = exp(-((lane - 90) / 40) ** 2)
    return min(1, max(0, 0.85 * (1 - pieces.smooth(160, 560, lane)) + 0.2 * rut + 0.22 + 0.24 * sin(x / 233 + 1.4 * sin(y / 287))))


def prepare():
    material = pieces.surface("MI_CaravanSteppe", "Grass_Near_01", "Sand_Near_01", (0.86, 0.80, 0.56), (0.74, 0.71, 0.68))
    pieces.heightfield("CaravanSteppe", steppe, tracks, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", linen("01c"))
    for s in (-1, 1):
        b.part(POLE, 0, s * 344, -40, (1.05, 1.05, 1.34))
        b.part(POLE, 30, s * 410, -40, (0.8, 0.8, 1.1))
        b.part(LANTERN, 70, s * 300, -14, (1.0, 1.0, 1.0))
        hang(b, RUGS[int(s > 0)], 46, s * 344, 300, 90, 0.62, 1.05)
    b.part(POLE, 0, -430, 560, (0.8, 0.8, 1.66), roll=90)
    b.part(CLOTH, 60, 0, 520, (0.62, 0.92, 0.5), 180)
    return b.actors


def camp(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Camp")
    for s in (-1, 1):
        # Travellers gather on carpets around each fire.
        # 여행자들이 양탄자를 깔고 모닥불에 둘러앉는 자리다.
        x, y = 90, s * 1530
        d.place(FIREPIT, x, y, 0, height=60, z=-20, folder="Fires")
        d.t.fx(FIRE, x, y, 24, 1.3)
        d.light(x, y, 120, 70, 900, (255, 166, 92))
        for n in range(4):
            a = radians(90 * n + 45)
            d.place(RUGS[(n + (s > 0)) % 3], x + 245 * cos(a), y + 245 * sin(a), 90 * n + 45, 0.92, z=-11, folder="Fires")
            d.place(oasis.PROP + "Pillow_01a", x + 215 * cos(a), y + 215 * sin(a), 40 * n, 1.2, z=-8, folder="Fires")
        d.place(HOOKAH, x + 160, y + 40, 30, 1.0, z=-12, folder="Fires")
        for i, (x, y, yaw) in enumerate(((1620, 1540, 200), (-1660, 1500, 20), (-1240, 2620, -30), (120, 2480, 90))):
            d.place(CARTS[(i + (s > 0)) % 4], x, s * y, yaw * s, 1.12, z=-18, folder="Wagons")
        for x, y in ((1660, 760), (110, 2880), (-1640, 2660), (1720, 2560)):
            d.place(WAGON if x > 0 else BARROW, x, s * y, rng.randrange(360), height=120, z=-18, folder="Wagons")
            for n in range(6):
                d.place((CHESTS + ROLLED + CRATES + DRAPED[:2])[(n * 3 + (s > 0)) % 11], x + rng.randint(-150, 150), s * y + rng.randint(-150, 150), rng.randrange(360), rng.uniform(0.7, 0.95), z=-16, folder="Cargo")
        for x, y in ((760, 470), (-440, 790), (-1380, 500), (1500, 470)):
            d.place(POLE, x, s * y, 0, stretch=(0.26, 0.26, 0.86), z=-30, folder="Lamps")
            d.place(LANTERN, x, s * (y - 40), 0, 0.5, z=236, folder="Lamps")
            d.light(x, s * (y - 40), 240, 30, 620, (255, 192, 116))
        # Pennant strings link the lamp poles over the lanes.
        # 등 기둥 사이로 작은 깃발 줄을 잇는다.
        poles = ((1500, 470), (760, 470), (-440, 790), (-1380, 500))
        for i, (start, end) in enumerate(zip(poles, poles[1:])):
            pieces.garland(d, PENNANTS[i % 2], (start[0], s * start[1], 330), (end[0], s * end[1], 330), "Pennants")
        for i, (x, y) in enumerate(((1690, 1080), (1740, 2060), (-1840, 620), (-1820, 2880), (60, 3000), (1840, 2980))):
            d.place(oasis.PALMS[i % 3], x, s * y, rng.randrange(360), height=rng.randint(620, 860), z=-34, folder="Palms")
        d.place(STALL, 1640, s * 2220, 200 * s, 1.05, z=-16, folder="Cargo")
        for i in range(16):
            d.place(oasis.REEDS[i % 2], rng.randint(-1850, 1800), s * rng.randint(2860, 3120), rng.randrange(360), height=rng.randint(50, 96), z=-28, folder="Grass")


def horizon(d):
    rng = d.rng
    for s in (-1, 1):
        for i, (x, y, yaw) in enumerate(((2450, 900, 190), (2500, 2000, 160), (3300, 1400, 200), (3350, 2700, 150), (900, 3650, -90), (-500, 3700, -80), (-1650, 3650, -100))):
            z = steppe(x, y) - 6
            b = pieces.Builder(d, (x, s * y, yaw if s > 0 else -yaw), "Encampment", linen(("01b", "02a", "01e", "02b", "01c")[(i + (s > 0)) % 5]))
            b.part(LEAN, 190, 0, z, (1.0, 1.2, 1.75), 0)
            b.part(LEAN, -190, 0, z, (1.0, 1.2, 1.75), 180)
            b.part(PAVILION if i % 3 == 0 else GUYED, 660, 0, z, (1, 1, 1), 0)
        for i in range(20):
            x, y = (rng.randint(2350, 5600), s * rng.randint(480, 4200)) if i < 12 else (rng.randint(-2300, 3600), s * rng.randint(4000, 5000))
            d.place(oasis.PALMS[i % 3], x, y, rng.randrange(360), height=rng.randint(640, 980), z=steppe(x, y) - 20, folder="Palms")
        for i in range(12):
            x, y = (rng.randint(2300, 4600), s * rng.randint(420, 3400)) if i < 8 else (rng.randint(-2200, 2200), s * rng.randint(3300, 4400))
            d.place(CLIFFS[i % 4], x, y, rng.randrange(360), height=rng.randint(90, 260), z=steppe(x, y) - 40, folder="Rocks")
    pieces.restyle_horizon(d, oasis.PALMS, CLIFFS, ((CLIFFS[0], 900), (CLIFFS[2], 1300), (CLIFFS[1], 760)), steppe, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_CaravanHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.72, 0.68, 0.62), 900, 0.86, 0.95), 60000, -220)
    d.place("CaravanSteppe", 0, 0, 0, folder="Ground")
    for n in range(4):
        d.place(RUGS[n % 3], 330 * cos(radians(90 * n)), 330 * sin(radians(90 * n)), 90 * n, 1.1, z=-11, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    camp(d)
    horizon(d)
