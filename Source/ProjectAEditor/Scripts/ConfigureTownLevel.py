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


PLAZA = (400.0, 0.0)


def plaza_yaw(x, y):
    # The plaza well itself looks back toward the gate.
    # 광장 우물 자체는 성문 쪽을 바라봅니다.
    if abs(x - PLAZA[0]) < 300.0 and abs(y - PLAZA[1]) < 300.0:
        return 180.0
    return math.degrees(math.atan2(PLAZA[1] - y, PLAZA[0] - x))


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
        # The building's +X faces the plaza so its zoom camera stands on the plaza side; the given yaw is legacy input.
        # 건물의 +X가 광장을 보게 해 줌인 카메라가 광장 쪽에 서며 전달된 yaw는 과거 입력입니다.
        yaw = plaza_yaw(x, y)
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
    component.set_editor_property("field_of_view", OVERVIEW_FOV)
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


# Themed towns sit beside the basic town on the same row; each area owns its folder so reruns replace only it.
# 테마 마을은 기본 마을 옆 같은 줄에 두며 영역마다 폴더를 가져 다시 실행하면 그 폴더만 교체합니다.
THEMES_ONLY = "-TownThemes" in COMMAND_LINE
SNOW_ORIGIN = (30000.0, 40000.0, 0.0)
VOLCANO_ORIGIN = (-30000.0, 40000.0, 0.0)
THEME_FOLDERS = ("TownSnow", "TownVolcano", "TownFX")
OUTLINE_MATERIAL = MATERIAL_DIR + "/M_Town_Outline"
# Depth-edge outline: compares each pixel's depth with four neighbours relative to its own distance.
# 깊이 경계 외곽선이며 각 픽셀 깊이를 자기 거리 대비 상하좌우 이웃과 비교합니다.
OUTLINE_HLSL = """float2 UV = GetDefaultSceneTextureUV(Parameters, 1);
float2 P = View.BufferSizeAndInvSize.zw * Thickness;
float D = SceneTextureLookup(UV, 1, false).r;
float E = abs(SceneTextureLookup(UV + float2(P.x, 0), 1, false).r - D);
E = max(E, abs(SceneTextureLookup(UV - float2(P.x, 0), 1, false).r - D));
E = max(E, abs(SceneTextureLookup(UV + float2(0, P.y), 1, false).r - D));
E = max(E, abs(SceneTextureLookup(UV - float2(0, P.y), 1, false).r - D));
float Edge = saturate((E / max(D, 1.0) - Threshold) * 40.0);
return lerp(Base.rgb, OutlineColor.rgb, Edge * Opacity);"""


def make_town_tag(name):
    # GameplayTag exposes no setter to Python; import its text form and verify the round trip.
    # GameplayTag는 Python 설정 함수가 없어 텍스트 형식으로 가져온 뒤 왕복 결과를 확인합니다.
    tag = unreal.GameplayTag()
    tag.import_text('(TagName="' + name + '")')
    require(name in tag.export_text(), "Could not build gameplay tag " + name)
    return tag


def overview_camera(builder, offset, target, theme, label):
    location = builder.world(*offset)
    rotation = unreal.MathLibrary.find_look_at_rotation(location, builder.world(*target))
    camera = ACTORS.spawn_actor_from_class(unreal.CameraActor, location, rotation)
    camera.set_actor_label(label)
    camera.set_folder_path(builder.folder + "/Cameras")
    camera.tags = [unreal.Name("TownOverview"), unreal.Name(theme)]
    component = camera.get_editor_property("camera_component")
    component.set_editor_property("field_of_view", OVERVIEW_FOV)
    component.set_editor_property("constrain_aspect_ratio", False)
    return camera


def themed_building(builder, theme, slot, label, x, y, yaw, half_extent, camera_offset):
    actor = builder.building(slot, label, x, y, yaw, half_extent, camera_offset)
    actor.set_folder_path(builder.folder + "/Buildings")
    actor.set_editor_property("town_tag", make_town_tag(theme))
    return actor


