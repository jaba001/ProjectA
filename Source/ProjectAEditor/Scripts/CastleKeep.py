from math import exp, sin

import unreal

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Medieval_Environment/Medieval_Castle_Vol1/Meshes/"
PART = PACK + "SM_CF_01_"
WHOLE = PACK + "Merged/SM_"
NATURE = "/Game/Medieval_Environment/Real_Landscape/Default/Meshes/"
OAKS = [NATURE + "Trees/SM_White_Oak_01", NATURE + "Trees/SM_White_Oak_02"]
ROCKS = [NATURE + f"Rocks/SM_Small_Rock_0{i}" for i in range(1, 6)]
UNDERGROWTH = [NATURE + "Plants/SM_" + name for name in ("Fern_01", "Fern_01_Var01", "Plant_01", "Plant_05_Var01", "Grass_Long_01_Var01")] + [NATURE + "Trees/SM_White_Oak_Sapling_02"]
TURF = [NATURE + "Plants/SM_Grass_01", NATURE + "Plants/SM_Grass_01_Var01"]
WALL = PART + "Stone_Wall_Thin_01"
TILES = PART + "Shingle_Roof_01"
STATUE = L.ICE + "/EXO_RockyRuins/StaticMesh/SM_Statue01"
STONE = "/Game/Medieval_Environment/Medieval_Castle_Vol1/Materials/MI_CF_01_Stone_Floor_01"
CAULDRON = L.DMV + "/SM_Cauldron_01"
FIRE = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fire_dungeon_01_Niagara"
FLAG = L.DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02"

# Cool northern daylight that still separates grey masonry from the timber roofs.
# 회색 석벽과 목재 지붕이 구분되는 서늘한 북쪽 햇빛이다.
LOOK = {"sky": (8.2, (255, 238, 214), (0.50, 0.63, 0.74), -45, -57), "exposure": 0.56, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((548, 62, 196, 37, 412, (255, 196, 138)), (300, -150, 236, 16, 420, (255, 222, 184)))
WALL_X = 1980

# Wall height and roof of each slot; the last entry is the inn.
# 슬롯마다 벽 높이와 지붕을 정하며 마지막은 여관이다.
FRONTS = ((442, "keep"), (392, "gable"), (408, "turret"), (452, "keep"), (402, "turret"), (388, "gable"), (396, "gable"), (384, "gable"))
ROOFS = {"keep": 104, "gable": 214, "turret": 250}


def paving():
    # Muted child of the pack flagstones, so the square does not outshine the walls.
    # 광장이 성벽보다 밝게 뜨지 않도록 팩 바닥돌의 자식 인스턴스를 차분한 색으로 낮춘다.
    tints = {"Layer_00_BC_Coloration": (0.58, 0.56, 0.49, 1), "Layer_01_BC_Coloration": (0.52, 0.51, 0.46, 1), "Layer_02_BC_Coloration": (0.33, 0.33, 0.32, 1), "Layer_04_BC_Coloration": (0.44, 0.42, 0.37, 1)}
    return {"MI_CF_01_Stone_Floor_01": L.tint_instance("MI_FortressPaving", STONE, tints), "MI_CF_01_FlagStone_01": L.tint_instance("MI_FortressInlay", STONE.replace("Stone_Floor", "FlagStone"), tints)}


def half(slot):
    height, roof = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + ROOFS[roof]) / 2)


def gable_roof(b, height, depth, width, rise):
    # Two shingle slopes meet over the middle and stone wedges close both ends.
    # 너와 지붕 두 면이 가운데서 만나고 양 끝은 삼각 석벽으로 막는다.
    run = depth + 34
    for s in (-1, 1):
        b.part(TILES, s * run / 2, 0, height - 22, ((2 * width + 74) / 300, (run + 6) / 300, (rise + 32) / 330), -90 * s)
        for half_index, name in enumerate(("Slope_Left_01", "Slope_Right_01")):
            forward = (-1 if half_index == 0 else 1) * s * depth / 2
            b.part(PART + "Stone_Wall_Thin_" + name, forward, s * (width - 27), height - 32, (depth / 300, 0.5, (rise + 14) / 300), 90 - 90 * s)
    b.part(PART + "Wood_Plank_01", 0, 0, height + rise - 2, ((2 * width + 74) / 299, 1.5, 2.4), 90)


