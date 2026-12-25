from math import atan2, degrees, exp, hypot, sin

import unreal

import CastleKeep as castle
import OrcWarcamp as ruins
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/Gothic_Cathedral/Meshes/"
NAVE = PACK + "cathedral/SM_"
WALL = NAVE + "Cathedral_Wall"
DOORWAY = NAVE + "Small_entrance"
DOOR = NAVE + "Small_door"
ROOF = NAVE + "Cathedral_roof"
GABLE = NAVE + "Roof_Nave"
PINNACLE = NAVE + "Pinnacle"
SPIRE = NAVE + "Tower_top"
ROSE = NAVE + "Rose_window_big"
ENTRANCE = NAVE + "Entrance"
WINDOW = NAVE + "Gothic_window"
PANEL = NAVE + "Wall_2"
FLYER = NAVE + "Flyer"
TILES = NAVE.replace("SM_", "Cathedral_tiles/SM_") + "Cathedral_tiles"
ARCADE = PACK + "Tower/SM_Arcade"
CREST = PACK + "Tower/SM_Battlements"
PAVEMENT = PACK + "Ground_tiles_pavement/SM_Stone_Pavement"
ROUND = PACK + "Ground_tiles_pavement/SM_Stone_Pavement_circle"
RAIL = PACK + "Guardrail/SM_Guardrail"
RAIL_POST = PACK + "Guardrail/SM_Guardrail_pillar"
POST = PACK + "Fences_Gate_Wall/SM_Pillar_02"
GATE_POST = PACK + "Fences_Gate_Wall/SM_Pillar_01"
LAMP = PACK + "Misc_exterior/SM_Lantern_02"
BENCH = PACK + "Misc_exterior/SM_Bench_exterior"
FOUNTAIN = PACK + "Misc_exterior/Fountain/SM_Fountain"
STATUES = [PACK + "Statues/SM_" + name for name in ("Priestess_2", "Saint_statue", "Priestess", "Archangel_statue")]
ANGEL = PACK + "Statues/SM_Angel_statue"
GARGOYLE = PACK + "Statues/SM_Gargoyle_02"
CLIFFS = [PACK + "Foliage/Rocks/SM_" + name for name in ("Rock_01", "Rock_02", "Rock_Cliff_01", "Rock_Cliff_02")]
SHRUBS = [PACK + "Foliage/Grass_Weeds/" + name for name in ("Blueberry_bush", "Blueberry_bush_2", "SM_Mint_01", "SM_Poppy_01", "SM_Clover_01")]
TREES = ruins.TREES
BOOKS = [L.DUNGEON + f"/small_deco/SM_PROP_book_dungeon_0{i}" for i in (1, 2, 3, 4)]
STONE = (WALL, DOORWAY, GABLE, PINNACLE, SPIRE, ROSE, ENTRANCE, WINDOW, PANEL, FLYER, ARCADE, CREST, RAIL, RAIL_POST, POST, GATE_POST, FOUNTAIN, ANGEL, GARGOYLE, *STATUES)

# Late sun over pale halls, with cool lamp light under the eaves.
# 늦은 햇살이 밝은 석조 교사를 비추고 처마 밑에는 푸른 등불이 켜진다.
LOOK = {"sky": (8.0, (255, 232, 212), (0.56, 0.62, 0.80), -42, -58), "exposure": 0.80, "saturation": 0.94}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = castle.COUNTER
CRATES = [PACK + "Clutter/SM_Box_01a", PACK + "Clutter/SM_Barrel"]
SHOP_LIGHTS = ((548, 62, 196, 34, 412, (255, 206, 160)), (300, -150, 236, 13, 420, (214, 222, 250)))

# Roof and wall height of each slot; the last entry is the inn.
# 슬롯마다 지붕과 벽 높이를 정하며 마지막은 여관이다.
FRONTS = (("nave", 404), ("tower", 420), ("nave", 396), ("court", 428), ("tower", 410), ("nave", 412), ("court", 418), ("nave", 400))
CROWNS = {"nave": 250, "tower": 386, "court": 190}
SWAPS = {}


