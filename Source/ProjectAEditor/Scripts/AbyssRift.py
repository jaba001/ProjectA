from math import cos, radians, sin

import unreal

import CrimsonAbbey as abbey
import CryptQuarter as crypt
import DragonHollow as hollow
import MushroomHollow as cave
import TownSetPieces as pieces
import TownThemeLib as L

STONE = cave.STONE
WALL = cave.WALL
LINTEL = cave.LINTEL
PILLAR = STONE + "Pillar_2x3_A"
TALL = STONE + "Pillar_2x6"
FLOOR = STONE + "Floor_3x3"
SPIRES = hollow.SPIRES
ROCKS = hollow.STONES
CLIFFS = cave.CLIFFS
LAMP = cave.LAMP
KRAKEN = "/Game/Kraken/Meshes/KRAKEN"
IDLE = "/Game/Kraken/Animations/KRAKEN_idle"
FOG = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"

# Violet gloom hangs over the rift and lamps mark the solid ground.
# 보랏빛 어둠이 균열 위에 깔리고 등불이 디딜 땅을 표시한다.
LOOK = {"sky": (4.4, (196, 180, 255), (0.34, 0.32, 0.52), -46, -58), "exposure": 1.0, "saturation": 0.92}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = abbey.COUNTER
CRATES = abbey.CRATES
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 190, 140)), (300, -150, 236, 26, 420, (190, 160, 255)))

# Roof spire and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕 첨석과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = ((0, 330), (1, 316), (2, 338), (3, 322), (1, 334), (0, 318), (2, 328), (3, 324))


def half(slot):
    return (303 if slot == 7 else 438, 304, min(520, FRONTS[slot][1] + 250) / 2)


def spire(b, index, forward, side, z, wide, tall, angle=0):
    box = L.require(unreal.load_asset(SPIRES[index % 4]), "spire").get_bounding_box()
    b.part(SPIRES[index % 4], forward, side, z, (wide / (box.max.x - box.min.x), wide / (box.max.y - box.min.y), tall / (box.max.z - box.min.z)), angle)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    crown, height = FRONTS[slot]
    inn = slot == 7
    depth = 172 if inn else 206
    tall = (height + 20) / 306
    # Carved elder stones close the room and basalt horns pierce the roof.
    # 고대 석벽으로 방을 막고 현무암 뿔이 지붕을 뚫는다.
    for s in (-1, 1):
        b.part(WALL, 0, s * 214, -20, (0.62, depth / 206, tall), 90 + 90 * s)
        b.part(PILLAR, depth - 30, s * 216, -20, (0.42, 0.42, tall))
        b.part(PILLAR, 30 - depth, s * 216, -20, (0.42, 0.42, tall))
    b.part(WALL, 34 - depth, 0, -20, (0.62, 1.12, tall), 180)
    b.part(LINTEL, depth - 50, 0, -20, (0.42, 0.90, tall))
    b.part(crypt.part("Door_03"), depth - 56, 0, -14, (1.3, 1.6, 1.0), 0)
    b.part(crypt.part("Floor_Flagstone_01"), 0, 0, height - 12, ((2 * depth + 44) / 400, 1.36, 2.4))
    spire(b, crown, -40, 0, height - 20, 190, 270, 40 * slot)
    spire(b, crown + 1, 70, 150, height - 20, 110, 150, 90 + 30 * slot)
    spire(b, crown + 2, 60, -160, height - 20, 100, 128, 200 + 30 * slot)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LAMP, 246, -226, -12, (2.2, 2.2, 2.3))
        return b.actors
    b.part(crypt.part("Floor_Flagstone_01"), 330, 0, 262, (0.62, 1.34, 1.9))
    for s in (-1, 1):
        b.part(PILLAR, 420, s * 236, -20, (0.26, 0.26, 0.94))
        spire(b, crown + (s > 0), 420, s * 226, 284, 60, 96, 70 * s)
        b.part(LAMP, 300, s * 226, -12, (1.7, 1.7, 1.9))
        x, y = d.t.offset(*location, 320, s * 226)
        d.light(x, y, 92, 14, 300, (200, 160, 255))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, LINTEL, SPIRES[FRONTS[slot][0]]])


def chasm(x, y):
    # The square is an island of rock; everything past its rim drops into the rift.
    # 광장은 바위섬이고 가장자리를 벗어나면 균열 아래로 떨어진다.
    rim = 90 * sin(x / 310 + 0.8) + 80 * sin(y / 270)
    far = pieces.outside(x, y, 2180, 3260) + rim * pieces.smooth(0, 200, pieces.outside(x, y, 2080, 3160))
    road = 1 - pieces.smooth(330, 620, abs(y)) if x > 1500 else 0
    fall = pieces.smooth(60, 700, far) * (1 - road * (1 - pieces.smooth(2600, 3300, x)))
    return -30 + 5 * sin(x / 180) * sin(y / 210) - 1900 * fall + 160 * fall * sin(x / 240) * sin(y / 260)


def ash(x, y):
    return min(1, max(0, 0.4 + 0.34 * sin(x / 230 + 1.4 * sin(y / 280)) + 0.2 * sin(x / 93) * sin(y / 109)))