def battlements(b, height, depth, width, forward=0, side=0):
    b.around(PART + "Stone_Machicolation_01", forward, side, height - 62, depth + 34, width + 34, 300, 0.68, 0.68, 14)
    for s in (-1, 1):
        for i in (-1, 1):
            b.part(PART + "Stone_Wall_Battlements_02", forward + s * (depth + 18), side + i * (width + 34) / 2, height, ((width + 34) / 300, 0.7, 1), -90 * s)
            b.part(PART + "Stone_Wall_Battlements_02", forward + i * (depth + 34) / 2, side + s * (width + 18), height, ((depth + 34) / 300, 0.7, 1), 90 - 90 * s)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    height, roof = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 213), 252
    tall = (height + 12) / 300
    b.around(WALL, 0, 0, -12, depth, width, 300, tall, 0.5, 26, (1, 2, 3))
    # Keep the doorway at its own width and finish the front with narrow wall strips.
    # 문은 원래 폭을 유지하고 남는 정면은 좁은 벽으로 마감한다.
    b.part(PART + "Stone_Wall_Thin_Door_01", depth - 26, 0, -12, (1, 0.5, 1.02), -90)
    b.part(WALL, depth - 26, 0, 290, (1, 0.5, (height - 290) / 300), -90)
    for s in (-1, 1):
        b.part(PART + "Stone_Wall_Thin_1m_01", depth - 26, s * (width + 148) / 2, -12, ((width - 148) / 100, 0.5, tall), -90)
        b.part(PART + "Wood_Door_01_" + ("Left_01" if s < 0 else "Right_01"), depth - 30, s * 38, -8, (1, 1, 1.02), -90)
        for end in (-1, 1):
            b.part(PART + "Wood_Pillar_01", end * (depth - 4), s * (width - 4), -14, (0.62, 0.62, (height + 6) / 300))
    b.part(PART + "Stone_Floor_01", 0, 0, height - 22, ((depth + 34) / 150, (width + 34) / 150, 1))
    if roof == "gable":
        gable_roof(b, height, depth, width, 208)
    else:
        battlements(b, height, depth, width)
    if roof == "turret":
        # A round stair turret rises from the rear corner of the flat roof.
        # 평지붕 뒤쪽 모서리에 원형 계단탑을 세운다.
        b.quarters(PART + "Stone_Wall_Thin_Round_01", -96, 118, height - 20, 116, 400, 0.42)
        b.quarters(PART + "Shingle_Roof_Round_01", -96, 118, height + 100, 146, 300, 0.24)
    if inn:
        b.part(PART + "Wood_Hourdes_01", depth + 22, -128, height - 190, (0.6, 0.34, 0.44), -90)
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PART + "Wood_Pillar_04", 251, -234, -12, (0.9, 0.9, 0.62))
        b.part(L.DUNGEON + "/light/SM_PROP_candle_dungeon_05", 251, -234, 172, (1.4, 1.4, 1.4))
        return b.actors
    # A shingled lean-to shelters the counter; its posts stand clear of the merchant.
    # 계산대 위에 너와 처마를 덧대고 기둥은 상인에게서 떨어뜨린다.
    b.part(TILES, 328, 0, 276, ((2 * width + 44) / 300, 246 / 300, 0.35), -90)
    for s in (-1, 1):
        b.part(PART + "Wood_Pillar_04", 430, s * (width - 2), -12, (1.25, 1.25, 1.01))
        b.part(FLAG, depth + 12, s * 196, 74, (0.82, 0.82, 0.62), 0)
    b.part(PART + "Wood_Plank_01", 430, 0, 282, ((2 * width + 40) / 299, 1.1, 3.6), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, PART + "Stone_Wall_Thin_Door_01"] + ([] if slot == 7 else [TILES]))


