from math import exp, sin

import BazaarOasis as oasis
import TownSetPieces as pieces
import TownThemeLib as L
import WitchFen as fen

PACK = "/Game/LakeTown/Meshes/SM_"
RUIN = "/Game/ModularLostRuinKit/Models/"
SHANTY = "/Game/ShantyTown/Models/"
PLATE = RUIN + "Structure/SM_Wood_Plate_4X2"
LAMP = PACK + "Lamp"
TREES = [SHANTY + "Foliage/Trees/SM_" + n for n in ("Palm_Tree_01", "Palm_Tree_Small_01", "Small_Tree_01")]
ROCKS = [RUIN + f"Nature/Rocks/SM_Medium_Rock_{i}" for i in (1, 2, 4, 6)]

# Bright morning over a clear lagoon.
# 맑은 석호 위로 환한 아침 햇빛이 비친다.
LOOK = {"sky": (8.4, (255, 242, 222), (0.48, 0.62, 0.78), -44, -54), "exposure": 0.72, "saturation": 0.98}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [RUIN + "Props/SM_Barrel", RUIN + "Props/SM_WoodenBox1"]
SHOP_LIGHTS = ((548, 62, 196, 26, 412, (255, 214, 164)), (300, -150, 236, 12, 420, (198, 228, 255)))
WATER = -150

# House, turn, scale and forward shift of each slot; the last entry is the inn.
# 슬롯마다 집·방향·배율·앞뒤 위치를 정하며 마지막은 여관이다.
FRONTS = (("HouseB", 180, 0.58, -104), ("HouseD", 180, 0.55, -84), ("TowerB", 180, 0.62, -60), ("HouseA", 180, 0.62, -120), ("HouseC", 180, 0.62, -96), ("TowerB", 180, 0.60, -60), ("HouseB", 180, 0.60, -104), ("HouseA", 180, 0.58, -124))
FLOORS = {**fen.FLOORS, "TowerB": -418, "TowerC": -430, "TowerA": -418, "HouseE": -427}
TOPS = {**fen.TOPS, "TowerB": 1089}


def half(slot):
    name, _, scale, _ = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, TOPS[name] * scale / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, fen.thawed())
    name, turn, scale, shift = FRONTS[slot]
    b.pivot(PACK + name, shift, 0, -22, (scale, scale, scale), turn)
    if slot == 7:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "SeatB", 236, -214, -12, (0.9, 0.9, 0.9), 90)
        return b.actors
    b.part(PACK + "Market", 352, 0, -14, (0.86, 0.72, 0.94), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [PACK + FRONTS[slot][0]] + ([] if slot == 7 else [PACK + "Market"]))


def shoals(x, y):
    # Sandbars and islets rise beyond the timber square.
    # 목조 광장 너머로 모래톱과 작은 섬이 올라온다.
    far = pieces.outside(x, y, 2050, 3400)
    bars = sin(x / 610 + 1.3 * sin(y / 720)) * sin(y / 580 - x / 1500)
    islets = sum(tall * exp(-(((x - a) / 620) ** 2 + ((y - b) / 560) ** 2)) for a, b, tall in ((3900, 3300, 330), (3500, -3500, 300), (5600, 700, 380), (-600, 4900, 300), (-900, -4900, 320), (2100, 5100, 260)))
    return WATER - 150 + 96 * bars * pieces.smooth(100, 900, far) + islets + pieces.smooth(5000, 8600, far) * 620


def reef(x, y):
    return min(1, max(0, pieces.smooth(WATER + 90, WATER - 90, shoals(x, y)) + 0.16 * sin(x / 121) * sin(y / 109)))


