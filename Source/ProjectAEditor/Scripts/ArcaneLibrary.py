import random
from math import atan2, ceil, cos, degrees, hypot, radians, sin

import unreal

import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/MagicianLabatory"
BUILDING = PACK + "/Source/Building"
PROPS = PACK + "/Source/Props"
PARQUET = BUILDING + "/Floor1F/Floor1F5/SM_Floor_5"
SHELL = BUILDING + "/OutsideWall3/SM_OutsideWall3"
POST = BUILDING + "/Wood_Pillar/SM_Wood_Pillar"
COLUMN = BUILDING + "/Pillar/SM_Pillar"
VAULTS = (BUILDING + "/SmallRoof/SM_SmallRoof", BUILDING + "/SmallRoof2/SM_SmallRoof2")
PANEL = BUILDING + "/Wall/SM_Wall"
BEAM = BUILDING + "/Rail/SM_Rail"
DECK = BUILDING + "/Floor2F/Floor2F3/SM_Floor_Pannel3"
LANDING = BUILDING + "/Floor2F/Floor2F6/SM_Floor_Pannel6"
BALUSTERS = BUILDING + "/Stair_Pillar6/SM_Stair_Pillar6"
HANDRAIL = BUILDING + "/Stair_Pillar10/SM_Stair_Pillar10"
STAIRS = (BUILDING + "/Stair1/SM_Stair1", BUILDING + "/Stair2/SM_Stair2")
BOOKCASE = PROPS + "/Bookshelf/SM_Bookshelf"
ARCADE = PROPS + "/Hallwall/SM_Hallwall"
PANE = PROPS + "/HallwallGlass/SM_HallwallGlass"
TRACERY = PROPS + "/HallwallGlassBar/SM_HallwallGlassBar"
BUTTRESS = PROPS + "/Hallpillar/SM_Hallpillar"
PORTAL = PROPS + "/Entrance/SM_Entrance"
DOOR = PACK + "/BP/HiddenDoor/StaticMesh/SM_HiddenDoor"
ROSETTE = PROPS + "/HallDeco/SM_HallDeco"
CARPETS = [PROPS + "/Carpet/SM_Carpet", PROPS + "/Carpet2/SM_Carpet2", PROPS + "/Carpet3/SM_Carpet3"]
LANTERN = (PROPS + "/Lantern/SM_Lantern", PROPS + "/LanternGlass/SM_LanternGlass")
SCONCE = (PROPS + "/WallLamp/SM_Wall_Lamp", PROPS + "/WallLampGlass/SM_Wall_Lamp_Glass")
DESK = PROPS + "/Desk2/SM_Desk2"
LECTERN = PROPS + "/Platform/SM_Platform"
GLOBE = PROPS + "/Globe2/SM_Globe2"
CAULDRON = PROPS + "/Pot/SM_Pot"
CRYSTAL = PACK + "/BP/Crystal/BP/BP_Crystal"
BREW = PACK + "/BP/PoisonPot/BP/BP_PoisonPot"
BOOK = PACK + "/BP/BookGenerator/StaticMesh/SM_Book"
LEATHER = PACK + "/BP/BookGenerator/Material/MI_Book_Ancient"
BOOKS = pieces.FOLDER + "/SM_MageTowerBooks"
WARM = (255, 196, 128)

# Light enters the roofless hall from the open front, so the walls shade only the outer aisles. A slight gamma lift opens the dark walnut without overexposing the marble, and thin fog keeps the far wall of books clear.
# 지붕을 걷어낸 홀에 트인 앞쪽에서 빛이 들어와 벽 그림자는 바깥 통로에만 진다. 감마를 조금 올려 대리석을 날리지 않고 어두운 호두나무를 밝히며, 안개를 옅게 해 먼 서가 벽이 흐려지지 않게 한다.
LOOK = {"sky": (6.4, (255, 234, 210), (0.30, 0.34, 0.58), -50, -18), "exposure": 0.7, "saturation": 0.98, "gamma": 1.06, "fog_density": 0.014}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (DESK, 200)
CRATES = [CAULDRON, LECTERN, PROPS + "/PotTable/SM_Pot_Table"]
SHOP_LIGHTS = ((548, 62, 196, 24, 412, (255, 200, 140)), (300, -150, 236, 18, 420, (255, 214, 168)))

