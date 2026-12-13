import json
import math
from pathlib import Path

import unreal


# Inspect and update the existing Town level only; this tool never creates the level.
# 기존 마을 레벨만 검사하고 갱신하며 레벨을 새로 만들지 않습니다.
ROOT = Path(unreal.Paths.project_dir()).resolve()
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

# Far from the combat grid, so the grid camera and the town camera never see each other.
# 전투 그리드에서 멀리 두어 그리드 카메라와 마을 카메라가 서로를 보지 않습니다.
TOWN_ORIGIN = (0.0, 40000.0, 0.0)


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def load_town():
    # Every mode edits the authored Town level and stops when it is missing.
    # 모든 모드는 제작된 마을 레벨을 편집하며 레벨이 없으면 중단합니다.
    require(ASSETS.does_asset_exist(TOWN_MAP), "Town level is missing: " + TOWN_MAP + " (this tool no longer creates it)")
    return require(unreal.EditorLoadingAndSavingUtils.load_map(TOWN_MAP), "Could not load Town")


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
    load_town()
    actors = ACTORS.get_all_level_actors()
    arena, grid, camera = arena_context(actors)
    write_report("Inventory.json", {
        "level": TOWN_MAP,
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


# Themed towns sit beside the basic town on the same row; each area owns its folder so reruns replace only it.
# 테마 마을은 기본 마을 옆 같은 줄에 두며 영역마다 폴더를 가져 다시 실행하면 그 폴더만 교체합니다.
THEMES_ONLY = "-TownThemes" in COMMAND_LINE
SNOW_ORIGIN = (30000.0, 40000.0, 0.0)
VOLCANO_ORIGIN = (-30000.0, 40000.0, 0.0)
THEME_FOLDERS = ("TownSnow", "TownVolcano", "TownFX")
OUTLINE_MATERIAL = MATERIAL_DIR + "/M_Town_Outline"
# Custom-depth edge outline (scene texture 13): only meshes that render custom depth, the shops, get an edge.
# An edge is hidden where scene depth (texture 1) shows something nearer than the shop, such as a tree in front.
# 커스텀 뎁스 경계 외곽선(씬 텍스처 13)이며 커스텀 뎁스를 쓰는 메시, 즉 상점에만 경계가 생깁니다.
# 씬 깊이(텍스처 1)에 상점보다 가까운 물체(앞의 나무 등)가 보이면 그 경계는 숨깁니다.
OUTLINE_HLSL = """float2 UV = GetDefaultSceneTextureUV(Parameters, 13);
float2 P = View.BufferSizeAndInvSize.zw * Thickness;
float D = SceneTextureLookup(UV, 13, false).r;
float R = SceneTextureLookup(UV + float2(P.x, 0), 13, false).r;
float L = SceneTextureLookup(UV - float2(P.x, 0), 13, false).r;
float U = SceneTextureLookup(UV + float2(0, P.y), 13, false).r;
float B = SceneTextureLookup(UV - float2(0, P.y), 13, false).r;
float E = max(max(abs(R - D), abs(L - D)), max(abs(U - D), abs(B - D)));
float Near = min(min(D, min(R, L)), min(U, B));
float Visible = step(Near * 0.97, SceneTextureLookup(UV, 1, false).r);
float Edge = saturate((E / max(Near, 1.0) - Threshold) * 40.0) * Visible;
float3 Color = lerp(Base.rgb, OutlineColor.rgb, Edge * Opacity);
float2 F = View.BufferSizeAndInvSize.zw * FocusThickness;
float Inside = step(abs(Stencil - FocusStencil), 0.5);
float Ring = 0.0;
for (int i = 0; i < 12; i++)
{
    float2 O = float2(cos(i * 0.5236), sin(i * 0.5236)) * F;
    Ring = max(Ring, step(abs(SceneTextureLookup(UV + O, 25, false).r - FocusStencil), 0.5));
}
Ring *= 1.0 - Inside;
float Front = Inside * step(D * 0.97, SceneTextureLookup(UV, 1, false).r);
Color = lerp(Color, FocusColor.rgb, Ring * FocusOpacity);
return lerp(Color, FocusColor.rgb, Front * FocusFill);"""
# The focused building writes FocusStencil (custom stencil, texture 25; needs r.CustomDepth=3).
# It gets a thick FocusColor ring drawn through occluders and a faint fill on its visible pixels.
# 포커스된 건물은 FocusStencil(커스텀 스텐실, 텍스처 25, r.CustomDepth=3 필요)을 씁니다.
# 가려도 보이는 두꺼운 FocusColor 테두리와 보이는 픽셀에 옅은 채움을 받습니다.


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


QUEST_ONLY = "-TownQuestAndGear" in COMMAND_LINE
GEAR_FOLDERS = ("/Slot5_Gloves", "/Slot6_Boots", "/QuestGiver")
GEAR_LABELS = ("_Slot5_GloveShop", "_Slot6_BootShop", "_QuestGiver")
ROG_GLOVES = "/Game/ROG_Modular_Armor/Accessories_Robes/ROG_CodeSpartan/ROG_Male/Gloves/Meshes/"
# Quest board on the plaza edge facing the gate road; development values kept clear of the plaza props.
# 성문 길을 바라보는 광장 가장자리의 퀘스트 게시판이며 광장 소품을 피한 개발 초기값입니다.
QUEST_SPOT = (-250.0, -450.0)


def quest_and_gear(builder, theme):
    # Slot 6 glove shop and slot 7 boot shop take the two keep-side houses; their cameras lean toward the keep to clear the neighbouring shop.
    # 슬롯 6 장갑 상점과 슬롯 7 신발 상점은 성채 쪽 집 두 채를 쓰며 카메라는 이웃 상점을 피해 성채 쪽으로 비켜 섭니다.
    gloves = builder.folder + "/Slot5_Gloves"
    builder.mesh(DUNGEON + "/furniture/SM_PROP_table_dungeon_01", 1500, -1650, yaw=45.0, size=200.0, folder=gloves)
    builder.mesh(ROG_GLOVES + "SM_Gloves1_Heavy_T1", 1500, -1650, yaw=45.0, size=70.0, z=80.0, folder=gloves)
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02", 1750, -1450, yaw=45.0, size=160.0, folder=gloves)
    themed_building(builder, theme, 5, builder.label_prefix + "_Slot5_GloveShop", 2300, -2300, 0.0, (650.0, 650.0, 500.0), (1600.0, -500.0, 900.0))
    boots = builder.folder + "/Slot6_Boots"
    for x, y, prop, size in ((1500, 1650, "/container/SM_PROP_crate_dungeon_01", 110.0), (1650, 1500, "/container/SM_PROP_sack_dungeon_01", 80.0),
                             (1350, 1800, "/container/SM_PROP_sack_dungeon_01", 80.0)):
        builder.mesh(DUNGEON + prop, x, y, yaw=(x + y) % 360, size=size, folder=boots)
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02", 1750, 1450, yaw=-45.0, size=160.0, folder=boots)
    themed_building(builder, theme, 6, builder.label_prefix + "_Slot6_BootShop", 2300, 2300, 0.0, (650.0, 650.0, 500.0), (1600.0, 500.0, 900.0))
    quest = builder.folder + "/QuestGiver"
    x, y = QUEST_SPOT
    # The NPC faces the gate road and the overview camera; its quest table stands behind it on the plaza side.
    # NPC는 성문 길과 전경 카메라를 바라보며 퀘스트 탁자는 그 뒤 광장 쪽에 둡니다.
    toward_plaza = math.radians(plaza_yaw(x, y))
    behind = (x + math.cos(toward_plaza) * 130.0, y + math.sin(toward_plaza) * 130.0)
    builder.mesh(DUNGEON + "/furniture/SM_PROP_table_dungeon_01", behind[0], behind[1], yaw=plaza_yaw(x, y) + 90.0, size=170.0, folder=quest)
    builder.mesh(DUNGEON + "/small_deco/SM_PROP_scroll_dungeon_01", behind[0], behind[1], yaw=30.0, size=45.0, z=75.0, folder=quest)
    builder.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_01", behind[0] + 90.0, behind[1] - 90.0, yaw=plaza_yaw(x, y) + 90.0, size=170.0, folder=quest)
    quest_npc(builder, x, y, plaza_yaw(x, y) + 180.0, quest, builder.label_prefix + "_QuestNpc")
    actor = themed_building(builder, theme, 0, builder.label_prefix + "_QuestGiver", x, y, 0.0, (220.0, 220.0, 250.0), (-650.0, 0.0, 260.0))
    actor.set_editor_property("quest_giver", True)
    return actor


QUEST_NPC_MESH = "/Game/Primitive_Characters_Pack/Mesh/Primitive_01/Mesh_UE4/Full/SK_Primitive_Charater_01_02"
QUEST_NPC_IDLE = "/Game/Primitive_Characters_Pack/Demoscene_UE4/Animations/ThirdPersonIdle"
# Slightly larger than the party so the NPC reads from the overview camera; development value.
# 전경 카메라에서 알아보도록 파티보다 조금 크게 두는 개발 초기값입니다.
QUEST_NPC_SCALE = 1.4


def quest_npc(builder, x, y, facing, folder, label):
    mesh = require(unreal.load_asset(QUEST_NPC_MESH), "Missing NPC mesh " + QUEST_NPC_MESH)
    # Skeletal characters face +Y, so turn them a quarter back to face the given yaw.
    # 스켈레탈 캐릭터는 +Y를 보므로 주어진 방향을 보도록 90도 돌립니다.
    actor = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, builder.world(x, y), unreal.Rotator(0.0, 0.0, facing - 90.0))
    component = actor.skeletal_mesh_component
    component.set_skinned_asset_and_update(mesh, True)
    actor.set_actor_scale3d(unreal.Vector(QUEST_NPC_SCALE, QUEST_NPC_SCALE, QUEST_NPC_SCALE))
    idle = unreal.load_asset(QUEST_NPC_IDLE)
    if idle and idle.get_editor_property("skeleton") == mesh.get_editor_property("skeleton"):
        component.override_animation_data(idle, True, True, 0.0, 1.0)
    else:
        unreal.log_warning("Quest NPC idle skipped: skeleton mismatch")
    actor.set_actor_label(label)
    actor.set_folder_path(folder)
    return actor


def place_quest_and_gear():
    # Replace only this tool's quest and gear actors in all three towns.
    # 세 마을에서 이 도구가 만든 퀘스트·장비 액터만 교체합니다.
    for actor in ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()).endswith(GEAR_FOLDERS) or actor.get_actor_label().endswith(GEAR_LABELS):
            ACTORS.destroy_actor(actor)
    placed = []
    for origin, folder, prefix, theme in ((TOWN_ORIGIN, "Town", "TownBuilding", "Town.Theme.Basic"),
                                          (SNOW_ORIGIN, "TownSnow", "TownSnowBuilding", "Town.Theme.Snow"),
                                          (VOLCANO_ORIGIN, "TownVolcano", "TownVolcanoBuilding", "Town.Theme.Volcano")):
        builder = TownBuilder(unreal.Vector(*origin))
        builder.folder = folder
        builder.label_prefix = prefix
        quest_and_gear(builder, theme)
        placed.append(prefix)
    return placed