def town_walls(builder, battlement, corner, folder):
    for index in range(-3, 4):
        builder.mesh(battlement, 4000, index * 900.0, yaw=90.0, size=950.0, folder=folder)
    for side in (-1, 1):
        for index in range(0, 6):
            builder.mesh(battlement, 3600 - index * 1000.0, side * 3400.0, size=1000.0, folder=folder)
        builder.mesh(corner, 4000, side * 3400.0, yaw=90.0 if side > 0 else 0.0, size=900.0, folder=folder)


def gate_shops(builder, theme):
    # Slot 1 armor shop and slot 2 general store occupy the two houses beside the gate road.
    # 슬롯 1 방어구상점과 슬롯 2 잡화상점은 성문 길 양옆의 집 두 채를 씁니다.
    armor = builder.folder + "/Slot1_Armor"
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_shield_dungeon_01", -650, -2050, yaw=120.0, folder=armor)
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_shield_dungeon_02", -450, -2150, yaw=80.0, folder=armor)
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_01", -300, -2350, yaw=90.0, size=160.0, folder=armor)
    themed_building(builder, theme, 1, builder.label_prefix + "_Slot1_ArmorShop", -1100, -2700, 0.0, (600.0, 600.0, 500.0), (2100.0, 0.0, 1000.0))
    general = builder.folder + "/Slot2_General"
    for x, y, prop, size in ((-650, 2050, "/container/SM_PROP_barrel_dungeon_01", 90.0), (-500, 2150, "/container/SM_PROP_crate_dungeon_01", 110.0),
                             (-750, 1900, "/container/SM_PROP_sack_dungeon_01", 80.0), (-350, 2300, "/container/SM_PROP_chest_dungeon_01", 120.0)):
        builder.mesh(DUNGEON + prop, x, y, yaw=(x + y) % 360, size=size, folder=general)
    themed_building(builder, theme, 2, builder.label_prefix + "_Slot2_GeneralStore", -1100, 2700, 0.0, (600.0, 600.0, 500.0), (2100.0, 0.0, 1000.0))


def update_basic_town():
    # The hand-editable basic town keeps its actors: shift the old slots, face buildings to the plaza and add the gate shops.
    # 손으로 고칠 수 있는 기본 마을은 액터를 유지하며 기존 슬롯을 옮기고 건물을 광장 쪽으로 돌린 뒤 성문 상점을 추가합니다.
    renamed = {"TownBuilding_Slot1_SpecialtyShop": (3, "TownBuilding_Slot3_SpecialtyShop"), "TownBuilding_Slot2_Spring": (4, "TownBuilding_Slot4_Spring")}
    for actor in ACTORS.get_all_level_actors():
        label = actor.get_actor_label()
        folder = str(actor.get_folder_path())
        if folder in ("Town/Slot1_Armor", "Town/Slot2_General") or label.startswith(("TownBuilding_Slot1_Armor", "TownBuilding_Slot2_General")):
            ACTORS.destroy_actor(actor)
            continue
        if not isinstance(actor, unreal.TownBuilding):
            continue
        if label in renamed:
            slot, new_label = renamed[label]
            actor.set_editor_property("slot_index", slot)
            actor.set_actor_label(new_label)
        location = actor.get_actor_location()
        actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, plaza_yaw(location.x - TOWN_ORIGIN[0], location.y - TOWN_ORIGIN[1])), False)
    builder = TownBuilder(unreal.Vector(*TOWN_ORIGIN))
    builder.folder = "Town"
    builder.label_prefix = "TownBuilding"
    gate_shops(builder, "Town.Theme.Basic")
    return builder