# Depth, width and height of each stone vault in the pack.
# 팩의 돌 볼트 지붕 두 종류의 깊이·너비·높이다.
SPANS = ((452, 444, 301), (489, 490, 269))
# Leather and gilt colours of the book bindings.
# 책 장정의 가죽색과 금박색이다.
BINDINGS = (("Wine", (0.025, 0.0033, 0.0027), (0.21, 0.10, 0.02)), ("Navy", (0.0033, 0.0073, 0.025), (0.24, 0.17, 0.05)), ("Moss", (0.0053, 0.0167, 0.0067), (0.21, 0.12, 0.03)),
            ("Ochre", (0.0283, 0.0183, 0.004), (0.10, 0.03, 0.01)), ("Plum", (0.014, 0.0047, 0.0207), (0.24, 0.17, 0.05)))
# Tops of the five shelf boards, measured from the centre of the pack's bookcase.
# 팩 책장의 중심에서 잰 선반 다섯 단의 윗면 높이다.
SHELVES = (-114.5, -68.3, -19.5, 28.5, 77.5)
# One gallery level of the pack's library wall.
# 팩의 서고 벽에서 회랑 한 층의 높이다.
TIER = 480
# Inner faces of the hall walls, walked with the hall on the left: side, corner, back, corner, side. The side walls start in front of the overview's lower edge, so their ends never show.
# 홀 벽 안쪽 면의 꼭짓점이며 홀을 왼쪽에 두고 옆벽·모서리·뒷벽·모서리·옆벽 순서로 돈다. 옆벽은 전경 화면의 아래 가장자리보다 앞에서 시작해 끝이 보이지 않는다.
CORNERS = ((-2050, -2690), (1300, -2690), (2050, -1940), (2050, 1940), (1300, 2690), (-2050, 2690))
# Wall height and gallery tiers of each run. The side walls rise higher to close the corners of the overview.
# 구간별 벽 높이와 회랑 층수다. 옆벽은 전경 화면의 모서리를 막도록 더 높인다.
RUNS = ((1.3, 4), (1.15, 4), (1.0, 3), (1.15, 4), (1.3, 4))


def half(slot):
    return (303 if slot == 7 else 438, 304, 285)


def vault(b, forward, side, z, depth, width, rise):
    # The ribs and the shell are two meshes that the pack lays over each other.
    # 리브와 지붕 판은 팩이 겹쳐 놓는 두 메시다.
    for path, (x, y, tall) in zip(VAULTS, SPANS):
        b.part(path, forward, side, z, (depth / x, width / y, rise / tall))


def lantern(b, forward, side, z, size=1.5):
    # The glass shares the lantern's pivot, as the pack assembles it.
    # 유리는 팩의 조립대로 등불과 같은 피벗에 놓는다.
    b.pivot(LANTERN[0], forward, side, z + 13 * size, (size, size, size))
    b.pivot(LANTERN[1], forward, side, z, (size, size, size))


def bookcase(b, forward, side, z, stretch, angle=0, backed=False):
    # The pack's bookcase is empty and pivots at its centre, 125 above its base. A baked shelf-load of books takes the same pivot.
    # 팩의 책장은 비어 있고 피벗이 바닥에서 125 위인 중심에 있다. 구운 책 묶음을 같은 피벗에 놓는다.
    b.part(BOOKCASE, forward, side, z, stretch, angle)
    b.pivot(BOOKS + str(b.d.t.count % 3), forward, side, z + 125 * stretch[2], stretch, angle)
    if backed:
        # It has no back board either, so a thin wall panel closes it where no wall stands behind.
        # 뒤판도 없으므로 뒤에 벽이 없는 곳은 얇은 판벽으로 막는다.
        reach, turn = 18 * stretch[0] + 6, radians(angle)
        b.part(PANEL, forward - reach * cos(turn), side - reach * sin(turn), z, (0.3, stretch[1] * 376 / 386, stretch[2] * 250 / 366), angle)