def prepare():
    material = pieces.surface("MI_LagoonShoal", "Grass_Near_01", "Sand_Near_01", (0.60, 0.72, 0.42), (1.04, 1.06, 1.02))
    pieces.heightfield("LagoonShoals", shoals, reef, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(PACK + "Market", 0, 0, -20, (1.06, 0.72, 1.24), 90)
    for s in (-1, 1):
        b.part(PACK + "CombinePropsG", 90, s * 380, -18, (0.8, 0.8, 0.8), 20 * s)
    return b.actors


def rails(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        # Mooring walks continue the pack's own railings around the square.
        # 광장 둘레는 팩의 난간 달린 잔교로 잇는다.
        for i in range(4):
            b.part(PACK + "BridgeC", 2130, s * (760 + i * 820), -946, (0.86, 1.0, 1.0), 0)
        for i in range(5):
            b.part(PACK + "BridgeC", 1620 - i * 820, s * 3480, -946, (0.86, 1.0, 1.0), 90)
        for x, y in ((2060, 3420), (-2060, 3420), (2060, 330)):
            b.part(RUIN + "Structure/SM_Rock_Block_1X1", x, s * y, WATER - 60, (1.5, 1.5, 3.4))


def pier(d):
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1500, 520)):
            d.place(LAMP, x, s * y, 90 - 90 * s, height=390, z=-16, folder="Lamps")
            d.light(x, s * y, 262, 30, 620, (255, 204, 140))
        for name, x, y, yaw, tall in (
            ("CombinePropsG", 90, 1560, 0, 84), ("CombinePropsE", 70, 1960, 90, 176), ("CombinePropsD", 90, 2560, 20, 196), ("CombinePropsF", -1640, 1520, 80, 112), ("CombinePropsB", -1660, 2240, 90, 118),
            ("CombinePropsA", 1700, 1500, 80, 160), ("WoodPileA", 1700, 2540, 12, 66), ("BoxC", 150, 1180, 10, 76), ("Boat", -1650, 2920, 60, 84),
        ):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-18, folder="Stores")
        for x, y in ((90, 3080), (1750, 3060), (-1760, 980)):
            d.place(TREES[1], x, s * y, x % 360, height=330, z=-22, folder="Palms")
            d.place(RUIN + "Props/SM_Relic_Jar", x + 90, s * y, 0, height=86, z=-18, folder="Palms")


def lagoon(d):
    rng = d.rng
    pieces.restyle_horizon(d, TREES, ROCKS, ((PACK + "HouseE", 1100), (PACK + "TowerA", 1600), (PACK + "HouseB", 1050)), lambda x, y: max(shoals(x, y), WATER - 40), lambda x, y: (x, y))
    for i in range(4):
        d.place(PACK + "BridgeA", 2560 + i * 960, 0, 90, stretch=(0.72, 0.94, 1.0), z=-945, folder="Causeway")
    for s in (-1, 1):
        for x, y, name, yaw, scale in ((3300, 1150, "HouseB", 180, 0.92), (3450, 2300, "HouseD", 196, 0.90), (4700, 1500, "HouseE", 90, 0.95), (4950, 3050, "TowerA", 180, 1.0), (4350, 640, "TowerC", 180, 0.9), (1050, 4500, "HouseC", -90 * s, 0.9), (-900, 4450, "HouseA", -90 * s, 0.9)):
            d.place(PACK + name, x, s * y, yaw, scale, z=20 + FLOORS[name] * scale, folder="Stilts")
            d.light(x - 440, s * y, 190, 34, 900, (255, 206, 138))
        for i, (x, y, yaw) in enumerate(((2650, 620, 30), (2750, 1650, 110), (2800, 2800, 60), (300, 3950, 80), (-1500, 3950, 100), (3900, 1750, 10))):
            d.place(PACK + ("Boat" if i % 2 else "CombinePropsG"), x, s * y, yaw * s, 1.15, z=WATER - 26, folder="Boats")
        for i in range(24):
            x, y = (rng.randint(2700, 6000), s * rng.randint(300, 4200)) if i < 14 else (rng.randint(-2300, 3000), s * rng.randint(4200, 5700))
            z = shoals(x, y)
            if z > WATER + 6:
                d.place(TREES[i % 3], x, y, rng.randrange(360), height=(1150, 520, 560)[i % 3], z=z - 24, folder="Palms")
            else:
                d.place(ROCKS[i % 4], x, y, rng.randrange(360), height=rng.randint(130, 250), z=z - 20, folder="Rocks")


def compose(d):
    d.t.ground(L.ground_instance("MI_LagoonHorizon", pieces.SURFACES + "Sand_Near_01_BC", (0.80, 0.90, 0.86), 900, 0.86, 0.95), 60000, -420)
    d.place("LagoonShoals", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_LagoonWater", oasis.LAKE_SURFACE, {"Water_MainColor": (0.012, 0.20, 0.25, 1), "Water_ShoreColor": (0.13, 0.52, 0.50, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.05})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # One timber deck carries the whole square above the water.
    # 물 위에 넓은 목조 마루를 놓아 광장 전체를 받친다.
    # Weathered planks from the houses replace the red desert timber.
    # 붉은 사막 목재 대신 가옥과 같은 낡은 판자 재질을 쓴다.
    deck = fen.thawed()["M_Planks_TileA.M_"]
    for i in range(-6, 7):
        for j in range(-5, 6):
            d.place(PLATE, i * 316, j * 634, 180 * ((i + j) % 2), stretch=(1.62, 1.6, 1.0), z=-42 - (i + j) % 2, folder="Deck").static_mesh_component.set_material(0, deck)
    d.place(RUIN + "Structure/SM_Symbolic_Structure_4X4", 0, 0, 0, stretch=(1.32, 1.32, 0.4), z=-24, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    rails(d)
    pier(d)
    lagoon(d)
    fen.thaw()