def build_snow_town(builder):
    theme = "Town.Theme.Snow"
    folder = builder.folder
    snow = color_material("MI_Town_Snow", (0.82, 0.86, 0.92))
    ice = color_material("MI_Town_Ice", (0.48, 0.64, 0.80))
    path = color_material("MI_Town_SnowPath", (0.50, 0.50, 0.54))
    builder.mesh("/Engine/BasicShapes/Plane", 0, 0, stretch=(140.0, 140.0, 1.0), z=-1.0, material=snow, folder=folder + "/Ground", label="TownSnow_Ground")
    builder.mesh("/Engine/BasicShapes/Cylinder", 400, 0, stretch=(26.0, 26.0, 0.02), material=ice, folder=folder + "/Ground", label="TownSnow_Plaza")
    builder.mesh("/Engine/BasicShapes/Cube", -2600, 0, stretch=(36.0, 7.0, 0.02), material=path, folder=folder + "/Ground", label="TownSnow_GateRoad")
    builder.mesh(ICE + "/Env_Ice_Rocky/StaticMesh/SM_Env_Ice_Weetower001", 2800, 0, yaw=180.0, size=1500.0, folder=folder + "/Keep", label="TownSnow_Keep")
    town_walls(builder, ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_003", ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_Corner_002", folder + "/Walls")

    # Slot 0 weapon smithy, 3 stone weapon guild, 4 frozen apothecary; slots 1-2 are the gate-side houses.
    # 슬롯 0 무기 대장간, 3 돌집 무기 길드, 4 얼어붙은 약초 우물이며 슬롯 1·2는 성문 쪽 집입니다.
    builder.mesh(ICE + "/Env_Ice_Buildings/StaticMesh/SM_Viking_House_A", 900, -1900, yaw=90.0, size=1200.0, folder=folder + "/Slot0_Smithy", label="TownSnow_Smithy")
    builder.mesh(ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Anvil", 150, -1500, yaw=20.0, size=120.0, folder=folder + "/Slot0_Smithy")
    builder.mesh(DUNGEON + "/light/SM_PROP_brazier_dungeon_01", 250, -1150, size=110.0, folder=folder + "/Slot0_Smithy")
    themed_building(builder, theme, 0, "TownSnowBuilding_Slot0_BasicShop", 650, -1800, -90.0, (700.0, 700.0, 550.0), (1400.0, 0.0, 560.0))
    builder.mesh(ICE + "/DR_Ice_Mountain/StaticMesh/SM_Stone_House_HI", 900, 1900, yaw=-90.0, size=1200.0, folder=folder + "/Slot1_Guild", label="TownSnow_Guild")
    builder.mesh(DUNGEON + "/tools/SM_PROP_weapon_sword_dungeon_01", 150, 1500, yaw=-70.0, folder=folder + "/Slot1_Guild")
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02", 450, 2500, yaw=-90.0, size=160.0, folder=folder + "/Slot1_Guild")
    themed_building(builder, theme, 3, "TownSnowBuilding_Slot3_Specialty", 650, 1800, 90.0, (700.0, 700.0, 550.0), (1400.0, 0.0, 560.0))
    builder.mesh(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Well", 500, 0, size=340.0, folder=folder + "/Slot2_Apothecary", label="TownSnow_Apothecary")
    builder.mesh(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Barrel1", 700, 300, size=90.0, folder=folder + "/Slot2_Apothecary")
    builder.mesh(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_Barrel2", 700, -300, size=90.0, folder=folder + "/Slot2_Apothecary")
    themed_building(builder, theme, 4, "TownSnowBuilding_Slot4_Apothecary", 500, 0, 180.0, (280.0, 280.0, 280.0), (900.0, 0.0, 420.0))

    for x, y, yaw in ((2300, -2300, 45.0), (2300, 2300, -45.0), (-1100, -2700, 90.0), (-1100, 2700, -90.0)):
        builder.mesh(ICE + "/Env_Ice_Buildings/StaticMesh/SM_Viking_House_A", x, y, yaw=yaw, size=950.0, folder=folder + "/Houses")
    gate_shops(builder, theme)
    for x, y, statue in ((-900, -700, "Statue1"), (-900, 700, "Statue2"), (1500, -800, "Statue3"), (1500, 800, "Statue4")):
        builder.mesh(ICE + "/Env_Ice_Deco2/StaticMesh/SM_Env_Ice_Deco2_" + statue, x, y, size=180.0, folder=folder + "/Props")
    for index, (x, y) in enumerate(((3300, -2600), (3300, 2600), (1700, -3000), (1700, 3000), (-1900, -1900), (-1900, 1900), (-2600, -2900), (-2600, 2900))):
        builder.mesh(KOBO + "/SM-Pine/SM-Pine-0" + str(index % 3 + 1), x, y, yaw=(x * 7 + y) % 360, size=520.0, folder=folder + "/Trees")
    return overview_camera(builder, OVERVIEW_OFFSET, OVERVIEW_TARGET, theme, "TownSnowOverviewCamera")


def build_volcano_town(builder):
    theme = "Town.Theme.Volcano"
    folder = builder.folder
    ash = color_material("MI_Town_Ash", (0.10, 0.08, 0.07))
    basalt = color_material("MI_Town_Basalt", (0.24, 0.19, 0.16))
    lava = color_material("MI_Town_Lava", (1.0, 0.22, 0.02))
    builder.mesh("/Engine/BasicShapes/Plane", 0, 0, stretch=(140.0, 140.0, 1.0), z=-1.0, material=ash, folder=folder + "/Ground", label="TownVolcano_Ground")
    builder.mesh("/Engine/BasicShapes/Cylinder", 400, 0, stretch=(26.0, 26.0, 0.02), material=basalt, folder=folder + "/Ground", label="TownVolcano_Plaza")
    builder.mesh("/Engine/BasicShapes/Cube", -2600, 0, stretch=(36.0, 7.0, 0.02), material=basalt, folder=folder + "/Ground", label="TownVolcano_GateRoad")
    # Lava channels run along both sides outside the market.
    # 용암 수로가 시장 바깥 양쪽을 따라 흐릅니다.
    for side in (-1, 1):
        builder.mesh("/Engine/BasicShapes/Cube", 600, side * 3000.0, stretch=(60.0, 3.0, 0.03), material=lava, folder=folder + "/Ground", label="TownVolcano_Lava_" + ("L" if side < 0 else "R"))
    builder.mesh(CROPOUT + "/Building/SM_Monument_03", 2800, 0, yaw=180.0, size=1500.0, folder=folder + "/Keep", label="TownVolcano_Keep")
    town_walls(builder, ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_004", ICE + "/EXO_RockyRuins/StaticMesh/SM_REL_Battlement_Corner_001", folder + "/Walls")

    # Slot 0 weapon forge, 3 rare-goods vault, 4 ember spring; slots 1-2 are the gate-side houses.
    # 슬롯 0 무기 용광로, 3 희귀품 금고, 4 불씨 샘이며 슬롯 1·2는 성문 쪽 집입니다.
    builder.mesh(CROPOUT + "/Building/SM_House_03", 900, -1900, yaw=90.0, size=1200.0, folder=folder + "/Slot0_Forge", label="TownVolcano_Forge")
    builder.mesh("/Game/Dungeon_Modular_V1/Meshes/SM_GroundBrazier_01", 250, -1150, size=160.0, folder=folder + "/Slot0_Forge")
    builder.mesh(ICE + "/EX_Env_Ice_Artifacts/StaticMesh/SM_Exo_Anvil", 150, -1500, yaw=20.0, size=120.0, folder=folder + "/Slot0_Forge")
    themed_building(builder, theme, 0, "TownVolcanoBuilding_Slot0_BasicShop", 650, -1800, -90.0, (700.0, 700.0, 550.0), (1400.0, 0.0, 560.0))
    builder.mesh(CROPOUT + "/Building/SM_House_04", 900, 1900, yaw=-90.0, size=1200.0, folder=folder + "/Slot1_Vault", label="TownVolcano_Vault")
    builder.mesh(DUNGEON + "/container/SM_PROP_chest_dungeon_01", 300, 2250, yaw=-90.0, size=130.0, folder=folder + "/Slot1_Vault")
    builder.mesh("/Game/Dungeon_Modular_V1/Meshes/SM_Brazier_01", 200, 1300, size=110.0, folder=folder + "/Slot1_Vault")
    themed_building(builder, theme, 3, "TownVolcanoBuilding_Slot3_Specialty", 650, 1800, 90.0, (700.0, 700.0, 550.0), (1400.0, 0.0, 560.0))
    builder.mesh(DUNGEON + "/construct/SM_PROP_well_dungeon_01", 500, 0, size=320.0, folder=folder + "/Slot2_EmberSpring", label="TownVolcano_EmberSpring")
    builder.mesh("/Engine/BasicShapes/Cylinder", 500, 0, stretch=(2.4, 2.4, 0.02), z=120.0, material=lava, folder=folder + "/Slot2_EmberSpring", label="TownVolcano_EmberPool")
    themed_building(builder, theme, 4, "TownVolcanoBuilding_Slot4_EmberSpring", 500, 0, 180.0, (280.0, 280.0, 280.0), (900.0, 0.0, 420.0))

    for x, y, yaw in ((2300, -2300, 45.0), (2300, 2300, -45.0), (-1100, -2700, 90.0), (-1100, 2700, -90.0)):
        builder.mesh(CROPOUT + "/Building/SM_House_0" + str(1 + int(abs(x + y)) % 4), x, y, yaw=yaw, size=950.0, folder=folder + "/Houses", material=basalt)
    gate_shops(builder, theme)
    for index, (x, y) in enumerate(((3300, -2600), (3300, 2600), (1700, -3200), (1700, 3200), (-1900, -1900), (-1900, 1900))):
        builder.mesh(CROPOUT + "/Crops/SM_Stone_0" + str(index % 3 + 1), x, y, yaw=(x + y) % 360, size=420.0, folder=folder + "/Rocks", material=basalt)
    for x, y in ((-900, -700), (-900, 700), (1500, -800), (1500, 800)):
        builder.mesh("/Game/Dungeon_Modular_V1/Meshes/SM_Brazier_01", x, y, size=100.0, folder=folder + "/Props")
    return overview_camera(builder, OVERVIEW_OFFSET, OVERVIEW_TARGET, theme, "TownVolcanoOverviewCamera")


def outline_material():
    if ASSETS.does_asset_exist(OUTLINE_MATERIAL):
        return unreal.load_asset(OUTLINE_MATERIAL)
    lib = unreal.MaterialEditingLibrary
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Town_Outline", MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    require(material, "Could not create outline material")
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    scene = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -700, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", OUTLINE_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "TownOutline")
    names = ("Base", "Thickness", "Threshold", "OutlineColor", "Opacity")
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    require(lib.connect_material_expressions(scene, "Color", custom, "Base"), "Could not connect scene color")
    # Designer-tunable parameters; values are development defaults.
    # 디자이너가 조정하는 파라미터이며 값은 개발 초기값입니다.
    for row, (name, value) in enumerate((("Thickness", 1.5), ("Threshold", 0.035), ("Opacity", 0.9))):
        parameter = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -700, 200 + row * 120)
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", value)
        require(lib.connect_material_expressions(parameter, "", custom, name), "Could not connect " + name)
    color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -700, 600)
    color.set_editor_property("parameter_name", "OutlineColor")
    color.set_editor_property("default_value", unreal.LinearColor(0.02, 0.018, 0.015, 1.0))
    require(lib.connect_material_expressions(color, "", custom, "OutlineColor"), "Could not connect color")
    require(lib.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR), "Could not connect emissive")
    lib.recompile_material(material)
    require(ASSETS.save_loaded_asset(material), "Could not save outline material")
    return material


def outline_volume(origin, label, material):
    # Bounded so only cameras inside a town draw outlines; the grid combat far away stays untouched.
    # 범위를 두어 마을 안의 카메라만 외곽선을 그리며 멀리 있는 그리드 전투는 영향받지 않습니다.
    volume = ACTORS.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(origin[0], origin[1], 2500.0))
    volume.set_actor_label(label)
    volume.set_folder_path("TownFX")
    volume.set_actor_scale3d(unreal.Vector(60.0, 60.0, 30.0))
    volume.set_editor_property("unbound", False)
    settings = volume.get_editor_property("settings")
    blendables = unreal.WeightedBlendables()
    blendables.set_editor_property("array", [unreal.WeightedBlendable(1.0, material)])
    settings.set_editor_property("weighted_blendables", blendables)
    volume.set_editor_property("settings", settings)
    return volume


def fix_basic_art(report):
    # SM_House_01 is a low cottage, so the basic blacksmith uses the taller SM_House_04 at the same footprint.
    # SM_House_01은 낮은 오두막이라 기본 대장간은 같은 폭의 더 높은 SM_House_04를 씁니다.
    path = CROPOUT + "/Building/SM_House_04"
    asset = require(unreal.load_asset(path), "Missing mesh " + path)
    box = asset.get_bounding_box()
    factor = 1100.0 / max(box.max.x - box.min.x, box.max.y - box.min.y, 1.0)
    for actor in ACTORS.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor) or actor.get_actor_label() != "Town_Blacksmith":
            continue
        actor.static_mesh_component.set_static_mesh(asset)
        actor.set_actor_scale3d(unreal.Vector(factor, factor, factor))
        location = actor.get_actor_location()
        actor.set_actor_location(unreal.Vector(location.x, location.y, TOWN_ORIGIN[2] - box.min.z * factor), False, False)
        origin, extent = bounds(actor)
        report.append({"label": actor.get_actor_label(), "mesh": path, "height": round(extent.z * 2.0, 1)})


