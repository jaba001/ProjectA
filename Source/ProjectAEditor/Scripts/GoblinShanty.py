from math import exp, sin

import BazaarOasis as oasis
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/ShantyTown/Models/"
WALLS = PACK + "Buildings/Walls/"
ROOF = PACK + "Buildings/Roofs/SM_Roof_Half_0"
SHELTER = PACK + "Buildings/Shelters/SM_Shelter_0"
FENCE = PACK + "Fences/"
JUNK = PACK + "Debris/SM_"
SHEET = PACK + "Metal_Sheets/SM_Iron_Sheet_"
POLE = PACK + "Power_Poles/SM_Power_Pole_0"
TREE = PACK + "Foliage/Trees/SM_"
PLANT = PACK + "Foliage/Plants/SM_"
RUIN = "/Game/ModularLostRuinKit/Models/Nature/Rocks/SM_"
TREES = [TREE + n for n in ("Large_Tree_01", "Small_Tree_01", "Palm_Tree_01", "Palm_Tree_Small_01")]
WEEDS = [PLANT + n for n in ("Cocks_Foot_01", "Cocks_Foot_02", "Red_Clover_02", "Ribwort_Plantain_01")]
ROCKS = [RUIN + f"Medium_Rock_{i}" for i in (1, 2, 4, 5)]
DRUM = "/Game/ModularLostRuinKit/Models/Props/SM_Large_Bowl"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
SMOKE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Hazy late afternoon over a riverside scrapyard.
# 강가 고물상에 흐릿한 늦은 오후 햇빛이 비친다.
LOOK = {"sky": (7.6, (255, 226, 184), (0.54, 0.58, 0.58), -40, -55), "exposure": 0.84, "saturation": 0.92}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
# Goblin-sized wares keep the low shop camera clear.
# 고블린 몸집에 맞춘 작은 상품으로 낮은 상점 카메라를 가리지 않는다.
GOODS_SCALE = 0.55
CRATES = [JUNK + "Tyre_Stack_01", "/Game/ModularLostRuinKit/Models/Props/SM_WoodenBox1"]
SHOP_LIGHTS = ((548, 62, 196, 26, 412, (255, 204, 146)), (300, -150, 236, 12, 420, (206, 226, 255)))
WATER = -118

# Front with a door, remaining walls, roof and awning of each slot; the last entry is the inn.
# 슬롯마다 문이 있는 앞벽·나머지 벽·지붕·차양을 정하며 마지막은 여관이다.
METAL = (WALLS + "Metal/SM_Metal_Wall_Half_Door_01", WALLS + "Metal/SM_Metal_Wall_Half_01")
PATCH = (WALLS + "Metal/SM_Wall_Half_Door_01", WALLS + "Metal/SM_Wall_Half_01")
BRICK = (WALLS + "Metal/SM_Wall_Half_Door_02", WALLS + "Brick/SM_BrickWall_Half_01")
WOOD = (WALLS + "Metal/SM_Metal_Wall_Half_Door_01", WALLS + "Wood/SM_WoodWall_Half_01")
FRONTS = ((WOOD, 1, 5, 316), (METAL, 2, 6, 306), (BRICK, 1, 5, 322), (PATCH, 2, 6, 330), (METAL, 1, 5, 310), (WOOD, 2, 6, 326), (BRICK, 2, 5, 312), (PATCH, 1, 5, 320))


def half(slot):
    return (303 if slot == 7 else 438, 304, (FRONTS[slot][3] + 160) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    (front, wall), roof, awning, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (180 if inn else 214), 250
    tall = (height + 26) / 300
    b.around(front, 0, 0, -26, depth, width, 600, tall, 1.2, 0, (0,))
    b.around(wall, 0, 0, -26, depth, width, 600, tall, 1.2, 0, (1, 2, 3))
    for i in (-1, 1):
        for s in (-1, 1):
            b.part(PACK + "Posts/SM_Concrete_Post_01", i * depth, s * width, -26, (1.1, 1.1, tall * 1.02))
    b.part(ROOF + str(roof), 0, 0, height - 8, ((depth * 2 + 70) / 634, (width * 2 + 70) / 622, 0.95), 180 * (slot % 2))
    # Scrap piled on the roof keeps the iron sheets from blowing away.
    # 지붕 철판이 날아가지 않도록 고철을 얹는다.
    side = 1 if slot % 2 else -1
    b.part(JUNK + "Tyre_01", 40, side * 120, height + 66, (1.2, 1.2, 1.4), 20)
    b.part(SHEET + "08", -70, -side * 90, height + 62, (0.8, 0.8, 0.8), 14 * slot)
    b.part(SHEET + "0" + str(1 + slot % 4), depth + 12, side * (width - 60), 40, (0.5, 0.5, 1), 0, pitch=84)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "Buildings/Roofs/SM_Chimney_01", -90, 130, height - 10, (0.8, 0.8, 0.8))
        b.part(JUNK + "Tyre_Stack_01", 236, -214, -14, (1, 1, 0.8))
        return b.actors
    b.pivot(SHELTER + str(awning), depth - 4, 0, 292, (0.90, 1.02 if awning == 5 else 0.66, 0.9), -90)
    for s in (-1, 1):
        b.part(PACK + "Posts/SM_Concrete_Post_V_01", 424, s * 238, -26, (0.7, 0.7, 0.98))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    (front, wall), roof, _, _ = FRONTS[slot]
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [front, wall, ROOF + str(roof)])


