from math import exp, sin

import BazaarOasis as oasis
import CastleKeep as keep
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/ModularTemplePlaza/Models/"
HOUSE = PACK + "House/SM_House"
WALL = HOUSE + "Wall"
SMALL = HOUSE + "WallSmall"
WINDOWS = HOUSE + "WallWindows"
DOORWAY = HOUSE + "Doorway"
SLAB = HOUSE + "FloorCenter"
COLUMN = PACK + "House/SM_ColumnHouse"
TEMPLE = PACK + "Temple/SM_Temple"
TERRACE = PACK + "TempleTerrace/SM_Terrace"
TOWN = PACK + "TownWallsTiles/SM_"
PROP = PACK + "Props/SM_"
PALMS = ["/Game/ShantyTown/Models/Foliage/Trees/SM_" + n for n in ("Palm_Tree_01", "Palm_Tree_Small_01", "Palm_Tree_Small_02")]
ROCK = PACK + "Rocks/SM_RockBackround"
BRAZIER = PROP + "Brazier"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"

# Clear noon sun over white salt and turquoise water.
# 흰 소금과 옥빛 물 위로 맑은 한낮의 햇빛이 비친다.
LOOK = {"sky": (6.4, (255, 240, 220), (0.46, 0.58, 0.72), -44, -52), "exposure": 0.52, "saturation": 0.98}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [PROP + "Barell", "/Game/ModularLostRuinKit/Models/Props/SM_WoodenBox1"]
SHOP_LIGHTS = ((548, 62, 196, 24, 412, (255, 214, 166)), (300, -150, 236, 10, 420, (206, 232, 255)))
WATER = -72

# Roof and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("dome", 316), ("gable", 306), ("hip", 312), ("gable", 324), ("dome", 306), ("hip", 326), ("gable", 312), ("dome", 322))
CROWNS = {"dome": 176, "gable": 150, "hip": 164}


def half(slot):
    style, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[style]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 214), 250
    tall = (height + 26) / 250
    # Pack walls run along their Y axis, so each face turns with the side it closes.
    # 팩의 벽은 Y축으로 뻗으므로 막는 면의 방향에 맞춰 돌린다.
    b.part(DOORWAY, depth, 0, -26, (1.2, 1, tall))
    for s in (-1, 1):
        b.part(SMALL, depth, s * (100 + (width - 100) / 2), -26, (1.2, (width - 100) / 100, tall))
        b.part(HOUSE + "Door", depth - 14, s * 36, -14, (1, 1, tall * 0.98), 90 + 90 * s)
        for i in (-1, 1):
            b.part(WINDOWS if i > 0 else WALL, i * depth / 2, s * width, -26, (1.2, depth / 200, tall), 90 * s)
        b.part(WALL, -depth, s * width / 2, -26, (1.2, width / 200, tall), 180)
        b.part(COLUMN, depth - 2, s * (width - 4), -26, (1.25, 1.25, (height + 26) / 290))
        b.part(COLUMN, -depth + 2, s * (width - 4), -26, (1.25, 1.25, (height + 26) / 290))
    b.part(SLAB, 0, 0, height - 12, ((depth * 2 + 64) / 200, (width * 2 + 64) / 200, 1.1))
    if style == "dome":
        span = depth * 2 - 6
        b.part(TEMPLE + "Roof", 0, 0, height + 6, (span / 1765, span / 1758, 0.32))
    elif style == "gable":
        b.part(HOUSE + "RoofCenterSimple", 0, 0, height + 4, ((depth * 2 + 90) / 630, (width * 2 + 80) / 530, 0.92))
    else:
        for turn in (0, 180):
            b.pivot(HOUSE + "RoofMarginBig", 0, 0, height + 4, ((depth * 2 + 90) / 630, (width * 2 + 80) / 632, 1.0), turn)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(BRAZIER, 250, -218, -14, (0.62, 0.62, 0.9))
        x, y = d.t.offset(*location, 250, -218)
        d.t.fx(FIRE, x, y, 66, 0.5)
        return b.actors
    b.part(HOUSE + "EntranceRoof", 334, 0, 232, (1.72, 1.62, 1.0))
    for s in (-1, 1):
        b.part(COLUMN, 418, s * 232, -26, (0.8, 0.8, 1.0))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, DOORWAY, SLAB])


