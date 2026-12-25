from math import exp, sin

import unreal

import BazaarOasis as oasis
import CastleKeep as castle
import SnowOnsen as onsen
import TownSetPieces as pieces
import TownThemeLib as L

BAMBOO = [f"/Game/Kobo_Nature/Meshes/SM-Bamboo/SM-Bamboo-0{i}" for i in range(1, 6)]
PARK = "/Game/Traditional_Chinese_Style_Park/models/SM_"
RUIN = "/Game/ModularLostRuinKit/Models/Nature/"
ROCKS = [RUIN + f"Rocks/SM_Medium_Rock_{i}" for i in (1, 2, 4, 6)]
FERNS = [RUIN + f"Foliage/SM_Fol_{name}" for name in ("Fern1", "Fern2", "Fern4", "Undergrown_Set1", "Bush_2")]
MIST = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Soft green morning light filters through the grove.
# 대숲 사이로 부드러운 녹색 아침 햇빛이 스며든다.
LOOK = {"sky": (7.0, (255, 244, 214), (0.46, 0.58, 0.50), -46, -52), "exposure": 0.62, "saturation": 0.94}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = onsen.COUNTER
CRATES = [onsen.BUCKET, PARK + "bronze_tripod_low"]
SHOP_LIGHTS = ((548, 62, 196, 26, 412, (255, 208, 150)), (300, -150, 236, 12, 420, (222, 244, 206)))
WATER = -104

# Ridge direction, roof tile, timber and upper wall height of each slot; the last entry is the inn.
# 슬롯마다 용마루 방향·기와·목재·윗벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("gable", "Grey", "Dark", 96), ("eaves", "Grey", "Dark", 84), ("gable", "Blue", "Dark", 104), ("eaves", "Blue", "Dark", 96), ("gable", "Grey", "Dark", 88), ("eaves", "Grey", "Dark", 108), ("gable", "Blue", "Dark", 92), ("eaves", "Grey", "Dark", 100))


def half(slot):
    ridge, _, _, upper = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (onsen.FLOOR + 320 + upper + (113 if ridge == "eaves" else 143) + 60) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, {**castle.paving(), **onsen.tiles()})
    ridge, tile, wood, upper = FRONTS[slot]
    inn = slot == 7
    back = -34 if inn else 0
    house = onsen.House(b, wood, tile, back)
    top = onsen.FLOOR + 320 + upper
    b.part(castle.PART + "Stone_Floor_01", back, 0, -16, ((onsen.HALF_DEPTH + 16) / 150, (onsen.HALF_WIDTH + 16) / 150, 2.2))
    house.storey(onsen.FLOOR, onsen.BAYS, onsen.DEEP, True, onsen.paper())
    house.band(onsen.FLOOR + 320, onsen.BAYS, onsen.DEEP, upper)
    if ridge == "eaves":
        house.gable(top + onsen.HALF_DEPTH / 2 + 13, 3, 2 * onsen.HALF_WIDTH + 90, onsen.HALF_DEPTH, onsen.HALF_WIDTH - 10, snow=False)
    else:
        house.gable(top + onsen.HALF_WIDTH / 2 + 13, 3, 2 * onsen.HALF_DEPTH + 120, onsen.HALF_WIDTH, onsen.HALF_DEPTH - 10, 90, snow=False)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(onsen.LANTERN, 236, -222, -12, (0.95, 0.95, 0.95))
        return b.actors
    house.put(house.wood + "Outer_Long", onsen.HALF_DEPTH, onsen.HALF_WIDTH, 0, (0.58, 2 * onsen.HALF_WIDTH / 500, 1))
    for row in range(2):
        house.put(house.tile + "Roof_Long", onsen.HALF_DEPTH + 4 + 118 * row, onsen.HALF_WIDTH + 28, top - upper + 32 - 53 * row, (0.98, (2 * onsen.HALF_WIDTH + 56) / 480, 0.88))
    house.put(house.wood + "Log_Horizontal_Long", 418, onsen.HALF_WIDTH + 10, 282, (1, (2 * onsen.HALF_WIDTH + 20) / 480, 1))
    for s in (-1, 1):
        house.put(house.wood + "Log", 418, s * onsen.HALF_WIDTH - 10, -8, (1, 1, 292 / 445))
        b.part(onsen.LANTERN, 366, s * 330, -12, (0.95, 0.95, 0.95))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=20, folder=group))
    return b.actors


def check_facade(building, slot):
    wood = onsen.BASE + FRONTS[slot][2] + "Wood_"
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [wood + "Window_Shoji_A", wood + "Log"])