def add_quest_and_gear():
    # Place the quest and gear buildings, save, then reapply polish so the new shops get fill lights and outlines.
    # 퀘스트·장비 건물을 배치해 저장한 뒤 다듬기를 다시 적용해 새 상점에도 보조광과 외곽선을 둡니다.
    world = load_town()
    placed = place_quest_and_gear()
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    polish()
    buildings = [describe(actor) | {"slot": actor.get_editor_property("slot_index"), "quest_giver": actor.get_editor_property("quest_giver")}
                 for actor in ACTORS.get_all_level_actors() if isinstance(actor, unreal.TownBuilding) and actor.get_actor_label().endswith(GEAR_LABELS)]
    write_report("QuestAndGear.json", {"towns": placed, "buildings": buildings, "gameplay_test": "not run"})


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


def volcano_house(x, y):
    # SM_House_01 is a flat construction stage (79 cm tall), so houses pick from the finished SM_House_02-04.
    # SM_House_01은 높이 79cm의 평평한 건설 단계라 집은 완성형 SM_House_02~04 중에서 고릅니다.
    return CROPOUT + "/Building/SM_House_0" + str(2 + int(abs(x + y) / 100) % 3)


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
        builder.mesh(volcano_house(x, y), x, y, yaw=yaw, size=950.0, folder=folder + "/Houses", material=basalt)
    gate_shops(builder, theme)
    for index, (x, y) in enumerate(((3300, -2600), (3300, 2600), (1700, -3200), (1700, 3200), (-1900, -1900), (-1900, 1900))):
        builder.mesh(CROPOUT + "/Crops/SM_Stone_0" + str(index % 3 + 1), x, y, yaw=(x + y) % 360, size=420.0, folder=folder + "/Rocks", material=basalt)
    for x, y in ((-900, -700), (-900, 700), (1500, -800), (1500, 800)):
        builder.mesh("/Game/Dungeon_Modular_V1/Meshes/SM_Brazier_01", x, y, size=100.0, folder=folder + "/Props")
    return overview_camera(builder, OVERVIEW_OFFSET, OVERVIEW_TARGET, theme, "TownVolcanoOverviewCamera")


