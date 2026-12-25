from math import exp, sin

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Dwarven_city/Meshes/"
HOUSE = PACK + "Houses/SM_"
DOOR = PACK + "Arch/SM_door"
POST = PACK + "Modules/Pillar/SM_pillar"
BEAM = PACK + "Modules/Beam/SM_Beam_02"
SLAB = PACK + "Modules/Floor/SM_floor_06"
BRAZIER = PACK + "Brasero/SM_Brasero"
FENCE = PACK + "Fence/SM_stone_fence"
COLONNADE = PACK + "Modules/Wall/SM_Wall_module"
COLUMN = PACK + "Pillar/SM_pillar_02"
CRAGS = [PACK + f"Rock/SM_Rock_0{i}" for i in range(1, 5)]
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"

# Cold light falls through the mountain while braziers and lit windows warm the halls.
# 산 틈으로 찬 빛이 내려오고 화로와 창의 불빛이 석조 전당을 데운다.
LOOK = {"sky": (7.6, (214, 226, 255), (0.56, 0.64, 0.80), -52, -57), "exposure": 1.2, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [PACK + "Crate/SM_barrels", PACK + "Crate/SM_Crates_03"]
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 190, 124)), (300, -150, 236, 14, 420, (255, 214, 168)))

# House of each slot; the last entry is the inn.
# 슬롯마다 쓸 집을 정하며 마지막은 여관이다.
FRONTS = ("houses_10", "house_11", "houses_08", "houses_06", "houses_08", "houses_10", "house_11", "houses_06")
# Width, depth and height scale with the finished height of each house.
# 집마다 폭·깊이·높이 배율과 완성 높이를 둔다.
SHAPES = {
    "houses_10": ((0.47, 0.54, 0.66), 413),
    "house_11": ((0.39, 0.43, 0.43), 526),
    "houses_08": ((0.39, 0.36, 0.45), 429),
    "houses_06": ((0.60, 0.62, 0.70), 432),
}


def polished():
    # The pack's dark floor stone swallows the seal, so the inlay uses a lighter child instance.
    # 팩의 어두운 바닥돌에 문장이 묻히므로 중앙 장식은 밝힌 자식 인스턴스를 쓴다.
    return {"MI_floor": L.tint_instance("MI_DwarfInlay", "/Game/Dwarven_city/Materials/MI_floor", {"Base Color": (0.42, 0.41, 0.40, 0)}), "MI_statue2": L.tint_instance("MI_DwarfSentinel", "/Game/Dwarven_city/Materials/MI_statue2", {"Base Color": (3.4, 3.3, 3.1, 0)})}


def half(slot):
    return (303 if slot == 7 else 438, 304, SHAPES[FRONTS[slot]][1] / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    name = FRONTS[slot]
    stretch, _ = SHAPES[name]
    inn = slot == 7
    b.part(HOUSE + name, -8, 0, -12, stretch, -90)
    if name != "houses_06":
        # A carved gate marks the entrance below the lit windows.
        # 불 켜진 창 아래에 조각된 석문을 세워 입구를 드러낸다.
        b.part(DOOR, 196, 0, -12, (0.25, 0.25, 0.225), -90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(BRAZIER, 246, -222, -12, (1.05, 1.05, 1.3))
        x, y = d.t.offset(*location, 246, -222)
        d.t.fx(FIRE, x, y, 74, 0.62)
        return b.actors
    # A stone canopy on carved posts shelters the counter.
    # 조각 기둥이 받치는 석판 처마로 계산대를 덮는다.
    b.part(SLAB, 338, 0, 282, (0.49, 0.34, 1.25), -90)
    b.part(BEAM, 432, 0, 256, (0.36, 0.106, 0.3), 0)
    for s in (-1, 1):
        b.part(POST, 432, s * 246, -12, (0.82, 0.82, 0.79))
        b.part(POST, 250, s * 246, -12, (0.82, 0.82, 0.86))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [HOUSE + FRONTS[slot]] + ([] if slot == 7 else [SLAB]))


def cavern(x, y):
    # The hold sits in a bowl that climbs in terraces toward the back of the mountain.
    # 산 안쪽으로 갈수록 단을 이루며 올라가는 분지에 마을을 둔다.
    far = pieces.outside(x, y, 2260, 3420)
    terraces = sum(pieces.smooth(edge, edge + 260, far) for edge in (520, 1500, 2700, 4000))
    return -44 + terraces * 330 + pieces.smooth(60, 600, far) * (26 * sin(x / 287 + y / 351) + 17 * sin(y / 143 - x / 201))


def rubble(x, y):
    road = exp(-((y - 80 * sin(x / 700)) / 330) ** 2) * (1 if abs(x) > 1700 else 0)
    return min(1, 0.9 * road + 0.24 + 0.24 * sin(x / 197) * sin(y / 241))


def prepare():
    material = pieces.surface("MI_DwarfCavern", "Rock_Near_01", "Dirt_Near_01", (0.40, 0.40, 0.42), (0.30, 0.285, 0.27))
    pieces.heightfield("DwarfCavern", cavern, rubble, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(DOOR, 0, 0, -12, (0.6, 0.6, 0.56), -90)
    for s in (-1, 1):
        b.part(BRAZIER, 170, s * 330, -12, (1.7, 1.7, 1.7))
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(3):
            b.part(COLONNADE, 1990, s * (950 + i * 880), -20, (0.98, 0.8, 0.78), 90)
        for i in range(4):
            b.part(COLUMN, 1960, s * (510 + i * 880), -20, (0.42, 0.42, 0.34))
        b.part(PACK + "Dragon/SM_dragon", 1880, s * 510, 582, (0.36, 0.36, 0.36), 180)
        for i in range(12):
            b.part(FENCE, 1690 - i * 299, s * 3320, -16, (1.3, 1.6, 1.25), 0)
        for i in range(9):
            b.part(FENCE, -1930, s * (560 + i * 299), -16, (1.3, 1.6, 1.0), 90)
        for x, y in ((1940, 3320), (-1930, 3320), (-1930, 405)):
            b.part(COLUMN, x, s * y, -20, (0.36, 0.36, 0.16))


def halls(d):
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1500, 520)):
            d.place(BRAZIER, x, s * y, 0, stretch=(1.5, 1.5, 1.6), z=-12, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 92, 1.1)
            d.light(x, s * y, 205, 74, 660, (255, 158, 78))
        d.place(PACK + "Statue/SM_statue_02", 1560, s * 860, 180 - s * 20, height=430, z=-12, folder="Sentinels", swap=polished())
        d.place(PACK + "Statue/SM_statue_02", -1640, s * 1040, s * -24, height=360, z=-12, folder="Sentinels", swap=polished())
        # Ore wagons, axes and crates wait in the lane between the shop rows.
        # 두 상점 줄 사이에 광석 수레와 도끼, 상자를 둔다.
        for name, x, y, yaw, tall in (
            ("Crate/SM_crates_group_01", 90, 1530, 20, 150), ("Cart/SM_Wagon", 70, 1900, 84, 142), ("Cart/SM_Wagon", 60, 2130, 96, 142), ("Crate/SM_Merchbag_group", 90, 2530, 60, 158),
            ("Cart/SM_cart_01", 60, 2900, 70, 124), ("Crate/SM_barrels", -1650, 1480, 0, 128), ("Crate/SM_barrels_02", -1570, 1560, 40, 122), ("Crate/SM_Crates_02", -1660, 2200, 12, 82),
        ):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-12, folder="Stores")
        d.place(L.WEAPONS + "/Props/Interior/SM_Weapon_rack_1", -60, s * 1780, 90 * s, height=214, z=-12, folder="Stores")