def glen(x, y):
    # A stream bends behind the wall and mossy slopes close the glen.
    # 담 뒤로 개울이 굽이치고 이끼 낀 비탈이 골짜기를 감싼다.
    far = pieces.outside(x, y, 2150, 3430)
    stream = exp(-((x - 2750 - 230 * sin(y / 900)) / 330) ** 2)
    climb = pieces.smooth(500, 5200, far)
    return -34 + 8 * sin(x / 151) * sin(y / 171) + (climb * 820 + 70 * sin(x / 430) * sin(y / 510)) * pieces.smooth(40, 800, far) * (1 - stream) - 175 * stream


def path(x, y):
    lanes = min(abs(y), abs(x - 640) * 0.8, abs(x + 1290) * 0.8)
    wet = pieces.smooth(-60, -110, glen(x, y))
    return min(1, max(wet, 0.75 * (1 - pieces.smooth(200, 520, lanes))) + 0.2 + 0.2 * sin(x / 211 + 1.4 * sin(y / 263)))


def prepare():
    material = pieces.surface("MI_BambooGlen", "Grass_Near_01", "Dirt_Near_01", (0.50, 0.58, 0.38), (0.58, 0.52, 0.42))
    pieces.heightfield("BambooGlen", glen, path, material)


def gateway(d):
    return onsen.gateway(d, False)


def evergreen():
    # The pack paints each culm a different autumn colour. Two natural greens cover every shape.
    # 팩은 대나무마다 단풍색을 입힌다. 모든 모양에 자연스러운 녹색 두 가지만 쓴다.
    pack = "/Game/Kobo_Nature/Materials/M-Instances/"
    looks = []
    for name, top, bottom, trunk in (("Deep", (0.62, 0.86, 0.34, 1), (0.17, 0.36, 0.13, 1), (0.80, 1.15, 0.62, 1)), ("Pale", (0.86, 0.96, 0.42, 1), (0.28, 0.44, 0.16, 1), (1.05, 1.22, 0.62, 1))):
        looks.append((
            L.tint_instance("MI_Bamboo" + name + "Culm", pack + "MI-Trunk/MI-Bamboo-06", {"Color Multiplier": trunk}, {"Emissive Intensity": 0.0, "Saturation": 0.4}),
            L.tint_instance("MI_Bamboo" + name + "Leaves", pack + "MI-Leaves/MI-BambooLeaves-02", {"Gradient Top": top, "Gradient Bottom": bottom}, {"Desaturate": 0.25, "Emissive Intensity": 0.25}),
        ))
    for actor in L.ACTORS.get_all_level_actors():
        for component in actor.get_components_by_class(unreal.StaticMeshComponent):
            mesh = component.static_mesh
            path = mesh.get_path_name().split(".")[0] if mesh else ""
            if path in BAMBOO:
                for index, material in enumerate(looks[BAMBOO.index(path) % 2]):
                    component.set_material(index, material)


def garden(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 470), (-430, 790), (-1370, 500), (1500, 480), (1640, 1560), (240, 2700)):
            d.place(onsen.LANTERN, x, s * y, 0, 1.75, z=-14, folder="Lanterns")
            d.light(x, s * y, 162, 18, 520, (255, 206, 142))
        # Carp statues and a bronze incense vessel mark the tea garden.
        # 잉어 석상과 청동 향로로 차 정원을 꾸민다.
        d.place(PARK + "bronze_tripod_low", 90, s * 1530, 0, height=176, z=-16, folder="Garden")
        d.t.fx(MIST, 90, s * 1530, 128, 0.5)
        d.place(PARK + "carpstatue_" + ("2" if s < 0 else "3"), 90, s * 2040, 90, height=214, z=-16, folder="Garden")
        for x, y, yaw in ((-20, 1820, 90), (150, 2380, 90)):
            d.place(onsen.DECOR + "DarkWood_Table", x, s * y, yaw, 1.25, z=-14, folder="Garden")
        for x, y, tall in ((1740, 2840, 860), (-1690, 2820, 700), (100, 2930, 820), (1770, 1090, 760), (-1720, 1160, 640), (110, 1180, 620)):
            for n in range(3):
                d.place(BAMBOO[rng.randrange(5)], x + rng.randint(-85, 85), s * y + rng.randint(-85, 85), rng.randrange(360), height=tall + rng.randint(-110, 110), z=-34, folder="Bamboo")
            d.place(rng.choice(ROCKS), x + 90, s * y - 60, rng.randrange(360), size=130, z=-26, folder="Rocks")
        for i in range(26):
            x, y = (rng.randint(-1840, 1800), s * rng.randint(2900, 3040)) if i < 16 else (rng.randint(-1860, -1720), s * rng.randint(330, 2900))
            d.place(rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(36, 78), z=-26, folder="Undergrowth")