def outline_material(rebuild=False):
    # An existing material keeps designer edits; only the explicit -TownFocus mode rebuilds its graph.
    # 기존 머티리얼은 디자이너 수정을 유지하며 명시적인 -TownFocus 모드만 그래프를 다시 만듭니다.
    lib = unreal.MaterialEditingLibrary
    if ASSETS.does_asset_exist(OUTLINE_MATERIAL):
        material = unreal.load_asset(OUTLINE_MATERIAL)
        if not rebuild:
            return material
        lib.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Town_Outline", MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    require(material, "Could not create outline material")
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    scene = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -700, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    stencil = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -700, -160)
    stencil.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_CUSTOM_STENCIL)
    custom = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", OUTLINE_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "TownOutline")
    names = ("Base", "Stencil", "Thickness", "Threshold", "OutlineColor", "Opacity", "FocusStencil", "FocusThickness", "FocusOpacity", "FocusFill", "FocusColor")
    inputs = []
    for name in names:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    require(lib.connect_material_expressions(scene, "Color", custom, "Base"), "Could not connect scene color")
    stencil_mask = lib.create_material_expression(material, unreal.MaterialExpressionComponentMask, -500, -160)
    stencil_mask.set_editor_property("r", True)
    require(lib.connect_material_expressions(stencil, "Color", stencil_mask, ""), "Could not connect stencil")
    require(lib.connect_material_expressions(stencil_mask, "", custom, "Stencil"), "Could not connect stencil mask")
    # Designer-tunable parameters; values are development defaults. FocusStencil must match ATownBuilding.FocusStencilValue.
    # 디자이너가 조정하는 파라미터이며 값은 개발 초기값입니다. FocusStencil은 ATownBuilding.FocusStencilValue와 같아야 합니다.
    scalars = (("Thickness", 1.5), ("Threshold", 0.035), ("Opacity", 0.9), ("FocusStencil", 1.0), ("FocusThickness", 3.0), ("FocusOpacity", 1.0), ("FocusFill", 0.12))
    for row, (name, value) in enumerate(scalars):
        parameter = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -700, 200 + row * 120)
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", value)
        require(lib.connect_material_expressions(parameter, "", custom, name), "Could not connect " + name)
    for row, (name, value) in enumerate((("OutlineColor", unreal.LinearColor(0.02, 0.018, 0.015, 1.0)), ("FocusColor", unreal.LinearColor(1.0, 0.72, 0.22, 1.0)))):
        color = lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -700, 200 + (len(scalars) + row) * 120)
        color.set_editor_property("parameter_name", name)
        color.set_editor_property("default_value", value)
        require(lib.connect_material_expressions(color, "", custom, name), "Could not connect " + name)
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
    world = load_town()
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
    place_quest_and_gear()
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
    world = load_town()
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
        elif isinstance(actor, unreal.TownBuilding) and not actor.get_editor_property("departure") and actor.get_editor_property("slot_index") in (1, 2, 5, 6):
            lights.append(fill_light(actor).get_actor_label())
    exits = town_exits()
    outlined = flag_shop_outlines()
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    write_report("Polish.json", {"cameras": cameras, "fill_lights": lights, "exits": exits, "outlined": outlined, "gameplay_test": "not run"})