def polished():
    # Clean, lighter children of the pack materials turn the mossy ruin into a kept school.
    # 이끼 낀 폐허 재질을 밝고 깨끗한 자식 인스턴스로 바꿔 관리된 학교로 만든다.
    if SWAPS:
        return SWAPS
    pale = {f"Color tint mat {i}": (1.55, 1.48, 1.36, 1) for i in (1, 2, 3)}
    slate = {f"Color tint mat {i}": (0.62, 0.80, 1.35, 1) for i in (1, 2, 3)}
    for path in (*STONE, ROOF):
        for slot in L.require(unreal.load_asset(path), path).static_materials:
            source = slot.material_interface.get_path_name().split(".")[0]
            name = source.rsplit("/", 1)[1]
            if name in SWAPS or not L.ASSETS.does_asset_exist(source) or "Dirt" not in map(str, L.MEL.get_scalar_parameter_names(slot.material_interface)):
                continue
            colors = {**(slate if path == ROOF else pale), "Color tint snow / moss": (0.30, 0.31, 0.27, 1), "Disrt color": (0.16, 0.14, 0.12, 1)}
            SWAPS[name] = L.tint_instance("MI_Academy_" + name[3:], source, colors, {"Dirt": 0.35})
    return SWAPS


def half(slot):
    roof, height = FRONTS[slot]
    return (303 if slot == 7 else 438, 304, (height + CROWNS[roof]) / 2)


def pitched(b, height, depth, width, rise, forward=0, side=0):
    # Two slate slopes run back from a carved gable.
    # 조각된 박공 뒤로 석판 지붕 두 면이 이어진다.
    run = width + 22
    angle = degrees(atan2(rise, run))
    for s in (-1, 1):
        b.part(ROOF, forward, side + s * run / 2, height - 10, ((2 * depth + 44) / 518, hypot(run, rise) / 429 * 1.05, 0.7), 0, roll=s * angle)
    for i in (-1, 1):
        b.part(GABLE, forward + i * (depth - 14), side, height - 14, (0.62, (2 * width + 30) / 1350, (rise + 30) / 414), 0)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, polished())
    roof, height = FRONTS[slot]
    inn = slot == 7
    depth, width = (176 if inn else 210), 250
    tall = (height + 14) / 612
    b.part(DOORWAY, depth - 24, 0, -14, (2 * width / 684, 0.8, tall), -90)
    for s in (-1, 1):
        b.part(DOOR, depth - 30, s * 45, -10, (1.18, 0.8, tall * 0.80), -90)
        b.part(WALL, 0, s * (width - 22), -14, ((2 * depth - 20) / 684, 0.7, tall), 0 if s > 0 else 180)
        for i in (-1, 1):
            b.part(PINNACLE, i * (depth - 8), s * (width - 8), -14, (0.62, 0.62, (height + (120 if roof == "nave" else 160)) / 639))
    b.part(WALL, -depth + 22, 0, -14, (2 * width / 684, 0.7, tall), 90)
    if roof == "nave":
        pitched(b, height, depth, width, 210)
    else:
        b.part(PAVEMENT, 0, 0, height - 10, ((2 * depth) / 400, (2 * width) / 400, 2.4))
        for i in (-1, 1):
            b.part(CREST, i * (depth - 16), 0, height - 4, (2 * width / 551, 0.42, 0.36), 90)
            b.part(CREST, 0, i * (width - 16), height - 4, (2 * depth / 551, 0.42, 0.36), 0)
    if roof == "tower":
        b.part(SPIRE, -50, 0, height - 6, (0.24, 0.24, 0.112))
    elif roof == "court":
        b.part(GARGOYLE, depth - 40, 0, height + 4, (1.25, 1.25, 1.25), 0)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(LAMP, 238, -224, -14, (0.8, 0.8, 0.8))
        d.light(*d.t.offset(*location, 238, -224), 270, 26, 420, (164, 194, 255))
        return b.actors
    # A slate lean-to on stone posts shelters the counter.
    # 돌기둥 위에 석판 처마를 얹어 계산대를 가린다.
    b.part(ROOF, 336, 0, 262, (2 * width / 518 * 1.08, 266 / 429, 0.6), -90, roll=14)
    for s in (-1, 1):
        b.part(POST, 428, s * (width - 14), -14, (0.62, 0.62, 1.12))
        b.part(castle.FLAG, depth + 26, s * 206, 74, (0.82, 0.82, 0.62), 0)
        b.part(BOOKS[(slot + (s > 0)) % 4], 404, s * 196, -10, (2.4, 2.4, 2.4), 40 * slot)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [DOORWAY, WALL, PINNACLE] + ([] if slot == 7 else [ROOF]))


def grounds(x, y):
    # Lawns climb gently to the great hall.
    # 잔디밭이 본관까지 완만하게 오른다.
    far = pieces.outside(x, y, 2200, 3400)
    knoll = 300 * exp(-(((x - 5300) / 2000) ** 2 + (y / 2700) ** 2))
    return -30 + 4 * sin(x / 170) * sin(y / 190) + pieces.smooth(60, 1000, far) * (60 * sin(x / 640 + 0.4) * sin(y / 560) + knoll) + 620 * pieces.smooth(3700, 7400, far)


