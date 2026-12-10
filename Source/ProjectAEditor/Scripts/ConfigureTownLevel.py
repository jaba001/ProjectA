import json
import math
from pathlib import Path

import unreal


# Build the town prototype level from the legacy Gameplay level; the source level is never saved.
# 기존 Gameplay 레벨에서 마을 시제품 레벨을 만들며 원본 레벨은 저장하지 않습니다.
ROOT = Path(unreal.Paths.project_dir()).resolve()
SOURCE_MAP = "/Game/User_JeHoon/LEVEL/Core/Gameplay"
TOWN_MAP = "/Game/User_JeHoon/LEVEL/Core/Town"
MATERIAL_DIR = "/Game/User_JeHoon/Town/Materials"
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
INVENTORY_ONLY = "-TownInventoryOnly" in COMMAND_LINE
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
OUTPUT = ROOT / "Saved/Automation/Town"

CROPOUT = "/Game/Environment/Meshes"
DUNGEON = "/Game/Fantastic_Dungeon_Pack/meshes/props"
ICE = "/Game/InfinityBladeIceLands/Environments/Ice"
KOBO = "/Game/Kobo_Nature/Meshes"

# Actors the grid-only combat keeps; everything else that only decorates the old arena is removed.
# 그리드 전투가 유지하는 액터이며 기존 전투장을 꾸미기만 하는 나머지는 제거합니다.
KEEP_CLASSES = {
    "CombatArena", "CombatGridManager", "CameraActor", "DirectionalLight", "SkyLight", "SkyAtmosphere",
    "ExponentialHeightFog", "VolumetricCloud", "PostProcessVolume", "NavMeshBoundsVolume", "RecastNavMesh",
    "PlayerStart", "WorldSettings", "WorldDataLayers", "WorldPartitionMiniMap", "LightmassImportanceVolume",
    "AbstractNavData", "Brush", "DefaultPhysicsVolume", "GameplayDebuggerPlayerManager", "LevelBounds",
}
REMOVE_CLASSES = {"EncounterPrototypeStage", "EncounterDungeonRoute"}
# The template floor under the grid and the sky sphere stay; the thirteen unified regions go.
# 그리드 아래의 템플릿 바닥과 하늘 구체는 남기고 통합 지역 13곳은 제거합니다.
KEEP_LABELS = {"Floor", "SM_SkySphere"}
# Far beyond every removed region, so the grid camera and the town camera never see each other.
# 제거한 모든 지역보다 멀리 두어 그리드 카메라와 마을 카메라가 서로를 보지 않습니다.
TOWN_ORIGIN = (0.0, 40000.0, 0.0)


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def short_class(actor):
    return actor.get_class().get_name().removesuffix("_C")


def bounds(actor):
    origin, extent = actor.get_actor_bounds(False)
    return origin, extent


def describe(actor):
    origin, extent = bounds(actor)
    entry = {
        "label": actor.get_actor_label(),
        "class": actor.get_class().get_path_name(),
        "location": [round(v, 1) for v in (origin.x, origin.y, origin.z)],
        "extent": [round(v, 1) for v in (extent.x, extent.y, extent.z)],
        "tags": [str(tag) for tag in actor.tags],
        "folder": str(actor.get_folder_path()),
    }
    if isinstance(actor, unreal.StaticMeshActor):
        mesh = actor.static_mesh_component.static_mesh
        entry["mesh"] = mesh.get_path_name() if mesh else None
    return entry


def arena_context(actors):
    arenas = [actor for actor in actors if isinstance(actor, unreal.CombatArena)]
    grids = [actor for actor in actors if isinstance(actor, unreal.CombatGridManager)]
    require(len(arenas) == 1 and len(grids) == 1, "Level must contain exactly one arena and grid")
    camera = require(arenas[0].get_editor_property("camera_anchor"), "Arena camera is missing")
    return arenas[0], grids[0], camera


def write_report(name, report):
    OUTPUT.mkdir(parents=True, exist_ok=True)
    path = OUTPUT / name
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    unreal.log("TOWN_LEVEL_REPORT " + str(path))


def inventory():
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(SOURCE_MAP), "Could not load Gameplay")
    actors = ACTORS.get_all_level_actors()
    arena, grid, camera = arena_context(actors)
    write_report("Inventory.json", {
        "level": SOURCE_MAP,
        "arena": describe(arena),
        "grid": describe(grid),
        "camera": describe(camera),
        "actors": sorted((describe(actor) for actor in actors), key=lambda entry: (entry["class"], entry["label"])),
    })


