from math import cos, hypot, radians, sin

import unreal

import CrimsonAbbey as abbey
import TownSetPieces as pieces
import TownThemeLib as L

ROOTS = ("/Game/Dungeon_Modular_V1", "/Game/Necropolis/Placeables", "/Game/Necropolis/Foliage/Meshes")
FOUND = {}


def find(root, name):
    # The packs sort their meshes into many folders, so look each one up by name once.
    # 팩의 메시가 여러 폴더에 나뉘어 있어 이름으로 한 번만 찾는다.
    if not FOUND:
        for folder in ROOTS:
            for path in L.ASSETS.list_assets(folder, recursive=True):
                path = path.split(".")[0]
                FOUND.setdefault((folder, path.rsplit("/", 1)[1]), path)
    return L.require(FOUND.get((root, "SM_" + name)), name)


def part(name):
    return find(ROOTS[0], name)


def tomb(name):
    return find(ROOTS[1], name)


def plant(name):
    return find(ROOTS[2], name)


BONES = "/Game/Cave_Ruins/Meshes/SM_Skeleton_Pile_0"
FIRE = "/Game/Necropolis/VFX/NS_Fire"
FOG = "/Game/Fantastic_Dungeon_Pack/effects/PS_FX_fog_dungeon_02_big_01_Niagara"
SOUL = (112, 255, 196)
CANDLE = (255, 190, 122)

# Cold overcast light on blue-grey stone. Green soul lanterns mark the lanes and candles mark open doors.
# 차고 흐린 빛이 청회색 돌을 비추고, 녹청색 혼불은 골목을, 촛불은 문을 연 집을 표시한다.
LOOK = {"sky": (5.0, (190, 208, 226), (0.40, 0.48, 0.52), -38, -52), "exposure": 0.94, "saturation": 0.80, "fog_density": 0.036, "fog_start": 5200}
OVERVIEW = ((-5060, 0, 4060), (470, 0, 640), 60)
COUNTER = abbey.COUNTER
CRATES = abbey.CRATES
SHOP_LIGHTS = ((548, 62, 196, 38, 412, CANDLE), (300, -150, 236, 16, 420, SOUL))

# Lanes fan out from the great mausoleum behind the gate, so every tomb turns toward the central square.
# 골목이 출구 뒤 대영묘에서 부챗살처럼 퍼지며 납골당마다 중앙 광장을 향한다.
LAYOUT = ([(1290, -1060, 163), (760, -2230, 146), (-520, -2360, 154), (-860, -1130, 172), (1180, 1190, 201), (560, 2260, 216), (-640, 2280, 204)], (-960, 1140))

# Body, scale, depth of its front and canopy of each slot; the last entry is the inn.
# 슬롯마다 몸체, 배율, 정면 위치와 처마를 정하며 마지막은 여관이다.
FRONTS = (
    ("crypt_large_01", 0.66, 226, "arch"), ("crypt_01", 0.78, 226, "slab"), ("crypt_small_02", 1.30, 214, "arch"), ("spire_02", 0.72, 226, "slab"),
    ("crypt_small_01", 1.22, 120, "dome"), ("crypt_passage_01", 0.78, 226, "arch"), ("spire_01", 0.66, 226, "slab"), ("crypt_passage_large_01", 0.66, 196, ""),
)


def paving():
    # The pack blends its tiles into its own landscape, which turns them black here. Switch that off in a child instance.
    # 팩 타일은 전용 지형과 섞이도록 되어 있어 여기서는 검게 나온다. 자식 인스턴스에서 그 옵션을 끈다.
    return {"MI_stone_tiles_01": L.tint_instance("MI_SkeletonPaving", "/Game/Necropolis/Materials/MI_stone_tiles_01", switches={"Use RVT landscape blend": False})}


def body(slot):
    name, scale, front, canopy = FRONTS[slot]
    box = L.require(unreal.load_asset(tomb(name)), name).get_bounding_box()
    return tomb(name), scale, front, canopy, (box.max.y - box.min.y) * scale, (box.max.z - box.min.z) * scale


