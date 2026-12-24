from math import cos, hypot, sin, tau

import unreal

import BazaarOasis as oasis
import FrostHold as frost
import TownSetPieces as pieces
import TownThemeLib as L

PACK = "/Game/PolyPixel/MedievalDocks/Models/"
HOUSE = PACK + "Houses/"
WALL = HOUSE + "Wall_"
QUAY = PACK + "Foundation_"
POST = PACK + "Dock_Pillar_VarB_mdl"
DECK = [PACK + "Dock_B_VarA_mdl", PACK + "Dock_B_VarC_mdl"]
SHIP = PACK + "Boat_large_mdl"
SKIFF = PACK + "Boat_Small_mdl"
TOWER = PACK + "Lighthouse_mdl"
BARREL = PACK + "Barrel_mdl"
THATCHED = "/Game/PolyPixel/MedievalDocks/Materials/INST_ThatchedRoof"
ROCKS = [PACK + name for name in ("Rock_Large_VarA_mdl", "Rock_Large_VarB_mdl", "Rock_large_VarC_mdl")]
STONES = [PACK + "Rock_medium_VarB_mdl", PACK + "Rock_medium_VarC_mdl"]
PINES = ["/Game/NaturePackage/Meshes/flora/Conifer1", frost.PINES[1]]
LAMP = oasis.PROP + "Lamp_01a"

# Pale northern morning over cold water, with enough sun to separate stone, thatch and planks.
# 차가운 바다 위의 옅은 북쪽 아침 햇빛으로 돌·초가·널빤지가 구분되게 한다.
LOOK = {"sky": (7.4, (255, 236, 210), (0.50, 0.62, 0.70), -40, -58), "exposure": 0.52, "saturation": 1.0}
OVERVIEW = ((-4780, 0, 4380), (143, 0, 273), 54)
COUNTER = (PACK + "Table_mdl", 244)
CRATES = [BARREL, PACK + "Crate_mdl", PACK + "CrabTrap_mdl"]
SHOP_LIGHTS = ((548, 62, 196, 34, 412, (255, 196, 134)), (300, -150, 236, 16, 420, (255, 224, 188)))
SEA = -170

# Wall build, wall height, thatch and awning dye of each slot; the last entry is the inn.
# 슬롯마다 벽 구조·벽 높이·초가지붕·차양 색을 정하며 마지막은 여관이다.
FRONTS = (("Stone", 352, "D", "01b"), ("WoodHigh", 336, "E", "02a"), ("Stone", 366, "A", "01c"), ("WoodHigh", 350, "D", "01e"), ("WoodLow", 344, "E", "02b"), ("Stone", 340, "D", "01c"), ("WoodHigh", 360, "A", "01b"), ("Stone", 356, "D", "01a"))
# Thatch mesh, size and turn that point its ridge along the front.
# 용마루가 정면과 나란하도록 고른 초가지붕 메시와 크기, 회전이다.
THATCH = {"D": ("House_D_VarA_Roof_mdl", 1186, 1752, 0), "E": ("House_E_VarB_Roof_mdl", 1316, 1351, 0), "A": ("House_A_VarA_Roof_mdl", 1223, 910, 90)}
RISE = 258


def thatch():
    # Weathered straw in place of the pack's saturated orange.
    # 팩의 진한 주황색 대신 비바람에 바랜 짚 색을 쓴다.
    values = {"Base Color Tint": (0.50, 0.49, 0.43, 0), "Sub Surface Tint": (0.42, 0.34, 0.24, 0)}
    return {"INST_ThatchedRoof": L.tint_instance("MI_HarborThatch", THATCHED, values, {"Desaturation": 0.4})}


def half(slot):
    return (303 if slot == 7 else 438, 304, (FRONTS[slot][1] + RISE - 44) / 2)