def build_themes():
    require(unreal.load_class(None, "/Script/ProjectA.TownBuilding"), "Compile ProjectA before adding town themes")
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(TOWN_MAP), "Could not load Town")
    for actor in ACTORS.get_all_level_actors():
        folder = str(actor.get_folder_path())
        # Fill lights belong to -TownPolish and sit on buildings rebuilt at the same spot, so a themes rerun keeps them.
        # 보조광은 -TownPolish 소관이고 같은 자리에 다시 짓는 건물에 붙어 있어 테마를 다시 실행해도 남깁니다.
        if folder.split("/")[0] in THEME_FOLDERS and folder != FILL_FOLDER:
            ACTORS.destroy_actor(actor)
    scaled = []
    fix_basic_art(scaled)
    update_basic_town()
    snow = TownBuilder(unreal.Vector(*SNOW_ORIGIN))
    snow.folder = "TownSnow"
    snow.label_prefix = "TownSnowBuilding"
    build_snow_town(snow)
    volcano = TownBuilder(unreal.Vector(*VOLCANO_ORIGIN))
    volcano.folder = "TownVolcano"
    volcano.label_prefix = "TownVolcanoBuilding"
    build_volcano_town(volcano)
    material = outline_material()
    for origin, label in ((TOWN_ORIGIN, "TownOutline_Basic"), (SNOW_ORIGIN, "TownOutline_Snow"), (VOLCANO_ORIGIN, "TownOutline_Volcano")):
        outline_volume(origin, label, material)
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    buildings = [describe(actor) | {"slot": actor.get_editor_property("slot_index"), "town_tag": actor.get_editor_property("town_tag").export_text()}
                 for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.TownBuilding)]
    write_report("Themes.json", {
        "level": TOWN_MAP,
        "snow_meshes": snow.count,
        "volcano_meshes": volcano.count,
        "scaled_basic": scaled,
        "buildings": buildings,
        "outline_material": OUTLINE_MATERIAL,
        "gameplay_test": "not run",
    })


