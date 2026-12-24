import random
from itertools import pairwise
from math import cos, hypot, sin, tau

import BakeFormFrameEquipment as importer
import TownArchitecture as kit
import TownCraft as craft
import TownDistricts as districts
import TownThemeLib as L
import unreal

FOLDER = "/Game/User_JeHoon/Town/Architecture"
FLORA = "/Game/NaturePackage/Meshes/flora/"
BARK = "/Game/NaturePackage/Materials/flora/tree_bark"
VILLAGE = "/Game/MedievalVillage/Meshes/"
PARTS = VILLAGE + "Structure_Components/SM_"
FLOOR = VILLAGE + "Structure/SM_Floor_2mx2m_001"
STONES = [VILLAGE + f"Props/SM_Decorative_Stone_00{i}" for i in range(1, 4)]
WALL = PARTS + "wall_3mx3m_001"
ROOF = PARTS + "Roof_M_001"
EAVES = (395, 314, 365, 346, 391, 325, 303, 343)
RIDGE = (212, 154, 213, 175, 248, 185, 156, 222)
LOOK = {"sky": (6.6, (255, 225, 172), (0.38, 0.53, 0.49), -57, 39), "exposure": 0.55, "fog_density": 0.31, "fog_falloff": 0.031, "fog_start": 9100}
OVERVIEW = ((-6180, 0, 2750), (0, 0, 1118), 55)
COUNTER = ("/Game/User_JeHoon/Town/Architecture/SM_Counter", 258)
CRATES = [L.DUNGEON + "/container/SM_PROP_barrel_dungeon_02", L.DUNGEON + "/container/SM_PROP_crate_dungeon_01"]
SHOP_LIGHTS = ((554, 61, 190, 23, 475, (255, 228, 201)), (465, -162, 209, 13, 392, (174, 219, 247)))


def half(slot):
    return (303 if slot == 7 else 438, 315, (EAVES[slot] + RIDGE[slot]) / 2)


def roof_tiles(slot):
    if slot in (0, 5, 7):
        return None
    folder = "/Game/User_JeHoon/MedievalVillage/Materials/Tileable"
    moss = slot in (1, 4)
    name = "MI_WorldTreeMoss" if moss else "MI_WorldTreeSlate"
    if L.ASSETS.does_asset_exist(folder + "/" + name):
        return unreal.load_asset(folder + "/" + name)
    parent = unreal.load_asset(ROOF).static_materials[0].material_interface
    instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    instance.set_editor_property("parent", parent)
    for key, tint in (("C1", (0.28, 0.8, 0.39) if moss else (0.26, 0.53, 0.95)), ("C2", (0.35, 0.79, 0.41) if moss else (0.36, 0.61, 0.93))):
        L.require(L.MEL.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*tint, 1)), key)
    L.require(L.ASSETS.save_loaded_asset(instance), name)
    return instance


