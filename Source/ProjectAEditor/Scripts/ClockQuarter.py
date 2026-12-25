from math import cos, radians, sin

import unreal

import CastleKeep as castle
import GothicAcademy as academy
import TownSetPieces as pieces
import TownThemeLib as L

PART = castle.PART
WALL = castle.WALL
TILES = castle.TILES
COG = pieces.FOLDER + "/SM_Cog"
WHEEL = "/Game/Dwarven_city/Meshes/Elevator/SM_gear"
CRADLE = "/Game/Dwarven_city/Meshes/Elevator/SM_Gear_base"
BRASS = "/Game/PalaceHall/Mat/INST/MI_Gold"
TOWER = "/Game/SkyTown/Meshes/SM_BellTower01"
LAMP = "/Game/SkyTown/Meshes/SM_Lantern01_Item04"
PILLAR = PART + "Wood_Pillar_04"
TREES = castle.OAKS

# Low amber sun rakes over green copper roofs and brass gears.
# 낮게 든 호박색 햇빛이 청록 구리 지붕과 황동 톱니를 비춘다.
LOOK = {"sky": (8.6, (255, 220, 172), (0.60, 0.58, 0.56), -38, -54), "exposure": 0.92, "saturation": 0.96}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = castle.CRATES
SHOP_LIGHTS = ((548, 62, 196, 36, 412, (255, 198, 134)), (300, -150, 236, 20, 420, (255, 220, 176)))

# Wall height and gear size of each slot; the last entry is the inn.
# 슬롯마다 벽 높이와 톱니 크기를 정하며 마지막은 여관이다.
FRONTS = ((372, 0.44), (350, 0.38), (388, 0.42), (360, 0.46), (380, 0.38), (354, 0.42), (368, 0.44), (374, 0.40))
RISE = 196


def masonry():
    folder = castle.STONE.rsplit("/", 1)[0] + "/MI_CF_01_"
    brick = {f"Layer_0{i}_BC_Coloration": (tone, tone * 0.80, tone * 0.64, 1) for i, tone in ((0, 0.62), (1, 0.52), (2, 0.36), (4, 0.46))}
    return {
        "MI_CF_01_Stone_Wall_01": L.tint_instance("MI_ClockworkWall", folder + "Stone_Wall_01", brick),
        "MI_CF_01_Stone_Floor_01": L.tint_instance("MI_ClockworkStone", folder + "Stone_Floor_01", brick),
        "MI_CF_01_Wood_Shingle_01": L.tint_instance("MI_ClockworkRoof", folder + "Wood_Shingle_01", {"Base_Color_Tint": (0.42, 0.98, 0.84, 1)}),
        "MI_CF_01_Wood_01": L.tint_instance("MI_ClockworkTimber", folder + "Wood_01", {"Base_Color_Tint": (0.42, 0.34, 0.28, 1)}),
    }


def gild(actor):
    # Dress every slot of the gear in the pack's worn gold.
    # 톱니의 모든 재질 칸에 팩의 금 재질을 입힌다.
    component = actor.static_mesh_component
    metal = L.require(unreal.load_asset(BRASS), BRASS)
    for index in range(component.get_num_materials()):
        component.set_material(index, metal)
    return actor


def cog(d, x, y, yaw, size, z, folder, thick=1.0, **values):
    return gild(d.place(COG, x, y, yaw, stretch=(size * thick, size, size), z=z, folder=folder, **values))


def half(slot):
    height, size = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, min(520, height + 846 * size - 40) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, masonry())
    height, size = FRONTS[slot]
    inn = slot == 7
    depth, width = (170 if inn else 213), 252
    tall = (height + 12) / 300
    b.around(WALL, 0, 0, -12, depth, width, 300, tall, 0.5, 26, (1, 2, 3))
    b.part(PART + "Stone_Wall_Thin_Door_01", depth - 26, 0, -12, (1, 0.5, 1.02), -90)
    b.part(WALL, depth - 26, 0, 290, (1, 0.5, (height - 290) / 300), -90)
    for s in (-1, 1):
        b.part(PART + "Stone_Wall_Thin_1m_01", depth - 26, s * (width + 148) / 2, -12, ((width - 148) / 100, 0.5, tall), -90)
        b.part(PART + "Wood_Door_01_" + ("Left_01" if s < 0 else "Right_01"), depth - 30, s * 38, -8, (1, 1, 1.02), -90)
        for end in (-1, 1):
            b.part(PART + "Wood_Pillar_01", end * (depth - 4), s * (width - 4), -14, (0.62, 0.62, (height + 6) / 300))
        # Meshing gears run beside the door.
        # 문 옆에서 맞물린 톱니가 돈다.
        for scale, side, z in ((0.17, 196, 172), (0.11, 150, 92)):
            b.actors.append(cog(d, *d.t.offset(*location, depth + 4, s * side), location[2], scale, z, group, 0.9))
    castle.gable_roof(b, height, depth, width, RISE)
    # The great drive wheel breaks through the roof and turns a smaller one.
    # 큰 구동 톱니가 지붕 위로 솟아 작은 톱니와 맞물린다.
    b.actors.append(cog(d, *d.t.offset(*location, 104, -56), location[2], size, height - 34, group))
    b.actors.append(cog(d, *d.t.offset(*location, 104, -56 + 423 * size + 90), location[2], 0.22, height + 60, group, 1.4))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PILLAR, 251, -234, -12, (0.9, 0.9, 0.62))
        b.part(LAMP, 251, -234, 172, (1.1, 1.1, 1.1))
        return b.actors
    b.part(TILES, 328, 0, 276, ((2 * width + 44) / 300, 246 / 300, 0.35), -90)
    for s in (-1, 1):
        b.part(PILLAR, 430, s * (width - 2), -12, (1.25, 1.25, 1.01))
        b.actors.append(cog(d, *d.t.offset(*location, 446, s * (width - 2)), location[2], 0.10, 236, group, 0.9))
    b.part(PART + "Wood_Plank_01", 430, 0, 282, ((2 * width + 40) / 299, 1.1, 3.6), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, COG] + ([] if slot == 7 else [TILES]))