def facade(d, slot, location, group):
    build, height, roof, dye = FRONTS[slot]
    b = pieces.Builder(d, location, group, {**thatch(), "INST_MarketCover_Cloth": L.require(unreal.load_asset(oasis.CLOTH + dye), dye)})
    inn = slot == 7
    depth, width = (172 if inn else 208), 256
    kind = WALL + build + "_"
    tail = "_Main_mdl" if build == "Stone" else "_mdl"
    tall = (height + 14) / 313
    for i, part in enumerate(("Window", "Door", "Window")):
        b.pivot(kind + part + tail, depth - 14, -width + (i + 1) * width * 2 / 3, -4, (1, width / 450, tall), 0)
    for s in (-1, 1):
        b.pivot(kind + "Window" + tail, -s * depth, s * (width - 14), -4, (1, depth / 150, tall), 90 * s)
        b.pivot(kind + "Wall" + tail, -depth + 14, -width * (s < 0), -4, (1, width / 300, tall), 180)
        for end in (-1, 1):
            b.part(POST, end * (depth - 6), s * (width - 6), -14, (1, 1, (height + 20) / 518))
    # The thatch overhangs every wall top; its ridge poles come with the mesh.
    # 초가지붕이 벽 위 이음새를 모두 덮으며 용마루 장대는 메시에 포함되어 있다.
    name, across, along, angle = THATCH[roof]
    cover = (2 * depth + 150, 2 * width + 130)
    stretch = (cover[0] / across, cover[1] / along) if not angle else (cover[1] / across, cover[0] / along)
    mesh = L.require(unreal.load_asset(HOUSE + name), name).get_bounding_box()
    b.part(HOUSE + name, 0, 0, height - 44, (*stretch, RISE / (mesh.max.z - mesh.min.z)), angle)
    if inn:
        b.actors.append(d.place("SignInn", *d.t.offset(*location, 251, 218), location[2] - 11, 1.12, -10, group, label=d.key + "_Inn_Sign"))
        b.part(PACK + "TrestleBench", 236, -196, -10, (1, 0.9, 1))
        b.part(LAMP, depth + 40, -104, 236, (1.2, 1.2, 1.2))
        return b.actors
    # A sailcloth awning covers the counter; nets, crates and barrels stay beside it.
    # 돛천 차양으로 계산대를 덮고 그물과 상자, 술통은 옆에 둔다.
    b.part(PACK + "MarketCover_mdl", 334, 0, -10, (0.98, 1.58, 1.33))
    for s in (-1, 1):
        name, tall = WARES[slot][s > 0]
        box = L.require(unreal.load_asset(PACK + name), name).get_bounding_box()
        size = tall / (box.max.z - box.min.z)
        b.part(PACK + name, depth + 60, s * 214, -10, (size, size, size), 28 * s)
    b.actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(*location, 66, 0), location[2], stretch=(0.86, 0.86, 0.86), z=34, folder=group))
    return b.actors


WARES = (
    (("workbench", 96), ("Barrel_Open_mdl", 104)), (("Crate_cloth_mdl", 118), ("Barrel_mdl", 106)), (("Lumber_VarA_mdl", 62), ("Crate_mdl", 98)), (("Barrel_mdl", 106), ("Crate_large_mdl", 104)),
    (("Barrel_Open_mdl", 104), ("Crate_mdl", 98)), (("Crate_cloth_mdl", 122), ("CrabTrap_mdl", 74)), (("CrabTrap_02_mdl", 74), ("Barrel_mdl", 106)),
)


def check_facade(building, slot):
    build = FRONTS[slot][0]
    pieces.check_parts(building, "Inn" if slot == 7 else L.SLOT_NAMES[slot], [WALL + build + "_Door" + ("_Main_mdl" if build == "Stone" else "_mdl")] + ([] if slot == 7 else [PACK + "MarketCover_mdl"]))


def fjord(x, y):
    # Steep walls close both sides of a deep inlet; a low shelf carries the fishing village.
    # 깊은 만의 양쪽을 가파른 절벽이 막고 낮은 대지 위에 어촌이 놓인다.
    wobble = 260 * sin(x / 1130) + 140 * sin(x / 430 + 1.1)
    wall = pieces.smooth(4650 + wobble, 7700 + wobble, abs(y)) if x > -2600 else pieces.smooth(4300, 7300, hypot(x + 2600, y))
    head = pieces.smooth(6900 + 300 * sin(y / 900), 8700, x) * pieces.smooth(900, 2600, abs(y + 900))
    ridge = 0.72 + 0.28 * abs(sin(x / 760 + 0.8 * sin(y / 910)))
    shelf = 1 - pieces.smooth(0.72, 1.12, hypot((x - 4050) / 2150, (y - 2750) / 2050) + 0.05 * sin(x / 210 + y / 260))
    land = -560 + max(wall, head) * 3300 * ridge + shelf * (540 + 210 * pieces.smooth(2700, 5600, x))
    return land + 24 * sin(x / 233 + y / 310) + 13 * sin(y / 127 - x / 173)