def facade(d, slot, location, group):
    actors = []
    height, rise = EAVES[slot], RIDGE[slot]
    width = (272, 230, 261, 282, 239, 237, 247, 272)[slot]
    depth = 170 if slot == 7 else 237
    x, y, yaw = location
    tiles = roof_tiles(slot)

    def part(name, forward, side, z, scale, angle=0):
        path = name if name.startswith("/") else PARTS + name
        actors.append(d.place(path, *d.t.offset(x, y, yaw, forward, side), yaw + angle, stretch=scale, z=z, folder=group))
        if path == ROOF and tiles:
            actors[-1].static_mesh_component.set_material(0, tiles)

    # Assemble around the existing merchant origin. Projected signs and counters stay in the click volume.
    # 기존 상인 기준점 주위에 조립하고 간판과 계산대는 선택 범위 안에 둔다.
    for s in (-1, 1):
        part(WALL, s * depth, 0, -13, (width / 150, 1, (height + 16) / 300), 90 * s)
        part(WALL, 0, s * width, -13, (depth / 150, 1, (height + 16) / 300), 90 + s * 90)
        for end in (-1, 1):
            part("Pole_001", s * depth, end * width, -14, (1.32, 1.32, (height + 25) / 100))
        part("Window_003", depth + 16, s * width * 0.62, 95, (1.1, 1.52, 1.6))
        part("Fence_H_01", depth + 12, s * width * 0.53, 62, (width / 206, 2.1, 1), 90)
        for bay in (-1, 0, 1):
            part(ROOF, bay * (depth + 43) * 2 / 3, s * (width + 31) / 2, height - 24, ((width + 39) / 206, (depth + 44) / 150, (rise + 25) / 111), -90 * s)
        part("Fence_H_01", 0, s * (width + 24), height - 26, ((depth + 46) / 100, 4, 1.25))
    part("Door_Exterior_Frame_001", depth + 14, 0, -21, (1.15, 1.18, 1.14))
    part("Door_Exterior_001_new", depth + 15, 0, -10, (1, 1.18, 1.14))
    part("Fence_H_01", 0, 0, height + rise - 18, ((depth + 46) / 100, 5, 1.15))
    part("Fence_H_01", depth + 18, 0, height - 43, (width / 94, 3, 1.33), 90)
    actors.append(d.place("WorldTreeGable", x, y, yaw, stretch=(depth / 200, width / 250, rise / 200), z=height - 20, folder=group))
    if slot in (0, 2, 4, 7):
        part("Chimney_Inclined_001", -88, (1 if slot in (0, 7) else -1) * 132, height + rise * 0.26, (1.48, 1.32, 3.6))
    for i in range(12):
        side = (1 if slot % 3 else -1) * (width - 19 * i)
        pos = d.t.offset(x, y, yaw, depth + 7 - 29 * i, side)
        species = ("bush03", "moss01", "bush01", "moss03")[(i + slot) % 4]
        d.place(FLORA + species, *pos, yaw + 43 * i, height=127 - 5 * i, z=height + rise * (1 - abs(side) / width) - 28, folder="RoofGardens")
    if slot in (0, 3, 4, 7):
        for i in range(5):
            pos = d.t.offset(x, y, yaw, depth + 41, (width - 28 + i * 7) * (1 if slot != 3 else -1))
            d.place(FLORA + "moss02", *pos, yaw + 88 * i, height=124 - i * 9, z=height - 71 - 38 * i, folder="RoofGardens")
    if slot != 7:
        cloth = ("Wine", "Sea", "Indigo", "Copper", "Moss", "Copper", "Sea")[slot]
        actors.append(d.place("Awning" + cloth, x, y, yaw, stretch=(1, 0.81, 1), z=-10, folder=group))
        actors.append(d.place("Sign" + L.SLOT_NAMES[slot], *d.t.offset(x, y, yaw, 66, 0), yaw, stretch=(0.86, 0.86, 0.86), z=32, folder=group))
    else:
        actors.append(d.place("SignInn", *d.t.offset(x, y, yaw, 251, 218), yaw - 11, 1.12, -10, group, label="WorldTree_Inn_Sign"))
        actors.append(d.place("Beacon", *d.t.offset(x, y, yaw, 251, -234), yaw, 0.73, -11, group))
    return actors


def check_facade(building, slot):
    paths = [a.static_mesh_component.static_mesh.get_path_name().split(".")[0] for a in building.get_editor_property("highlight_actors") if isinstance(a, unreal.StaticMeshActor)]
    sign = "Inn" if slot == 7 else L.SLOT_NAMES[slot]
    L.require(paths.count(WALL) == 4 and paths.count(ROOF) == 6, building.get_actor_label())
    L.require(FOLDER + "/SM_Sign" + sign in paths, sign)


def path_distance(x, y):
    # Keep a winding main path, two market lanes and a clearing around the seal.
    # 굽은 중앙 길, 두 상점 골목과 문장 주위의 공터를 확보한다.
    spine = abs(y - 87 * sin(x / 385)) - 214
    lanes = max(abs(y) - 2120, min(abs(x - 568 - 76 * sin(y / 353)), abs(x + 1320 + 86 * cos(y / 398))) - 202)
    edge = min(spine, lanes, hypot(x, y) - 665)
    return edge + 41 * sin(x / 92 + y / 93) + 24 * cos(x / 36 - y / 54) + 17 * sin(y / 21)


