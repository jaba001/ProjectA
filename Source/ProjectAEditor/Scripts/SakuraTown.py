from math import exp, sin

import unreal

import BazaarOasis as oasis
import CastleKeep as castle
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Asian_town/Assets/"
MODULES = PACK + "Modules/SM_"
DOOR = MODULES + "door"
PANEL = MODULES + "modules_01"
SHOJI = MODULES + "modules_02"
LATTICE = MODULES + "modules_03"
BEAM = MODULES + "beam"
COLUMN = MODULES + "column"
GABLE = MODULES + "roof_06"
EAVES = MODULES + "roof_07"
TILES = "/Game/Asian_town/Materials/MI_roof_tile"
CHERRY = PACK + "tree/SM_tree_01"
MAPLE = PACK + "tree/SM_tree_02"
TORII = PACK + "Torii/SM_Torii_03"
SHRINE_GATE = PACK + "Torii/SM_Torii_01"
RAMPART = PACK + "wall/SM_great_wall_01"
TOWER = PACK + "wall/SM_tower"
STAND = PACK + "Stand/SM_Stand"
LAMP = PACK + "Lamp/SM_lamp"
PAPER = [PACK + "Lamp/" + name for name in ("Sm_lamp_01", "SM_lamp_02", "SM_lamp_03")]
WALK = PACK + "Boardwalk/SM_boardwalk"
BED = PACK + "ground_grass/SM_garden_"
GRASS = [PACK + "ground_grass/SM_" + name for name in ("grass_02", "high_grass", "flower_yellow")]
PARASOLS = [PACK + f"Umbrella/SM_umbrella_0{i}" for i in (1, 2, 3, 4)]
CARTS = [PACK + f"Cart/SM_cart_0{i}" for i in (1, 2, 3, 4)]
ROCKS = ["/Game/AncientTempleRuins/Environment/Rock/Rock01/SM_Rock01", "/Game/AncientTempleRuins/Environment/Rock/Rockwall_01/SM_RockWall_01"]

# Late afternoon spring light keeps the blossom warm and the paper screens bright.
# 늦은 봄 오후 햇빛으로 꽃을 따뜻하게, 창호를 밝게 비춘다.
LOOK = {"sky": (8.4, (255, 234, 214), (0.66, 0.66, 0.74), -42, -52), "exposure": 0.74, "saturation": 0.95}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (PACK + "Bench/SM_bench_02", 236)
CRATES = [PACK + "Vases/SM_stone_jar", PACK + "Vases/SM_wood_jar", PACK + "Barrel/SM_barrel_02"]
SHOP_LIGHTS = ((548, 62, 196, 28, 412, (255, 206, 150)), (300, -150, 236, 14, 420, (255, 226, 206)))
WATER = -96

# Roof tile, front screen, eave height and storeys of each slot; the last entry is the inn.
# 슬롯마다 기와·앞면 창호·처마 높이·층수를 정하며 마지막은 여관이다.
FRONTS = (("Green", SHOJI, 312, 2), ("Red", PANEL, 324, 1), ("Red", LATTICE, 316, 2), ("Green", PANEL, 330, 1), ("Red", SHOJI, 318, 1), ("Green", LATTICE, 322, 2), ("Red", PANEL, 326, 1), ("Green", SHOJI, 318, 2))
HALF_WIDTH = 244


def tiles(color):
    return {"/MI_roof_tile.": unreal.load_asset(TILES + "_02")} if color == "Red" else {}


def half(slot):
    _, _, eave, storeys = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (eave + (212 if storeys == 1 else 372)) / 2)


def screens(b, x0, x1, width, base, tall, front, door):
    # Four walls from timber and paper panels; the front carries the door.
    # 나무틀과 창호 판으로 네 벽을 세우고 앞면에 문을 단다.
    depth = (x1 - x0) / 2
    center = (x0 + x1) / 2
    lift = tall / 370
    for s in (-1, 1):
        for x, yaw, path in ((x1, -90, DOOR if door and s < 0 else front), (x0, 90, PANEL)):
            b.part(path, x, s * width / 2, base, (width / 300, 0.9, lift), yaw)
        for i in (-1, 1):
            b.part(LATTICE if i > 0 else PANEL, center + i * depth / 2, s * width, base, (depth / 300, 0.9, lift), 0 if s > 0 else 180)
            b.part(BEAM, center + i * depth, s * width, base - 4, (0.95, 0.95, (tall + 6) / 240))


