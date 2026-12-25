from math import cos, exp, sin, tau

import unreal

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/DeepElderCaves/"
STONE = PACK + "Meshes/Architecture/SM_"
PROP = PACK + "Meshes/Props/SM_"
WALL = STONE + "Wall_4x3_A"
LINTEL = STONE + "WallArchway_3x3"
PILLAR = STONE + "Pillar_2x3_B"
LAMP = PROP + "GroundLamp"
CAPS = [PROP + "Mushroom_" + name for name in "ABCDEF"]
GLOW = [PROP + "Mushroom_Green_" + name for name in "ABCDEF"]
CLIFFS = [PROP + f"Cliff_0{i}" for i in range(4, 8)]
ROCKS = [PROP + "Generic_Rock_" + name for name in "ABCDE"]
SHRUBS = [PROP + "Shrub_" + name for name in "AEIKNO"]
FLOWERS = [PROP + "Flower_" + name for name in "ABCD"]

# Dim cave light leaves the picture to glowing gills, stone lanterns and blue flowers.
# 어두운 동굴 빛 아래에서 빛나는 버섯과 석등, 푸른 꽃이 풍경을 이끈다.
LOOK = {"sky": (4.2, (188, 214, 255), (0.36, 0.46, 0.56), -50, -57), "exposure": 0.95, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (L.DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 236)
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", L.DUNGEON + "/container/SM_PROP_sack_dungeon_03"]
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 206, 150)), (300, -150, 236, 16, 420, (120, 226, 214)))

# Cap mesh, cap width and lean of each slot; the last entry is the inn.
# 슬롯마다 갓 메시와 폭, 방향을 정하며 마지막은 여관이다.
FRONTS = (("D", 640, 20), ("B", 660, 140), ("C", 650, 250), ("D", 620, 95), ("C", 640, 40), ("B", 650, 200), ("D", 650, 310), ("C", 600, 160))
WIDTHS = {"B": 454, "C": 402, "D": 254}
TOPS = {"B": 0.44, "C": 0.42, "D": 0.40}
WALL_TOP = 316


def half(slot):
    return (303 if slot == 7 else 438, 304, 270)


def lit(name):
    path = PACK + "Materials/MI_Mushroom_Lit_" + name
    return L.require(unreal.load_asset(path), path)


# Cap colours: russet, violet, amber and moss.
# 갓 색은 적갈색·보라·호박색·이끼색이다.
TINTS = ((0.80, 0.24, 0.13), (0.46, 0.30, 0.66), (0.92, 0.55, 0.22), (0.42, 0.60, 0.36))


def tinted(name, index):
    return L.tint_instance(f"MI_MushroomCap_{name}_{index % 4}", PACK + "Materials/MI_Mushroom_" + name, {"AlbedoColor": (*TINTS[index % 4], 1)})


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    name, width, turn = FRONTS[slot]
    inn = slot == 7
    depth = 170 if inn else 206
    # Weathered cave stones ring the room and a natural arch forms the entrance.
    # 풍화된 동굴 바위로 방을 두르고 자연 아치로 입구를 만든다.
    for s in (-1, 1):
        b.part(WALL, 0, s * 214, -20, (0.62, depth / 206, 1.04), 90 + 90 * s)
        b.part(STONE + "WallRock_A", depth - 24, s * 212, -20, (0.62, 0.72, 0.97), 30 * s)
    b.part(WALL, -depth + 34, 0, -20, (0.62, 1.12, 1.06), 180)
    b.part(LINTEL, depth - 56, 0, -20, (0.42, 0.86, 0.80))
    # The stalk rises through the roof and its cap shelters the whole hut.
    # 버섯 기둥이 지붕을 뚫고 올라가고 갓이 오두막 전체를 덮는다.
    scale = width / WIDTHS[name]
    mesh = L.require(unreal.load_asset(PROP + "Mushroom_" + name), name).get_bounding_box()
    tall = 0.98 * (WALL_TOP + 190)
    b.part(PROP + "Mushroom_" + name, 22, 0, -30, (scale, scale, tall / (mesh.max.z - mesh.min.z)), turn).static_mesh_component.set_material(0, tinted(name, slot))
    b.part(CAPS[4], -depth + 60, 190, 214, (1.25, 1.25, 1.2), 70 + turn)
    b.part(CAPS[5], depth - 40, -228, 236, (1.35, 1.35, 1.35), turn)
    x, y = d.t.offset(*location, 120, 0)
    d.light(x, y, 268, 34, 460, (120, 230, 210))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LAMP, 246, -226, -12, (2.2, 2.2, 2.3))
        return b.actors
    for s in (-1, 1):
        b.part(LAMP, 372, s * 276, -12, (2.0, 2.0, 2.1))
        x, y = d.t.offset(*location, 400, s * 276)
        d.light(x, y, 92, 16, 330, (255, 190, 110))
        b.part(CAPS[5], 236, s * 262, -16, (1.0, 1.0, 1.15), 120 * s + turn)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL, LINTEL, PROP + "Mushroom_" + FRONTS[slot][0]])


