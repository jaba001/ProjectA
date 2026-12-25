from math import sin

import CastleKeep as castle
import RoyalCapital as capital
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/ModularTemplePlaza/Models/"
FOUND = {}


def part(name):
    # Look each temple piece up by name because the pack nests it by category.
    # 신전 팩은 종류별 폴더로 나뉘어 있어 부품을 이름으로 찾는다.
    if not FOUND:
        for path in L.ASSETS.list_assets(PACK, recursive=True):
            path = path.split(".")[0]
            FOUND.setdefault(path.rsplit("/", 1)[1], path)
    return L.require(FOUND.get("SM_" + name), name)


COLUMN = capital.COLUMN
STATUES = capital.STATUES
VASE = capital.VASE
RAIL = capital.RAIL
SLAB = capital.SLAB
CYPRESS = "/Game/SkyTown/Meshes/SM_SpruceTree01"
BUSH = capital.BUSH
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"

# Soft dawn light keeps the white stone calm and lets the gold trim glow.
# 부드러운 새벽빛이 흰 돌을 차분하게 비추고 금빛 테두리를 살린다.
LOOK = {"sky": (6.6, (255, 236, 214), (0.66, 0.74, 0.88), -38, -50), "exposure": 0.40, "saturation": 0.96}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [VASE, "/Game/SkyTown/Meshes/SM_Basket01_Closed"]
SHOP_LIGHTS = ((548, 62, 196, 28, 412, (255, 214, 164)), (300, -150, 236, 14, 420, (255, 230, 198)))

# Roof and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("dome", 372), ("tile", 352), ("dome", 364), ("tile", 362), ("cross", 356), ("dome", 368), ("tile", 356), ("cross", 360))
CROWNS = {"dome": 214, "tile": 168, "cross": 172}


def half(slot):
    roof, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[roof]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, capital.palette())
    roof, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (172 if inn else 206), 250
    tall = (height + 14) / 250
    # Ashlar walls with triple lancets surround a gilded doorway.
    # 삼중 창을 낸 다듬은 돌벽이 금빛 테두리 문을 둘러싼다.
    b.part(part("HouseDoorway"), depth - 14, 0, -14, (1.5, 1.0, tall), 0)
    b.part(part("HouseDoor"), depth - 26, -35, -12, (1.4, 0.98, 1.24), 0)
    b.part(part("HouseDoor"), depth - 26, 35, -12, (1.4, 0.98, 1.24), 180)
    for s in (-1, 1):
        b.part(part("HouseWallWindows"), depth - 14, s * 172, -14, (1.5, 0.76, tall), 0)
        for i in (-1, 1):
            b.part(part("HouseWallWindows" if i > 0 else "HouseWall"), i * depth / 2, s * (width - 14), -14, (1.5, depth / 200, tall), 90)
            b.part(part("HouseWall"), 14 - depth, i * width / 2, -14, (1.5, width / 200, tall), 0)
            b.part(COLUMN, i * (depth - 2), s * (width - 2), -14, (0.24, 0.24, (height + 16) / 722))
    b.part(SLAB, 0, 0, height - 6, ((2 * depth + 44) / 100, (2 * width + 44) / 100, 1.5))
    if roof == "dome":
        b.part(part("TempleRoof"), -6, 0, height + 6, ((2 * depth + 6) / 1765, (2 * depth + 6) / 1758, 0.38))
        for s in (-1, 1):
            for i in (-1, 1):
                b.part(VASE, i * (depth + 2), s * (width + 2), height + 6, (0.44, 0.44, 0.44))
    elif roof == "tile":
        b.part(part("HouseRoofCenterSimple"), 0, 0, height + 4, ((2 * width + 40) / 630, (2 * depth + 40) / 530, 1.0), 90)
    else:
        b.part(part("HouseRoofCrossCenter"), 0, 0, height + 4, ((2 * depth + 40) / 630, (2 * width + 40) / 630, 1.08))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(VASE, 236, -222, -14, (0.62, 0.62, 0.62))
        return b.actors
    # Slim columns carry a shallow tiled porch over the counter.
    # 가는 기둥이 얕은 기와 현관을 받쳐 계산대를 덮는다.
    b.part(SLAB, 326, 0, 268, (2.5, (2 * width + 30) / 100, 1.3))
    b.part(part("HouseRoofMarginSmall"), 336, 0, 280, (1.9, (2 * width + 34) / 400, 0.9), 0)
    for s in (-1, 1):
        b.part(COLUMN, 430, s * (width - 14), -14, (0.24, 0.24, 0.394))
        b.part(VASE, depth + 34, s * 214, -14, (0.52, 0.52, 0.52))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [part("HouseDoorway"), part("HouseWallWindows"), COLUMN])