def hill(x, y):
    far = pieces.outside(x, y, 2260, 3420)
    climb = pieces.smooth(300, 4300, far)
    return -46 + climb * (260 + 170 * sin(x / 1460 + 1.1) * sin(y / 1310)) + pieces.smooth(60, 700, far) * (22 * sin(x / 341 + y / 393) + 13 * sin(y / 171 - x / 260))


def track(x, y):
    road = exp(-((y - 120 * sin(x / 900)) / 290) ** 2) * (1 if abs(x) > 1700 else 0)
    foot = exp(-(pieces.outside(x, y, 2200, 3360) / 190) ** 2)
    return 0.95 * road + 0.62 * foot + 0.16 * sin(x / 113) * sin(y / 139)


def prepare():
    material = pieces.surface("MI_FortressTurf", "Grass_Near_01", "Dirt_Near_01", (0.92, 0.95, 0.80))
    pieces.heightfield("FortressHill", hill, track, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(PART + "Stone_Wall_Thick_Gate_03", 0, 0, -12, (1, 0.8, 0.98), -90)
    b.part(PART + "Gate_01", 40, 0, 268, (0.93, 1, 0.52), -90)
    for i in (-1, 1):
        b.part(PART + "Stone_Wall_Battlements_02", 92, i * 150, 576, (1, 1, 1), -90)
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        # Towers flank the gate and turn the corners; the wall walk faces the square.
        # 탑이 성문과 모서리를 받치고 성벽 통로는 광장을 향한다.
        b.part(WHOLE + "Tower_Round_01_Exterior", 1880, s * 505, -20, (0.36, 0.36, 0.36))
        b.part(WHOLE + "Tower_Round_04_Exterior", WALL_X, s * 3290, -20, (0.46, 0.46, 0.42))
        for i in range(4):
            b.part(WHOLE + f"Stone_Wall_Thick_12m_0{1 + i % 3}", WALL_X, s * (956 + i * 620), -20, (0.518, 0.56, 0.42), -90)
            b.part(FLAG, WALL_X - 142, s * (956 + i * 620), 216, (1.5, 1.5, 1.3), 90)
        for i in range(12):
            b.part(PART + "Stone_Wall_Thick_01", 1650 - i * 300, s * 3300, -20, (1, 0.42, 0.62), 90 - 90 * s)
            b.part(PART + "Stone_Wall_Battlements_02", 1650 - i * 300, s * 3330, 166, (1, 1, 0.9), 90 - 90 * s)
        for i in range(4):
            b.part(PART + "Stone_Wall_Thin_Unfinished_01", -1880, s * (760 + i * 640), -14, (2.1, 0.7, 1), 90)
        b.part(PART + "Stone_Wall_Thin_Corner_01", -1880, s * 3290, -20, (1.7, 1.7, 0.75))


def yard(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505)):
            d.place(CAULDRON, x, s * y, 0, height=112, z=-12, folder="Braziers")
            d.t.fx(FIRE, x, s * y, 92, 1.25)
            d.light(x, s * y, 205, 78, 640)
        d.place(STATUE, 1530, s * 505, 180 + s * 16, height=455, z=-12, folder="Sentinels")
        d.place(STATUE, -1600, s * 1040, 180 + s * 24, height=390, z=-12, folder="Sentinels")
        for i, (name, x, y, yaw) in enumerate((
            ("/container/SM_PROP_crate_dungeon_01", 110, 1480, 12), ("/container/SM_PROP_barrel_dungeon_02", 35, 1570, 0), ("/container/SM_PROP_barrel_dungeon_02", 130, 1625, 40),
            ("/carts/SM_PROP_cart_barrel_dungeon", 60, 2080, 90), ("/container/SM_PROP_crate_dungeon_01", 80, 2560, 33), ("/container/SM_PROP_sack_dungeon_03", 155, 2470, 10))):
            d.place(L.DUNGEON + name, x, s * y, yaw * s, height=(118, 126, 126, 205, 124, 92)[i], z=-12, folder="Stores")
        d.place(L.WEAPONS + "/Props/Interior/SM_Weapon_rack_1", -60, s * 1830, 90 * s, height=214, z=-12, folder="Stores")
        for i in range(17):
            x, y = rng.randint(-1760, 1740), s * rng.randint(3080, 3215)
            d.place(rng.choice(UNDERGROWTH), x, y, rng.randrange(360), height=rng.randint(48, 118), z=-14, folder="Undergrowth")