def clearing():
    # Reuse the mesh's red channel as a soft soil mask. The outer skirt sinks into the distant meadow.
    # 메시의 빨간 채널로 흙길을 부드럽게 섞고 외곽은 멀리 있는 초원 아래로 내린다.
    radius = 92
    stride = radius * 2 + 1
    for i in range(-radius, radius + 1):
        for j in range(-radius, radius + 1):
            x, y = 40 * i, 40 * j
            blend = min(1, max(0, 0.52 - path_distance(x, y) / 168))
            z = -10 - max(0, max(abs(i), abs(j)) - 79) ** 2
            k = len(kit.VERTS)
            kit.VERTS.append((x / 100, z / 100, y / 100, 0, 1, 0, x / 452, y / 452, blend, 0, 0, 1, 0, 1))
            if i > -radius and j > -radius:
                kit.INDICES.extend((k - stride - 1, k, k - 1, k - stride - 1, k - stride, k))


def soil_material(rebuild=False):
    name = "M_WorldTreeClearing"
    if L.ASSETS.does_asset_exist(L.MATERIAL_DIR + "/" + name):
        material = unreal.load_asset(L.MATERIAL_DIR + "/" + name)
        if not rebuild:
            return material
        L.MEL.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, L.MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mask = L.MEL.create_material_expression(material, unreal.MaterialExpressionVertexColor, -540, 500)
    for row, prop in enumerate((unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_NORMAL)):
        mix = L.MEL.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -260, 530 * row)
        L.require(L.MEL.connect_material_expressions(mask, "R", mix, "Alpha"), name)
        for index, texture in enumerate(("Ground01", "Ground03")):
            sample = L.MEL.create_material_expression(material, unreal.MaterialExpressionTextureSample, -850, 540 * row + 255 * index)
            path = "/Game/NaturePackage/Textures/ground/" + texture + ("_N" if row else "_D")
            sample.set_editor_property("texture", L.require(unreal.load_asset(path), path))
            if row:
                sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            if not row and not index:
                tint = L.MEL.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -840, -180)
                tint.set_editor_property("constant", unreal.LinearColor(0.33, 0.74, 0.38, 1))
                green = L.MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -529, -98)
                L.require(L.MEL.connect_material_expressions(sample, "RGB", green, "A"), path)
                L.require(L.MEL.connect_material_expressions(tint, "", green, "B"), path)
                L.require(L.MEL.connect_material_expressions(green, "", mix, "A"), path)
            else:
                L.require(L.MEL.connect_material_expressions(sample, "RGB", mix, "AB"[index]), path)
        L.require(L.MEL.connect_material_property(mix, "", prop), name)
    L.MEL.recompile_material(material)
    L.require(L.ASSETS.save_loaded_asset(material), name)
    return material


def trunk():
    # Sweep a fluted trunk and twisting buttresses around the opening facing the camera.
    # 카메라 쪽 출구를 감싸도록 세로 골이 있는 줄기와 비틀린 판근을 만든다.
    rings = []
    for z, r in [(-170, 852), (85, 774), (360, 571), (702, 471), (1030, 424), (1290, 463), (1590, 390), (1930, 239), (2200, 93)]:
        ring = []
        for j in range(96):
            a = tau * j / 96
            radius = r * (1 + 0.089 * sin(11 * a + z / 353) + 0.056 * cos(6 * a - z / 540) + 0.022 * sin(31 * a))
            ring.append((radius * cos(a) + 98 * sin(z / 333), radius * sin(a) + 71 * sin(z / 240), z))
        rings.append(ring)
    for lower, upper in pairwise(rings):
        kit.connect(lower, upper, "oak")
    for i in range(15):
        a = (i + 0.5) * tau / 15
        if abs(a - tau / 2) < 0.34:
            continue
        rings = []
        for j in range(24):
            t = j / 23
            angle = a + 0.2 * sin(5 * t + i) + 0.22 * t
            length = 236 + t ** 1.6 * (1380 + 489 * sin(8 * a))
            z = (1190 + 220 * cos(a * 7)) * (1 - t) ** 2 + 64 * sin(t * 10 + i) - 54
            width = 186 * (1 - t ** 2) + 13
            ring = []
            for k in range(20):
                u = tau * k / 20
                r = width * (1 + 0.13 * sin(5 * u + 8 * t + i))
                along = length + r * cos(u) * cos(1.57 * t)
                side = r * sin(u)
                ring.append((along * cos(angle) - side * sin(angle), along * sin(angle) + side * cos(angle), z + r * cos(u) * sin(1.57 * t)))
            rings.append(ring)
        for lower, upper in pairwise(rings):
            kit.connect(upper, lower, "oak")