def rocky(x, y):
    steep = abs(fjord(x + 80, y) - fjord(x - 80, y)) + abs(fjord(x, y + 80) - fjord(x, y - 80))
    shore = 1 - pieces.smooth(20, 130, abs(fjord(x, y) - SEA))
    return max(pieces.smooth(70, 190, steep + 34 * sin(x / 151) * sin(y / 173)), 0.9 * shore)


def prepare():
    material = pieces.surface("MI_FjordLand", "Grass_Near_01", "Rock_Near_01", (0.40, 0.42, 0.33), (0.66, 0.70, 0.74))
    pieces.heightfield("FjordLand", fjord, rocky, material)


def gateway(d):
    # Stone piers carry a thatched timber gate that opens onto the long jetty.
    # 돌기둥 위에 초가를 얹은 목조 문이 긴 잔교로 이어진다.
    b = pieces.Builder(d, (1775, 0, 180), "Waygate", thatch())
    for s in (-1, 1):
        b.part(QUAY + "Pillar_mdl", 0, s * 330, -12, (1.1, 1.1, 1.08))
        b.part(POST, 74, s * 236, -12, (1, 1, 0.8))
        b.part(LAMP, 92, s * 330, 214, (1.6, 1.6, 1.6))
    b.part(WALL + "WoodHigh_HalfWall_mdl", 0, 0, 356, (2.4, 2.72, 0.62))
    b.part(HOUSE + THATCH["D"][0], 0, 0, 424, (0.36, 0.52, 0.36))
    return b.actors


def quay(d):
    b = pieces.Builder(d, (0, 0, 0), "Masonry")
    for i in range(7):
        for j in range(14):
            d.place(QUAY + "Floor_mdl", -1200 + 400 * i, -2600 + 400 * j, 90 * ((i * 3 + j) % 4), stretch=(1.002, 1.002, 1), z=-10, folder="Masonry")
    edge, corner = QUAY + "Lower_Straight_mdl", QUAY + "Lower_OutterCorner_mdl"
    for i in range(7):
        b.pivot(edge, -1400 + 400 * i, 3200, -10)
        b.pivot(edge, -1000 + 400 * i, -3200, -10, angle=180)
    for j in range(14):
        b.pivot(edge, 1800, -2400 + 400 * j, -10, angle=-90)
    for x, y, angle in ((1400, 3200, 0), (1800, -2800, -90)):
        b.pivot(corner, x, y, -10, angle=angle)
    # Plank decks step down to the water on the camera side.
    # 카메라 쪽은 널빤지 부두가 물가로 내려간다.
    for j in range(16):
        for i, x in enumerate((-1596, -1998)):
            b.pivot(DECK[i], x, -3200 + 400 * j, -8 - 34 * i, angle=90)


def pier(d):
    b = pieces.Builder(d, (0, 0, 0), "Pier")
    for i in range(7):
        b.pivot(DECK[0], 1850 + 440 * i, 0, -40, (1.1, 1.25, 1))
    for i in range(3):
        b.pivot(DECK[i % 2], 4500, 250 + 400 * i, -40, (1.1, 1, 1), 90)
        b.pivot(DECK[i % 2], 4500, -250 - 400 * i, -40, (1.1, 1, 1), -90)
    for x, y, yaw, scale in ((2500, -560, 8, 0.8), (3250, 540, 188, 0.86), (2320, 3560, 80, 0.8), (-2520, -1500, 96, 0.62), (-2560, 1750, 84, 0.62)):
        d.place(SKIFF, x, y, yaw, scale, z=SEA - 126 * scale + 66, folder="Boats")
    for x, y, yaw, scale, path in ((3420, -1620, 200, 0.96, SHIP), (5350, -760, 158, 0.92, PACK + "Boat_large_B_mdl"), (600, -4150, 176, 0.86, SHIP), (900, 4250, 4, 0.82, PACK + "Boat_large_B_mdl")):
        d.place(path, x, y, yaw, scale, z=SEA - 150 * scale, folder="Boats")