def half(slot):
    _, _, _, _, _, tall = body(slot)
    return (303 if slot == 7 else 438, 296, min(tall, 760) / 2)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group, paving())
    path, scale, front, canopy, depth, _ = body(slot)
    # Doors of the pack open on +Y, so a quarter turn faces them to the square.
    # 팩의 문은 +Y를 향하므로 90도 돌려 광장을 보게 한다.
    b.part(path, front - depth / 2, 0, -22, (scale, scale, scale), -90)
    d.light(*d.t.offset(*location, front - depth * 0.35, 0), 170, 26, 430, CANDLE)
    if slot == 7:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(tomb("coffin_lid_cross"), 214, -196, -10, (1, 1, 1), 60)
        b.part(tomb("candle_base_01"), 246, -222, -8, (1.3, 1.3, 1.3))
        return b.actors
    if canopy == "arch":
        b.part(tomb("gate_large"), 432, 0, -14, (1.34, 0.9, 0.92), 90)
    elif canopy == "slab":
        b.part(tomb("stone_tile_02"), 330, 0, 268, (1.06, 1.36, 1.0))
        for s in (-1, 1):
            b.part(tomb("pillar_big_01"), 412, s * 236, -14, (0.62, 0.62, 1.05))
            b.part(tomb("statue_gargoyle"), 412, s * 236, 292, (0.72, 0.72, 0.72), -90)
    else:
        b.part(tomb("pavillion"), 330, 0, -16, (0.94, 0.98, 0.86), 90)
    for s in (-1, 1):
        b.part(tomb("candle_base_01"), 300, s * 214, -12, (1.5, 1.5, 1.5), 90 * s)
        b.part(tomb(("statue_wiseman", "monument_01", "statue_vase", "obelisk")[(slot + (s > 0)) % 4]), 262, s * 356, -20, (0.8, 0.8, 0.8), -90)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [tomb(FRONTS[slot][0])])


def necropolis(x, y):
    # Graves climb the bowl around the square.
    # 광장을 두른 분지 비탈까지 무덤이 이어진다.
    far = pieces.outside(x, y, 2150, 3200)
    return -34 + 5 * sin(x / 200) * sin(y / 230) + 620 * pieces.smooth(300, 4300, far) + pieces.smooth(60, 700, far) * 60 * sin(x / 510 + 0.8) * sin(y / 460)


def soil(x, y):
    return min(1, max(0, 0.5 + 0.34 * sin(x / 210 + 1.5 * sin(y / 260)) + 0.2 * sin(x / 87) * sin(y / 101)))


def prepare():
    material = pieces.surface("MI_SkeletonSoil", "Grass_Near_01", "Dirt_Near_01", (0.46, 0.46, 0.38), (0.58, 0.54, 0.50))
    pieces.heightfield("SkeletonBarrow", necropolis, soil, material)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    b.part(tomb("gate_large"), 0, 0, -20, (1.62, 1.5, 1.42), 90)
    for s in (-1, 1):
        b.part(tomb("pillar_big_01"), 0, s * 384, -20, (1.35, 1.35, 1.5))
        b.part(tomb("statue_gargoyle_winged"), 0, s * 384, 384, (1.7, 1.7, 1.7), -90)
    return b.actors


def on_lane(x, y):
    # Paved cells: the round square, the processional way and one lane to each tomb.
    # 포장 구역은 둥근 광장과 참배로, 납골당마다 이어지는 골목이다.
    if hypot(x, y) < 1330 or abs(y) < 420 and x > -2300:
        return True
    for lot_x, lot_y, yaw in (*LAYOUT[0], (*LAYOUT[1], 180)):
        end_x, end_y = lot_x + 430 * cos(radians(yaw)), lot_y + 430 * sin(radians(yaw))
        along = min(1, max(0, (x * end_x + y * end_y) / (end_x * end_x + end_y * end_y)))
        if hypot(x - along * end_x, y - along * end_y) < 300:
            return True
    return False


def lantern(d, x, y):
    # A soul flame burns on a stone post.
    # 돌기둥 위에서 혼불이 탄다.
    d.place(tomb("pillar_small_01"), x, y, 0, stretch=(0.72, 0.72, 0.9), z=-26, folder="Lanterns")
    d.place(tomb("lantern"), x, y, 30, 1.7, z=102, folder="Lanterns")
    d.light(x, y, 176, 30, 620, SOUL)


def boundary(d):
    # The cemetery wall leaves the processional way open.
    # 묘지 담장은 참배로만 열어 둔다.
    for s in (-1, 1):
        for i in range(7):
            d.place(tomb("wall_01_fence"), 1990, s * (650 + 402 * i), 90, z=-32, folder="Walls")
        for i in range(9):
            d.place(tomb("wall_01_fence"), 1790 - 402 * i, s * 3190, 0, z=-32, folder="Walls")