def hill(x, y):
    # The precinct rests on a hill and the great temple crowns the rise behind the gate.
    # 성역은 언덕 위에 있고 문 뒤 높은 곳에 대신전이 선다.
    far = pieces.outside(x, y, 2250, 3400)
    rise = 330 * pieces.smooth(2350, 3300, x) * (1 - pieces.smooth(2200, 3900, abs(y)))
    return -32 + 3 * sin(x / 180) * sin(y / 210) + rise + pieces.smooth(500, 3600, far) * 130 * sin(x / 800 + 0.5) * sin(y / 720) + 620 * pieces.smooth(3900, 7600, far)


def paths(x, y):
    return min(1, max(0, 0.08 + 0.15 * sin(x / 251 + sin(y / 307)) + (0.7 if abs(y) < 300 and x > 1800 else 0)))


def prepare():
    material = pieces.surface("MI_SanctuaryLawn", "Grass_Near_01", "Dirt_Near_01", (0.66, 0.72, 0.56), (0.92, 0.86, 0.74))
    pieces.heightfield("SanctuaryHill", hill, paths, material)
    capital.palette()


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", capital.palette())
    for s in (-1, 1):
        b.part(part("BrazierCube"), 0, s * 400, -20, (0.86, 0.86, 0.66))
        for i in (-1, 1):
            for t in (-1, 1):
                b.part(COLUMN, 62 * i, s * 400 + 62 * t, 138, (0.30, 0.30, 0.58))
        b.part(STATUES[1 if s > 0 else 0], 10, s * 400, 640, (1.0, 1.0, 1.0), 90)
    b.part(SLAB, 0, 0, 556, (2.6, 10.6, 3.0))
    b.part(part("HouseRoofCenterSimple"), 0, 0, 588, (0.82, 0.56, 0.9), 90)
    return b.actors


def precinct(d):
    rng, swaps = d.rng, capital.palette()
    b = pieces.Builder(d, (0, 0, 0), "Precinct", swaps)
    for s in (-1, 1):
        for i in range(8):
            b.part(RAIL, 1990, s * (780 + 344 * i), -20, (0.98, 1, 0.86), 90)
        for i in range(11):
            b.part(RAIL, 1810 - 344 * i, s * 3150, -20, (0.98, 1, 0.86), 0)
        for x, y in ((1990, 600), (1990, 3150), (-1960, 3150)):
            b.part(part("BrazierCube"), x, s * y, -20, (0.52, 0.52, 0.62))
            b.part(VASE, x, s * y, 128, (0.9, 0.9, 0.9))
        # Mosaic courts gather benches and a sacred flame.
        # 모자이크 뜰에 긴 의자를 두르고 성화를 피운다.
        d.place(part("DecorativeCircleSmall"), 90, s * 1530, 0, 1.18, z=-16, folder="Court")
        d.place(part("Brazier"), 90, s * 1530, 0, 0.92, z=-2, folder="Court", swap=swaps)
        d.t.fx(FIRE, 90, s * 1530, 78, 1.15)
        d.light(90, s * 1530, 190, 46, 820, (255, 204, 138))
        for i, (x, y, yaw) in enumerate(((90, 2240, 180), (1600, 800, 180), (-1660, 940, 180), (90, 2740, 180))):
            d.place(part("BrazierCube"), x, s * y, 0, stretch=(0.5, 0.5, 0.42), z=-20, folder="Statues", swap=swaps)
            d.place(STATUES[i], x, s * y, yaw, height=300, z=80, folder="Statues", swap=swaps)
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(COLUMN, x, s * y, 0, stretch=(0.2, 0.2, 0.24), z=-16, folder="Lamps", swap=swaps)
            d.place(part("Brazier"), x, s * y, 0, 0.34, z=154, folder="Lamps", swap=swaps)
            d.t.fx(FIRE, x, s * y, 182, 0.46)
            d.light(x, s * y, 240, 24, 600, (255, 206, 142))
        for i in range(9):
            d.place(CYPRESS, 1860, s * (900 + 260 * i), 40 * i, height=rng.randint(330, 420), z=-30, folder="Trees")
        for i in range(10):
            d.place(BUSH, 1500 - 330 * i, s * 3040, rng.randrange(360), height=rng.randint(80, 120), z=-28, folder="Trees")