def limb(points, sign, phase):
    # Sweep tapering, ridged sections along a Catmull-Rom curve, from the trunk out to the twigs.
    # 줄기에서 잔가지까지 캣멀롬 곡선을 따라 골이 있는 단면을 점차 좁힌다.
    control = [points[0], *points, points[-1]]
    rings = []
    for i in range(len(points) - 1):
        for step in range(9):
            t = step / 9
            values = []
            for a, b, c, e in zip(*control[i:i + 4]):
                values.append(b + t * 0.5 * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a))))
            x, y, z, radius = values
            ring = []
            for j in range(24):
                angle = tau * j / 24
                r = radius * (1 + 0.12 * sin(6 * angle + phase + i + t) + 0.05 * cos(9 * angle - i - t))
                ring.append((x + r * sin(angle), sign * y, z + r * cos(angle)))
            rings.append(ring)
    for a, b in pairwise(rings[::sign]):
        kit.connect(a, b, "oak")
    kit.face(rings[-1][::sign], "oak")


def boughs():
    for s in (-1, 1):
        # Each lower bough passes through the three lantern cord ends, then splits under the crown.
        # 아래쪽 가지는 등줄 끝 세 곳을 지나 수관 아래에서 갈라진다.
        base = [(-102, 158, 838, 273), (-473, 553, 1051 + 61 * s, 213), (-829, 871, 1160 + 47 * s, 169)]
        hooks = [(-1136, 1222, 1220, 119), (-1244, 1458, 1392, 88), (-1352, 1714, 1568, 56)]
        limb(base + hooks + [(-935, 1850, 1735 + 49 * s, 33), (-852, 1950, 1939, 3)], s, 1)
        limb([base[1], (-513, 811, 1376, 154), (-532, 984, 1670 + 62 * s, 104), (-327, 1451, 1879, 62), (-80, 1716, 2192, 2)], s, 2)
        limb([hooks[0], (-903, 1510, 1240 + 41 * s, 73), (-685, 1765, 1351, 42), (-570, 1910, 1675, 2)], s, 3)
        limb([(-185, 30, 1210, 277), (-385, 303, 1537, 206), (-413, 489, 1709, 139), (-274, 748, 2018, 66), (-140, 978, 2225, 2)], s, 4)


def garlands():
    craft.pigments()
    rng = random.Random(587)
    for sign in (-1, 1):
        for branch in range(3):
            prev = None
            for j in range(37):
                t = j / 36
                pos = (-502 - branch * 108 + 129 * sin(t * 5), sign * (152 + t * (1070 + 236 * branch)), 1021 + branch * 175 - 391 * sin(t * 3.14) + 173 * t)
                if prev:
                    kit.rod("beam", prev, pos, 4, n=5)
                prev = pos
                if j % 3 == 1:
                    x, y, z = pos
                    drop = rng.uniform(44, 228)
                    kit.rod("brass", pos, (x, y, z - drop), 2, n=4)
                    craft.orb("light", x, y, z - drop, 13, 13, 30, 6)
        for i in range(112):
            size = rng.uniform(2, 7)
            craft.orb("amber", rng.uniform(-1580, -506), sign * rng.uniform(256, 1441), rng.uniform(80, 1090), size, size, size * 1.5, 4)


def gable():
    for s in (-1, 1):
        def panel(x):
            return [(x, -250, 0), (x, 250, 0), (x, 0, 200)]

        kit.solid(panel(200 * s - 10), panel(200 * s + 10), "plaster")
        kit.block("beam", 214 * s, 0, 8, 20, 534, 19)
        for i in range(-2, 3):
            h = 200 - 70 * abs(i)
            kit.block("oak", 214 * s, 86 * i, 0, 17, 17, h)
        for side in (-1, 1):
            kit.rod("beam", (214 * s, side * 277, -14), (214 * s, 0, 208), 15)
        craft.frame(228 * s, 0, 91, 44, 7, "brass")
        kit.rod("amber", (218 * s, 0, 91), (230 * s, 0, 91), 39, n=16)
        for a in range(3):
            y, z = 39 * cos(a * tau / 6), 39 * sin(a * tau / 6)
            kit.rod("beam", (232 * s, y, 91 + z), (232 * s, -y, 91 - z), 4)