def prepare():
    material = pieces.surface("MI_AbyssRock", "Rock_Near_01", "Dirt_Near_01", (0.30, 0.28, 0.36), (0.24, 0.21, 0.28))
    pieces.heightfield("AbyssRim", chasm, ash, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(STONE + "WallArchway_3x6", 0, 0, -20, (0.8, 1.5, 0.98))
    for s in (-1, 1):
        spire(b, int(s > 0), 0, s * 470, -60, 330, 860, 60 * s)
        spire(b, 2, 120, s * 600, -60, 220, 520, 140 * s)
        b.part(cave.PROP + "EntryTotem", 150, s * 330, -12, (0.9, 0.9, 1.1), 70 * s)
    return b.actors


def rim(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Rim")
    for s in (-1, 1):
        for i in range(9):
            spire(b, i, 2040, s * (680 + 310 * i), -90, rng.randint(180, 280), rng.randint(280, 640), rng.randrange(360))
        for i in range(12):
            spire(b, i + 1, 1860 - 340 * i, s * 3190, -90, rng.randint(160, 260), rng.randint(200, 460), rng.randrange(360))
        # A broken shrine stands in each side court.
        # 양쪽 뜰에 부서진 제단이 있다.
        for i in range(6):
            a = radians(60 * i)
            d.place(PILLAR, 90 + 330 * cos(a), s * 1530 + 330 * sin(a), 60 * i, stretch=(0.46, 0.46, (0.9, 0.5, 1.0, 0.7, 0.3, 0.86)[i]), z=-30, folder="Shrine")
        d.place(crypt.part("Pillar_01_Base"), 90, s * 1530, 0, 2.0, z=-30, folder="Shrine")
        spire(b, 1, 90, s * 1530, 40, 130, 280, 30)
        d.light(90, s * 1530, 230, 90, 1100, (164, 100, 255))
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(LAMP, x, s * y, 0, 3.0, z=-26, folder="Lamps")
            d.light(x, s * y, 150, 34, 640, (196, 150, 255))
        for i, (x, y) in enumerate(((1690, 1090), (1700, 2500), (-1720, 1500), (-1690, 2640), (90, 2450), (-1660, 880))):
            for n in range(3):
                spire(b, i + n, x + 110 * cos(2.1 * n), s * y + 110 * sin(2.1 * n), -60, rng.randint(90, 160), rng.randint(160, 420), rng.randrange(360))
            d.place(ROCKS[i % 3], x - 230, s * (y + 50), rng.randrange(360), height=rng.randint(40, 90), z=-36, folder="Rocks")
        d.t.fx(FOG, 2500, s * 1700, -500, 4.0)
        d.t.fx(FOG, 200, s * 3700, -500, 4.0)


def lanterns(d):
    # Pale light picks the hooded client out of the dark.
    # 두건을 쓴 의뢰인이 어둠에 묻히지 않도록 옅은 빛을 비춘다.
    for s in (-1, 1):
        d.light(-420, s * 330, 230, 46, 620, (206, 186, 255))


def rift(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Rift")
    # The kraken climbs out of the rift beside the bridge.
    # 크라켄이 다리 옆 균열에서 기어오른다.
    bounds = L.require(unreal.load_asset(KRAKEN), KRAKEN).get_bounds()
    scale = 2300 / (2 * bounds.box_extent.z)
    d.t.skeletal(KRAKEN, *d.point(4900, 0), 180 + d.turn, scale, IDLE, z=-1250, folder="Kraken")
    d.light(3000, 0, 700, 380, 3600, (150, 96, 255))
    for s in (-1, 1):
        d.light(2700, s * 1900, -700, 420, 3200, (120, 70, 255))
        d.light(0, s * 4000, -700, 420, 3200, (120, 70, 255))
        for i in range(26):
            x, y = (rng.randint(2700, 6000), s * rng.randint(1500, 4600)) if i < 14 else (rng.randint(-2600, 2400), s * rng.randint(3800, 5600))
            spire(b, i, x, y, -2000, rng.randint(500, 1000), rng.randint(1700, 3300), rng.randrange(360))
        for i in range(5):
            # Slabs of ruin drift above the drop.
            # 무너진 폐허 조각이 허공에 떠 있다.
            x, y, z = 2700 + 420 * i, s * (900 + 260 * (i % 3)), 40 + 150 * (i % 3)
            d.place(FLOOR, x, y, 40 * i, 1.0, z=z, folder="Floating", pitch=rng.randint(-14, 14))
            d.place(PILLAR, x, y, 25 * i, stretch=(0.7, 0.7, (1.0, 0.5, 0.8)[i % 3]), z=z + 20, folder="Floating", pitch=rng.randint(-8, 8))
    pieces.restyle_horizon(d, SPIRES, ROCKS, ((SPIRES[0], 2600), (SPIRES[2], 3000), (SPIRES[1], 2400)), lambda x, y: -900, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_AbyssHorizon", pieces.SURFACES + "Rock_Near_01_BC", (0.10, 0.08, 0.15), 1200, 0.9, 0.95), 60000, -2100)
    d.place("AbyssRim", 0, 0, 0, folder="Ground")
    slab = crypt.part("Floor_Flagstone_01")
    for i in range(-5, 5):
        for j in (-0.5, 0.5):
            d.place(slab, i * 404 + 180, j * 404, 90 * (i * 3 % 4), stretch=(1.012, 1.012, 1), z=-31 - (i * i) % 3, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -8, "Inlay")
    rim(d)
    lanterns(d)
    rift(d)