def facade(d, slot, location, group):
    color, front, eave, storeys = FRONTS[slot]
    b = pieces.Builder(d, location, group, tiles(color))
    inn = slot == 7
    x0, x1 = (-186, 168) if inn else (-214, 186)
    for i in (-1, 1):
        for s in (-1, 1):
            b.part(WALK, (x0 + x1) / 2 + i * (x1 - x0 + 30) / 4, s * HALF_WIDTH / 2 + s * 8, -14, ((x1 - x0 + 30) / 500, (HALF_WIDTH + 16) / 180, 1.1), 0)
    screens(b, x0, x1, HALF_WIDTH, 6, eave - 4, front, True)
    # One sweeping roof shelters both the room and the open counter.
    # 큰 지붕 하나가 방과 바깥 계산대를 함께 덮는다.
    reach = 268 if inn else 442
    span, middle = reach - x0 + 46, (reach + x0 - 46) / 2
    b.part(EAVES if slot % 2 else GABLE, middle, 0, eave - 8, (span / 1068, 596 / (1268 if slot % 2 else 1110), 0.47))
    if storeys == 2:
        peak = eave + 104
        screens(b, -112, 88, 168, peak, 150, SHOJI, False)
        b.part(EAVES, -12, 0, peak + 136, (318 / 1068, 470 / 1268, 0.32))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LAMP, 236, -226, -12, (0.62, 0.62, 0.62))
        return b.actors
    for s in (-1, 1):
        b.part(COLUMN, 414, s * 262, -10, (0.52, 0.52, (eave + 4) / 374))
        b.part(PAPER[slot % 3], 404, s * 206, eave - 112, (0.82, 0.82, 0.82))
    b.part(BEAM, 414, -274, eave - 26, (0.62, 0.62, 2.28), roll=90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [DOOR, FRONTS[slot][1], EAVES if slot % 2 else GABLE])


def vale(x, y):
    # A stream runs behind the wall and gentle hills rise around the town.
    # 성벽 뒤로 개울이 흐르고 완만한 언덕이 마을을 둘러싼다.
    far = pieces.outside(x, y, 2150, 3380)
    stream = exp(-((x - 2700 - 160 * sin(y / 860)) / 300) ** 2)
    return -30 + 5 * sin(x / 160) * sin(y / 180) + (pieces.smooth(500, 5200, far) * 900 + 60 * sin(x / 520) * sin(y / 560)) * pieces.smooth(40, 900, far) * (1 - stream) - 170 * stream


def trodden(x, y):
    wet = pieces.smooth(-60, -110, vale(x, y))
    lanes = min(abs(y), abs(x - 640) * 0.8, abs(x + 1290) * 0.8)
    return min(1, max(wet, 0.8 * (1 - pieces.smooth(180, 520, lanes))) + 0.16 + 0.18 * sin(x / 223 + sin(y / 271)))