POLISH_ONLY = "-TownPolish" in COMMAND_LINE
# Overview framing that keeps the gate-side shops inside the frame; development values tuned from screenshots.
# 성문 쪽 상점까지 화면에 들어오는 전경 구도이며 스크린샷으로 맞춘 개발 초기값입니다.
OVERVIEW_OFFSET = (-4600.0, -3000.0, 4300.0)
OVERVIEW_TARGET = (300.0, 0.0, 0.0)
OVERVIEW_FOV = 55.0
OVERVIEW_ORIGINS = {"": TOWN_ORIGIN, "Town.Theme.Basic": TOWN_ORIGIN, "Town.Theme.Snow": SNOW_ORIGIN, "Town.Theme.Volcano": VOLCANO_ORIGIN}
FILL_FOLDER = "TownFX/FillLights"


def town_origin_of(tags):
    for tag in tags:
        if str(tag) in OVERVIEW_ORIGINS:
            return OVERVIEW_ORIGINS[str(tag)]
    return TOWN_ORIGIN


def fill_light(building):
    # A shadowless fill light in front of the facade so the zoom view is not lost in the sun's shadow.
    # 햇빛 그림자에 정면이 묻히지 않도록 건물 앞에 그림자 없는 보조광을 둡니다.
    location = building.get_actor_transform().transform_location(unreal.Vector(900.0, 0.0, 650.0))
    light = ACTORS.spawn_actor_from_class(unreal.PointLight, location)
    light.set_actor_label("TownFill_" + building.get_actor_label())
    light.set_folder_path(FILL_FOLDER)
    component = light.get_component_by_class(unreal.PointLightComponent)
    component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    component.set_editor_property("intensity", 60.0)
    component.set_editor_property("attenuation_radius", 1800.0)
    component.set_editor_property("cast_shadows", False)
    component.set_editor_property("light_color", unreal.Color(255, 236, 205, 255))
    return light