def yard(x, y):
    far = pieces.outside(x, y, 2260, 3360)
    return -34 + 4 * sin(x / 190) * sin(y / 230) + pieces.smooth(500, 5200, far) * (300 + 170 * sin(x / 1210 + 0.5) * sin(y / 1100))


def worn(x, y):
    # Packed earth covers the working yards and grass returns past the walls.
    # 작업 마당은 다져진 흙이고 담장 밖부터 풀이 돋는다.
    far = pieces.outside(x, y, 2050, 3150)
    return min(1, max(0.06, 0.86 * (1 - pieces.smooth(0, 500, far)) + 0.16 * sin(x / 170) * sin(y / 190)))


def prepare():
    material = pieces.surface("MI_ClockworkYard", "Grass_Near_01", "Dirt_Near_01", (0.66, 0.62, 0.42), (0.70, 0.62, 0.52))
    pieces.heightfield("ClockworkYard", yard, worn, material)
    masonry()


def dial(d, x, y, yaw, z, size, folder):
    # The town seal is a clock face; stand it upright.
    # 마을 문장이 시계 문자판이므로 세워서 쓴다.
    d.place("SealClockwork", x, y, yaw, size, z, folder, pitch=90)


def clock_tower(d, x, y, z, width, storeys, folder):
    # A square masonry tower with dials, gears and a steep copper roof.
    # 문자판과 톱니, 가파른 구리 지붕을 단 사각 석탑이다.
    b = pieces.Builder(d, (x, y, 180), folder, masonry())
    rise = width * 1.1
    top = z + storeys * rise
    for i in range(storeys):
        b.around(WALL, 0, 0, z + i * rise, width, width, 300, rise / 300, width / 300, 0)
        for s in (-1, 1):
            for end in (-1, 1):
                b.part(PART + "Wood_Pillar_01", end * width, s * width, z + i * rise, (width / 190, width / 190, rise / 300))
    b.part(PART + "Stone_Floor_01", 0, 0, top - 10, (width / 118, width / 118, 3))
    b.quarters(PART + "Shingle_Roof_Round_01", 0, 0, top, width * 1.24, 300, width / 300)
    dial(d, x - width * 1.17, y, 0, top - rise * 1.42, width / 158, folder)
    for s in (-1, 1):
        cog(d, x - width * 1.12, y + s * width * 0.66, 0, width / 760, top - rise * 2.3, folder, 0.8)
    d.light(x - width * 2, y, top - rise * 0.9, width / 9, width * 4, (255, 206, 140))


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", masonry())
    # A drive wheel turns above the road between two gear towers.
    # 톱니탑 두 개 사이, 길 위에서 큰 구동 톱니가 돈다.
    for s in (-1, 1):
        b.around(WALL, 0, s * 430, -20, 104, 104, 300, 1.9, 0.42, 14)
        b.quarters(PART + "Shingle_Roof_Round_01", 0, s * 430, 546, 142, 300, 0.46)
        for scale, side, z in ((0.22, 430, 120), (0.15, 430, 330)):
            b.actors.append(cog(d, *d.t.offset(1775, 0, 180, 112, s * side), 180, scale, z, "Waygate"))
    b.part(PART + "Wood_Plank_01", 0, 0, 372, (2.4, 3.0, 9), 90)
    b.actors.append(cog(d, 1775, 0, 180, 0.66, 384, "Waygate"))
    dial(d, 1728, 0, 0, 500, 1.4, "Waygate")
    return b.actors