def prepare():
    material = pieces.surface("MI_CherryVale", "Grass_Near_01", "Dirt_Near_01", (0.72, 0.80, 0.50), (0.86, 0.74, 0.66))
    pieces.heightfield("CherryVale", vale, trodden, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", tiles("Red"))
    b.part(PACK + "Arch/SM_arch", 0, 0, -20, (0.27, 0.62, 0.32), 90)
    for s in (-1, 1):
        b.part(PACK + "Lion/SM_Lion", 210, s * 306, -14, (1.75, 1.75, 1.75), 90)
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        # The covered wall closes the far side, low fences keep the sides open.
        # 지붕 덮인 성벽이 뒤를 막고 양옆은 낮은 울타리로 열어 둔다.
        for i in range(3):
            b.part(RAMPART, 2090, s * (980 + i * 830), -24, (0.46, 0.26, 0.27), 90)
        for i in range(18):
            b.part(PACK + "Fence/SM_fence", 1790 - i * 206, s * 3080, -20, (1.02, 1.1, 1.0), 0)
        for i in range(12):
            b.part(PACK + "Fence/SM_fence_02", -1880, s * (520 + i * 212), -20, (1.1, 1.1, 0.9), 90)


def street(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((770, 480), (-440, 800), (-1370, 500), (1500, 500), (1650, 1520), (90, 2560)):
            d.place(LAMP, x, s * y, 90 * s, 0.98, z=-14, folder="Lamps")
            d.light(x, s * y, 222, 26, 620, (255, 212, 150))
        for x, y, tall in ((90, 1560, 760), (60, 2320, 700), (1700, 2700, 900), (-1660, 2740, 760), (-1690, 1080, 640), (1560, 860, 700)):
            d.place(BED + "small", x, s * y, 45 * (x % 2), 1.35, z=-22, folder="Beds")
            d.place(CHERRY, x, s * y, rng.randrange(360), height=tall, z=-28, folder="Blossom")
            for n in range(5):
                d.place(rng.choice(GRASS), x + rng.randint(-88, 88), s * y + rng.randint(-88, 88), rng.randrange(360), height=rng.randint(28, 52), z=-12, folder="Beds")
        # Parasols shade benches where visitors watch the petals fall.
        # 꽃놀이 손님이 쉬는 긴 의자에 종이 양산을 세운다.
        for n, (x, y, yaw) in enumerate(((90, 1930, 90), (-1600, 1560, 0), (-1560, 2180, 0))):
            d.place(PACK + "Bench/SM_bench_01", x, s * y, yaw + 90, 1.1, z=-14, folder="Rest")
            d.place(PARASOLS[(n + (s > 0)) % 4], x + 60, s * y + 104, 0, 1.75, z=-14, folder="Rest")
        d.place(CARTS[0 if s > 0 else 3], 1640, s * 2120, 60 * s, 1.0, z=-14, folder="Rest")
        d.place(PACK + f"Market/SM_market_0{2 if s > 0 else 1}", 110, s * 2880, 90, 1.15, z=-14, folder="Rest")
        d.place(PACK + "Decorative_stone/SM_decorative_stone", -610, s * 1520, 0, 1.6, z=-16, folder="Rest")


def valley(d):
    rng = d.rng
    water = L.tint_instance("MI_CherryStream", oasis.LAKE_SURFACE, {"Water_MainColor": (0.030, 0.105, 0.110, 1), "Water_ShoreColor": (0.13, 0.25, 0.22, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.06})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    d.place(PACK + "Bridge/SM_bridge_02", 2700, 0, 0, stretch=(0.86, 1.6, 0.9), z=-36, folder="Water")
    d.place(TOWER, 4500, 1900, 200, 0.40, z=vale(4500, 1900) - 40, folder="Landmarks")
    d.place(STAND, 3900, -1700, 30, 0.78, z=vale(3900, -1700) - 30, folder="Landmarks")
    d.place(PACK + "House/SM_house_01", 3650, 1250, 0, 0.9, z=vale(3650, 1250) - 30, folder="Landmarks")
    d.place(PACK + "Boat/SM_boat", 2740, -1150, 82, 0.62, z=WATER - 34, folder="Water")
    for i in range(5):
        x = 3250 + i * 330
        d.place(SHRINE_GATE, x, 0, 90, 0.86, z=vale(x, 0) - 20, folder="Shrine")
    pieces.restyle_horizon(d, [CHERRY, MAPLE], ROCKS, ((STAND, 900), (TOWER, 1700), (STAND, 760)), vale, lambda x, y: (x, y))
    # Blossom covers the hills; instancing keeps the crowns cheap.
    # 언덕을 덮는 벚나무는 인스턴스로 묶는다.
    spots = {CHERRY: [], MAPLE: []}
    for i in range(190):
        s = 1 if i % 2 else -1
        x, y = (rng.randint(2950, 6000), s * rng.randint(420, 4600)) if i % 5 < 3 else (rng.randint(-2700, 4300), s * rng.randint(3400, 5000))
        z = vale(x, y)
        if z < WATER + 20 or any(abs(x - a) < 640 and abs(y - c) < 640 for a, c in ((4500, 1900), (3900, -1700), (3650, 1250))):
            continue
        spots[MAPLE if i % 7 == 0 else CHERRY].append((x, y, z - 26, rng.randrange(360), rng.randint(720, 1150)))
    for name, items in spots.items():
        pieces.planted(d, name, items, "Blossom", True)
    for s in (-1, 1):
        for i in range(26):
            x, y = rng.randint(2280, 3200), s * rng.randint(260, 3300)
            d.place(ROCKS[i % 2] if i % 3 == 0 else rng.choice(GRASS), x, y, rng.randrange(360), height=rng.randint(60, 150), z=vale(x, y) - 14, folder="Stream")


def compose(d):
    d.t.ground(L.ground_instance("MI_CherryHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.52, 0.60, 0.38), 900, 0.86, 0.95), 60000, -240)
    d.place("CherryVale", 0, 0, 0, folder="Ground")
    # Flagstone walks frame lawns and planted beds.
    # 판석 길이 잔디와 꽃밭 사이를 잇는다.
    stone = castle.paving()

    def flag(x, y, turn):
        d.place(castle.PART + ("Stone_Floor_01" if turn else "Stone_Floor_02"), x, y, 90 * turn, stretch=(1.03, 1.03, 1), z=-25, folder="Masonry", swap=stone)

    for i in range(-6, 8):
        for j in (-1, 0, 1):
            flag(i * 304, j * 304, (i + j) % 2 * 2)
    for s in (-1, 1):
        for i in range(2, 10):
            for x in (640, -1290):
                for n in (0, 1):
                    flag(x - 152 + 304 * n, s * i * 304, (i + n) % 2 * 2)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 1.2, "Inlay")
    rampart(d)
    street(d)
    valley(d)