def polish():
    # Re-frame every overview camera and light the gate-side shops without rebuilding any town.
    # 마을을 다시 짓지 않고 전경 카메라 구도를 맞추고 성문 쪽 상점에 보조광을 둡니다.
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(TOWN_MAP), "Could not load Town")
    cameras = []
    lights = []
    for actor in ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()) == FILL_FOLDER:
            ACTORS.destroy_actor(actor)
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.CameraActor) and any(str(tag) == "TownOverview" for tag in actor.tags):
            origin = town_origin_of(actor.tags)
            location = unreal.Vector(origin[0] + OVERVIEW_OFFSET[0], origin[1] + OVERVIEW_OFFSET[1], origin[2] + OVERVIEW_OFFSET[2])
            target = unreal.Vector(origin[0] + OVERVIEW_TARGET[0], origin[1] + OVERVIEW_TARGET[1], origin[2] + OVERVIEW_TARGET[2])
            actor.set_actor_location_and_rotation(location, unreal.MathLibrary.find_look_at_rotation(location, target), False, False)
            actor.get_editor_property("camera_component").set_editor_property("field_of_view", OVERVIEW_FOV)
            cameras.append(actor.get_actor_label())
        elif isinstance(actor, unreal.TownBuilding) and actor.get_editor_property("slot_index") in (1, 2):
            lights.append(fill_light(actor).get_actor_label())
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    write_report("Polish.json", {"cameras": cameras, "fill_lights": lights, "gameplay_test": "not run"})