def works(d):
    rng = d.rng
    b = pieces.Builder(d, (0, 0, 0), "Rampart", masonry())
    for s in (-1, 1):
        # A flywheel engine idles in each side court.
        # 양쪽 뜰마다 거대한 바퀴 기관이 놓여 있다.
        d.place(CRADLE, 90, s * 1530, 90, 0.86, z=-30, folder="Engines")
        gild(d.place(WHEEL, 90, s * 1530, 90, 0.92, z=30, folder="Engines"))
        cog(d, 90, s * 1530 - 190, 90, 0.42, -10, "Engines")
        cog(d, 330, s * 1530 - 190, 90, 0.26, 20, "Engines")
        d.light(90, s * 1200, 260, 50, 900, (255, 206, 140))
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(PILLAR, x, s * y, 0, stretch=(0.9, 0.9, 0.66), z=-26, folder="Lamps")
            d.place(LAMP, x, s * y, 0, 1.25, z=170, folder="Lamps")
            d.light(x, s * (y - 24), 200, 32, 640, (255, 200, 128))
        for i in range(8):
            y = s * (700 + 300 * i)
            b.part(WALL, 2030, y, -34, (1, 0.5, 0.72), -90 if i % 2 else 90)
            b.part(PART + "Wood_Pillar_01", 2030, y - s * 150, -34, (0.8, 0.8, 0.82))
            if i % 2:
                cog(d, 2000, y, 0, 0.24, 2, "Rampart", 0.8)
        for i in range(13):
            x = 1880 - 300 * i
            b.part(WALL, x, s * 3130, -34, (1, 0.5, 0.72), 0 if s > 0 else 180)
            b.part(PART + "Wood_Pillar_01", x - 150, s * 3130, -34, (0.8, 0.8, 0.82))
        for i, (x, y) in enumerate(((1690, 1080), (1690, 2500), (-1720, 1480), (-1690, 2640), (90, 2500), (-1660, 900))):
            cog(d, x, s * y, rng.randrange(360), 0.40 + 0.06 * (i % 3), -70, "Scrap", pitch=rng.randint(60, 78))
            cog(d, x + 150, s * (y - 110), rng.randrange(360), 0.24, -34, "Scrap", pitch=90)
            d.place(CRATES[i % 2], x - 160, s * (y + 80), rng.randrange(360), 1.1, z=-30, folder="Scrap")
            d.place(TREES[i % 2], x + 60, s * (y + 230), rng.randrange(360), height=rng.randint(420, 560), z=-40, folder="Trees")


def skyline(d):
    rng = d.rng
    clock_tower(d, 4300, 0, yard(4300, 0) - 40, 430, 4, "ClockTower")
    for s in (-1, 1):
        clock_tower(d, 3300, s * 1750, yard(3300, s * 1750) - 40, 230, 3, "Towers")
        clock_tower(d, 1300, s * 4150, yard(1300, s * 4150) - 40, 250, 3, "Towers")
        for i, (x, y, size) in enumerate(((2850, 900, 1.2), (3650, 2850, 1.7), (-900, 3950, 1.3), (5000, 1500, 2.6))):
            cog(d, x, s * y, 20 * i * s, size, yard(x, y) - 330 * size, "GreatGears")
        for i in range(26):
            x, y = (rng.randint(2500, 6000), s * rng.randint(700, 4600)) if i < 14 else (rng.randint(-2600, 2300), s * rng.randint(3600, 5600))
            d.place(TREES[i % 2], x, y, rng.randrange(360), height=rng.randint(480, 860), z=yard(x, y) - 24, folder="Trees")
    pieces.restyle_horizon(d, TREES, castle.ROCKS, ((TOWER, 2400), (COG, 1100)), yard, lambda x, y: (x, y))
    for actor in L.ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()) == "Horizon/District" and isinstance(actor, unreal.StaticMeshActor) and actor.static_mesh_component.static_mesh.get_name() == "SM_Cog":
            gild(actor)


def compose(d):
    d.t.ground(L.ground_instance("MI_ClockworkHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.56, 0.53, 0.36), 900, 0.9, 0.95), 60000, -220)
    d.place("ClockworkYard", 0, 0, 0, folder="Ground")
    for i in range(-5, 5):
        for j in (-0.5, 0.5):
            d.place(academy.PAVEMENT, i * 402 + 180, j * 402, 90 * (i * 3 % 4), stretch=(1.01, 1.01, 1), z=-30 - (i * i) % 3 * 0.6, folder="Masonry")
    for x in (640, -1290):
        for s in (-1, 1):
            for j in range(1, 7):
                d.place(academy.PAVEMENT, x, s * (j + 0.5) * 402, 90 * ((j + s) % 4), stretch=(1.0, 1.01, 1), z=-31.5 - j % 2 * 0.6, folder="Masonry")
    # Brass gears are let into the road around the clock seal.
    # 시계 문장 둘레의 길바닥에 황동 톱니를 박아 넣는다.
    cog(d, 0, 0, 0, 0.62, -18, "Inlay", 0.13, pitch=90)
    for x in (820, -820):
        cog(d, x, 0, 0, 0.44, -18, "Inlay", 0.18, pitch=90)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -4, "Inlay")
    works(d)
    skyline(d)