def terraces(x, y):
    # Salt pans step down into shallow water around the paved island.
    # 포장된 섬 둘레로 소금 웅덩이가 얕은 물속까지 층을 이룬다.
    far = pieces.outside(x, y, 2080, 3420)
    pan = sin(x / 520 + 1.4 * sin(y / 610)) * sin(y / 470 - x / 1300)
    rim = exp(-(pan / 0.16) ** 2)
    basin = WATER - 46 + 66 * rim
    bank = pieces.smooth(20, 260, far)
    hills = pieces.smooth(3300, 6200, far) * 760 * (0.7 + 0.3 * sin(x / 900) * sin(y / 1100))
    return -30 * (1 - bank) + basin * bank + hills


def crust(x, y):
    return min(1, max(0, 0.18 + 0.5 * pieces.smooth(WATER, WATER - 50, terraces(x, y)) + 0.14 * sin(x / 130) * sin(y / 117)))


def prepare():
    material = pieces.surface("MI_SaltCrust", "Sand_Near_01", "Sand_Near_01", (1.36, 1.86, 3.10), (0.92, 1.50, 2.30))
    pieces.heightfield("SaltTerraces", terraces, crust, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(TEMPLE + "Entrance", 0, 0, -30, (0.62, 0.62, 0.62), 180)
    for s in (-1, 1):
        b.part(PACK + "MonumentDecorations/SM_Monument", -40, s * 560, -20, (0.42, 0.42, 0.42))
    return b.actors


def walls(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(6):
            b.part(TOWN + "TownWallShort", 1990, s * (920 + i * 476), -28, (1, 1.2, 0.9), 90)
        for i in range(8):
            b.part(TOWN + "TownWallShort", 1720 - i * 476, s * 3330, -28, (1, 1.2, 0.6), 90 - 90 * s)
        for x, y in ((1990, 3330), (1990, 680), (-1850, 3330)):
            b.part(PROP + "BrazierCube", x, s * y, -40, (0.62, 0.62, 1.4 if x > 0 else 1.0))


def plaza(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(BRAZIER, x, s * y, 0, stretch=(0.78, 0.78, 1.0), z=-16, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 74, 0.8)
            d.light(x, s * y, 200, 34, 620, (255, 190, 112))
        # A reflecting mosaic with stone benches sits between the shop rows.
        # 두 상점 줄 사이에 모자이크 바닥과 돌의자를 둔다.
        d.place(PACK + "MonumentDecorations/SM_DecorativeCircleSmall", 90, s * 1560, 0, 1.15, z=-8, folder="Inlay")
        d.place(PACK + "MonumentDecorations/SM_Monument", 90, s * 1560, 0, stretch=(0.30, 0.30, 0.34), z=-14, folder="Garden")
        for turn in (0, 180):
            d.place(PROP + "ForumBench", 90, s * (1560 + (300 if turn else -300)), turn + 45, stretch=(0.62, 0.62, 0.5), z=-16, folder="Garden")
        for name, x, y, yaw, scale in (("WeaponStand", 1700, 1520, 180, 0.9), ("BigChestBase", -1640, 1500, 20, 0.9), ("Barell", -1650, 2250, 0, 1.0), ("Barell", -1580, 2330, 0, 0.9), ("ChestSmallBase", 1700, 2560, 30, 1.2), ("Barell", 1700, 2470, 0, 1.0)):
            d.place(PROP + name, x, s * y, yaw * s, scale, z=-18, folder="Stores")
        # Raked salt waits along the edges.
        # 가장자리에 긁어모은 소금 더미를 둔다.
        for i, (x, y) in enumerate(((-1700, 2920), (1740, 2980), (150, 3080), (-1690, 1010), (120, 2560))):
            salted(d, ROCK + str(1 + i % 3), x, s * y, rng.randrange(360), 84 + 16 * i, -34, "Salt")


def salted(d, path, x, y, yaw, tall, z, folder):
    actor = d.place(path, x, y, yaw, height=tall, z=z, folder=folder)
    actor.static_mesh_component.set_material(0, pieces.surface("MI_SaltCrust", "Sand_Near_01", "Sand_Near_01"))


def lake(d):
    rng = d.rng
    boulders = [ROCK + str(i) for i in (1, 2, 3)]
    pieces.restyle_horizon(d, PALMS, boulders, ((TOWN + "SiegeWall", 900), (PACK + "MonumentDecorations/SM_Monument", 1500)), terraces, lambda x, y: (x, y))
    # The rotunda pieces share one pivot, as the pack assembles them.
    # 원형 신전 조각은 팩의 조립 기준처럼 피벗 하나를 함께 쓴다.
    b = pieces.Builder(d, (4700, 0, 0), "Rotunda")
    for path in [TEMPLE + n for n in ("Floor", "Columns", "Entrance", "Roof", "SideRoof", "SideWall")] + [TERRACE + n for n in ("Columns", "Floor", "WallRound")]:
        b.pivot(path, 0, 0, -20, (1.15, 1.15, 1.15))
    for i in range(3):
        d.place(PACK + "BridgeRoad/SM_Bridge", 2370 + i * 582, 0, 0, stretch=(1, 1.15, 1), z=-1220, folder="Causeway")
    for s in (-1, 1):
        for x, y, turn in ((3300, 1700, 0), (3700, 3000, 0), (1100, 4500, 90)):
            c = pieces.Builder(d, (x, s * y, 0), "Shrines")
            c.part(SLAB, 0, 0, WATER - 20, (4.6, 4.6, 5.0))
            c.part(TEMPLE + "Columns", 0, 0, WATER + 60, (0.42, 0.42, 0.48))
            c.part(TEMPLE + "Roof", 0, 0, WATER + 440, (0.46, 0.46, 0.46), turn)
        for i in range(26):
            x, y = (rng.randint(2500, 5200), s * rng.randint(500, 3500)) if i < 13 else (rng.randint(-2700, 4300), s * rng.randint(3750, 4900))
            salted(d, boulders[i % 3], x, y, rng.randrange(360), rng.randint(60, 250), terraces(x, y) - 30, "Salt")


def compose(d):
    d.t.ground(L.ground_instance("MI_SaltHorizon", pieces.SURFACES + "Sand_Near_01_BC", (1.20, 1.62, 2.70), 900, 0.86, 0.95), 60000, -260)
    d.place("SaltTerraces", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_SaltWater", oasis.LAKE_SURFACE, {"Water_MainColor": (0.05, 0.30, 0.32, 1), "Water_ShoreColor": (0.42, 0.72, 0.68, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.05})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # Bleached child of the castle flagstones.
    # 성채 바닥돌을 희게 바랜 자식 인스턴스다.
    pale = {f"Layer_0{i}_BC_Coloration": tint for i, tint in ((0, (1.0, 0.98, 0.92, 1)), (1, (0.92, 0.94, 0.94, 1)), (2, (0.62, 0.68, 0.70, 1)), (4, (0.80, 0.82, 0.80, 1)))}
    stone = {"MI_CF_01_Stone_Floor_01": L.tint_instance("MI_SaltPaving", keep.STONE, pale)}
    for i in range(-3, 4):
        for j in range(-6, 7):
            d.place(keep.PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), i * 560, j * 520, 90 * ((i * 3 + j) % 4), stretch=(1.9, 1.9, 1), z=-28, folder="Masonry", swap=stone)
    d.place(PACK + "MonumentDecorations/SM_DecorativeCircleBig", 0, 0, 0, stretch=(0.62, 0.62, 0.8), z=-7, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 4, "Inlay")
    walls(d)
    plaza(d)
    lake(d)