def goods(d):
    rng = d.rng
    for s in (-1, 1):
        for name, x, y, yaw, tall in (
            ("Crane_mdl", 1380, 2700, 74, 420), ("Food_stand_mdl", 80, 1520, 180, 96), ("Market_crate_fish_mdl", 40, 1880, 90, 16), ("Market_crate_oyster_mdl", 118, 1880, 90, 16), ("CrabTrap_mdl", 40, 2060, 20, 74), ("CrabTrap_02_mdl", 150, 2090, 65, 74),
            ("CrabTrap_mdl", 92, 2076, 41, 74), ("Lumber_VarA_mdl", 130, 2420, 0, 70), ("Crate_cloth_mdl", -1290, 2560, 14, 150), ("Crate_large_mdl", -1290, 2720, 40, 112), ("Barrel_mdl", -1160, 2700, 0, 110), ("Barrel_mdl", -1090, 2640, 0, 110),
            ("Barrel_mdl", 40, 2640, 0, 110), ("Barrel_Open_mdl", 130, 2690, 0, 110), ("Crate_mdl", -1330, 700, 22, 104), ("Barrel_mdl", -1340, 830, 0, 110),
        ):
            d.place(PACK + name, x, s * y, yaw * s, height=tall, z=-10, folder="Cargo")
        for i, (x, y) in enumerate(((-1250, 1390), (190, 2860), (1560, 760), (-1430, 2360), (1500, 2380))):
            d.place(PACK + f"RopePile_{'ABC'[i % 3]}_mdl", x, s * y, 50 * i, 1.2, z=-9, folder="Cargo")
        for x, y in ((760, 470), (-430, 770), (-1330, 500), (1560, 560)):
            d.place(POST, x, s * y, 0, stretch=(0.8, 0.8, 0.46), z=-12, folder="Lamps")
            d.place(LAMP, x, s * y, 0, 1.4, z=226, folder="Lamps")
            d.light(x, s * y, 262, 22, 560)
        for i in range(5):
            d.place(PACK + "Wood_Fence_B_mdl", 1740, s * (720 + 480 * i), 90, 1.05, z=-10, folder="Rails")
        for i in range(6):
            d.place(PACK + "Wood_Fence_B_mdl", 1240 - 480 * i, s * 3130, 0, 1.05, z=-10, folder="Rails")
        for i in range(7):
            x, y = rng.randint(-1900, 1900), s * rng.randint(3400, 3700)
            d.place(STONES[i % 2], x, y, rng.randrange(360), size=rng.randint(260, 420), z=SEA - 120, folder="Shore")


def dwelling(d, plan, x, y, yaw, scale, floors=1, folder="Village"):
    # Pack walls and thatch share one pivot, so a whole house needs only a storey offset.
    # 팩의 벽과 초가지붕은 피벗이 같아 층 높이만 더하면 집 한 채가 된다.
    b = pieces.Builder(d, (x, y, yaw), folder, thatch())
    name = HOUSE + "House_" + plan
    b.pivot(name + "_Main_mdl", 0, 0, fjord(x, y) - 30, (scale, scale, scale))
    if floors == 2:
        b.pivot(name + "_Mid_mdl", 0, 0, fjord(x, y) - 30 + 310 * scale, (scale, scale, scale))
    b.pivot(name + "_Roof_mdl", 0, 0, fjord(x, y) - 30 + 310 * scale * floors, (scale, scale, scale))