def temple(d):
    # The pack's round temple is assembled on its shared pivot.
    # 팩의 원형 신전을 공통 피벗 기준으로 조립한다.
    rng, swaps = d.rng, capital.palette()
    b = pieces.Builder(d, (4350, 0, 180), "Temple")
    base = hill(4350, 0) + 240
    for name in ("TempleFloor", "TempleColumns", "TempleEntrance", "TempleSideWall", "TempleSideRoof", "TempleRoof", "TerraceFloor"):
        b.pivot(part(name), 0, 0, base, (1.15, 1.15, 1.15), 180)
    for s in (-1, 1):
        d.place(part("Monument"), 3100, s * 1500, 0, 0.78, z=hill(3100, s * 1500) - 20, folder="Temple")
        for i in range(6):
            x = 2250 + 260 * i
            d.place(COLUMN, x, s * 420, 0, stretch=(0.5, 0.5, 0.56), z=hill(x, s * 420) - 16, folder="Colonnade", swap=swaps)
            d.place(VASE, x, s * 420, 0, 0.9, z=hill(x, s * 420) + 386, folder="Colonnade", swap=swaps)
        for i, (x, y, yaw) in enumerate(((2950, 2300, 200), (3700, 3100, 215), (1200, 4100, -90), (-300, 4200, -90), (-1800, 4100, -80))):
            z = hill(x, s * y) - 90
            h = pieces.Builder(d, (x, s * y, yaw if s > 0 else -yaw), "Cloister", swaps)
            for side in (-1, 1):
                for n in range(4):
                    h.part(part("HouseWallWindows"), side * 380, (n - 1.5) * 280, z, (1.8, 1.4, 2.0), 0)
                for n in range(3):
                    h.part(part("HouseWall"), (n - 1) * 253, side * 560, z, (1.8, 1.27, 2.0), 90)
            h.part(part("HouseRoofCenterSimple"), 0, 0, z + 490, (1.90, 1.56, 1.8), 90)
        for i in range(26):
            x, y = (rng.randint(2300, 5400), s * rng.randint(900, 4200)) if i < 14 else (rng.randint(-2400, 2400), s * rng.randint(3400, 5000))
            d.place(CYPRESS, x, y, rng.randrange(360), height=rng.randint(420, 820), z=hill(x, y) - 24, folder="Trees")
    pieces.restyle_horizon(d, [CYPRESS, castle.OAKS[0]], [part("RockBackround1"), part("RockBackround2")], ((part("Monument"), 1100), (COLUMN, 900)), hill, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_SanctuaryHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.54, 0.62, 0.46), 900, 0.9, 0.95), 60000, -220)
    d.place("SanctuaryHill", 0, 0, 0, folder="Ground")
    slab = part("HouseFloorCenter")
    for i in range(-9, 10):
        for j in range(-2, 3):
            d.place(slab, i * 202, j * 202, 90 * ((i * 3 + j) % 4), stretch=(1.01, 1.01, 1), z=-28 - (i * i + j) % 3 * 0.5, folder="Masonry")
    for x in (740, 538, -1190, -1392):
        for s in (-1, 1):
            for j in range(3, 14):
                d.place(slab, x, s * j * 202, 90 * ((j + s) % 4), stretch=(1.01, 1.01, 1), z=-28.6 - j % 2 * 0.5, folder="Masonry")
    d.place(part("DecorativeCircleBig"), 0, 0, 0, 0.42, z=-9, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    precinct(d)
    temple(d)