def hollow(x, y):
    far = pieces.outside(x, y, 2260, 3420)
    climb = pieces.smooth(300, 4100, far)
    return -44 + climb * (900 + 340 * sin(x / 1180 + 0.8) * sin(y / 1050)) + pieces.smooth(60, 600, far) * (40 * sin(x / 297 + y / 373) + 22 * sin(y / 149 - x / 223))


def moss(x, y):
    road = exp(-((y - 110 * sin(x / 800)) / 280) ** 2) * (1 if abs(x) > 1700 else 0)
    return min(1, road + pieces.smooth(0.2, 0.9, 0.5 + 0.5 * sin(x / 331 + 1.2 * sin(y / 277))) * 0.55)


def prepare():
    material = pieces.surface("MI_MushroomSoil", "Grass_Near_01", "Dirt_Near_01", (0.20, 0.25, 0.22), (0.30, 0.27, 0.27))
    pieces.heightfield("MushroomHollow", hollow, moss, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(STONE + "WallArchway_3x6", 0, 0, -20, (0.8, 1.5, 0.98))
    for s in (-1, 1):
        b.part(PROP + "EntryTotem", 150, s * 330, -12, (0.9, 0.9, 1.1), 70 * s)
    return b.actors


def border(d):
    b = pieces.Builder(d, (0, 0, 0), "Rampart")
    for s in (-1, 1):
        for i in range(7):
            b.part(STONE + ("Wall_4x3_A", "WallRock_B", "Wall_4x3_A")[i % 3], 1990 + 40 * (i % 2), s * (640 + i * 410), -60, (1, 1.05, (1.2, 0.9, 1.05)[i % 3]), 180 + 14 * (i % 3))
        for i in range(17):
            b.part(ROCKS[i % 5], 1760 - i * 230, s * (3330 + 34 * (i % 3)), -30, (1.25, 1.25, 1.0), 67 * i)
        for i in range(12):
            b.part(ROCKS[(i + 2) % 5], -1960 - 30 * (i % 2), s * (520 + i * 236), -34, (1.1, 1.1, 0.8), 53 * i)


def cluster(d, x, y, sizes, names, folder="Caps", glow=False):
    # Fungi grow in rings: one tall stalk with smaller ones around it.
    # 큰 버섯 하나를 가운데 두고 작은 버섯이 둘레에 자란다.
    for i, tall in enumerate(sizes):
        reach = 0 if i == 0 else 0.44 * sizes[0]
        px, py = x + reach * cos(i * tau / max(1, len(sizes) - 1) + x), y + reach * sin(i * tau / max(1, len(sizes) - 1) + x)
        name = names[i % len(names)]
        actor = d.place((GLOW if glow else CAPS)["ABCDEF".index(name)], px, py, (i * 97 + int(x)) % 360, height=tall, z=hollow(px, py) - 0.10 * tall, folder=folder)
        if actor and not glow:
            actor.static_mesh_component.set_material(0, lit(name) if i % 2 else tinted(name, int(abs(x) / 90 + abs(y) / 130)))
    d.light(x, y, hollow(x, y) + 0.62 * sizes[0], 26 + sizes[0] / 14, 420 + 1.3 * sizes[0], (188, 236, 96) if glow else (110, 224, 214))


def garden(d):
    rng = d.rng
    for s in (-1, 1):
        for x, y in ((760, 452), (-455, 780), (-1330, 505), (1500, 560)):
            d.place(LAMP, x, s * y, 0, height=158, z=-12, folder="Braziers")
            d.light(x, s * y, 150, 60, 620, (255, 188, 104))
        cluster(d, 90, s * 1560, (430, 230, 170, 150), "CDEF")
        cluster(d, 80, s * 2560, (380, 210, 160), "BDE", glow=True)
        cluster(d, -1650, s * 1500, (330, 190, 150), "DEF")
        cluster(d, 1690, s * 3040, (520, 300, 210, 180), "BCDE")
        cluster(d, -1690, s * 3020, (300, 180, 130), "CEF", glow=True)
        d.place(PROP + "GiantHead_" + ("A" if s < 0 else "B"), -1640, s * 1020, 90 - 60 * s, height=270, z=-24, folder="Sentinels")
        d.place(PROP + "FigureInhabitant_Group_A", 60, s * 1960, 90 * s, height=62, z=-12, folder="Folk")
        for i in range(44):
            x, y = rng.randint(-1840, 1820), s * rng.randint(3020, 3290)
            if i >= 26:
                x, y = rng.randint(-1890, -1740), s * rng.randint(330, 3200)
            d.place(rng.choice(FLOWERS if i % 3 == 0 else SHRUBS), x, y, rng.randrange(360), height=rng.randint(58, 130), z=-14, folder="Undergrowth")


def caverns(d):
    rng = d.rng
    pieces.restyle_horizon(d, CAPS[:3] + CLIFFS[:1], CLIFFS[1:], ((CAPS[0], 1650), (CAPS[1], 1450), (CLIFFS[1], 1300)), hollow, lambda x, y: (x, y))
    for s in (-1, 1):
        for i, (x, y, tall) in enumerate(((2820, 980, 1050), (3150, 2150, 1380), (2900, 3150, 960), (4150, 1500, 1720), (4350, 3050, 1560), (900, 4100, 860), (-900, 4060, 720), (-2200, 3850, 620))):
            cluster(d, x, s * y, (tall, tall * 0.55, tall * 0.4, tall * 0.3), ("ACDE", "BCDE", "CDEF")[i % 3], glow=i % 3 == 2)
        for i in range(12):
            x, y = (2650 + i * 390, s * (3950 + 240 * (i % 2))) if i < 5 else (-2500 + (i - 5) * 760, s * (4640 + 190 * (i % 2)))
            d.place(CLIFFS[i % 4], x, y, 67 * i, height=rng.randint(900, 1500), z=hollow(x, y) - 180, folder="Cliffs")
        for i in range(30):
            x, y = rng.randint(-2500, 4300), s * rng.randint(3560, 4500)
            path = ROCKS[i % 5] if i % 3 == 0 else rng.choice(SHRUBS + FLOWERS)
            d.place(path, x, y, rng.randrange(360), height=rng.randint(90, 230), z=hollow(x, y) - 16, folder="Undergrowth")


def compose(d):
    d.t.ground(L.ground_instance("MI_MushroomHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.22, 0.27, 0.27), 900, 0.86, 0.95), 60000, -190)
    d.place("MushroomHollow", 0, 0, 0, folder="Ground")
    for i in range(-3, 4):
        for j in range(-5, 6):
            d.place(STONE + "Floor_6x6", i * 610, j * 624, 90 * ((i * 3 + j) % 4), stretch=(0.96, 0.96, 0.6), z=-40, folder="Masonry")
    for i in range(6):
        for s in (-1, 1):
            x = s * (2300 + i * 330)
            d.place(STONE + ("Floor_Piece_B" if i % 2 else "Floor_Piece_C"), x, 60 * sin(x / 300), 71 * i, z=hollow(x, 0) - 16, folder="Road")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.4, "Inlay")
    border(d)
    garden(d)
    caverns(d)