def village(d):
    rng = d.rng
    homes = (("A_VarA", 3380, 1400, 188, 0.58, 1), ("D_VarB", 3420, 2480, 172, 0.56, 1), ("E_VarB", 3150, 3500, 200, 0.6, 1), ("F_VarB", 4650, 1650, 180, 0.8, 1), ("C_VarB", 4750, 3050, 165, 0.78, 2), ("B_VarB", 4500, 4350, 195, 0.8, 1), ("G_VarB", 5750, 2450, 178, 0.84, 1), ("E_VarA", 5700, 3850, 190, 0.86, 2))
    for plan, x, y, yaw, scale, floors in homes:
        dwelling(d, plan, x, y, yaw, scale, floors)
    # The lighthouse stands on a skerry across the channel.
    # 등대는 수로 건너편 바위섬에 선다.
    for i in range(9):
        a = i * tau / 9
        d.place(ROCKS[i % 3], 5150 + 560 * cos(a), -2650 + 560 * sin(a), i * 53, 0.92, z=SEA - 260, folder="Skerry")
    d.place(ROCKS[2], 5150, -2650, 0, 1.35, z=SEA - 480, folder="Skerry")
    d.place(TOWER, 5150, -2650, 150, 0.86, z=70, folder="Skerry", swap=thatch())
    d.light(5150, -2650, 2010, 90, 1300, (255, 214, 150))
    for i in range(150):
        s = -1 if i % 2 else 1
        x, y = rng.randint(-2600, 7600), s * rng.randint(4300, 7000)
        ground = fjord(x, y)
        if ground < SEA + 70 or any(hypot(x - h[1], y - h[2]) < 900 for h in homes):
            continue
        d.place(PINES[0], x, y, rng.randrange(360), height=rng.randint(520, 980), z=ground - 30, folder="Pines")
    for i in range(46):
        a = rng.uniform(0, tau)
        x, y = 4050 + 2050 * cos(a), 2750 + 1980 * sin(a)
        ground = fjord(x, y)
        if x < 2250 and y < 3600:
            continue
        d.place(rng.choice(STONES), x, y, rng.randrange(360), size=rng.randint(220, 480), z=ground - 60, folder="Shore")
        if ground > SEA + 40 and i % 3 == 0:
            d.place(PINES[0], x, y, rng.randrange(360), height=rng.randint(420, 700), z=ground - 30, folder="Pines")


def horizon():
    # Swap only the painted meshes of the authored horizon; adjusted pack meshes survive a rebake.
    # 원경에 배치된 채색 메시만 바꾸고 이미 팩 메시로 바꾼 배치는 다시 구워도 보존한다.
    for actor in L.ACTORS.get_all_level_actors():
        folder = str(actor.get_folder_path())
        if folder not in ("Horizon/District", "Horizon/Islands", "Horizon/Grove") or not isinstance(actor, unreal.StaticMeshActor):
            continue
        source = actor.static_mesh_component.static_mesh.get_path_name()
        if source.startswith(("/Game/PolyPixel", "/Game/NaturePackage")):
            continue
        number = int(actor.get_actor_label().rsplit("_", 1)[1])
        point = actor.get_actor_location()
        name = source.rsplit(".", 1)[1]
        ground = fjord(point.x, point.y)
        if name == "SM_Sail":
            pieces.restyle(actor, SHIP, 2050, point.x, point.y, SEA - 150)
        elif name == "SM_Inn":
            pieces.restyle(actor, TOWER, 1500, point.x, point.y, max(ground, 120))
        elif name.startswith("SM_Pine"):
            pieces.restyle(actor, PINES[0], 520 + number * 97 % 300, point.x, point.y, max(ground - 30, 60))
        elif folder == "Horizon/Islands":
            pieces.restyle(actor, ROCKS[2], 860, point.x, point.y, max(ground, SEA) - 560)
        else:
            pieces.restyle(actor, ROCKS[number % 3], 260 + number * 53 % 220, point.x, point.y, max(ground, SEA) - 150)


def compose(d):
    d.t.ground(L.ground_instance("MI_FjordHorizon", pieces.SURFACES + "Rock_Near_01_BC", (0.42, 0.50, 0.56), 900, 0.82, 0.95), 60000, -900)
    d.place("FjordLand", 0, 0, 0, folder="Ground")
    water = L.tint_instance("MI_FjordWater", oasis.LAKE_SURFACE, {"Water_MainColor": (0.006, 0.045, 0.062, 1), "Water_ShoreColor": (0.035, 0.13, 0.14, 1)}, {"Water_Metallic": 0.3, "Water_Roughness": 0.08})
    d.place(oasis.NATURE + "Water/SM_Water_Plane_01", 0, 0, 0, size=17500, z=SEA, folder="Sea", shadow=False).static_mesh_component.set_material(0, water)
    quay(d)
    d.place("Seal" + d.key, 0, 0, 0, 2.6, -7.5, "Inlay")
    pier(d)
    goods(d)
    village(d)
    horizon()