def color_material(name, color):
    path = MATERIAL_DIR + "/" + name
    if ASSETS.does_asset_exist(path):
        material = unreal.load_asset(path)
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_DIR, unreal.MaterialInstanceConstant, factory)
        require(material, "Could not create " + path)
        material.set_editor_property("parent", unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial"))
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(material, "Color", unreal.LinearColor(*color, 1.0))
    require(ASSETS.save_loaded_asset(material), "Could not save " + path)
    return material


class TownBuilder:
    def __init__(self, origin):
        self.origin = origin
        self.count = 0

    def world(self, x, y, z=0.0):
        return unreal.Vector(self.origin.x + x, self.origin.y + y, self.origin.z + z)

    def mesh(self, path, x, y, yaw=0.0, size=None, scale=1.0, z=0.0, folder="Town/Props", label=None, material=None, stretch=None):
        asset = require(unreal.load_asset(path), "Missing mesh " + path)
        box = asset.get_bounding_box()
        width = max(box.max.x - box.min.x, box.max.y - box.min.y, 1.0)
        factor = size / width if size else scale
        actor = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, self.world(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
        component = actor.static_mesh_component
        component.set_static_mesh(asset)
        actor.set_actor_scale3d(unreal.Vector(*(stretch if stretch else (factor, factor, factor))))
        # Rest the mesh on the town floor regardless of its pivot.
        # 피벗 위치와 관계없이 메시를 마을 바닥 위에 올립니다.
        lift = -box.min.z * (stretch[2] if stretch else factor)
        actor.set_actor_location(self.world(x, y, z + lift), False, False)
        if material:
            for index in range(component.get_num_materials()):
                component.set_material(index, material)
        self.count += 1
        actor.set_actor_label(label or ("Town_" + path.rsplit("/", 1)[1] + "_" + str(self.count)))
        actor.set_folder_path(folder)
        return actor

    def building(self, slot, label, x, y, yaw, half_extent, camera_offset):
        actor = ACTORS.spawn_actor_from_class(unreal.TownBuilding, self.world(x, y), unreal.Rotator(0.0, 0.0, yaw))
        actor.set_actor_label(label)
        actor.set_folder_path("Town/Buildings")
        actor.set_editor_property("slot_index", slot)
        box = actor.get_component_by_class(unreal.BoxComponent)
        box.set_box_extent(unreal.Vector(*half_extent), False)
        box.set_relative_location(unreal.Vector(0.0, 0.0, half_extent[2]), False, False)
        camera = actor.get_component_by_class(unreal.CameraComponent)
        # Frame the entrance from the plaza side; designers adjust it in the level.
        # 광장 쪽에서 입구를 비추며 디자이너가 레벨에서 조정합니다.
        camera.set_relative_location(unreal.Vector(*camera_offset), False, False)
        look = unreal.MathLibrary.find_look_at_rotation(unreal.Vector(*camera_offset), unreal.Vector(0.0, 0.0, half_extent[2] * 0.6))
        camera.set_relative_rotation(look, False, False)
        return actor


def build_town(builder):
    grass = color_material("MI_Town_Grass", (0.20, 0.42, 0.12))
    plaza = color_material("MI_Town_Plaza", (0.55, 0.47, 0.36))
    road = color_material("MI_Town_Road", (0.42, 0.34, 0.24))

    # Ground, cobbled plaza and the road toward the gate.
    # 바닥, 돌 광장, 성문으로 이어지는 길입니다.
    builder.mesh("/Engine/BasicShapes/Plane", 0, 0, stretch=(140.0, 140.0, 1.0), z=-1.0, material=grass, folder="Town/Ground", label="Town_Ground")
    builder.mesh("/Engine/BasicShapes/Cylinder", 400, 0, stretch=(26.0, 26.0, 0.02), material=plaza, folder="Town/Ground", label="Town_Plaza")
    builder.mesh("/Engine/BasicShapes/Cube", -2600, 0, stretch=(36.0, 7.0, 0.02), material=road, folder="Town/Ground", label="Town_GateRoad")

    # Small keep behind the plaza, framed by the inner wall.
    # 광장 뒤의 작은 성채와 이를 감싸는 안쪽 성벽입니다.
    builder.mesh(CROPOUT + "/Building/SM_TownHall", 2700, 0, yaw=180.0, size=1900.0, folder="Town/Keep", label="Town_Keep")
    for index in range(-3, 4):
        builder.mesh(ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_001", 4000, index * 900.0, yaw=90.0, size=950.0, folder="Town/Walls")
    for side in (-1, 1):
        for index in range(0, 6):
            builder.mesh(ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_002", 3600 - index * 1000.0, side * 3400.0, yaw=0.0, size=1000.0, folder="Town/Walls")
        builder.mesh(ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_Corner_001", 4000, side * 3400.0, yaw=90.0 if side > 0 else 0.0, size=900.0, folder="Town/Walls")

    # Slot 0: basic shop (blacksmith) on the left with anvil, weapons and forge fire.
    # 슬롯 0: 왼쪽의 기본 상점(대장간)이며 모루, 무기, 화로를 둡니다.
    builder.mesh(CROPOUT + "/Building/SM_House_01", 900, -1900, yaw=90.0, size=1100.0, folder="Town/Slot0_Blacksmith", label="Town_Blacksmith")
    builder.mesh(ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Anvil", 150, -1500, yaw=20.0, size=120.0, folder="Town/Slot0_Blacksmith")
    builder.mesh(DUNGEON + "/light/SM_PROP_brazier_dungeon_01", 250, -1150, size=110.0, folder="Town/Slot0_Blacksmith")
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_sword_dungeon_01", 80, -1750, yaw=70.0, scale=1.0, folder="Town/Slot0_Blacksmith")
    builder.mesh(DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 300, -2250, yaw=90.0, size=220.0, folder="Town/Slot0_Blacksmith")
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_01", 450, -2500, yaw=90.0, size=160.0, folder="Town/Slot0_Blacksmith")
    builder.building(0, "TownBuilding_Slot0_BasicShop", 650, -1800, -90.0, (650.0, 650.0, 500.0), (1400.0, 0.0, 520.0))

    # Slot 1: specialty shop on the right with shields and banners.
    # 슬롯 1: 오른쪽의 전문점이며 방패와 깃발을 둡니다.
    builder.mesh(CROPOUT + "/Building/SM_House_02", 900, 1900, yaw=-90.0, size=1100.0, folder="Town/Slot1_Specialty", label="Town_SpecialtyShop")
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_shield_dungeon_01", 150, 1450, yaw=-110.0, scale=1.0, folder="Town/Slot1_Specialty")
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_shield_dungeon_02", 150, 1650, yaw=-70.0, scale=1.0, folder="Town/Slot1_Specialty")
    builder.mesh(DUNGEON + "/container/SM_PROP_chest_dungeon_01", 300, 2250, yaw=-90.0, size=130.0, folder="Town/Slot1_Specialty")
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_03", 450, 2500, yaw=-90.0, size=160.0, folder="Town/Slot1_Specialty")
    builder.building(1, "TownBuilding_Slot1_SpecialtyShop", 650, 1800, 90.0, (650.0, 650.0, 500.0), (1400.0, 0.0, 520.0))

    # Slot 2: optional encounter (recovery spring) as the plaza well.
    # 슬롯 2: 광장 우물 형태의 선택 인카운터(회복의 샘)입니다.
    builder.mesh(DUNGEON + "/construct/SM_PROP_well_dungeon_01", 500, 0, size=320.0, folder="Town/Slot2_Spring", label="Town_Spring")
    builder.building(2, "TownBuilding_Slot2_Spring", 500, 0, 180.0, (260.0, 260.0, 260.0), (900.0, 0.0, 420.0))

    # Background houses, market clutter and trees fill the commercial district.
    # 배경 집, 시장 소품, 나무로 상업지구를 채웁니다.
    for x, y, yaw, house in ((2300, -2300, 45.0, "SM_House_03"), (2300, 2300, -45.0, "SM_House_04"), (-1100, -2700, 90.0, "SM_House_04"), (-1100, 2700, -90.0, "SM_House_03")):
        builder.mesh(CROPOUT + "/Building/" + house, x, y, yaw=yaw, size=950.0, folder="Town/Houses")
    for x, y, prop, size in ((-300, -900, "/carts/SM_PROP_cart_dungeon_01", 300.0), (-200, 900, "/container/SM_PROP_crate_dungeon_01", 110.0),
                             (-150, 1100, "/container/SM_PROP_barrel_dungeon_01", 90.0), (-250, -1150, "/container/SM_PROP_sack_dungeon_01", 80.0),
                             (1400, -700, "/light/SM_PROP_lamp_dungeon_01", 80.0), (1400, 700, "/light/SM_PROP_lamp_dungeon_01", 80.0),
                             (-900, -700, "/light/SM_PROP_torch_standing_dungeon", 60.0), (-900, 700, "/light/SM_PROP_torch_standing_dungeon", 60.0)):
        builder.mesh(DUNGEON + prop, x, y, size=size, folder="Town/Props")
    for x, y, tree in ((3300, -2600, "SM_Tree_01"), (3300, 2600, "SM_Tree_02"), (1700, -3000, "SM_Tree_02"), (1700, 3000, "SM_Tree_01"),
                       (-1900, -1900, "SM_Tree_01"), (-1900, 1900, "SM_Tree_02")):
        builder.mesh(CROPOUT + "/Crops/" + tree, x, y, yaw=(x + y) % 360, size=520.0, folder="Town/Trees")
    for x, y, shrub in ((-500, -2000, "SM_Shrub_01"), (-500, 2000, "SM_Shrub_02"), (1900, -1300, "SM_Shrub_02"), (1900, 1300, "SM_Shrub_01")):
        builder.mesh(CROPOUT + "/Crops/" + shrub, x, y, size=220.0, folder="Town/Trees")

    # High quarter view over the commercial district with the keep in the back.
    # 성채가 뒤에 보이는 상업지구를 높은 쿼터뷰로 내려다봅니다.
    camera_location = builder.world(-3400.0, -2300.0, 3300.0)
    target = builder.world(900.0, 0.0, 0.0)
    rotation = unreal.MathLibrary.find_look_at_rotation(camera_location, target)
    overview = ACTORS.spawn_actor_from_class(unreal.CameraActor, camera_location, rotation)
    overview.set_actor_label("TownOverviewCamera")
    overview.set_folder_path("Town/Cameras")
    overview.tags = [unreal.Name("TownOverview")]
    component = overview.get_editor_property("camera_component")
    component.set_editor_property("field_of_view", 50.0)
    component.set_editor_property("constrain_aspect_ratio", False)
    return overview


def strip_level(actors, arena, grid, camera):
    removed = []
    keep = {arena, grid, camera}
    for actor in actors:
        name = short_class(actor)
        legacy_marker = any(str(tag) == "GameplayEncounterOverview" for tag in actor.tags)
        if actor in keep or actor.get_actor_label() in KEEP_LABELS:
            continue
        if name in REMOVE_CLASSES or legacy_marker or name not in KEEP_CLASSES:
            removed.append(describe(actor))
            ACTORS.destroy_actor(actor)
    return removed


def build():
    require(unreal.load_class(None, "/Script/ProjectA.TownBuilding"), "Compile ProjectA before building the town level")
    require(not ASSETS.does_asset_exist(TOWN_MAP), "Town level already exists; edit it in the editor instead of rebuilding")
    source_file = ROOT / "Content" / (SOURCE_MAP.removeprefix("/Game/") + ".umap")
    source_hash = source_file.read_bytes()
    # Edit the loaded Gameplay world in memory and save it only under the Town path.
    # 불러온 Gameplay 월드를 메모리에서 편집하고 Town 경로로만 저장합니다.
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(SOURCE_MAP), "Could not load Gameplay")
    actors = ACTORS.get_all_level_actors()
    arena, grid, camera = arena_context(actors)
    removed = strip_level(actors, arena, grid, camera)
    origin = unreal.Vector(*TOWN_ORIGIN)
    builder = TownBuilder(origin)
    build_town(builder)
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    require(source_file.read_bytes() == source_hash, "Gameplay level changed on disk")
    require(ASSETS.does_asset_exist(TOWN_MAP), "Town level was not written")
    write_report("Configuration.json", {
        "level": TOWN_MAP,
        "origin": [origin.x, origin.y, origin.z],
        "placed_meshes": builder.count,
        "removed": removed,
        "kept": sorted((describe(actor) for actor in ACTORS.get_all_level_actors()), key=lambda entry: (entry["class"], entry["label"])),
        "gameplay_test": "not run",
    })


if __name__ == "__main__":
    inventory() if INVENTORY_ONLY else build()