def portal():
    # Set a luminous tree in the arch. Leave the original departure actor in charge of interaction.
    # 아치 안에 빛나는 나무를 새기고 상호작용은 기존 출발 액터에 맡긴다.
    craft.pigments()
    for j in range(-10, 11):
        top = 308 + (218 ** 2 - (j * 20) ** 2) ** 0.5
        kit.block("kelp" if j % 2 else "turquoise", 12, j * 20, 0, 32, 20, top)
    craft.frame(37, 0, 257, 153, 6, "honey", 48)
    kit.rod("light", (42, 0, 97), (42, 0, 348), 13, 5)
    for s in (-1, 1):
        for i in range(3):
            z = 192 + i * 48
            y = s * (99 - 19 * i)
            kit.rod("light", (42, 0, z), (42, y, z + 63), 7, 4)
            craft.jewel("honey", 42, y, z + 79, 12, 23)
            kit.rod("light", (42, 0, 141 + 17 * i), (42, y, 126 + 14 * i), 6, 2)
        kit.rod("honey", (63, s * 198, 0), (63, s * 198, 303), 6)
    craft.jewel("light", 42, 0, 369, 18, 33)


def gateway(d):
    return [districts.gateway(d), d.place("WorldTreePortal", 1775, 0, 180, 1.03, -11, "Waygate")]


def prepare():
    kit.WORK.mkdir(parents=True, exist_ok=True)
    alloy = unreal.load_asset(L.MATERIAL_DIR + "/MI_TownAlloy")
    bark = unreal.load_asset(BARK)
    models = (("Clearing", clearing, soil_material()), ("Roots", trunk, bark), ("Boughs", boughs, bark), ("Garlands", garlands, alloy), ("Gable", gable, alloy), ("Portal", portal, alloy))
    for suffix, generate, material in models:
        name = "WorldTree" + suffix
        if not L.ASSETS.does_asset_exist(FOLDER + "/SM_" + name):
            L.require(material, name)
            generate()
            kit.save(name)
            importer.import_mesh(name, material, False, FOLDER, kit.WORK)


def crown_materials():
    # Only the sacred tree uses the golden palette. Keep each leaf atlas and wind mask from its parent.
    # 세계수만 금빛으로 물들이고 잎별 원본 텍스처와 바람 마스크를 유지한다.
    folder = "/Game/User_JeHoon/NaturePackage/Materials/flora"
    result = {}
    for index in (1, 2):
        source = f"TreeBrunch{index}"
        name = f"MI_WorldTreeCrown{index}"
        path = folder + "/" + name
        if not L.ASSETS.does_asset_exist(path):
            parent = L.require(unreal.load_asset("/Game/NaturePackage/Materials/flora/" + source), source)
            instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            instance.set_editor_property("parent", parent)
            for key, value in (("diffuse color", (3.12, 1.76, 0.25)), ("SubColor", (0.48, 0.35, 0.12)), ("emissive", (0.16, 0.071, 0.008))):
                L.require(L.MEL.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value, 1)), key)
            L.require(L.MEL.set_material_instance_scalar_parameter_value(instance, "desaturation", 0.31), source)
            L.require(L.ASSETS.save_loaded_asset(instance), path)
        result[source] = L.require(unreal.load_asset(path), path)
    return result


