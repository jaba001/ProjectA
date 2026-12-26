from math import atan2, cos, degrees, hypot, radians, sin

import unreal

import BakeFormFrameEquipment as importer
import TownArchitecture as kit
import TownThemeLib as L

FOLDER = "/Game/User_JeHoon/Town/Architecture"
MASTER = "M_TownTerrain"
SURFACES = "/Game/Medieval_Environment/Real_Landscape/Default/Textures/Landscape/T_Ground_"
SLOTS = (("Base", -900), ("Worn", -400))


def master():
    # Two photo-scanned surfaces are blended by the mesh's red vertex channel.
    # 실사 지면 두 종류를 메시 정점의 빨간 채널로 섞는다.
    path = L.MATERIAL_DIR + "/" + MASTER
    if L.ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    material = L.require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(MASTER, L.MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew()), MASTER)

    def node(cls, x, y, **values):
        expression = L.MEL.create_material_expression(material, cls, x, y)
        for key, value in values.items():
            expression.set_editor_property(key, value)
        return expression

    def link(source, output, target, pin):
        L.require(L.MEL.connect_material_expressions(source, output, target, pin), MASTER + " " + pin)

    mask = node(unreal.MaterialExpressionVertexColor, -900, 900)
    color = node(unreal.MaterialExpressionLinearInterpolate, -200, 0)
    normal = node(unreal.MaterialExpressionLinearInterpolate, -200, 500)
    for index, (name, y) in enumerate(SLOTS):
        albedo = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=name + "Color", texture=unreal.load_asset(SURFACES + "Sand_Near_01_BC"))
        tint = node(unreal.MaterialExpressionVectorParameter, -900, y + 260, parameter_name=name + "Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
        tinted = node(unreal.MaterialExpressionMultiply, -500, y)
        link(albedo, "RGB", tinted, "A")
        link(tint, "", tinted, "B")
        link(tinted, "", color, "AB"[index])
        bump = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, 300 + index * 300, parameter_name=name + "Normal",
                    texture=unreal.load_asset(SURFACES + "Sand_Near_01_N"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        link(bump, "RGB", normal, "AB"[index])
    for target in (color, normal):
        link(mask, "R", target, "Alpha")
    rough = node(unreal.MaterialExpressionScalarParameter, -200, 800, parameter_name="Roughness", default_value=0.93)
    specular = node(unreal.MaterialExpressionScalarParameter, -200, 900, parameter_name="Specular", default_value=0.2)
    for source, prop in ((color, unreal.MaterialProperty.MP_BASE_COLOR), (normal, unreal.MaterialProperty.MP_NORMAL), (rough, unreal.MaterialProperty.MP_ROUGHNESS), (specular, unreal.MaterialProperty.MP_SPECULAR)):
        L.require(L.MEL.connect_material_property(source, "", prop), MASTER)
    L.MEL.recompile_material(material)
    L.require(L.ASSETS.save_loaded_asset(material), path)
    return material


def surface(name, base, worn, base_tint=(1, 1, 1), worn_tint=(1, 1, 1)):
    path = L.MATERIAL_DIR + "/" + name
    if L.ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    instance = L.require(unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, L.MATERIAL_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()), path)
    instance.set_editor_property("parent", master())
    for slot, texture, tint in (("Base", base, base_tint), ("Worn", worn, worn_tint)):
        for key, suffix in (("Color", "_BC"), ("Normal", "_N")):
            asset = L.require(unreal.load_asset(SURFACES + texture + suffix), SURFACES + texture + suffix)
            L.require(L.MEL.set_material_instance_texture_parameter_value(instance, slot + key, asset), slot + key)
        L.require(L.MEL.set_material_instance_vector_parameter_value(instance, slot + "Tint", unreal.LinearColor(*tint, 1)), slot)
    L.require(L.ASSETS.save_loaded_asset(instance), path)
    return instance


def heightfield(name, height, blend, material, radius=80, step=110, tiling=520):
    # Bake a height function to a mesh. Vertex red marks worn soil and shorelines.
    # 높이 함수를 메시로 굽고 정점의 빨간 채널에 흙길과 물가를 기록한다.
    if L.ASSETS.does_asset_exist(FOLDER + "/SM_" + name):
        return
    kit.WORK.mkdir(parents=True, exist_ok=True)
    stride = radius * 2 + 1
    for i in range(-radius, radius + 1):
        for j in range(-radius, radius + 1):
            x, y = step * i, step * j
            dx = height(x - step, y) - height(x + step, y)
            dy = height(x, y - step) - height(x, y + step)
            length = hypot(dx, dy, 2 * step)
            k = len(kit.VERTS)
            kit.VERTS.append((x / 100, height(x, y) / 100, y / 100, dx / length, 2 * step / length, dy / length, x / tiling, y / tiling, min(1, max(0, blend(x, y))), 0, 0, 1, 0, 1))
            if i > -radius and j > -radius:
                kit.INDICES.extend((k - stride - 1, k, k - 1, k - stride - 1, k - stride, k))
    kit.save(name)
    importer.import_mesh(name, material, False, FOLDER, kit.WORK)


def seal(key):
    # Engrave a plaza crest only when its mesh is missing.
    # 광장 문장 메시가 없을 때만 새로 새긴다.
    if L.ASSETS.does_asset_exist(FOLDER + "/SM_Seal" + key):
        return
    import TownCraft
    from TownEmblems import engrave

    TownCraft.pigments()
    kit.WORK.mkdir(parents=True, exist_ok=True)
    engrave(key, kit)
    kit.save("Seal" + key)
    alloy = L.MATERIAL_DIR + "/MI_TownAlloy"
    importer.import_mesh("Seal" + key, L.require(unreal.load_asset(alloy), alloy), False, FOLDER, kit.WORK)


def orbit(actor, x, y, rate):
    # The engine's rotating movement carries an actor around a vertical axis at x, y.
    # 엔진의 회전 이동 컴포넌트로 액터를 x, y의 수직축 둘레로 돌린다.
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_instance(actor)[0]
    _, reason = subsystem.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.RotatingMovementComponent))
    movement = L.require(actor.get_component_by_class(unreal.RotatingMovementComponent), str(reason))
    point = actor.get_actor_location()
    pivot = unreal.MathLibrary.quat_unrotate_vector(actor.get_actor_rotation().quaternion(), L.vec(x - point.x, y - point.y))
    movement.set_editor_property("rotation_rate", unreal.Rotator(0, 0, rate))
    movement.set_editor_property("pivot_translation", pivot)


