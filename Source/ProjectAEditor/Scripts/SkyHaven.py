from math import cos, radians, sin

import CastleKeep as castle
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/SkyTown/Meshes/SM_"
COTTAGE = PACK + "WoodenStuff01_Prefab04"
CHALET = PACK + "House02"
STONEHOUSE = PACK + "HouseBase01"
DOOR = PACK + "WoodenStuff01_Prefab04_Door01"
SHED = PACK + "WoodenShed01"
MANORS = [PACK + name for name in ("House03", "House01", "House04")]
TOWER = PACK + "BellTower01"
WINDMILL = (PACK + "Windmill01_Pole01", PACK + "Windmill01_Base01")
LAMP = PACK + "Lantern01_Item02"
LANTERN = PACK + "Lantern01_Item04"
PENNANTS = PACK + "FlagsSky02_6m"
FENCE = PACK + "FenceGarden01_200cm"
WALL = PACK + "StoneWall01_4m"
POST = PACK + "StoneWall01_Column01"
CLIFF = PACK + "FlatCliff01"
ISLES = [PACK + "FlyingIsland0" + i for i in ("2", "4", "3", "4_Mirrored")]
TREES = [PACK + "AutumnTree0" + i for i in "124"]
SPRUCE = PACK + "SpruceTree02"
GRASS = PACK + "GrassSky01"
BENCH = PACK + "Furniture01_Bench02"
CART = PACK + "Cart01"
FOG = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"
CLOUDS = -1500

# Crisp high-altitude light over green turf and a pale cloud sea.
# 푸른 풀밭과 옅은 구름바다 위로 높은 하늘의 맑은 빛이 내린다.
LOOK = {"sky": (7.4, (255, 240, 220), (0.52, 0.68, 0.92), -44, -52), "exposure": 0.56, "saturation": 0.96}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [PACK + "Barrel01", PACK + "Basket01_Closed"]
SHOP_LIGHTS = ((548, 62, 196, 30, 412, (255, 208, 152)), (300, -150, 236, 20, 420, (255, 220, 176)))

# House and height of each slot; the last entry is the inn.
# 슬롯마다 집 종류와 높이를 정하며 마지막은 여관이다.
FRONTS = (("cottage", 500), ("chalet", 520), ("stone", 330), ("chalet", 500), ("stone", 340), ("cottage", 520), ("chalet", 510), ("cottage", 510))