SCREENSHOT_ONLY = "-TownScreenshot" in COMMAND_LINE


def capture(world, location, rotation, fov, path):
    target = unreal.RenderingLibrary.create_render_target2d(world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8, unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    actor = ACTORS.spawn_actor_from_class(unreal.SceneCapture2D, location, rotation)
    component = actor.get_editor_property("capture_component2d")
    component.set_editor_property("texture_target", target)
    component.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    component.set_editor_property("fov_angle", fov)
    component.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, target, str(path.parent), path.name)
    ACTORS.destroy_actor(actor)


def screenshots():
    # Finish shader and asset compilation first so captures do not show placeholder materials; the level is not saved.
    # 대체 머티리얼이 찍히지 않도록 셰이더·에셋 컴파일을 먼저 끝내며 레벨은 저장하지 않습니다.
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(TOWN_MAP), "Could not load Town")
    # A throwaway capture makes the renderer request every visible material's shaders before the wait.
    # 버리는 촬영으로 보이는 머티리얼의 셰이더 요청을 먼저 만든 뒤 기다립니다.
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.CameraActor) and any(str(tag) == "TownOverview" for tag in actor.tags):
            capture(world, actor.get_actor_location(), actor.get_actor_rotation(), 50.0, OUTPUT / "Screenshots" / "_warmup.png")
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")
    capture_all(world)


def capture_all(world):
    folder = OUTPUT / "Screenshots"
    folder.mkdir(parents=True, exist_ok=True)
    written = []
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.CameraActor) and any(str(tag) == "TownOverview" for tag in actor.tags):
            path = folder / (actor.get_actor_label() + ".png")
            capture(world, actor.get_actor_location(), actor.get_actor_rotation(), actor.get_editor_property("camera_component").field_of_view, path)
            written.append(str(path))
        elif isinstance(actor, unreal.TownBuilding) and actor.get_actor_label().startswith("TownBuilding_"):
            camera = actor.get_component_by_class(unreal.CameraComponent)
            path = folder / (actor.get_actor_label() + ".png")
            capture(world, camera.get_world_location(), camera.get_world_rotation(), 55.0, path)
            written.append(str(path))
    write_report("Screenshots.json", {"files": written})


if __name__ == "__main__":
    if INVENTORY_ONLY:
        inventory()
    elif THEMES_ONLY:
        build_themes()
    elif POLISH_ONLY:
        polish()
    elif SCREENSHOT_ONLY:
        screenshots()
    else:
        build()