EXIT_FOLDER = "TownFX/Exits"
# The stretch of every town's gate road that the overview camera still frames; development values matched to the gate road mesh.
# 전경 카메라에 보이는 모든 마을 성문 길 구간이며 성문 길 메시에 맞춘 개발 초기값입니다.
EXIT_CENTER = (-2000.0, 0.0)
EXIT_HALF_EXTENT = (500.0, 380.0, 200.0)


def town_exits():
    # One departure per town: clicking the gate road leaves for the next combat.
    # 마을마다 출발 지점 하나를 두며 성문 길을 클릭하면 다음 전투로 떠납니다.
    for actor in ACTORS.get_all_level_actors():
        if str(actor.get_folder_path()) == EXIT_FOLDER:
            ACTORS.destroy_actor(actor)
    placed = []
    for theme, origin in (("Town.Theme.Basic", TOWN_ORIGIN), ("Town.Theme.Snow", SNOW_ORIGIN), ("Town.Theme.Volcano", VOLCANO_ORIGIN)):
        location = unreal.Vector(origin[0] + EXIT_CENTER[0], origin[1] + EXIT_CENTER[1], origin[2])
        actor = ACTORS.spawn_actor_from_class(unreal.TownBuilding, location, unreal.Rotator(0.0, 0.0, 0.0))
        actor.set_actor_label("TownExit_" + theme.rsplit(".", 1)[1])
        actor.set_folder_path(EXIT_FOLDER)
        actor.set_editor_property("departure", True)
        actor.set_editor_property("town_tag", make_town_tag(theme))
        box = actor.get_component_by_class(unreal.BoxComponent)
        box.set_box_extent(unreal.Vector(*EXIT_HALF_EXTENT), False)
        box.set_relative_location(unreal.Vector(0.0, 0.0, EXIT_HALF_EXTENT[2]), False, False)
        placed.append(actor.get_actor_label())
    return placed