def sacred_tree(d):
    swaps = crown_materials()

    def crown(species, x, y, z, scale, yaw, roll=0):
        d.t.mesh(FLORA + f"Tree0{species}", x, y, yaw=yaw, stretch=scale, z=z, ground=False, roll=roll, folder="SacredTree", swap=swaps)

    d.place("WorldTreeRoots", 2910, 0, -15, folder="SacredTree")
    d.place("WorldTreeBoughs", 2910, 0, 0, folder="SacredTree")
    d.place("WorldTreeGarlands", 2400, 0, 0, z=24, folder="SacredTree")
    crown(8, 2770, 0, 1015, (0.68, 0.99, 0.395), -25)
    crown(2, 2440, 36, 1350, (1.34, 1.86, 0.92), 57)
    crown(1, 2580, 786, 1470, (1.04, 1.44, 0.77), 221)
    crown(2, 2580, -853, 1350, (0.90, 1.25, 0.82), 127)
    d.light(1724, -280, 1350, 574, 1780, (255, 204, 122))
    d.light(1511, 0, 311, 64, 514, (98, 255, 221))
    for s in (-1, 1):
        crown(6 if s == 1 else 5, 2990, s * 410, 1395, (0.89, 0.89, 0.55), s * 7, s * 66)
        crown(2, 1680, s * 1390, 1380 + s * 67, (1.1, 1.39, 0.69), s * 9 + 17, s * 33)
        crown(1, 2100, s * 497, 1530 + s * 67, (1.07, 1.35, 0.62), 17 - s * 32, s * 36)
        crown(2, 2460, s * 808, 1570 + s * 67, (1.17, 1.48, 0.74), 17 - s * 20, s * 24)
        crown(2, 1900, s * 1230, 1410 + s * 67, (1.07, 1.36, 0.78), 17 - s * 19, s * 39)
        crown(1, 2240, s * 390, 1550 + s * 67, (1.27, 1.61, 0.83), 17 - s * 4, s * 2)
        d.light(1890, s * 457, 529, 225, 1126, (255, 177, 71))
        d.light(1910, s * 890, 1480, 154, 1282, (255, 192, 95))