def structure(d, path, x, y, yaw=180, scale=1, z=0, folder="Skyline", swap=None):
    # Reference assembled pack buildings as they are, without copying their Blueprints.
    # 팩에서 조립해 둔 건물 블루프린트를 복사하지 않고 그대로 배치한다.
    blueprint = L.require(unreal.load_asset(path), path)
    actor = L.require(L.ACTORS.spawn_actor_from_class(blueprint.generated_class(), L.vec(x, y, z), unreal.Rotator(0, 0, yaw)), path)
    actor.set_actor_scale3d(L.vec(scale, scale, scale))
    d.t.count += 1
    actor.set_actor_label(f"{d.key}_{path.rsplit('/', 1)[1]}_{d.t.count}")
    actor.set_folder_path(L.GENERATED + "/" + folder)
    for component in actor.get_components_by_class(unreal.StaticMeshComponent) if swap else ():
        for index in range(component.get_num_materials()):
            original = component.get_material(index)
            for key, material in swap.items():
                if original and key in original.get_path_name():
                    component.set_material(index, material)
    return actor


def restyle(actor, path, tall, x, y, z):
    mesh = L.require(unreal.load_asset(path), path)
    box = mesh.get_bounding_box()
    scale = tall / (box.max.z - box.min.z)
    component = actor.static_mesh_component
    component.set_editor_property("override_materials", [])
    component.set_static_mesh(mesh)
    actor.set_actor_scale3d(L.vec(scale, scale, scale))
    actor.set_actor_location(L.vec(x, y, z - box.min.z * scale), False, False)


def planted(d, path, spots, folder, shadow=False):
    # Bake dense crops as one instanced component. Each spot is x, y, z, yaw and height.
    # 빽빽한 작물은 인스턴스 컴포넌트 하나로 굽는다. 항목은 x, y, z, 방향, 높이 순서다.
    mesh = L.require(unreal.load_asset(path), path)
    box = mesh.get_bounding_box()
    actor = L.ACTORS.spawn_actor_from_class(unreal.Actor, L.vec(0, 0))
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = subsystem.k2_gather_subobject_data_for_instance(actor)[0]
    _, reason = subsystem.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent))
    component = L.require(actor.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent), str(reason))
    component.set_static_mesh(mesh)
    component.set_collision_profile_name("NoCollision")
    component.set_editor_property("cast_shadow", shadow)
    transforms = []
    for x, y, z, yaw, tall in spots:
        scale = tall / (box.max.z - box.min.z)
        transforms.append(unreal.Transform(location=L.vec(x, y, z - box.min.z * scale), rotation=unreal.Rotator(0, 0, yaw), scale=L.vec(scale, scale, scale)))
    component.add_instances(transforms, False, True)
    L.require(component.get_instance_count() == len(spots), path)
    d.t.count += 1
    actor.set_actor_label(f"{d.key}_{path.rsplit('/', 1)[1]}_{d.t.count}")
    actor.set_folder_path(L.GENERATED + "/" + folder)
    return actor


def garland(d, path, start, end, folder):
    # Pack bunting is modelled upright, 6 m tall. Lay it between two x, y, z points with the flags hanging down.
    # 팩의 깃발 줄은 6m 높이로 세워져 있으므로 두 x, y, z 지점 사이에 눕혀 깃발이 아래로 늘어지게 건다.
    dx, dy = end[0] - start[0], end[1] - start[1]
    run = hypot(dx, dy)
    drop = start[2] - end[2]
    return d.place(path, start[0], start[1], degrees(atan2(dy, dx)) + 90, stretch=(1.5, 1.5, hypot(run, drop) / 600), z=start[2], folder=folder, roll=-90 - degrees(atan2(drop, run)))