def flag_shop_outlines():
    # The outline material draws only custom-depth edges, so only meshes standing inside a shop's click volume write custom depth.
    # Ground and wall pieces under a shop are excluded so the plaza never gets outlined.
    # 외곽선 머티리얼은 커스텀 뎁스 경계만 그리므로 상점 클릭 범위 안에 선 메시만 커스텀 뎁스를 씁니다.
    # 상점 아래의 바닥·성벽 조각은 제외해 광장에 외곽선이 생기지 않게 합니다.
    boxes = []
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.TownBuilding) and not actor.get_editor_property("departure"):
            box = actor.get_component_by_class(unreal.BoxComponent)
            boxes.append((box.get_world_transform(), box.get_unscaled_box_extent()))
    flagged = []
    for actor in ACTORS.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        folder = str(actor.get_folder_path())
        origin, extent = bounds(actor)
        inside = False
        if not folder.endswith(("/Ground", "/Walls")) and max(extent.x, extent.y) >= 150.0:
            for transform, half in boxes:
                local = transform.inverse_transform_location(origin)
                if abs(local.x) <= half.x * 1.1 and abs(local.y) <= half.y * 1.1:
                    inside = True
                    break
        actor.static_mesh_component.set_editor_property("render_custom_depth", inside)
        if inside:
            flagged.append(folder + "/" + actor.get_actor_label())
    return flagged