def yard(x, y):
    # A muddy river runs behind the wall and heaps rise around the yard.
    # 담 뒤로 흙탕물 강이 흐르고 마당 둘레에 고물 언덕이 솟는다.
    far = pieces.outside(x, y, 2120, 3440)
    river = exp(-((x - 3000 - 260 * sin(y / 1300)) / 520) ** 2)
    heaps = 150 * (0.5 + 0.5 * sin(x / 420 + sin(y / 390)) * sin(y / 460)) + 460 * pieces.smooth(1900, 5200, far)
    return -26 + 8 * sin(x / 141) * sin(y / 167) + heaps * pieces.smooth(60, 900, far) * (1 - river) - 210 * river


def mud(x, y):
    lanes = min(abs(y), abs(x - 640) * 0.8, abs(x + 1290) * 0.8, abs(x - 90) * 0.9)
    return min(1, 0.95 * (1 - pieces.smooth(200, 640, lanes)) + 0.34 + 0.34 * sin(x / 233 + 1.2 * sin(y / 281)))


def prepare():
    material = pieces.surface("MI_GoblinYard", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.58, 0.40), (0.74, 0.62, 0.50))
    pieces.heightfield("GoblinYard", yard, mud, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    for s in (-1, 1):
        b.part(FENCE + "Brick/SM_LowBrickWall_Quart_01", 0, s * 250, -30, (0.5, 3.4, 2.9), 90)
        b.part(JUNK + "Tyre_Wall_01", 70, s * 300, -20, (0.7, 1, 1.3), 90)
        b.part(PACK + "Posts/SM_Bamboo_02", 40, s * 176, 350, (1.8, 1.0, 1.8), 90)
    b.part(SHEET + "05", 0, 0, 418, (0.8, 2.3, 1.2), 0)
    b.part(SHEET + "08", 24, -70, 446, (0.7, 1.1, 1.0), 12)
    return b.actors


def fence(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    kinds = [FENCE + n for n in ("Metal/SM_Metal_Fence_01", "Chain_Link/SM_Chain_Fence_02", "Metal/SM_Metal_Fence_02", "Brick/SM_LowBrickWall_Half_01")]
    for s in (-1, 1):
        for i in range(5):
            b.part(kinds[i % 4], 1990, s * (600 + i * 606), -30, (1, 1.2, 1.7 if i % 4 == 3 else 1.0), 90)
        for i in range(6):
            b.part(kinds[(i + 1) % 4], 1680 - i * 606, s * 3340, -30, (1, 1.2, 0.9), 90 - 90 * s)
        for x, y, kind, yaw in ((2060, 2960, 1, 0), (-1900, 2700, 3, 0), (-1900, 1200, 2, 0)):
            b.part(POLE + str(kind), x, s * y, -40, (0.86, 0.86, 0.86), yaw + 90)


def scrapyard(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(DRUM, x, s * y, 0, height=118, z=-16, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 92, 0.95)
            d.light(x, s * y, 205, 44, 640, (255, 176, 96))
        for name, x, y, yaw, tall in (
            ("Debris/SM_Tyre_Wall_01", 90, 1480, 0, 96), ("Debris/SM_Tyre_Stack_01", -70, 1590, 0, 104), ("Debris/SM_Tyre_Stack_01", 250, 1600, 40, 84), ("Debris/SM_Wood_Bundle_01", 90, 2030, 90, 46), ("Debris/SM_Tyre_Stack_01", 60, 2540, 0, 112),
            ("Boats_Docks/SM_Boat_01", -1690, 1560, 20, 92), ("Debris/SM_Concrete_Block_01", -1650, 2240, 30, 44), ("Debris/SM_Tyre_Wall_01", 1760, 1520, 90, 96), ("Debris/SM_Wood_Bundle_02", 1730, 2540, 6, 34),
        ):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-18, folder="Scrap")
        # Leaning sheets and loose tyres fill the edges.
        # 기대 세운 철판과 굴러다니는 타이어로 가장자리를 채운다.
        for i in range(12):
            x, y = (rng.randint(-1800, 1700), s * rng.randint(3000, 3230)) if i < 8 else (rng.randint(-1860, -1700), s * rng.randint(400, 3000))
            d.place(SHEET + f"0{1 + i % 6}" if i % 3 else JUNK + "Tyre_01", x, y, rng.randrange(360), rng.uniform(0.7, 1.1), z=-18, folder="Scrap")
        for i in range(26):
            x, y = (rng.randint(-1860, 1800), s * rng.randint(3020, 3290)) if i < 16 else (rng.randint(-1900, -1730), s * rng.randint(330, 3150))
            d.place(rng.choice(WEEDS), x, y, rng.randrange(360), height=rng.randint(54, 112), z=-28, folder="Undergrowth")


def riverside(d):
    rng = d.rng
    pieces.restyle_horizon(d, TREES, ROCKS, ((POLE + "3", 1250), (SHELTER + "3", 560), (POLE + "1", 1300)), yard, lambda x, y: (x, y))
    for i in range(5):
        if i != 2:
            d.place(PACK + "Boats_Docks/SM_Dock_Walkway_0" + ("1" if i % 2 else "3"), 2300, -1600 + i * 800, 90, 1.0, z=-150, folder="Dock")
    for i in range(4):
        d.place(PACK + "Boats_Docks/SM_Dock_Walkway_04", 2280 + i * 540, 0, 90, stretch=(1.4, 1, 1), z=-34, folder="Dock")
    for s in (-1, 1):
        # Shacks climb the far bank.
        # 강 건너 둑에 판잣집이 층층이 들어선다.
        for i, (x, y, yaw) in enumerate(((4100, 700, 180), (4250, 1650, 170), (4050, 2600, 192), (4950, 1150, 180), (5050, 2250, 176), (900, 4250, -90 * s), (-900, 4200, -90 * s))):
            (front, wall), roof, awning, height = FRONTS[(i * 3 + (s > 0)) % 8]
            z = yard(x, s * y)
            b = pieces.Builder(d, (x, s * y, yaw), "Shacks")
            b.around(front, 0, 0, z - 40, 280, 320, 600, 1.25, 1.2, 0, (0,))
            b.around(wall, 0, 0, z - 40, 280, 320, 600, 1.25, 1.2, 0, (1, 2, 3))
            b.part(ROOF + str(roof), 0, 0, z + 322, (1.02, 1.12, 1.0), 180 * (i % 2))
            b.pivot(SHELTER + str(awning), 276, 0, z + 300, (1.0, 0.8, 0.9), -90)
            d.light(x - 420, s * y, z + 220, 46, 900, (255, 190, 112))
        d.place(PACK + "Boats_Docks/SM_Boat_01", 2900, s * 1250, 20 * s, 1.0, z=WATER - 24, folder="Dock")
        d.place(PACK + "Boats_Docks/SM_Dock_Shelter_01", 2500, s * 1250, 90, 1.0, z=-140, folder="Dock")
        for i in range(24):
            x, y = (rng.randint(3700, 5400), s * rng.randint(300, 3500)) if i < 10 else (rng.randint(-2700, 4200), s * rng.randint(3650, 4900))
            d.place(TREES[i % 4], x, y, rng.randrange(360), height=rng.randint(520, 1250), z=yard(x, y) - 24, folder="Trees")
        for i in range(24):
            x, y = rng.randint(-2600, 4300), s * rng.randint(3520, 4500)
            d.place(ROCKS[i % 4] if i % 6 == 0 else rng.choice(WEEDS), x, y, rng.randrange(360), height=rng.randint(70, 160), z=yard(x, y) - 12, folder="Undergrowth")


def compose(d):
    d.t.ground(L.ground_instance("MI_GoblinHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.52, 0.50, 0.36), 900, 0.86, 0.95), 60000, -260)
    d.place("GoblinYard", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_GoblinRiver", oasis.LAKE_SURFACE, {"Water_MainColor": (0.060, 0.070, 0.036, 1), "Water_ShoreColor": (0.17, 0.15, 0.08, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.12})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # Concrete pads and board mats lie where carts would sink.
    # 수레가 빠질 만한 곳에 콘크리트 판과 널판을 깐다.
    for i in range(-3, 4):
        d.place(PACK + "Buildings/Floors/SM_Concrete_Floor_Half_01", i * 600, 0, 90 * (i % 4), stretch=(1.0, 0.92, 1), z=-30, folder="Masonry")
    for s in (-1, 1):
        for i in range(5):
            d.place(PACK + "Buildings/Floors/SM_Outside_Floor_Half_01", -150, s * (590 + i * 600), 90 * (i % 4), stretch=(0.84, 1, 1), z=-34, folder="Masonry")
        for i, (x, y) in enumerate(((330, 1500), (650, 760), (-1180, 880), (680, 2050), (-1250, 1950))):
            d.place(JUNK + "Floor_Boards_01", x, s * y, 24 * i, 1.2, z=-17, folder="Masonry")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    fence(d)
    scrapyard(d)
    riverside(d)