def graves(d):
    rng = d.rng
    markers = [tomb(name) for name in ("grave_01", "grave_03", "grave_05", "grave_06", "grave_cross_01", "grave_cross_02", "grave_wood_02", "monument_01")]
    plots = {path: [] for path in markers}

    def bury(x, y, tall):
        if on_lane(x, y) or any(hypot(x - lot[0], y - lot[1]) < 640 for lot in (*LAYOUT[0], LAYOUT[1])):
            return
        path = markers[rng.randrange(len(markers) - 1 if rng.random() < 0.94 else len(markers))]
        plots[path].append((x, y, necropolis(x, y) - 6, 90 + rng.randint(-13, 13), tall * (1.8 if path == markers[-1] else 1)))

    for s in (-1, 1):
        for row in range(5):
            for i in range(17):
                bury(-1900 + 230 * i + rng.randint(-24, 24), s * (1640 + 330 * row) + rng.randint(-22, 22), rng.randint(104, 158))
        # The hillside graves thicken toward the horizon.
        # 비탈의 무덤은 지평선으로 갈수록 빽빽해진다.
        for _ in range(210):
            bury(rng.randint(2150, 4700), s * rng.randint(900, 4300), rng.randint(120, 230))
        for _ in range(170):
            bury(rng.randint(4600, 7400), s * rng.randint(200, 5200), rng.randint(170, 300))
        for _ in range(90):
            bury(rng.randint(-2600, 2000), s * rng.randint(3330, 4700), rng.randint(120, 220))
        for x, y in ((1560, 2620), (1560, 2940), (-1740, 1560)):
            d.place(tomb("sarcophagus_base"), x, s * y, 0, z=-26, folder="Coffins")
            d.place(tomb("sarcophagus_lid_01"), x + 24, s * y + 12, 7, z=84, folder="Coffins")
        for x, y in ((1540, 640), (420, 1480), (-1480, 640), (-260, 1500)):
            lantern(d, x, s * y)
        for i, (x, y) in enumerate(((1700, 1900), (-1500, 1980), (330, 2760))):
            d.place(f"{BONES}{(0, 1, 5)[i]}", x, s * y, rng.randrange(360), size=210, z=-28, folder="Bones")
        for x, y, tall in ((1760, 2560, 1050), (-1820, 2500, 820), (60, 2900, 900)):
            d.place(plant("tree_dead"), x, s * y, rng.randrange(360), height=tall, z=-44, folder="Trees")
        d.t.fx(FOG, 1700, s * 3300, -140, 3.2)
    for path, spots in plots.items():
        if spots:
            pieces.planted(d, path, spots, "Graves", True)
    tufts = [(x, y, necropolis(x, y) - 3, rng.randrange(360), rng.randint(26, 52)) for x, y in ((rng.randint(-2600, 3200), rng.randint(-3900, 3900)) for _ in range(1700)) if not on_lane(x, y)]
    pieces.planted(d, plant("grass_clump_lrg_01"), tufts, "Grass")


def mausoleum(d):
    # The great mausoleum closes the processional way, flanked by bell towers and terraces of family tombs.
    # 참배로 끝에 대영묘가 서고 양옆으로 종탑과 층층이 쌓인 가문 묘가 이어진다.
    chapel = tomb("chapel_01")
    d.place(chapel, 3400, 0, 90, 0.64, z=-46, folder="Mausoleum")
    for z, x in ((210, 2250), (330, 2360)):
        d.light(x, 0, z, 60, 1100, SOUL)
    for s in (-1, 1):
        d.place(tomb("statue_wiseman"), 2220, s * 300, 90, 1.7, z=-34, folder="Mausoleum")
        d.place(tomb("spire_01"), 2860, s * 1240, 90, 1.0, z=necropolis(2860, 1240) - 40, folder="Mausoleum")
        d.light(2420, s * 1180, 260, 44, 900, SOUL)
        for i, (name, x, y, scale) in enumerate((("crypt_large_01", 2760, 2160, 0.9), ("crypt_01", 3440, 1900, 0.95), ("crypt_passage_large_01", 3300, 2950, 0.95), ("spire_02", 4100, 2300, 1.1), ("crypt_01", 2700, 3150, 0.85), ("spire_01", 4300, 3500, 1.15))):
            d.place(tomb(name), x, s * y, 90 + s * (8 + 5 * i), scale, z=necropolis(x, y) - 46, folder="Mausoleum")
        for i in range(34):
            x, y = (d.rng.randint(-2600, 2400), s * d.rng.randint(3500, 5200)) if i < 12 else (d.rng.randint(4700, 7600), s * d.rng.randint(300, 6200))
            d.place(plant("tree_dead"), x, y, d.rng.randrange(360), height=d.rng.randint(800, 1300), z=necropolis(x, y) - 40, folder="Trees")


def compose(d):
    stone = paving()
    d.t.ground(L.ground_instance("MI_SkeletonHorizon", pieces.SURFACES + "Dirt_Near_01_BC", (0.46, 0.45, 0.40), 900, 0.9, 0.95), 60000, -220)
    d.place("SkeletonBarrow", 0, 0, 0, folder="Ground")
    for i in range(-6, 6):
        for j in range(-7, 8):
            if on_lane(i * 402, j * 402):
                d.place(tomb("stone_tile_01"), i * 402, j * 402, 90 * ((i * 3 + j) % 4), stretch=(1.014, 1.014, 1), z=-33 - (i * i + j) % 3, folder="Masonry", swap=stone)
    d.place("Seal" + d.key, 0, 0, 0, 1.6, -8, "Inlay")
    boundary(d)
    graves(d)
    mausoleum(d)
    pieces.restyle_horizon(d, [plant("tree_dead"), plant("tree_dead"), plant("pine")], [tomb("rock_boulder_01"), tomb("rock_cliff_01")], ((tomb("crypt_01"), 900), (tomb("spire_01"), 1500), (tomb("crypt_large_01"), 980)), necropolis, lambda x, y: (x, y))