def compose(d):
    rng = d.rng
    d.t.ground(unreal.load_asset(L.MATERIAL_DIR + "/MI_Meadow"), 50000, -97)
    d.place("WorldTreeClearing", 0, 0, 0, folder="Ground")
    d.place("PlazaWorldTree", 0, 0, 0, 0.48, -7, "Inlay")
    d.place("SealWorldTree", 0, 0, 0, 1.18, -5.85, "Inlay")
    sacred_tree(d)
    for s in (-1, 1):
        for i in range(10):
            x = -1324 + i * 556 + rng.randint(-135, 135)
            y = s * rng.randint(2970, 3660)
            species = rng.choice(("Tree01", "Tree02", "Tree03", "Tree05", "Tree07", "Conifer4"))
            height = rng.randint(698, 1120) if i < 3 else rng.randint(1455, 2610)
            d.place(FLORA + species, x, y + (s * 344 if species == "Tree07" else 0), rng.randrange(360), height=height, z=-95, folder="Canopy")
        for i in range(8):
            x, y = rng.randint(3800, 5600), s * rng.randint(251, 3970)
            d.place(FLORA + rng.choice(("Tree04", "Tree05", "Tree06", "Conifer1")), x, y, rng.randrange(360), height=rng.randint(1920, 3640) * 0.41, z=-143, folder="Canopy")
        for x, y in ((-1650, 304), (1252, 420)):
            d.place("Beacon", x, s * y, 0, 0.81, -14, "Lights")
            d.light(x, s * y, 163, 25, 379)
        for i in range(5):
            d.place(PARTS + "Fence_H_01", -2230 + 198 * i, s * 238, 0, z=80, folder="Bridge")
            d.place(PARTS + "Pole_001", -2330 + 198 * i, s * 238, 0, z=-11, folder="Bridge")
    for i in range(4):
        d.place(FLOOR, -2230 + 200 * i, 0, 0, stretch=(1, 2.42, 1), z=-23, folder="Bridge")
    # Broken stone courses guide the eye to the gate and the two rows of stalls.
    # 불규칙한 디딤돌 줄로 출구와 두 상점 골목을 연결한다.
    for i in range(-14, 16):
        x = i * 103
        if abs(x) < 515:
            continue
        for lane in (-1, 0, 1):
            y = lane * 105 + 60 * sin(x / 410) + rng.randint(-18, 18)
            d.place(rng.choice(STONES), x + rng.randint(-16, 16), y, rng.randrange(180), stretch=(1.15, 1.03, 0.55), z=-16, folder="Path")
    for s in (-1, 1):
        for i in range(14):
            y = s * (485 + i * 132)
            for x in (555 + 69 * sin(y / 353), -1344 + 82 * cos(y / 398)):
                d.place(rng.choice(STONES), x + rng.randint(-53, 53), y, rng.randrange(180), stretch=(1.42, 1.1, 0.57), z=-16, folder="Path")
        for i in range(29):
            x = rng.randint(-2010, 3040)
            y = s * rng.randint(2510, 2980)
            d.place(FLORA + rng.choice(("rock2", "rock3", "rock6", "bush01", "bush02")), x, y, rng.randrange(360), size=rng.randint(216, 519), z=-65, folder="Banks")
        for x, y in ((-1784, 688), (-1655, 1571), (-661, 529), (-588, 1534), (129, 2238), (945, 467), (1472, 1517), (1886, 2275), (1903, 706), (2174, 1300)):
            for i in range(14):
                px, py = x + rng.randint(-211, 211), s * (y + rng.randint(-135, 135))
                if path_distance(px, py) < -55 or d.in_shop_view(px, py, 49):
                    continue
                species = rng.choice(("flowers01", "flowers03", "Grass1_03", "Grass2_04", "moss01", "Ivan_tea01", "bush02"))
                d.place(FLORA + species, px, py, rng.randrange(360), height=rng.randint(44, 106), z=-23, folder="Wildflowers")
        for i in range(46):
            x, y = rng.randint(1750, 3320), s * rng.randint(552, 2912)
            d.place(FLORA + rng.choice(("bush01", "bush03", "bush05", "flowers03")), x, y, rng.randrange(360), height=rng.randint(204, 534), z=-43, folder="Understory")
        for x, y in ((-1732, 1176), (-1658, 2088), (-526, 551), (-420, 1512), (-165, 2065), (182, 2522), (1050, 551), (1477, 1538)):
            for j in range(9):
                px, py = x + rng.randint(-131, 131), s * (y + rng.randint(-111, 111))
                if d.in_shop_view(px, py, 71):
                    continue
                species = rng.choice(("bush01", "flowers01", "flowers04", "Ramashka02", "bush03"))
                d.place(FLORA + species, px, py, rng.randrange(360), height=rng.randint(97, 174), z=-33, folder="Wildflowers")
    for s in (-1, 1):
        for x, y in ((-1840, 2385), (-958, 2505), (-154, 2558), (681, 2641), (1661, 2823), (2114, 2039), (2770, 1475)):
            for j in range(7):
                size = rng.randrange(158, 305)
                species = rng.choice(("flowers04", "bush02", "bush05", "bush03"))
                d.place(FLORA + species, x + rng.randrange(-222, 222), s * (y + rng.randrange(-149, 149)), rng.randrange(360), size=size, z=-37, folder="Banks")
        for i in range(5):
            d.place(FLORA + "Tree02", 2460 + i * 156, s * (1404 + i * 246), rng.randrange(360), height=894 + i * 91, z=-78, folder="Canopy")
        # At wide aspect ratios the clearing ends inside the shot. Layer the forest across its edge.
        # 넓은 화면에서 공터 경계가 보이는 부분에 숲을 겹쳐 배치한다.
        for i in range(13):
            x = -2360 + 552 * i
            for row in range(2):
                species = rng.choice(("Tree02", "Tree05", "Tree06", "Conifer4"))
                height = rng.randrange(875, 1455) if i < 5 else rng.randrange(1440, 2220)
                y = 3660 + row * 743 + rng.randrange(-165, 165)
                d.place(FLORA + species, x + rng.randrange(-188, 188), s * y, rng.randrange(360), height=height, z=-107, folder="Canopy")
            for j in range(3):
                d.place(FLORA + "bush01", x + 175 * j, s * rng.randrange(3150, 3490), rng.randrange(360), height=rng.randrange(367, 665), z=-107, folder="Banks")
        for i in range(8):
            d.place(FLORA + "Tree01", -2342 + rng.randrange(-215, 65), s * (1190 + i * 295), rng.randrange(360), height=rng.randrange(383, 702), z=-47, folder="Canopy")
