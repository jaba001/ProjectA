from math import sin

import BazaarOasis as oasis
import CastleKeep as castle
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Nanite_Env_Bundle_1/VolcanicEnvironment/"
VOLCANO = PACK + "Mesh/S_Volcano_Type_1"
CLIFFS = [PACK + f"Mesh/S_Cliff_Type_{name}_Medium_1" for name in (19, 20, 21, 22, 23)]
ROCKS = [PACK + f"Mesh/S_Rock_Type_5_Medium_{i}" for i in range(1, 7)]
MOLTEN = PACK + "Materials/MI_Lava_WPO"
PART = castle.PART
WALL = castle.WALL
DUNGEON = L.DMV + "/SM_"
BRAZIER = "/Game/Dwarven_city/Meshes/Brasero/SM_Brasero"
STEAM = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_smoke_dungeon_Niagara"

# Ash cloud dims the sun, so molten rock and forge fires carry the warm side of the picture.
# 화산재가 햇빛을 가려 녹은 바위와 대장간 불빛이 따뜻한 색을 맡는다.
LOOK = {"sky": (7.8, (255, 224, 206), (0.62, 0.54, 0.54), -46, -58), "exposure": 0.95, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((548, 62, 196, 38, 412, (255, 176, 112)), (300, -150, 236, 20, 420, (255, 128, 62)))
LAVA = -150

# Roof and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("forge", 402), ("vault", 432), ("forge", 384), ("tower", 398), ("forge", 414), ("tower", 412), ("vault", 446), ("forge", 388))
CROWNS = {"forge": 392, "vault": 104, "tower": 330}


def basalt():
    # Soot-black children of the pack masonry share one hue family with the volcanic rock.
    # 팩 석재의 자식 인스턴스를 그을린 색으로 낮춰 화산암과 같은 계열로 맞춘다.
    def stone(level):
        return {f"Layer_0{i}_BC_Coloration": (level * k, level * k * 0.97, level * k * 0.98, 1) for i, k in ((0, 1), (1, 0.9), (2, 0.6), (3, 0.9), (4, 0.95))}

    folder = castle.STONE.rsplit("/", 1)[0] + "/MI_CF_01_"
    return {
        "MI_CF_01_Stone_Wall_01": L.tint_instance("MI_BasaltWall", folder + "Stone_Wall_01", stone(0.36)),
        "MI_CF_01_Stone_Floor_01": L.tint_instance("MI_BasaltPaving", folder + "Stone_Floor_01", stone(0.27)),
        "MI_CF_01_FlagStone_01": L.tint_instance("MI_BasaltTrim", folder + "FlagStone_01", {"Base_Color_Tint": (0.30, 0.31, 0.32, 1)}),
        "MI_CF_01_Wood_Shingle_01": L.tint_instance("MI_CharredShingle", folder + "Wood_Shingle_01", {"Base_Color_Tint": (0.36, 0.34, 0.34, 1)}),
        "MI_CF_01_Wood_01": L.tint_instance("MI_CharredWood", folder + "Wood_01", {"Base_Color_Tint": (0.46, 0.41, 0.38, 1)}),
    }


def half(slot):
    roof, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[roof]) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, basalt())
    roof, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 212), 250
    tall = (height + 12) / 300
    b.around(WALL, 0, 0, -12, depth, width, 300, tall, 0.5, 26, (1, 2, 3))
    b.part(PART + "Stone_Wall_Thin_Door_01", depth - 26, 0, -12, (1, 0.5, 1.02), -90)
    b.part(WALL, depth - 26, 0, 290, (1, 0.5, (height - 290) / 300), -90)
    for s in (-1, 1):
        b.part(PART + "Stone_Wall_Thin_1m_01", depth - 26, s * (width + 148) / 2, -12, ((width - 148) / 100, 0.5, tall), -90)
        b.part(PART + "Wood_Door_01_" + ("Left_01" if s < 0 else "Right_01"), depth - 30, s * 38, -8, (1, 1, 1.02), -90)
        for end in (-1, 1):
            # Heavy square piers carry the corners.
            # 두꺼운 사각 기둥이 모서리를 받친다.
            b.part(PART + "Stone_Wall_Thin_1m_01", end * (depth - 8), s * (width - 8), -14, (0.74, 0.7, (height + 34) / 300))
    b.part(PART + "Stone_Floor_01", 0, 0, height - 22, ((depth + 34) / 150, (width + 34) / 150, 1))
    if roof == "forge":
        castle.gable_roof(b, height, depth, width, 196)
    else:
        castle.battlements(b, height, depth, width)
    if roof != "vault":
        # Round flues vent the forge; the shorter one crowns a stair tower.
        # 원형 굴뚝으로 연기를 빼고 낮은 쪽은 계단탑 위에 얹는다.
        radius, base, rise = (66, height - 40, 1.34) if roof == "forge" else (112, height - 20, 1.12)
        side = 132 if slot % 2 else -132
        b.quarters(PART + "Stone_Wall_Thin_Round_01", -96, side, base, radius, 400, rise)
        x, y = d.t.offset(*location, -96, side)
        d.t.fx(STEAM, x, y, base + 300 * rise, 1.05)
        d.light(x, y, base + 300 * rise + 34, 26, 340, (255, 104, 32))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(DUNGEON + "StandingBrazier_01", 251, -226, -12, (1.1, 1.1, 1.1))
        x, y = d.t.offset(*location, 251, -226)
        d.t.fx(castle.FIRE, x, y, 118, 0.62)
        return b.actors
    b.part(castle.TILES, 328, 0, 276, ((2 * width + 44) / 300, 246 / 300, 0.35), -90)
    for s in (-1, 1):
        b.part(PART + "Wood_Pillar_04", 430, s * (width - 2), -12, (1.25, 1.25, 1.01))
    b.part(PART + "Wood_Plank_01", 430, 0, 282, ((2 * width + 40) / 299, 1.1, 3.6), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, PART + "Stone_Wall_Thin_Door_01"] + ([] if slot == 7 else [castle.TILES]))