def grove(d):
    rng = d.rng
    for x, y, yaw, bays, floors, scale, tile in ((3700, 1350, 176, 4, 2, 1.35, "Grey"), (3650, -1650, 190, 4, 1, 1.5, "Blue"), (4600, 300, 182, 4, 3, 1.5, "Grey"), (4100, -3100, 200, 4, 2, 1.35, "Grey"), (4150, 3050, 164, 4, 1, 1.5, "Blue")):
        b = pieces.Builder(d, (x, y, yaw), "Halls", onsen.tiles())
        house = onsen.House(b, "Dark", tile, z=glen(x, y) - 50, scale=scale)
        for floor in range(floors):
            house.storey(400 * floor, bays, 3, False, onsen.paper())
            if floor < floors - 1:
                for s in (-1, 1):
                    house.put(house.tile + "Roof_Long", s * 190, s * (60 * bays + 100), 400 * floor + 386, (1, (120 * bays + 200) / 480, 1), 90 - 90 * s)
                house.band(400 * floor + 320, bays, 3, 80)
        house.gable(400 * floors + 33, 3, 120 * bays + 130, 200, 60 * bays + 10, snow=False)
    pieces.restyle_horizon(d, BAMBOO, ROCKS, ((PARK + "carpstatue_1", 420), (onsen.LANTERN, 320)), glen, lambda x, y: (x, y))
    # Dense culms are instanced so the grove stays light to draw.
    # 빽빽한 대숲은 인스턴스로 묶어 그리기 부담을 줄인다.
    spots = {name: [] for name in BAMBOO}
    for i in range(420):
        s = 1 if i % 2 else -1
        x, y = (rng.randint(2300, 6200), s * rng.randint(340, 4600)) if i % 5 < 3 else (rng.randint(-2700, 4400), s * rng.randint(3420, 5000))
        z = glen(x, y)
        if z < WATER + 20 or any(abs(x - a) < 560 and abs(y - c) < 560 for a, c in ((3700, 1350), (3650, -1650), (4600, 300), (4100, -3100), (4150, 3050))):
            continue
        spots[BAMBOO[i % 5]].append((x, y, z - 22, rng.randrange(360), rng.randint(760, 1300)))
    for name, items in spots.items():
        pieces.planted(d, name, items, "Bamboo", True)
    for s in (-1, 1):
        for i in range(22):
            x, y = rng.randint(2250, 3300), s * rng.randint(300, 3300)
            d.place(ROCKS[i % 4] if i % 2 else rng.choice(FERNS), x, y, rng.randrange(360), height=rng.randint(60, 170), z=glen(x, y) - 14, folder="Stream")
        d.t.fx(MIST, 2750, s * 1500, WATER + 10, 2.2)


def compose(d):
    d.t.ground(L.ground_instance("MI_BambooHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.34, 0.42, 0.26), 900, 0.86, 0.95), 60000, -240)
    d.place("BambooGlen", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_BambooStream", oasis.LAKE_SURFACE, {"Water_MainColor": (0.020, 0.085, 0.070, 1), "Water_ShoreColor": (0.09, 0.21, 0.15, 1)}, {"Water_Metallic": 0.0, "Water_Roughness": 0.07})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=15000, z=WATER, folder="Water", shadow=False).static_mesh_component.set_material(0, water)
    # Stone walks cross the moss and meet at a round court.
    # 이끼 위로 돌길을 놓고 둥근 마당에서 만나게 한다.
    stone = castle.paving()
    for i in range(-6, 13):
        for j in (-1, 0, 1):
            if i < 7 or j == 0:
                d.place(castle.PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), i * 300, j * 300, 90 * ((i * 3 + j) % 4), stretch=(1.01, 1.01, 1), z=-25, folder="Masonry", swap=stone)
    for s in (-1, 1):
        for i in range(2, 11):
            for x in (640, -1290):
                d.place(castle.PART + ("Stone_Floor_02" if i % 2 else "Stone_Floor_01"), x, s * i * 300, 90 * (i % 4), stretch=(1.3, 1.01, 1) if i % 2 else (1.01, 1.3, 1), z=-27, folder="Masonry", swap=stone)
    d.place(castle.PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(2.1, 2.1, 1), z=-20, folder="Inlay", swap=stone)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 1.2, "Inlay")
    onsen.walls(d)
    garden(d)
    grove(d)
    evergreen()