def countryside(d):
    rng = d.rng
    pieces.restyle_horizon(d, OAKS, ROCKS, ((WHOLE + "Building_01", 620), (WHOLE + "Tower_Round_01_Exterior", 1350), (WHOLE + "Building_01", 560)), hill, lambda x, y: (x, y))
    for x, y, yaw, scale, name in ((3080, 1500, 104, 0.72, "Building_01"), (3150, -1850, 71, 0.72, "Building_01"), (4380, 2660, 188, 0.85, "Building_01"), (4650, -3000, 164, 0.85, "Building_01")):
        d.place(WHOLE + name, x, y, yaw, scale, z=hill(x, y) - 70, folder="Bailey")
    d.place(WHOLE + "Tower_Square_01_Exterior", 3700, -330, 180, 0.62, z=hill(3700, -330) - 60, folder="Bailey")
    d.place(WHOLE + "Tower_Round_01_Exterior", 4500, 1010, 40, 0.52, z=hill(4500, 1010) - 60, folder="Bailey")
    for s in (-1, 1):
        for i in range(12):
            x, y = 2620 + (i % 6) * 560 + rng.randint(-150, 150), s * (rng.randint(3050, 4700) if i < 6 else rng.randint(700, 2900))
            if i >= 6 and x < 4000:
                x += 1500
            d.place(OAKS[i % 2], x, y, rng.randrange(360), height=rng.randint(700, 1080), z=hill(x, y) - 25, folder="Oaks")
        for i in range(9):
            x, y = -2300 + i * 520 + rng.randint(-130, 130), s * rng.randint(3720, 4320)
            d.place(OAKS[i % 2], x, y, rng.randrange(360), height=rng.randint(640, 990), z=hill(x, y) - 25, folder="Oaks")
        for i in range(30):
            x, y = rng.randint(-2200, 4300), s * rng.randint(3500, 4500)
            if i % 5 == 0:
                d.place(rng.choice(ROCKS), x, y, rng.randrange(360), size=rng.randint(160, 420), z=hill(x, y) - 40, folder="Rocks")
            else:
                d.place(rng.choice(UNDERGROWTH), x, y, rng.randrange(360), height=rng.randint(70, 170), z=hill(x, y) - 8, folder="Undergrowth")
        for i in range(26):
            x, y = rng.randint(-2250, -1960), s * rng.randint(330, 3400)
            d.place(rng.choice(TURF), x, y, rng.randrange(360), height=rng.randint(38, 66), z=hill(x, y) - 4, folder="Turf")


def compose(d):
    d.t.ground(L.ground_instance("MI_FortressHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.92, 0.95, 0.80), 900, 0.82, 0.95), 60000, -190)
    d.place("FortressHill", 0, 0, 0, folder="Ground")
    stone = paving()
    for i in range(-3, 4):
        for j in range(-6, 7):
            d.place(PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), i * 560, j * 520, 90 * ((i * 3 + j) % 4), stretch=(1.9, 1.9, 1), z=-28, folder="Masonry", swap=stone)
    for i in range(7):
        for s in (-1, 1):
            d.place(PART + "Stone_Floor_01", s * (2120 + i * 300), 0, 0, stretch=(1.02, 1.6, 1), z=-31, folder="Road", swap=stone)
    d.place(PART + "Stone_Floor_Round_01", 0, 0, 0, stretch=(2.1, 2.1, 1), z=-22, folder="Inlay").static_mesh_component.set_material(0, stone["MI_CF_01_FlagStone_01"])
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -0.6, "Inlay")
    rampart(d)
    yard(d)
    countryside(d)