def flow(x):
    return -1500 + 520 * sin(x / 1270) + 210 * sin(x / 530)


def moat(x, y):
    # Lava rings the forge square and is fed by a river from the volcano; a causeway stays dry.
    # 화산에서 내려온 용암이 대장간 광장을 둘러싸며 가운데 둑길은 마른 땅으로 남는다.
    far = pieces.outside(x, y, 2070, 3420)
    wobble = 90 * sin(x / 283 + y / 331) + 60 * sin(y / 171 - x / 149)
    ring = pieces.smooth(20, 190, far) * (1 - pieces.smooth(640, 1080, far + wobble))
    if x > 0:
        ring *= pieces.smooth(250, 470, abs(y))
    width = 330 + 90 * sin(x / 410)
    river = (1 - pieces.smooth(width, width + 420, abs(y - flow(x)) + wobble)) * pieces.smooth(2300, 2900, x)
    return max(ring, river)


def crust(x, y):
    far = pieces.outside(x, y, 2260, 3560)
    climb = pieces.smooth(500, 5200, far)
    land = -40 + climb * (720 + 420 * abs(sin(x / 980 + 0.6 * sin(y / 760)))) + pieces.smooth(80, 700, far) * (34 * sin(x / 263 + y / 341) + 22 * sin(y / 131 - x / 187))
    bed = moat(x, y)
    return land * (1 - bed) + (LAVA - 90 + climb * 520) * bed


def cinder(x, y):
    return 0.5 + 0.3 * sin(x / 211 + 1.4 * sin(y / 287)) + 0.3 * sin(y / 97 - x / 143)


def prepare():
    material = pieces.surface("MI_LavaCrust", "Rock_Near_01", "Dirt_Near_01", (0.30, 0.27, 0.26), (0.20, 0.175, 0.165))
    pieces.heightfield("LavaCrust", crust, cinder, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", basalt())
    b.part(PART + "Stone_Wall_Thick_Gate_03", 0, 0, -12, (1, 0.8, 0.98), -90)
    b.part(PART + "Gate_01", 40, 0, 268, (0.93, 1, 0.52), -90)
    for i in (-1, 1):
        b.part(PART + "Stone_Wall_Battlements_02", 92, i * 150, 576, (1, 1, 1), -90)
    return b.actors


def rampart(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart", basalt())
    for s in (-1, 1):
        b.part(castle.WHOLE + "Tower_Round_01_Exterior", 1880, s * 505, -40, (0.34, 0.34, 0.30))
        for i in range(4):
            b.part(PART + "Stone_Wall_Thick_01", 1960, s * (900 + i * 600), -60, (2, 0.42, 0.98), -90)
            for k in (-1, 1):
                b.part(PART + "Stone_Wall_Battlements_02", 1990, s * (900 + i * 600) + k * 150, 234, (1, 1, 0.9), -90)
        # The low parapets keep the lava visible from the square.
        # 난간을 낮춰 광장에서도 용암이 보이게 한다.
        for i in range(12):
            b.part(PART + "Stone_Wall_Battlements_02", 1700 - i * 300, s * 3330, -22, (1, 1.2, 0.86), 90 - 90 * s)
        for i in range(9):
            b.part(PART + "Stone_Wall_Battlements_02", -1960, s * (560 + i * 300), -22, (1, 1.2, 0.7), 90)
        for x, y, size in ((1960, 3300, 760), (-1960, 3300, 420), (-1960, 390, 210)):
            b.part(PART + "Stone_Wall_Thick_01", x, s * y, -60, (0.62, 0.62, size / 300 * 0.62))


def forges(d):
    rng = d.rng
    for s in (-1, 1):
        # Molten veins break through the paving along the walls.
        # 벽 가까운 바닥에서 용암 줄기가 갈라져 올라온다.
        for x, y, size in ((1690, 2980, 620), (1500, 3140, 420), (-1700, 2960, 560), (-1730, 1900, 380), (1740, 950, 360), (120, 3110, 480)):
            d.place(PACK + "Mesh/S_Volcano_Ground_Type_1", x, s * y, rng.randrange(360), size=size, z=-52, folder="Veins")
            d.light(x, s * y, 60, 46, 620, (255, 92, 24))
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1560, 560)):
            d.place(BRAZIER, x, s * y, 0, stretch=(1.5, 1.5, 1.6), z=-12, folder="Braziers")
            d.t.fx(castle.FIRE, x, s * y, 92, 1.1)
            d.light(x, s * y, 205, 74, 660, (255, 164, 92))
        # An open-air smelter stands in the lane between the shop rows.
        # 두 상점 줄 사이에 노천 제련로를 둔다.
        d.place(DUNGEON + "Large_FirePit_01", 90, s * 1560, 0, height=96, z=-12, folder="Smelter")
        d.t.fx(castle.FIRE, 90, s * 1560, 46, 1.6)
        d.light(90, s * 1560, 160, 88, 760, (255, 150, 78))
        for name, x, y, yaw, tall in (
            ("/container/SM_PROP_crate_dungeon_01", 110, 2020, 12, 118), ("/container/SM_PROP_barrel_dungeon_02", 35, 2110, 0, 126), ("/container/SM_PROP_barrel_dungeon_02", 130, 2170, 40, 126),
            ("/carts/SM_PROP_cart_barrel_dungeon", 60, 2540, 90, 205), ("/container/SM_PROP_crate_dungeon_01", 80, 2860, 33, 124), ("/container/SM_PROP_crate_dungeon_01", -1640, 1500, 14, 122),
        ):
            d.place(L.DUNGEON + name, x, s * y, yaw * s, height=tall, z=-12, folder="Stores")
        d.place(L.WEAPONS + "/Props/Interior/SM_Weapon_rack_1", -40, s * 1830, 90 * s, height=214, z=-12, folder="Stores")