def paths(x, y):
    road = exp(-((y - 50 * sin(x / 800)) / 300) ** 2) * (1 if x > 1600 else 0)
    return min(1, max(0, 0.10 + road + 0.22 * sin(x / 263 + sin(y / 307)) + 0.1 * sin(x / 97) * sin(y / 113)))


def prepare():
    material = pieces.surface("MI_AcademyLawn", "Grass_Near_01", "Dirt_Near_01", (0.78, 0.84, 0.56), (0.72, 0.66, 0.58))
    pieces.heightfield("AcademyLawn", grounds, paths, material)
    polished()


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", polished())
    b.part(ENTRANCE, 0, 0, -20, (1.06, 1.1, 0.66), -90)
    b.part(GABLE, 0, 0, 586, (1.2, 0.60, 0.62), 0)
    for s in (-1, 1):
        b.part(PINNACLE, 0, s * 420, -20, (1.3, 1.3, 1.16))
    return b.actors


def cloister(d):
    # Traceried windows close the far side and railings line the others.
    # 정면은 고딕 창으로 막고 나머지는 난간으로 두른다.
    b = pieces.Builder(d, (0, 0, 0), "Rampart", polished())
    for s in (-1, 1):
        for i in range(4):
            y = s * (790 + i * 690)
            b.part((WINDOW, PANEL)[i % 2], 2000, y, -20, (0.94, 1.0, 0.60), -90)
            b.part(PINNACLE, 1990, y + s * 345, -20, (1.0, 1.0, 1.16))
        for i in range(9):
            b.part(RAIL, 1760 - i * 430, s * 3150, -16, (0.93, 1.3, 1.25), 0)
            b.part(RAIL_POST, 1975 - i * 430, s * 3150, -16, (1.5, 1.5, 1.0))
        for i in range(5):
            b.part(RAIL, -1900, s * (840 + i * 460), -16, (1.0, 1.3, 1.1), 90)
        # Corner towers stack two open arcades under a spire.
        # 모서리 탑은 아케이드 두 층 위에 첨탑을 올린다.
        for face in range(4):
            b.part(ARCADE, 2040 + (0, 220, 0, -220)[face], s * 3260 + (220, 0, -220, 0)[face], -30, (0.86, 0.8, 0.8), (0, -90, 180, 90)[face])
        b.part(SPIRE, 2040, s * 3260, 960, (0.66, 0.66, 0.40))


def yard(d):
    rng, stone = d.rng, polished()
    for s in (-1, 1):
        d.place(FOUNTAIN, 90, s * 1530, 0, 0.92, z=-14, folder="Fountain", swap=stone)
        d.place(PACK + "Misc_exterior/Fountain/SM_Fountain_water_plane", 90, s * 1530, 0, 0.92, z=30, folder="Fountain")
        d.light(90, s * 1530, 180, 44, 760, (136, 176, 255))
        for x, y in ((760, 470), (-455, 800), (-1330, 505), (1480, 540)):
            d.place(LAMP, x, s * y, 90, 0.92, z=-14, folder="Lamps")
            d.light(x, s * y, 300, 46, 640, (188, 208, 255))
        for i, (x, y) in enumerate(((90, 2150), (90, 2600), (-1620, 1060), (1500, 800))):
            d.place(STATUES[i], x, s * y, 180, height=370, z=-14, folder="Statues", swap=stone)
        for x, y, yaw in ((-1640, 1650, 0), (-1640, 2250, 0), (90, 980, 90 + 90 * s)):
            d.place(BENCH, x, s * y, yaw + 90, 1.0, z=-14, folder="Benches")
        for x, y, tall in ((1700, 1100, 640), (1690, 2930, 720), (-1690, 2930, 560)):
            d.place(TREES[(x + y) % 3], x, s * y, x % 360, height=tall, z=-24, folder="Trees")
        for i in range(34):
            x, y = (rng.randint(-1820, 1780), s * rng.randint(2920, 3080)) if i < 22 else (rng.randint(-1840, -1700), s * rng.randint(400, 2900))
            d.place(rng.choice(SHRUBS), x, y, rng.randrange(360), height=rng.randint(34, 70), z=-20, folder="Undergrowth")