def mountain(d):
    rng = d.rng
    pieces.restyle_horizon(d, CRAGS, CRAGS[::-1], ((HOUSE + "houses_12", 1500), (PACK + "Entrance/SM_tower_01", 2300), (HOUSE + "house_11", 1000)), cavern, lambda x, y: (x, y))
    # A colossal smith stands over the gate, with the terraces of the city around it.
    # 거대한 대장장이 석상이 성문 뒤에 서고 둘레에 단구 도시가 이어진다.
    d.place(PACK + "Statue/SM_statue", 5100, 0, 90, 0.155, z=cavern(5100, 0) - 60, folder="Colossus")
    for s in (-1, 1):
        d.light(4200, s * 620, cavern(4200, 620) + 260, 220, 2600, (255, 150, 70))
        for x, y, name, scale in ((3080, 1120, "houses_12", 0.62), (3120, 2260, "houses_07", 0.66), (3060, 3260, "house_11", 0.86), (4180, 1720, "houses_08", 0.95), (4260, 3000, "houses_12", 0.74), (4950, 2500, "house_11", 1.1)):
            z = cavern(x, y)
            d.place(HOUSE + name, x, s * y, 90, scale, z=z - 40, folder="Halls")
            d.light(x - 640, s * y, z + 240, 90, 1300, (255, 146, 64))
        d.place(PACK + "Entrance/SM_tower_01", 5150, s * 1500, 90, 0.42, z=cavern(5150, 1500) - 60, folder="Halls")
        for i in range(5):
            x, y = -2100 + i * 1080, s * (4560 + 260 * (i % 2))
            d.place(CRAGS[i % 4], x, y, 73 * i, scale=0.86 + 0.1 * (i % 3), z=cavern(x, y) - 1500, folder="Crags")
        for i in range(24):
            x, y = rng.randint(-2700, 4200), s * rng.randint(3640, 4500)
            d.place(CRAGS[i % 4], x, y, rng.randrange(360), height=rng.randint(240, 640), z=cavern(x, y) - 110, folder="Crags")
        for i in range(8):
            x, y = 2500 + rng.randint(-90, 120), s * rng.randint(700, 3300)
            d.place(CRAGS[i % 4], x, y, rng.randrange(360), height=rng.randint(180, 420), z=cavern(x, y) - 70, folder="Crags")


def compose(d):
    d.t.ground(L.ground_instance("MI_DwarfHorizon", pieces.SURFACES + "Rock_Near_01_BC", (0.34, 0.34, 0.36), 900, 0.86, 0.95), 60000, -190)
    d.place("DwarfCavern", 0, 0, 0, folder="Ground")
    for i in range(-2, 3):
        for j in range(-5, 6):
            d.place(SLAB, i * 860, j * 660, 0, stretch=(0.79, 0.97, 1), z=-29 - (i + j) % 2, folder="Masonry")
    for i in range(5):
        for s in (-1, 1):
            d.place(SLAB, s * (2500 + i * 620), 0, 0, stretch=(0.56, 1.25, 1), z=cavern(2500 + i * 620, 0) + 12, folder="Road")
    d.place(PACK + "Modules/Floor/SM_floor_05", 0, 0, 0, stretch=(0.62, 0.62, 1), z=-23, folder="Inlay", swap=polished())
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -0.6, "Inlay")
    rampart(d)
    halls(d)
    mountain(d)