def wasteland(d):
    rng = d.rng
    pieces.restyle_horizon(d, ROCKS[:3], ROCKS[3:], ((castle.WHOLE + "Tower_Round_01_Exterior", 1250), (castle.WHOLE + "Tower_Square_01_Exterior", 1150)), crust, lambda x, y: (x, y))
    d.place(VOLCANO, 15500, -2600, 200, size=17000, z=-900, folder="Volcano")
    for s in (-1, 1):
        for i in range(4):
            x, y = 3700 + i * 1150, s * (3300 + 520 * (i % 2)) + 900
            if abs(y - flow(x)) > 900:
                d.place(CLIFFS[i], x, y, 90 * i + 25, size=2300, z=crust(x, y) - 260, folder="Cliffs")
        for i in range(4):
            x, y = -1700 + i * 1500, s * (5050 + 180 * (i % 2))
            d.place(CLIFFS[(i + 2) % 5], x, y, 70 * i, size=2150, z=crust(x, y) - 260, folder="Cliffs")
        for i in range(30):
            x, y = rng.randint(-2700, 4300), s * rng.randint(3650, 4800)
            d.place(ROCKS[i % 6], x, y, rng.randrange(360), size=rng.randint(200, 620), z=crust(x, y) - 60, folder="Rocks")
        for i in range(16):
            x, y = rng.randint(2500, 4700), s * rng.randint(420, 3300)
            if moat(x, y) < 0.4:
                d.place(ROCKS[i % 6], x, y, rng.randrange(360), size=rng.randint(180, 520), z=crust(x, y) - 50, folder="Rocks")
        for x, y in ((600, 3860), (-1300, 3820), (2500, 1500), (2500, 2900), (-2450, 1300)):
            d.light(x, s * y, 40, 150, 1500, (255, 84, 18))
            d.t.fx(STEAM, x, s * y, LAVA + 30, 1.8)


def compose(d):
    d.t.ground(L.ground_instance("MI_LavaHorizon", pieces.SURFACES + "Rock_Near_01_BC", (0.13, 0.11, 0.105), 900, 0.86, 0.95), 60000, -900)
    d.place("LavaCrust", 0, 0, 0, folder="Ground")
    molten = L.tint_instance("MI_LavaFlow", MOLTEN, {"Lava Color": (1.0, 0.085, 0.004, 1)}, {"Emissive": 7.0, "Lava Scale": 900.0})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=9600, z=LAVA, folder="Lava", shadow=False).static_mesh_component.set_material(0, molten)
    stone = basalt()
    for i in range(-6, 7):
        for j in range(-11, 12):
            d.place(PART + ("Stone_Floor_01" if (i + j) % 2 else "Stone_Floor_02"), i * 306, j * 306, 90 * ((i * 3 + j) % 4), stretch=(1.03, 1.03, 1), z=-28, folder="Masonry", swap=stone)
    for i in range(7):
        d.place(PART + "Stone_Floor_01", 2120 + i * 300, 0, 0, stretch=(1.02, 1.5, 1), z=-30, folder="Road", swap=stone)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -0.6, "Inlay")
    rampart(d)
    forges(d)
    wasteland(d)