def facade(d, slot, location, group):
    b = pieces.Builder(d, location, group)
    inn = slot == 7
    # Bookcases face the plaza and both flanks, and a panelled wall closes the back.
    # 서가가 광장과 양옆을 향하고 판벽이 뒤를 막는다.
    bookcase(b, 82, 0, 0, (1.4, 1.3, 1.6), backed=True)
    for s in (-1, 1):
        bookcase(b, -50, s * 222, 0, (1.4, 0.7, 1.6), 90 * s, True)
    b.part(PANEL, -190, 0, 0, (1, 1.27, 1.1), 180)
    vault(b, -50, 0, 392, 350, 540, 170)
    b.part(CARPETS[slot % 2], 430 - 150 * inn, 0, 0.3, (1.0, 1.05, 1))
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        lantern(b, 238, -226, 0, 2.2)
        d.light(*d.t.offset(*location, 238, -226), 120, 24, 420, WARM)
        return b.actors
    # Marble columns and beams carry the sign over the counter.
    # 대리석 기둥과 들보가 계산대 위에 간판을 받친다.
    for s in (-1, 1):
        b.part(COLUMN, 446, s * 258, 0, (0.5, 0.5, 0.47))
        b.part(BEAM, 278, s * 258, 340, (1, 0.37, 1.3), 90)
        lantern(b, 446, s * 190, 262)
    b.part(BEAM, 446, 0, 340, (1, 0.6, 1.3))
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=26, folder=group))
    return b.actors


def check_facade(building, slot):
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [BOOKCASE, PANEL, *VAULTS])