def hall(d):
    # The great hall stands on the knoll with twin towers and flying buttresses.
    # 언덕 위 본관은 쌍둥이 탑과 버팀벽을 갖춘다.
    rng, stone = d.rng, polished()
    x0 = 4100
    base = grounds(x0, 0) - 60

    def put(path, x, y, yaw, stretch, z):
        d.place(path, x, y, yaw, stretch=stretch, z=z, folder="GreatHall", swap=stone)

    put(ENTRANCE, x0, 0, 90, (1.8, 1.6, 1.25), base)
    put(ROSE, x0 + 20, 0, 90, (0.92, 1.4, 1.0), base + 1150)
    put(GABLE, x0 + 40, 0, 0, (1.4, 1.08, 1.1), base + 2170)
    for s in (-1, 1):
        put(PANEL, x0 + 60, s * 620, 90, (0.9, 1.2, 1.1), base)
        for level in range(2):
            for face in range(4):
                put(ARCADE, x0 + 160 + (240, 0, -240, 0)[face], s * 1190 + (0, 240, 0, -240)[face], (-90, 0, 90, 180)[face], (0.95, 1, 1), base + level * 1240)
        put(SPIRE, x0 + 160, s * 1190, 0, (0.74, 0.74, 0.46), base + 2470)
        for i in range(4):
            x = x0 + 620 + 660 * i
            put(WINDOW, x, s * 760, 0, (0.92, 1.2, 1.5), base)
            put(FLYER, x, s * 1240, 90 * s, (0.9, 1.4, 1.2), base + 700)
            put(PINNACLE, x, s * 1640, 0, (2.0, 2.0, 1.9), base - 40)
            d.place(ROOF, x, s * 380, 0, stretch=(1.32, 2.1, 1.2), z=base + 1520, folder="GreatHall", swap=stone, roll=s * 38)
        # Lecture halls flank the drive.
        # 진입로 양옆에 강의동을 세운다.
        for x, y in ((2900, 1500), (3250, 2650)):
            b = pieces.Builder(d, (x, s * y, 180), "Lecture", stone)
            z = grounds(x, s * y) - 50
            for t in (-1, 1):
                b.part(PANEL, 340, t * 350, z, (0.96, 1, 0.62), -90)
                b.part(WINDOW, 0, t * 690, z, (0.96, 1, 0.62), 0)
                b.part(PINNACLE, 350, t * 690, z, (1.1, 1.1, 1.25))
            pitched(b, z + 630, 360, 700, 430)
        for i in range(26):
            x, y = (rng.randint(2400, 3900), s * rng.randint(520, 3300)) if i < 10 else (rng.randint(-2200, 4600), s * rng.randint(3560, 4500))
            d.place(TREES[i % 3], x, y, rng.randrange(360), height=rng.randint(560, 960), z=grounds(x, y) - 26, folder="Trees")
        for i in range(30):
            x, y = rng.randint(2300, 3900), s * rng.randint(330, 3200)
            d.place(rng.choice(SHRUBS), x, y, rng.randrange(360), height=rng.randint(50, 110), z=grounds(x, y) - 8, folder="Undergrowth")
    pieces.restyle_horizon(d, TREES, CLIFFS, ((SPIRE, 1500), (ROSE, 1000), (ARCADE, 1300)), grounds, lambda x, y: (x, y))


def compose(d):
    d.t.ground(L.ground_instance("MI_AcademyHorizon", pieces.SURFACES + "Grass_Near_01_BC", (0.60, 0.66, 0.44), 900, 0.86, 0.95), 60000, -200)
    d.place("AcademyLawn", 0, 0, 0, folder="Ground")
    # Paved walks cross the lawn between the shop rows.
    # 상점 줄 사이 잔디밭을 포장길이 가로지른다.
    for i in range(-5, 5):
        for j in (-1, 0, 1):
            d.place(TILES if j == 0 else PAVEMENT, i * 400 + 180, j * 400, 90 * ((i + j) % 4), stretch=(1.005, 1.005, 1), z=-13 - (i + j) % 2 * 0.4, folder="Masonry")
    for x in (780, 380, -1100, -1500):
        for s in (-1, 1):
            for j in range(2, 8):
                d.place(PAVEMENT, x, s * j * 400, 90 * ((j + s) % 4), stretch=(1.005, 1.005, 1), z=-13.6, folder="Masonry")
    for i in range(5):
        x = 2300 + i * 400
        d.place(TILES, x, 0, 90 * (i % 4), stretch=(1.1, 1.2, 1), z=max(grounds(x - 200, 0), grounds(x + 200, 0)) + 1, folder="Road")
    d.place(ROUND, 0, 0, 0, stretch=(1.5, 1.5, 1), z=-10, folder="Inlay")
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 0.6, "Inlay")
    cloister(d)
    yard(d)
    hall(d)