FOCUS_ONLY = "-TownFocus" in COMMAND_LINE


def focus_highlights():
    # Bake each building's focus highlight: rebuild the outline material, then list the meshes standing in its click volume
    # (shop meshes, plus the quest NPC's skeletal mesh) and place its focus light in front of the volume. Rerunning overwrites both.
    # 건물마다 포커스 강조를 굽습니다. 외곽선 머티리얼을 다시 만들고 클릭 범위 안에 선 메시(상점 메시와 퀘스트 NPC 스켈레탈 메시)를
    # 강조 목록에 넣으며 포커스 조명을 범위 앞에 둡니다. 다시 실행하면 둘 다 덮어씁니다.
    world = load_town()
    outline_material(rebuild=True)
    candidates = []
    for actor in ACTORS.get_all_level_actors():
        folder = str(actor.get_folder_path())
        if folder.endswith(("/Ground", "/Walls")):
            continue
        if isinstance(actor, unreal.SkeletalMeshActor):
            candidates.append((actor, bounds(actor)[0]))
        elif isinstance(actor, unreal.StaticMeshActor):
            origin, extent = bounds(actor)
            if max(extent.x, extent.y) >= 150.0:
                candidates.append((actor, origin))
    report = []
    for building in ACTORS.get_all_level_actors():
        if not isinstance(building, unreal.TownBuilding):
            continue
        box = building.get_component_by_class(unreal.BoxComponent)
        transform = box.get_world_transform()
        half = box.get_unscaled_box_extent()
        highlighted = []
        if not building.get_editor_property("departure"):
            for actor, origin in candidates:
                local = transform.inverse_transform_location(origin)
                if abs(local.x) <= half.x * 1.1 and abs(local.y) <= half.y * 1.1:
                    highlighted.append(actor)
        building.set_editor_property("highlight_actors", highlighted)
        # In front of the volume (+X faces the focus camera) at its top; development values.
        # 범위 앞(+X가 포커스 카메라 쪽) 윗부분에 두는 개발 초기값입니다.
        center = box.get_editor_property("relative_location")
        light = building.get_component_by_class(unreal.PointLightComponent)
        light.set_relative_location(unreal.Vector(center.x + half.x + 250.0, center.y, center.z + half.z * 0.5), False, False)
        light.set_editor_property("attenuation_radius", max(half.x, half.y, half.z) * 2.0 + 800.0)
        report.append({"building": building.get_actor_label(), "highlight": [actor.get_actor_label() for actor in highlighted]})
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, TOWN_MAP), "Could not save Town")
    write_report("Focus.json", {"outline_material": OUTLINE_MATERIAL, "buildings": report})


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
    world = load_town()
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
    elif QUEST_ONLY:
        add_quest_and_gear()
    elif POLISH_ONLY:
        polish()
    elif FOCUS_ONLY:
        focus_highlights()
    elif SCREENSHOT_ONLY:
        screenshots()
    else:
        # The Town level is authored in the editor; choose an update mode explicitly.
        # 마을 레벨은 에디터에서 제작하므로 갱신 모드를 명시적으로 선택합니다.
        raise RuntimeError("Choose -TownInventoryOnly, -TownThemes, -TownPolish, -TownFocus or -TownScreenshot; creating Town from Gameplay was removed")