def shelve(variant, covers):
    rng = random.Random(variant)
    source = L.require(unreal.load_asset(BOOK), BOOK)
    book, _ = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh_v2(source, unreal.DynamicMesh(), unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    # Shelves are seen from across the hall, so a book keeps about a hundred triangles.
    # 서가는 홀 건너편에서 보므로 책 한 권은 삼각형 100개 안팎만 남긴다.
    unreal.GeometryScript_MeshSimplification.apply_simplify_to_triangle_count(book, 96, unreal.GeometryScriptSimplifyMeshOptions())
    rows = [[] for _ in covers]
    for shelf in SHELVES:
        y = -178
        while y < 160:
            thick, tall, deep = rng.uniform(0.95, 1.9), rng.uniform(0.6, 0.84), rng.uniform(0.62, 0.74)
            # Now and then a gap is left where a book was taken out. Spines stop just inside the front edge of the shelf.
            # 가끔 책을 빼 간 빈자리를 남긴다. 책등은 선반 앞 가장자리 바로 안쪽에 맞춘다.
            if rng.random() > 0.07:
                rows[rng.randrange(len(covers))].append(unreal.Transform(location=L.vec(14 - 19.4 * deep, y, shelf), rotation=unreal.Rotator(0, 0, 0), scale=L.vec(deep, thick, tall)))
            y += 9.8 * thick + 0.5
    fill = unreal.DynamicMesh()
    for index, row in enumerate(rows):
        bound = unreal.GeometryScript_MeshEdits.append_mesh_transformed(unreal.DynamicMesh(), book, row, unreal.Transform())
        unreal.GeometryScript_Materials.remap_material_i_ds(bound, 0, index)
        unreal.GeometryScript_MeshEdits.append_mesh(fill, bound, unreal.Transform())
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.set_editor_property("enable_collision", False)
    asset, _ = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(fill, BOOKS + str(variant), options)
    # One material slot per binding, in the order of the triangle material IDs.
    # 삼각형 재질 번호 순서대로 장정마다 재질 슬롯을 하나씩 둔다.
    slots = unreal.GeometryScriptCopyMeshToAssetOptions()
    slots.set_editor_property("replace_materials", True)
    slots.set_editor_property("new_materials", covers)
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(fill, L.require(asset, BOOKS + str(variant)), slots, unreal.GeometryScriptMeshWriteLOD())
    L.require(L.ASSETS.save_loaded_asset(asset), BOOKS + str(variant))


def prepare():
    # The pack sells single books, so one bookcase's worth of them is baked into a mesh, three arrangements in all.
    # 팩의 책은 낱권이라 책장 하나 분량을 메시 하나로 굽고 배열은 세 가지를 둔다.
    covers = [L.tint_instance("MI_MageTowerBook" + name, LEATHER, {"CoverTextureColor": (*cover, 1), "SpineContentColor": (*gilt, 1)}) for name, cover, gilt in BINDINGS]
    for variant in range(3):
        if not L.ASSETS.does_asset_exist(BOOKS + str(variant)):
            shelve(variant, covers)


def gateway(d):
    b = pieces.Builder(d, (1775, 0, 180), "Waygate")
    # The stone entrance hall of the pack stands against the back wall as the way out.
    # 팩의 석조 현관 홀을 뒷벽에 붙여 출구로 삼는다.
    for s in (-1, 1):
        b.part(ARCADE, -150, s * 262, 0, angle=-90)
        b.part(PANE, -144, s * 262, 0, angle=-90)
        b.part(TRACERY, -144, s * 262, 0, angle=-90)
        for edge in (133, 391):
            b.part(BUTTRESS, -140, s * edge, 0, (0.9, 0.9, 1), -90)
        lantern(b, -40, s * 250, 0, 2.4)
        d.light(*d.t.offset(1775, 0, 180, -30, s * 250), 150, 40, 800, WARM)
    # The two halves of the arch share one pivot line, 105 apart.
    # 아치의 두 반쪽은 105 떨어진 같은 피벗 선을 쓴다.
    b.pivot(PORTAL, -130, 0, 125, (0.75, 0.75, 0.75))
    b.pivot(PORTAL, -209, 0, 125, (0.75, 0.75, 0.75), 180)
    b.part(DOOR, -160, 0, 0, (3.9, 1, 4.36), 90)
    b.part(ROSETTE, -128, 0, 505, (0.8, 1, 0.74), -90)
    vault(b, -125, 0, 660, 300, 800, 160)
    b.part(CARPETS[0], 130, 0, 0.3, angle=90)
    return b.actors


def parquet(d):
    # The pack models every plank, so one piece repeats on the plank grid: four chevrons across and 44 planks along.
    # 팩이 널을 하나씩 모델링했으므로 한 조각을 널 격자에 맞춰 반복한다. 가로는 갈매기 무늬 4개, 세로는 널 44장이다.
    for i in range(-5, 5):
        for j in range(-5, 6):
            x, y = 100 + i * 466.4, j * 568.9
            if x + abs(y) > 4510:
                continue
            # Overlapping neighbours sit on four heights so the same planks never fight for depth.
            # 겹치는 이웃 조각을 네 높이로 나눠 같은 널이 같은 깊이에서 깜박이지 않게 한다.
            d.place(PARQUET, x, y, 0, z=-2.25 + 0.25 * (i % 2) + 0.5 * (j % 2), folder="Masonry")


def ring(number):
    return f"{PROPS}/CenterRing/CenterRing{number}/SM_CenterRing{number}"


def orrery(d):
    # The celestial floor keeps the pack's assembly around one centre, pressed flat so the battlefield grid stays on top.
    # 천구 바닥은 한 중심을 공유하는 팩의 조립을 따르되 납작하게 눌러 전투 격자가 그 위에 보이게 한다.
    b = pieces.Builder(d, (0, 0, 0), "Orrery")
    wide, flat, base = 1.2, 0.07, 0.35
    for number in (1, 2, 3, 5, 6, 7, 8, 14):
        for turn in (0, 90, 180, -90):
            b.pivot(ring(number), 0, 0, base, (wide, wide, flat), turn)
    for number, squash, lift in ((4, 1, 0), (9, 1, 0), (10, 0.469, 2), (11, 1, 0), (12, 1, 0), (13, 1, 0)):
        b.pivot(ring(number), 0, 0, base + lift * flat, (wide, wide, flat * squash))
    for number, x, y, turn, size, lift in ((23, -125, 0, 90, 1.1, 0), (24, 136, -72, 140, 1, 3), (25, 2, 156, 130, 1, 4)):
        b.pivot(ring(number), x * wide, y * wide, base + lift * flat, (wide * size, wide * size, flat * size), turn)
    for x, y, numbers in ((-204, -55, (15, 16, 17)), (191, -83, (19, 18, 20)), (35, 196, (22, 21, 26, 27))):
        for number in numbers:
            b.pivot(ring(number), x * wide, y * wide, base + 19 * flat, (wide, wide, flat))
    d.place("Seal" + d.key, 0, 0, 0, 1.6, 2, "Inlay")
    # A marble baldachin shelters the floating crystal, the tower's celestial globe.
    # 대리석 닫집 아래에 탑의 천구의인 수정이 떠 있다.
    for sx in (-1, 1):
        for sy in (-1, 1):
            d.place(COLUMN, sx * 253, sy * 257, 0, z=1, folder="Baldachin")
    for path in VAULTS:
        d.place(path, 0, 0, 0, stretch=(1.15, 1.15, 1), z=723, folder="Baldachin")
    pieces.structure(d, CRYSTAL, 0, 0, 0, 1, 4, "Baldachin")


def run(d, start, end, tall, tiers, skip=()):
    # Dress one straight wall with the hall on its left. Skipped bays keep the wall but leave the gallery open.
    # 홀을 왼쪽에 둔 곧은 벽 한 구간을 꾸민다. skip에 든 칸은 벽만 두고 회랑을 비운다.
    (x0, y0), (x1, y1) = start, end
    length = hypot(x1 - x0, y1 - y0)
    ux, uy = (x1 - x0) / length, (y1 - y0) / length
    along = degrees(atan2(uy, ux))
    panels = ceil(length / 970)
    for i in range(panels):
        t = (i + 0.5) * length / panels
        d.place(SHELL, x0 + ux * t + uy * 37, y0 + uy * t - ux * 37, along, stretch=(length / panels / 968, 1, tall), z=-2, folder="Hall")
    count = round(length / 388)
    bay = length / count
    for i in range(count + 1):
        b = pieces.Builder(d, (x0 + ux * i * bay, y0 + uy * i * bay, along + 90), "Hall")
        # The next run starts where this one ends, so only the far end gets the corner post.
        # 다음 구간이 이 구간의 끝에서 시작하므로 모서리 기둥은 끝점에만 세운다.
        if i == count or i and i % 2 == 0:
            b.part(POST, 50, 0, 0, (0.8, 0.8, tall))
        elif i:
            b.pivot(SCONCE[0], 82, 0, 300, (2.2, 2.2, 2.2), -90)
            b.pivot(SCONCE[1], 82, 0, 300, (2.2, 2.2, 2.2), -90)
            for tier in range(3):
                d.light(*d.t.offset(*b.location, 220, 0), tier * TIER + 300, 40 - 6 * tier, 760, WARM)
    for i in range(count):
        b = pieces.Builder(d, (x0 + ux * (i + 0.5) * bay, y0 + uy * (i + 0.5) * bay, along + 90), "Hall")
        for tier in range(tiers):
            floor = tier * TIER
            b.part(PANEL, 20, 0, floor, (1, bay / 386, TIER / 366))
            bookcase(b, 58, 0, floor + 105, (1, (bay - 26) / 376, 1.36))
            if tier and i not in skip:
                # The straight gallery board is 1058 long, laid along the wall.
                # 끝이 곧은 회랑 널판은 길이가 1058이며 벽을 따라 놓는다.
                b.part(DECK, 150, 0, floor - 4, (1.03, bay / 1058, 1))
                b.part(BEAM, 292, 0, floor - 30, (0.6, bay / 945, 1))
                # The pack's level baluster set is 162 long and 90 tall, and its handrail piece 198 long.
                # 팩의 수평 난간동자 묶음은 길이 162·높이 90이고 손잡이 조각은 길이 198이다.
                for s in (-1, 1):
                    b.part(BALUSTERS, 292, s * bay / 4, floor, (1.2, bay / 324, 1.25))
                b.part(HANDRAIL, 292, 0, floor + 111, (bay / 198, 1.2, 1.2), 90)


def staircase(d):
    # The pack's two flights climb the back wall to the first gallery, between the two shops on the right.
    # 팩의 두 단 계단이 오른쪽 두 상점 사이에서 뒷벽을 타고 첫 회랑으로 오른다.
    b = pieces.Builder(d, (2050, 1510, 180), "Hall")
    b.pivot(STAIRS[0], 419, 0, 117, angle=90)
    b.pivot(LANDING, 152, 0, 230, angle=90)
    b.pivot(STAIRS[1], 168, -270, 348, angle=90)
    lantern(b, 560, -150, 0, 2.2)
    d.light(*d.t.offset(*b.location, 420, -150), 260, 30, 640, WARM)


def study(d):
    for s in (-1, 1):
        # A reading island lies between the shop rows on each side.
        # 양쪽 상점 줄 사이에 열람 공간을 둔다.
        b = pieces.Builder(d, (90, s * 1530, 180), "Study")
        b.part(CARPETS[2], 0, 0, 0.4, (2.2, 2.2, 1), 45)
        b.part(DESK, 60, 0, 0, (1.5, 1.5, 1.5), 90)
        b.part(GLOBE, 60, -60, 132, (2.6, 2.6, 2.6))
        lantern(b, 60, 70, 132, 1.3)
        b.part(LECTERN, -120, 110, 0, (1.4, 1.4, 1.4), 200)
        b.part(DESK, -40, -190, 0, (1.3, 1.3, 1.3), 20)
        b.actors.append(pieces.structure(d, BREW, 90 - 150, s * 1530 - 170, 0, 1.8, 0, "Study"))
        d.light(90, s * 1530, 190, 46, 760, WARM)
        # Carpets lead along the outer aisle toward the wall of books.
        # 바깥 통로를 따라 서가 벽 쪽으로 카펫이 이어진다.
        for i, x in enumerate((-1450, -150, 1500)):
            d.place(CARPETS[i % 2], x, s * 2480, 90, stretch=(1.3, 1.3, 1), z=0.3, folder="Study")
    for i, x in enumerate((-1500, -1150, 1130, 1450)):
        d.place(CARPETS[i % 2], x, 0, 90, stretch=(1.2, 1.0, 1), z=0.3, folder="Study")


def compose(d):
    d.t.ground(L.ground_instance("MI_MageTowerVoid", pieces.SURFACES + "Grass_Near_01_BC", (0.03, 0.03, 0.045), 900, 0.9, 0.95), 60000, -220)
    parquet(d)
    orrery(d)
    for i, (tall, tiers) in enumerate(RUNS):
        # The gate takes the middle of the back wall and the staircase its right end.
        # 뒷벽 가운데는 출구가, 오른쪽 끝은 계단이 차지한다.
        run(d, CORNERS[i], CORNERS[i + 1], tall, tiers, (4, 5, 8, 9) if i == 2 else ())
    staircase(d)
    study(d)