def half(slot):
    style, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + (150 if style == "stone" else 10)) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    style, height = FRONTS[slot]
    inn = slot == 7
    back = -40 if inn else 0
    if style == "cottage":
        b.part(COTTAGE, -76 + back, 0, -16, (0.64, 0.62, height / 732), 90)
        b.part(DOOR, 166 + back, 0, -12, (1.0, 1.0, 1.12), 90)
    elif style == "chalet":
        b.part(CHALET, -66 + back, 0, -16, (0.55, 0.54, height / 914), -90)
    else:
        # A stone vault with a roof garden and a timber door set in the arch.
        # 옥상 정원을 올린 석조 창고이며 아치 안에 나무 문을 단다.
        b.part(STONEHOUSE, -14 + back, 0, -16, (0.56, 0.62, height / 406))
        b.part(DOOR, 120 + back, 0, -12, (1.35, 1.0, 1.42), 90)
        for i in range(9):
            b.part(GRASS, -150 + 130 * (i // 3) + back, (i % 3 - 1) * 170, height - 26, (1.5, 1.5, 1.5), 47 * i)
        b.part(PACK + "Bush01", -90 + back, 100, height - 40, (0.18, 0.18, 0.18), 30)
        for s in (-1, 1):
            b.part(FENCE, -14 + back, s * 226, height - 26, (1.9, 1, 0.7))
        b.part(FENCE, 176 + back, 0, height - 26, (1.9, 1, 0.7), 90)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(BENCH, 212, -196, -12, (1, 1, 1), 0)
        return b.actors
    b.part(SHED, 330, 0, -14, (1.10, 1.14, 1.0), 180)
    for s in (-1, 1):
        b.part(LANTERN, 440, s * 176, 204, (1.0, 1.0, 1.0), 90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [CHALET if FRONTS[slot][0] == "chalet" else DOOR] + ([] if slot == 7 else [SHED]))


def plateau(x, y):
    # Rolling turf that breaks off into the clouds past the village edge.
    # 완만한 풀밭이 마을 가장자리에서 구름 속으로 끊어진다.
    far = pieces.outside(x, y, 2150, 3150) + 130 * sin(x / 420) * sin(y / 510)
    return -32 + 5 * sin(x / 180) * sin(y / 210) - 2300 * pieces.smooth(260, 700, far)


def paths(x, y):
    # Footpaths join the shop rows, the gate and the square.
    # 상점 줄과 문, 광장을 잇는 흙길이다.
    lane = min(abs(y + 40 * sin(x / 500)) - 170, abs(x - 640) - 110, abs(x + 1290) - 110, (x * x + y * y) ** 0.5 - 430)
    cliff = pieces.smooth(230, 420, pieces.outside(x, y, 2150, 3150))
    return min(1, max(cliff, 0.92 * (1 - pieces.smooth(-30, 170, lane + 50 * sin(x / 140) * sin(y / 120))), 0.12))


def prepare():
    material = pieces.surface("MI_SkyMeadow", "Grass_Near_01", "Dirt_Near_01", (0.62, 0.66, 0.48), (0.80, 0.72, 0.62))
    pieces.heightfield("SkyMeadow", plateau, paths, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    for s in (-1, 1):
        b.part(WALL, 0, s * 440, -30, (2.2, 1.0, 1.35))
        b.part(WALL, 60, s * 330, -30, (1.5, 0.5, 1.6))
        b.part(LANTERN, 122, s * 330, 380, (2.0, 2.0, 2.0), 90)
    b.actors.append(pieces.garland(d, PENNANTS, (1711, -430, 556), (1711, 430, 556), "Waygate"))
    b.part(castle.PART + "Wood_Plank_01", 40, 0, 560, (3.2, 3.0, 6.0), 90)
    b.part(PACK + "Bell02", 40, 0, 440, (1.2, 1.2, 1.2))
    return b.actors


def rim(d):
    rng = d.rng
    # Rock shelves from the pack ring the turf edge.
    # 팩의 바위 선반으로 풀밭 가장자리를 두른다.
    spots = [(2560, s * y) for s in (-1, 1) for y in range(520, 3300, 660)] + [(x, s * 3560) for s in (-1, 1) for x in range(-2100, 2500, 700)] + [(-2580, y) for y in range(-3300, 3400, 700)]
    for i, (x, y) in enumerate(spots):
        d.place(CLIFF, x, y, rng.randrange(360), 1.2, z=-930 * 1.2 - 18 + rng.randint(-34, 10), folder="Cliffs")
    b = pieces.Builder(d, (0, 0, 0), "Fences")
    for s in (-1, 1):
        for i in range(12):
            b.part(FENCE, 2050, s * (640 + 212 * i), -34, (1, 1, 1), 90)
        for i in range(18):
            b.part(FENCE, 1930 - 224 * i, s * 3090, -34, (1, 1, 1), 0)
        for x, y in ((2050, 540), (2050, 3090), (-2060, 3090)):
            b.part(POST, x, s * y, -50, (1.2, 1.2, 1.0))


def village(d):
    rng = d.rng
    for s in (-1, 1):
        d.place(PACK + "Well01", 90, s * 1530, 90 * s, 1.05, z=-16, folder="Well")
        for x, y, yaw in ((90, 1180, 90), (330, 1530, 0), (-150, 1530, 0)):
            d.place(BENCH, x, s * y, yaw, 1.0, z=-16, folder="Well")
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(LAMP, x, s * y, 90 if s > 0 else -90, 1.0, z=-20, folder="Lamps")
            d.light(x, s * (y - 30), 270, 26, 600, (255, 204, 136))
        for x, y, tall in ((1700, 1080, 780), (1660, 2760, 900), (-1760, 1530, 700), (-1720, 2850, 820), (60, 2700, 860)):
            d.place(TREES[(x + y) % 3], x, s * y, rng.randrange(360), height=tall, z=-40, folder="Trees")
        for x, y in ((1660, 780), (300, 2300)):
            d.place(CART, x, s * y, 60 * s + x % 90, 1.0, z=-18, folder="Carts")
            for n in range(5):
                d.place((PACK + "Barrel01", PACK + "Sacks01_Item01", PACK + "HayBale01", PACK + "Pumpkins01_Item01", PACK + "FruitCrate01")[n], x + rng.randint(-150, 150), s * y + rng.randint(140, 260), rng.randrange(360), 1.0, z=-18, folder="Carts")
        for i in range(4):
            d.place(PACK + "GardenPlot02", 1640 - 110 * i, s * 2320, 0, 0.8, z=-22, folder="Garden")
        # Small windmills catch the wind at the edge.
        # 가장자리에서 작은 풍차가 바람을 받는다.
        for x, y in ((1960, 1900), (-1900, 2300)):
            d.place(WINDMILL[0], x, s * y, 0, 1.6, z=-40, folder="Windmills")
            d.place(WINDMILL[1], x, s * y, 40, 1.6, z=430, folder="Windmills")
    spots = []
    for i in range(420):
        x, y = rng.randint(-2100, 2100), rng.choice((-1, 1)) * rng.randint(420, 3080)
        if paths(x, y) < 0.3 and not (-1100 < x < -160 or 760 < x < 1660):
            spots.append((x, y, plateau(x, y) - 2, rng.randrange(360), rng.randint(26, 52)))
    pieces.planted(d, GRASS, spots, "Grass")


def skies(d):
    rng = d.rng
    # A rope bridge leads to the bell tower isle.
    # 밧줄다리가 종탑 섬으로 이어진다.
    d.place(PACK + "RopeBridge01_40m", 4080, 0, -90, stretch=(0.86, 0.86, 0.42), z=-420, folder="Skyline")
    d.place(PACK + "FlyingIsland01", 7700, 0, 90, 0.96, z=-4640, folder="Skyline")
    d.place(TOWER, 7500, 0, 90, 0.36, z=-60, folder="Skyline")
    for s in (-1, 1):
        d.place(MANORS[1], 6700, s * 1150, 90 - 20 * s, 0.9, z=-60, folder="Skyline")
        for i, (x, y, z, scale) in enumerate(((4300, 2300, 60, 0.72), (6000, 4300, 420, 0.95), (2200, 5600, -220, 0.80), (-900, 5900, 120, 0.70))):
            isle = ISLES[(i + (s > 0)) % 4]
            tall = {0: 2408, 1: 1664, 2: 1394, 3: 1664}[(i + (s > 0)) % 4] * scale
            d.place(isle, x, s * y, 70 * i, scale, z=z - tall, folder="Isles")
            d.place((MANORS[0], CHALET, MANORS[2], COTTAGE)[(i + (s > 0)) % 4], x, s * y, 90 * i + 180, 0.62, z=z - 60, folder="Isles")
            for n in range(4):
                a = radians(90 * n + 40)
                d.place(TREES[n % 3] if n % 2 else SPRUCE, x + 640 * scale * cos(a), s * y + 640 * scale * sin(a), 80 * n, height=rng.randint(500, 760), z=z - 70, folder="Isles")
        for x, y in ((3500, 1200), (3000, 4300), (500, 5000)):
            d.t.fx(FOG, x, s * y, CLOUDS + 200, 7.0)
    for i, (x, y, yaw) in enumerate(((2900, -900, 30), (3600, 1500, -20))):
        d.t.creature("eagle", x, y, yaw + 180, 1.7, 700 + 120 * i)
    # The remaining horizon props become distant floating isles.
    # 남은 원경 소품은 멀리 떠 있는 섬으로 바꾼다.
    pieces.restyle_horizon(d, ISLES, ISLES, ((ISLES[0], 1700), (ISLES[1], 1500), (ISLES[2], 1300)), lambda x, y: -900 + 500 * sin(x / 1700 + y / 2300), lambda x, y: (x * 1.5, y * 1.5))
    # Basalt columns under the old isles give way to floating rock as well.
    # 예전 섬을 받치던 현무암 기둥도 떠 있는 바위섬으로 바꾼다.
    for number, actor in enumerate(L.ACTORS.get_all_level_actors()):
        if str(actor.get_folder_path()) == "Horizon/Islands" and "/SkyTown/" not in actor.static_mesh_component.static_mesh.get_path_name():
            point = actor.get_actor_location()
            pieces.restyle(actor, ISLES[number % 4], 900 + number * 97 % 500, point.x * 1.4, point.y * 1.4, -1300 + number * 131 % 700)


def compose(d):
    d.t.ground(L.ground_instance("MI_SkyCloudSea", L.ICE + "/DR_Ice_Mountain/Textures/T_Snow_Snow", (0.86, 0.92, 1.0), 2600, 0.98, 0.1), 60000, CLOUDS)
    d.place("SkyMeadow", 0, 0, 0, folder="Ground", shadow=False)
    d.place(PACK + "Pavement_Circle_01", 0, 0, 0, 0.42, z=-46, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    rim(d)
    village(d)
    skies(d)