def restyle_horizon(d, trees, rocks, landmarks, height, clear):
    # Keep the authored horizon actors, labels and spacing. Replace only the painted meshes with pack ones.
    # 원경 액터의 이름과 간격은 유지하고 채색 메시만 팩의 실사 메시로 바꾼다.
    replaced = {*trees, *rocks, *(path for path, _ in landmarks)}
    for actor in L.ACTORS.get_all_level_actors():
        folder = str(actor.get_folder_path())
        if folder not in ("Horizon/District", "Horizon/Grove") or not isinstance(actor, unreal.StaticMeshActor):
            continue
        # A rebake leaves actors that already use pack meshes alone, so editor adjustments survive.
        # 이미 팩 메시를 쓰는 액터는 다시 구워도 그대로 두어 에디터에서 조정한 배치를 보존한다.
        current = actor.static_mesh_component.static_mesh
        if current and current.get_path_name().split(".")[0] in replaced:
            continue
        number = int(actor.get_actor_label().rsplit("_", 1)[1])
        point = actor.get_actor_location()
        x, y = clear(point.x, point.y)
        if folder == "Horizon/District":
            path, tall = landmarks[number % len(landmarks)]
        elif number % 4 == 0:
            path, tall = rocks[number % len(rocks)], 150 + number * 53 % 170
        else:
            path, tall = trees[number % len(trees)], 760 + number * 97 % 420
        restyle(actor, path, tall, x, y, height(x, y) - 28)


class Builder:
    # Assemble pack meshes in the merchant's local axes: forward faces the plaza, side is to its right.
    # 상인 기준 축으로 팩 메시를 조립한다. forward는 광장 쪽, side는 그 오른쪽이다.
    def __init__(self, district, location, group, swap=None):
        self.d = district
        self.swap = swap
        self.location = location
        self.group = group
        self.actors = []

    def part(self, path, forward, side, z, stretch=(1, 1, 1), angle=0, **values):
        x, y, yaw = self.location
        actor = self.d.place(path, *self.d.t.offset(x, y, yaw, forward, side), yaw + angle, stretch=stretch, z=z, folder=self.group, swap=self.swap, **values)
        self.actors.append(actor)
        return actor

    def pivot(self, path, forward, side, z, stretch=(1, 1, 1), angle=0, **values):
        # Place a modular piece by its own pivot, as its pack assembles it, instead of by its centre.
        # 모듈 조각을 중심이 아닌 팩의 원래 피벗 기준으로 놓아 팩의 조립 규격을 그대로 쓴다.
        box = L.require(unreal.load_asset(path), path).get_bounding_box()
        x, y = (box.min.x + box.max.x) / 2 * stretch[0], (box.min.y + box.max.y) / 2 * stretch[1]
        turn = radians(angle)
        return self.part(path, forward + x * cos(turn) - y * sin(turn), side + x * sin(turn) + y * cos(turn), z + box.min.z * stretch[2], stretch, angle, **values)

    def around(self, path, forward, side, z, half_depth, half_width, length, height=1, thickness=1, inset=0, faces=(0, 1, 2, 3)):
        # Pack walls run along X with their outer face on +Y. Faces are front, right, back and left.
        # 팩의 벽은 X축으로 뻗고 +Y가 바깥 면이다. 면 순서는 앞·오른쪽·뒤·왼쪽이다.
        for face in faces:
            across = face % 2 == 0
            sign = 1 if face < 2 else -1
            span = 2 * (half_width if across else half_depth)
            place = (forward + sign * (half_depth - inset), side) if across else (forward, side + sign * (half_width - inset))
            self.part(path, *place, z, (span / length, thickness, height), (-90, 0, 90, 180)[face])

    def quarters(self, path, forward, side, z, radius, size, height):
        # Four quarter meshes share one centre and turn a right angle each.
        # 4분의 1 조각 네 개가 한 중심을 공유하며 90도씩 돈다.
        for angle, a, b in ((0, 1, 1), (90, -1, 1), (180, -1, -1), (270, 1, -1)):
            self.part(path, forward + a * radius / 2, side + b * radius / 2, z, (radius / size, radius / size, height), angle)


def check_parts(building, sign, required):
    # The label, the sign and the shared shell identify an authored facade.
    # 간판과 공통 골조로 제작된 외관인지 확인한다.
    paths = [a.static_mesh_component.static_mesh.get_path_name().split(".")[0] for a in building.get_editor_property("highlight_actors") if isinstance(a, unreal.StaticMeshActor)]
    L.require(FOLDER + "/SM_Sign" + sign in paths, building.get_actor_label() + " " + sign)
    for path in required:
        L.require(path in paths, building.get_actor_label() + " " + path)


def smooth(low, high, value):
    t = min(1, max(0, (value - low) / (high - low)))
    return t * t * (3 - 2 * t)


def outside(x, y, half_x, half_y):
    # Distance beyond the paved square, zero inside it.
    # 포장된 광장 밖으로 벗어난 거리이며 안쪽은 0이다.
    return hypot(max(0, abs(x) - half_x), max(0, abs(y) - half_y))
