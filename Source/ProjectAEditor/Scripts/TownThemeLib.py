import json
import math
from pathlib import Path

import unreal


# Shared editor-time helpers for baking themed town levels; runtime code only streams the saved levels.
# 테마 마을 레벨을 굽는 에디터 공용 도구이며 런타임은 저장된 레벨을 스트리밍만 합니다.
ROOT = Path(unreal.Paths.project_dir()).resolve()
OUTPUT = ROOT / "Saved/Automation/TownThemes"
LEVEL_DIR = "/Game/User_JeHoon/LEVEL/Towns"
THEME_DIR = "/Game/User_JeHoon/Town/Themes"
MATERIAL_DIR = "/Game/User_JeHoon/Town/Materials"
OUTLINE_MATERIAL = MATERIAL_DIR + "/M_Town_Outline"
GROUND_MATERIAL = MATERIAL_DIR + "/M_TownGround"
ASSETS = unreal.EditorAssetLibrary
ACTORS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
LEVELS = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
MEL = unreal.MaterialEditingLibrary
# Generated actors live under this folder so a rebuild replaces only them and keeps hand-placed actors.
# 생성 액터는 이 폴더 아래에 두어 다시 굽기가 생성물만 교체하고 직접 배치한 액터는 유지합니다.
GENERATED = "Generated"
# Material instances are kept when they exist so designer tweaks survive; set True only to re-apply recipe values on purpose.
# 머티리얼 인스턴스는 있으면 유지해 디자이너 조정을 보존하며 레시피 값을 의도적으로 다시 적용할 때만 True로 둡니다.
OVERWRITE_MATERIALS = False

# Asset roots referenced in place (never copied into User_JeHoon).
# 원래 경로에서 직접 참조하는 에셋 루트입니다(User_JeHoon으로 복사하지 않음).
CROPOUT = "/Game/Environment/Meshes"
DUNGEON = "/Game/Fantastic_Dungeon_Pack/meshes/props"
DMV = "/Game/Dungeon_Modular_V1/Meshes"
ICE = "/Game/InfinityBladeIceLands/Environments/Ice"
KOBO = "/Game/Kobo_Nature/Meshes"
ORASOT = "/Game/Orasot_Bundle"
BIOMS = ORASOT + "/Stylized_Landscape_5_Bioms"
FOREST = ORASOT + "/StylizedForestLandscape/Meshes"
LOWPOLY = ORASOT + "/LowPolyForestVol2/StaticMeshes/Environment"

IDLE_HUMAN = "/Game/Fantasy_Pack/Animations/2Without_Weapon/Anim_Idle_Without_Weapon"
NPC = {
    "dwarf": "/Game/Fantasy_Pack/Characters/Dwarf/Mesh/SK_Dwarf",
    "knight": "/Game/Fantasy_Pack/Characters/RPG_Knight/Mesh/SK_Knight_Full",
    "viking": "/Game/Fantasy_Pack/Characters/Viking_Ulf/Mesh/SK_Ulf_Full",
    "barbarian": "/Game/Fantasy_Pack/Characters/Barbarian/Mesh/SK_Barbarian_Full",
    "hooded": "/Game/Fantasy_Pack/Characters/Fantasy_Barbarian/Mesh/SK_Fantasy_Barbarian_Full",
    "warrior": "/Game/Fantasy_Pack/Characters/Warrior/Mesh/SK_Warrior",
    "skeleton": "/Game/Skeleton_Guard/Mesh_UE4/Full/SKM_Skeleton_Guard",
    "golem": "/Game/Fantasy_Pack/Characters/Golem/Mesh/SK_Golem",
    "orc": "/Game/Fantasy_Pack/Characters/Orc_Hummer/Mesh/SK_Orc_Hummer",
    "troll": "/Game/Fantasy_Pack/Characters/Troll/Mesh/SK_Troll",
}
# Creature meshes with their own idle; used as residents, landmarks and flying ambience.
# 고유 대기 동작이 있는 생물 메시이며 주민·랜드마크·비행 분위기 연출에 씁니다.
CREATURE_DIR = "/Game/StylizedCreaturesBundle"
CREATURES = {
    "eagle": (CREATURE_DIR + "/Meshes/Eagle/SK_Eagle", CREATURE_DIR + "/Animations/Eagle/A_Eagle_Idle_Fly"),
    "bat": (CREATURE_DIR + "/Meshes/Bat/SK_Bat", CREATURE_DIR + "/Animations/Bat/A_Bat_Fly_Idle"),
    "spider": (CREATURE_DIR + "/Meshes/Spider/SK_Spider", CREATURE_DIR + "/Animations/Spider/A_Spider_idle"),
    "cat": (CREATURE_DIR + "/Meshes/Cat/SK_Cat", CREATURE_DIR + "/Animations/Cat/A_Cat_idle"),
    "toad": (CREATURE_DIR + "/Meshes/Toad/SK_Toad", CREATURE_DIR + "/Animations/Toad/A_Toad_idle"),
}
# Each character pack ships its own copy of the UE4 mannequin skeleton, so the idle is chosen by the mesh's skeleton.
# 캐릭터 팩마다 UE4 마네킹 스켈레톤 사본이 따로 있으므로 대기 애니메이션은 메시의 스켈레톤으로 고릅니다.
IDLES = {
    "/Game/Fantasy_Pack/DemoScene/Mesh/UE4_Mannequin_Skeleton": IDLE_HUMAN,
    "/Game/Primitive_Characters_Pack/Demoscene_UE4/Mesh/UE4_Mannequin_Skeleton": "/Game/Primitive_Characters_Pack/Demoscene_UE4/Animations/ThirdPersonIdle",
    "/Game/Skeleton_Guard/Demoscene_UE4/Mesh/UE4_Mannequin_Skeleton": "/Game/Skeleton_Guard/Demoscene_UE4/Animations/ThirdPersonIdle",
    "/Game/Fantasy_Pack/Characters/Orc_Hummer/Mesh/SK_Orc_Hummer_Skeleton": "/Game/Fantasy_Pack/Characters/Orc_Hummer/Animations/Anim_Orc_Hummer_Idle",
    "/Game/Fantasy_Pack/Characters/Troll/Mesh/SK_Troll_Skeleton": "/Game/Fantasy_Pack/Characters/Troll/Animations/Anim_Troll_Idle",
}
AUTO_IDLE = "auto"
NPC["primitive1_1"] = "/Game/Primitive_Characters_Pack/Mesh/Primitive_01/Mesh_UE4/Full/SK_Primitive_Charater_01_01"
NPC["primitive1_2"] = "/Game/Primitive_Characters_Pack/Mesh/Primitive_01/Mesh_UE4/Full/SK_Primitive_Charater_01_02"
NPC["primitive2_1"] = "/Game/Primitive_Characters_Pack/Mesh/Primitive_02/Mesh_UE4/Full/SK_Primitive_02_Full"
for index in (3, 4, 5):
    for variant in (1, 2):
        NPC["primitive%d_%d" % (index, variant)] = "/Game/Primitive_Characters_Pack/Mesh/Primitive_0%d/Mesh_UE4/Full/SK_Primitive_0%d_Full_0%d" % (index, index, variant)

# Shop slot order shared by every town (TOWNS.csv columns): weapon, helmet, accessory, armor, potion, gloves, boots.
# 모든 마을이 공유하는 상점 슬롯 순서(TOWNS.csv 열)입니다: 무기·투구·액세서리·갑옷·물약·장갑·신발.
SLOT_NAMES = ("Weapon", "Helmet", "Accessory", "Armor", "Potion", "Gloves", "Boots")
# Potions are gone, so their slot has no shop. A town with encounters stands its host on that lot instead.
# 물약이 없어 그 슬롯에는 상점을 짓지 않는다. 인카운터가 있는 마을은 그 터에 담당자를 세운다.
CLOSED_SLOT = 4
SHOP_SLOTS = tuple(slot for slot in range(7) if slot != CLOSED_SLOT)

WEAPONS = "/Game/Weapon_Pack/Mesh"
ROG = "/Game/ROG_Modular_Armor"
ROG_ACC = ROG + "/Accessories_Robes/UE4_Mannequin"
POTION = "/Game/PurePoly/FreeLowPolyFantasyRPGWeapons/Meshes/SM_PP_Theme_06_Potion_002_PP_Theme_06_Potion_002"
HELM = ROG + "/Armor_Cloth/UE4_Mannequin/Helms/SkeletalMeshes/Base/SK_Helm0_Hunt_T4_dub"
BOOTS = ROG + "/Armor_Cloth/UE4_Mannequin/Boots/SkeletalMeshes/Base/SK_Boots2_Light_T7_1_dub"

# Goods that tell each shop slot apart at a glance; every town reuses them on its own stall or building style.
# 상점 슬롯을 한눈에 구분하게 하는 상품이며 모든 마을이 자기 가판대·건물 양식 위에 재사용합니다.
# Entries: (kind, path, size) where kind is "table" (on the counter), "side" (standing next to it) or "skeletal" (on the counter).
# 항목: (종류, 경로, 크기)이며 종류는 table(계산대 위), side(옆에 세움), skeletal(계산대 위 스켈레탈)입니다.
GOODS = {
    0: [("side", WEAPONS + "/Props/Interior/SM_Weapon_rack_1", 230.0), ("table", WEAPONS + "/Weapons/Weapons_Kit/SM_Sword", 120.0), ("table", WEAPONS + "/Weapons/Weapons_Kit/SM_Axe", 90.0), ("table", WEAPONS + "/Weapons/Weapons_Kit/SM_Mace", 80.0)],
    1: [("skeletal", HELM, 1.6), ("skeletal", HELM, 1.6), ("side", WEAPONS + "/Weapons/Weapons_Kit/SM_Shield", 120.0)],
    2: [("table", DUNGEON + "/container/SM_PROP_chest_dungeon_02", 80.0), ("table", DUNGEON + "/small_deco/SM_PROP_goldpile_dungeon_02", 60.0), ("table", DUNGEON + "/light/SM_PROP_candle_dungeon_05", 30.0), ("table", DUNGEON + "/small_deco/SM_PROP_coin_dungeon_02", 25.0)],
    3: [
        ("armor", ROG_ACC + "/Robes/Meshes/SM_Chest2_Light_T2", 1.5), ("armor", ROG_ACC + "/Shoulders/Meshes/SM_Shoulders_Heavy_T5", 1.5),
        ("side", WEAPONS + "/Weapons/Weapons_Kit/SM_Shield", 110.0), ("table", ROG_ACC + "/Shoulders/Meshes/SM_Shoulders_Heavy_T3", 97.0),
        ("table", ROG_ACC + "/Shoulders/Meshes/SM_Shoulders_Barb_T4", 97.0),
    ],
    4: [("side", "/Game/Dungeon_Modular_V1/Meshes/SM_Cauldron_01", 140.0), ("table", POTION, 45.0), ("table", DUNGEON + "/small_deco/SM_PROP_bottle_dungeon_03", 30.0), ("table", DUNGEON + "/small_deco/SM_PROP_bottle_dungeon_07", 30.0), ("table", DUNGEON + "/small_deco/SM_PROP_bottle_dungeon_12", 30.0)],
    5: [
        ("table", ROG_ACC + "/Gloves/Meshes/SM_Gloves1_Heavy_T3", 112.0), ("table", ROG_ACC + "/Gloves/Meshes/SM_Gloves1_Medium_T2", 112.0),
        ("side", DUNGEON + "/container/SM_PROP_crate_dungeon_01", 110.0),
    ],
    6: [("skeletal", BOOTS, 1.6), ("skeletal", BOOTS, 1.6), ("side", DUNGEON + "/container/SM_PROP_sack_dungeon_03", 100.0)],
}


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def make_tag(name):
    tag = unreal.GameplayTag()
    tag.import_text('(TagName="' + name + '")')
    require(name in tag.export_text(), "Unregistered gameplay tag " + name)
    return tag


def vec(x, y, z=0.0):
    return unreal.Vector(float(x), float(y), float(z))


def look_rotation(source, target):
    return unreal.MathLibrary.find_look_at_rotation(source, target)


def ground_material():
    # World-aligned stylized ground: tiled base texture times tint, broken up by a large noise, with optional emissive flow.
    # 월드 정렬 스타일 지면이며 타일 텍스처×색조에 큰 노이즈로 얼룩을 주고 선택적으로 흐르는 발광을 더합니다.
    if ASSETS.does_asset_exist(GROUND_MATERIAL):
        return unreal.load_asset(GROUND_MATERIAL)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_TownGround", MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    require(material, "Could not create ground material")

    def node(cls, x, y):
        return MEL.create_material_expression(material, cls, x, y)

    def scalar(name, value, x, y):
        expression = node(unreal.MaterialExpressionScalarParameter, x, y)
        expression.set_editor_property("parameter_name", name)
        expression.set_editor_property("default_value", value)
        return expression

    def color(name, value, x, y):
        expression = node(unreal.MaterialExpressionVectorParameter, x, y)
        expression.set_editor_property("parameter_name", name)
        expression.set_editor_property("default_value", unreal.LinearColor(*value))
        return expression

    world = node(unreal.MaterialExpressionWorldPosition, -1600, 0)
    mask = node(unreal.MaterialExpressionComponentMask, -1400, 0)
    mask.set_editor_property("r", True)
    mask.set_editor_property("g", True)
    MEL.connect_material_expressions(world, "", mask, "")
    time = node(unreal.MaterialExpressionTime, -1600, 200)
    flow = color("FlowSpeed", (0.0, 0.0, 0.0, 0.0), -1600, 300)
    flow_mask = node(unreal.MaterialExpressionComponentMask, -1400, 300)
    flow_mask.set_editor_property("r", True)
    flow_mask.set_editor_property("g", True)
    MEL.connect_material_expressions(flow, "", flow_mask, "")
    flow_offset = node(unreal.MaterialExpressionMultiply, -1200, 250)
    MEL.connect_material_expressions(time, "", flow_offset, "A")
    MEL.connect_material_expressions(flow_mask, "", flow_offset, "B")
    moved = node(unreal.MaterialExpressionAdd, -1050, 100)
    MEL.connect_material_expressions(mask, "", moved, "A")
    MEL.connect_material_expressions(flow_offset, "", moved, "B")
    tiling = scalar("Tiling", 400.0, -1050, -100)
    uv = node(unreal.MaterialExpressionDivide, -850, 0)
    MEL.connect_material_expressions(moved, "", uv, "A")
    MEL.connect_material_expressions(tiling, "", uv, "B")
    base = node(unreal.MaterialExpressionTextureSampleParameter2D, -650, 0)
    base.set_editor_property("parameter_name", "BaseTexture")
    base.set_editor_property("texture", unreal.load_asset(BIOMS + "/Biom_Green/Textures/T_Grass"))
    MEL.connect_material_expressions(uv, "", base, "UVs")
    macro_tiling = scalar("MacroTiling", 3500.0, -1050, 450)
    macro_uv = node(unreal.MaterialExpressionDivide, -850, 400)
    MEL.connect_material_expressions(mask, "", macro_uv, "A")
    MEL.connect_material_expressions(macro_tiling, "", macro_uv, "B")
    noise = node(unreal.MaterialExpressionTextureSampleParameter2D, -650, 400)
    noise.set_editor_property("parameter_name", "MacroTexture")
    noise.set_editor_property("texture", unreal.load_asset(BIOMS + "/Global/Textures/T_Noise"))
    MEL.connect_material_expressions(macro_uv, "", noise, "UVs")
    macro_dark = scalar("MacroDarken", 0.7, -450, 550)
    one = node(unreal.MaterialExpressionConstant, -450, 650)
    one.set_editor_property("r", 1.0)
    macro = node(unreal.MaterialExpressionLinearInterpolate, -250, 450)
    MEL.connect_material_expressions(macro_dark, "", macro, "A")
    MEL.connect_material_expressions(one, "", macro, "B")
    MEL.connect_material_expressions(noise, "R", macro, "Alpha")
    tint = color("Tint", (1.0, 1.0, 1.0, 1.0), -450, -200)
    tinted = node(unreal.MaterialExpressionMultiply, -250, -50)
    MEL.connect_material_expressions(base, "RGB", tinted, "A")
    MEL.connect_material_expressions(tint, "", tinted, "B")
    final = node(unreal.MaterialExpressionMultiply, -50, 100)
    MEL.connect_material_expressions(tinted, "", final, "A")
    MEL.connect_material_expressions(macro, "", final, "B")
    MEL.connect_material_property(final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(scalar("Roughness", 0.9, -250, 800), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar("Specular", 0.2, -250, 900), "", unreal.MaterialProperty.MP_SPECULAR)
    # Emissive = EmissiveColor * base luminance * macro noise, black by default; lava and glowing ground raise it.
    # 발광 = EmissiveColor × 기본 밝기 × 큰 노이즈이며 기본은 검정이고 용암·발광 지면이 올립니다.
    emissive_color = color("EmissiveColor", (0.0, 0.0, 0.0, 1.0), -450, 1000)
    emissive_a = node(unreal.MaterialExpressionMultiply, -250, 1000)
    MEL.connect_material_expressions(emissive_color, "", emissive_a, "A")
    MEL.connect_material_expressions(base, "R", emissive_a, "B")
    emissive = node(unreal.MaterialExpressionMultiply, -50, 1000)
    MEL.connect_material_expressions(emissive_a, "", emissive, "A")
    MEL.connect_material_expressions(noise, "R", emissive, "B")
    MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    require(ASSETS.save_loaded_asset(material), "Could not save ground material")
    return material


def ground_instance(name, texture, tint, tiling=400.0, macro=0.7, roughness=0.9, emissive=None, flow=None, macro_tiling=3500.0):
    # Material instances are kept when they exist so designer tweaks survive; pass overwrite through rebuild only.
    # 머티리얼 인스턴스가 있으면 유지해 디자이너 조정을 보존합니다.
    path = MATERIAL_DIR + "/" + name
    if ASSETS.does_asset_exist(path):
        if not OVERWRITE_MATERIALS:
            return unreal.load_asset(path)
        instance = unreal.load_asset(path)
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_DIR, unreal.MaterialInstanceConstant, factory)
    instance.set_editor_property("parent", ground_material())
    MEL.set_material_instance_texture_parameter_value(instance, "BaseTexture", require(unreal.load_asset(texture), "Missing texture " + texture))
    MEL.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(*tint, 1.0))
    MEL.set_material_instance_scalar_parameter_value(instance, "Tiling", tiling)
    MEL.set_material_instance_scalar_parameter_value(instance, "MacroTiling", macro_tiling)
    MEL.set_material_instance_scalar_parameter_value(instance, "MacroDarken", macro)
    MEL.set_material_instance_scalar_parameter_value(instance, "Roughness", roughness)
    if emissive:
        MEL.set_material_instance_vector_parameter_value(instance, "EmissiveColor", unreal.LinearColor(*emissive, 1.0))
    if flow:
        MEL.set_material_instance_vector_parameter_value(instance, "FlowSpeed", unreal.LinearColor(flow[0], flow[1], 0.0, 0.0))
    require(ASSETS.save_loaded_asset(instance), "Could not save " + path)
    return instance


def tint_instance(name, parent_path, vector_values=None, scalar_values=None, switches=None):
    # Tinted child of an existing pack material (never a copy of it) for town-specific palettes.
    # 마을 팔레트를 위한 기존 팩 머티리얼의 색조 자식 인스턴스이며 원본을 복사하지 않습니다.
    path = MATERIAL_DIR + "/" + name
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MATERIAL_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    instance.set_editor_property("parent", require(unreal.load_asset(parent_path), "Missing material " + parent_path))
    for key, value in (vector_values or {}).items():
        MEL.set_material_instance_vector_parameter_value(instance, key, unreal.LinearColor(*value))
    for key, value in (scalar_values or {}).items():
        MEL.set_material_instance_scalar_parameter_value(instance, key, value)
    for key, value in (switches or {}).items():
        MEL.set_material_instance_static_switch_parameter_value(instance, key, value)
        require(MEL.get_material_instance_static_switch_parameter_value(instance, key) == value, name + " " + key)
    if switches:
        MEL.update_material_instance(instance)
    require(ASSETS.save_loaded_asset(instance), "Could not save " + path)
    return instance


class Town:
    def __init__(self, key, tag, level_name):
        self.key = key
        self.tag = tag
        self.level = LEVEL_DIR + "/" + level_name
        self.count = 0
        self.shops = {}
        self.report = {"town": key, "level": self.level, "warnings": []}

    # ---------- level lifecycle ----------
    def open(self):
        if not ASSETS.does_asset_exist(self.level):
            require(LEVELS.new_level(self.level), "Could not create " + self.level)
        else:
            require(LEVELS.load_level(self.level), "Could not load " + self.level)
        # Rebuild replaces only generated actors; hand-placed or migrated actors stay.
        # 다시 굽기는 생성 액터만 교체하고 직접 배치하거나 이관한 액터는 유지합니다.
        generated = [actor for actor in ACTORS.get_all_level_actors() if str(actor.get_folder_path()).split("/")[0] == GENERATED]
        if generated:
            require(ACTORS.destroy_actors(generated), "Cannot clear " + self.level)
        return self

    def existing(self, label):
        for actor in ACTORS.get_all_level_actors():
            if actor.get_actor_label() == label:
                return actor
        return None

    def save(self):
        require(LEVELS.save_current_level(), "Could not save " + self.level)

    # ---------- placement ----------
    def mesh(self, path, x, y, yaw=0.0, size=None, scale=None, z=0.0, folder="Props", material=None, stretch=None, height=None, pitch=0.0, roll=0.0, ground=True, label=None, shadow=True, center=False, swap=None):
        asset = require(unreal.load_asset(path), "Missing mesh " + path)
        box = asset.get_bounding_box()
        width = max(box.max.x - box.min.x, box.max.y - box.min.y, 1.0)
        tall = max(box.max.z - box.min.z, 1.0)
        if stretch:
            factors = stretch
        else:
            factor = size / width if size else (height / tall if height else (scale or 1.0))
            factors = (factor, factor, factor)
        if center:
            # Move the pivot offset away so the mesh footprint is centred on (x, y); armor pieces keep mannequin offsets otherwise.
            # 피벗 오프셋을 상쇄해 메시 바닥 중심이 (x, y)에 오게 하며 갑옷 조각은 그렇지 않으면 마네킹 오프셋을 유지합니다.
            radians = math.radians(yaw)
            ox = (box.min.x + box.max.x) * 0.5 * factors[0]
            oy = (box.min.y + box.max.y) * 0.5 * factors[1]
            x -= ox * math.cos(radians) - oy * math.sin(radians)
            y -= ox * math.sin(radians) + oy * math.cos(radians)
        actor = ACTORS.spawn_actor_from_class(unreal.StaticMeshActor, vec(x, y, z), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
        component = actor.static_mesh_component
        component.set_static_mesh(asset)
        component.set_editor_property("cast_shadow", shadow)
        actor.set_actor_scale3d(vec(*factors))
        if ground and not pitch and not roll:
            # Rest the mesh on the given height regardless of its pivot.
            # 피벗과 관계없이 메시를 지정 높이 위에 올립니다.
            actor.set_actor_location(vec(x, y, z - box.min.z * factors[2]), False, False)
        elif ground:
            origin, extent = actor.get_actor_bounds(False)
            actor.set_actor_location(vec(x, y, z + (z - (origin.z - extent.z))), False, False)
        if material:
            for index in range(component.get_num_materials()):
                component.set_material(index, material)
        if swap:
            # Replace only the slots whose original material path contains a key, e.g. {"Leaves": pink} recolours foliage but keeps the bark.
            # 원래 머티리얼 경로에 키가 들어 있는 슬롯만 바꾸며 예를 들어 {"Leaves": 분홍}은 잎만 바꾸고 줄기는 유지합니다.
            for index in range(component.get_num_materials()):
                original = component.get_material(index)
                for key, replacement in swap.items():
                    if original and key in original.get_path_name():
                        component.set_material(index, replacement)
        self.count += 1
        actor.set_actor_label(label or ("%s_%s_%d" % (self.key, path.rsplit("/", 1)[1], self.count)))
        actor.set_folder_path(GENERATED + "/" + folder)
        return actor

    def creature(self, kind, x, y, facing, scale=1.0, z=0.0, folder="Creatures", start=0.0):
        path, anim = CREATURES[kind]
        return self.skeletal(path, x, y, facing, scale, anim, z=z, folder=folder, start=start)

    def scatter(self, paths, points, size_range, folder, material=None, seed=1, z=0.0, yaw_jitter=360.0):
        placed = []
        for index, (x, y) in enumerate(points):
            hashed = (index * 73856093 + seed * 19349663) & 0xFFFF
            size = size_range[0] + (size_range[1] - size_range[0]) * ((hashed % 997) / 996.0)
            yaw = (hashed % 3600) / 10.0 * (yaw_jitter / 360.0)
            placed.append(self.mesh(paths[hashed % len(paths)], x, y, yaw=yaw, size=size, z=z, folder=folder, material=material))
        return placed

    def ring(self, paths, radius, count, size_range, folder, material=None, seed=1, jitter=0.15, start=0.0, end=360.0, z=0.0, center=(0.0, 0.0)):
        points = []
        for index in range(count):
            angle = math.radians(start + (end - start) * (index + 0.5) / count)
            hashed = ((index + 1) * 2654435761 + seed * 97) & 0xFFFF
            r = radius * (1.0 + jitter * (((hashed % 1000) / 999.0) - 0.5) * 2.0)
            points.append((center[0] + math.cos(angle) * r, center[1] + math.sin(angle) * r))
        return self.scatter(paths, points, size_range, folder, material, seed, z)

    def skeletal(self, path, x, y, facing, scale=1.0, anim=None, z=0.0, folder="Npcs", label=None, play_rate=1.0, start=0.0):
        mesh = require(unreal.load_asset(path), "Missing skeletal mesh " + path)
        # Skeletal characters face +Y, so rotate a quarter back to face the given yaw.
        # 스켈레탈 캐릭터는 +Y를 보므로 주어진 방향을 보도록 90도 돌립니다.
        actor = ACTORS.spawn_actor_from_class(unreal.SkeletalMeshActor, vec(x, y, z), unreal.Rotator(0.0, 0.0, facing - 90.0))
        component = actor.skeletal_mesh_component
        component.set_skinned_asset_and_update(mesh, True)
        actor.set_actor_scale3d(vec(scale, scale, scale))
        if anim == AUTO_IDLE:
            anim = IDLES.get(mesh.get_editor_property("skeleton").get_path_name().split(".")[0])
            if not anim:
                self.report["warnings"].append("no idle for " + path)
        if anim:
            sequence = unreal.load_asset(anim)
            if sequence and sequence.get_editor_property("skeleton") == mesh.get_editor_property("skeleton"):
                component.override_animation_data(sequence, True, True, start, play_rate)
            else:
                self.report["warnings"].append("idle skipped for " + path)
        self.count += 1
        actor.set_actor_label(label or ("%s_%s_%d" % (self.key, path.rsplit("/", 1)[1], self.count)))
        actor.set_folder_path(GENERATED + "/" + folder)
        return actor

    def npc(self, key, x, y, facing, scale=1.25, anim=AUTO_IDLE, folder="Npcs", label=None, start=0.0):
        return self.skeletal(NPC[key], x, y, facing, scale, anim, folder=folder, label=label, start=start)

    def light(self, x, y, z, color, intensity=40.0, radius=1200.0, folder="Lights", shadows=False):
        actor = ACTORS.spawn_actor_from_class(unreal.PointLight, vec(x, y, z))
        component = actor.get_component_by_class(unreal.PointLightComponent)
        component.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        component.set_editor_property("intensity", intensity)
        component.set_editor_property("attenuation_radius", radius)
        component.set_editor_property("cast_shadows", shadows)
        component.set_editor_property("light_color", unreal.Color(r=color[0], g=color[1], b=color[2], a=255))
        self.count += 1
        actor.set_actor_label("%s_Light_%d" % (self.key, self.count))
        actor.set_folder_path(GENERATED + "/" + folder)
        return actor

    def fx(self, path, x, y, z=0.0, scale=1.0, folder="FX", yaw=0.0):
        system = require(unreal.load_asset(path), "Missing FX " + path)
        if isinstance(system, unreal.NiagaraSystem):
            actor = ACTORS.spawn_actor_from_class(unreal.NiagaraActor, vec(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
            actor.get_component_by_class(unreal.NiagaraComponent).set_asset(system)
        else:
            actor = ACTORS.spawn_actor_from_class(unreal.Emitter, vec(x, y, z), unreal.Rotator(0.0, 0.0, yaw))
            actor.get_component_by_class(unreal.ParticleSystemComponent).set_editor_property("template", system)
        actor.set_actor_scale3d(vec(scale, scale, scale))
        self.count += 1
        actor.set_actor_label("%s_FX_%d" % (self.key, self.count))
        actor.set_folder_path(GENERATED + "/" + folder)
        return actor

    def offset(self, x, y, facing, forward, right):
        radians = math.radians(facing)
        return (x + math.cos(radians) * forward - math.sin(radians) * right, y + math.sin(radians) * forward + math.cos(radians) * right)

    def top(self, actor):
        origin, extent = actor.get_actor_bounds(False)
        return origin.z + extent.z

    def stall(self, slot, x, y, facing, counter=DUNGEON + "/furniture/SM_PROP_table_dungeon_01", counter_size=260.0, cloth=DUNGEON + "/fabrics/SM_PROP_rug_table_01",
              banner=DUNGEON + "/fabrics/SM_PROP_flag_dungeon_02", banner_height=380.0, z=0.0, goods_scale=1.0, counter_turn=90.0, side_props=True):
        # Counter facing the plaza (facing yaw) with the slot's goods on and beside it, framed by two banners behind.
        # 광장(facing 방향)을 보는 계산대에 슬롯 상품을 올리고 옆에 세우며 뒤쪽 양옆에 깃발을 세웁니다.
        folder = "Shops/Slot%d" % slot
        actors = [self.mesh(counter, x, y, yaw=facing + counter_turn, size=counter_size, z=z, folder=folder, center=True)]
        top = self.top(actors[0])
        if cloth:
            actors.append(self.mesh(cloth, x, y, yaw=facing + 90.0, size=counter_size * 0.9, z=top - 2.0, folder=folder, center=True))
            top = max(top, self.top(actors[-1]) - 3.0)
        table_items = [item for item in GOODS[slot] if item[0] in ("table", "skeletal")]
        for index, (kind, path, size) in enumerate(table_items):
            lateral = (index - (len(table_items) - 1) / 2.0) * counter_size * 0.8 / max(len(table_items), 1)
            px, py = self.offset(x, y, facing, 0.0, lateral)
            if kind == "skeletal":
                actors.append(self._display_skeletal(path, px, py, facing, size * goods_scale, top, folder))
            else:
                mesh = require(unreal.load_asset(path), path)
                span = mesh.get_bounding_box()
                scale = size * goods_scale / max(span.max.x - span.min.x, span.max.y - span.min.y, span.max.z - span.min.z, 1)
                actors.append(self.mesh(path, px, py, yaw=facing + 90.0 + index * 25, scale=scale, z=top, folder=folder, center=True))
        side_index = 0
        for kind, path, size in GOODS[slot]:
            if kind == "side" and side_props:
                px, py = self.offset(x, y, facing, -40.0, (counter_size * 0.5 + 110.0) * (1 if side_index % 2 == 0 else -1))
                actors.append(self.mesh(path, px, py, yaw=facing + 90.0, height=size * goods_scale, z=z, folder=folder, center=True))
                side_index += 1
            elif kind == "armor":
                # Chest and shoulder pieces share the mannequin origin, so stacking them forms a hollow armor stand.
                # 가슴·어깨 조각은 마네킹 원점을 공유하므로 겹치면 빈 갑옷 거치대가 됩니다.
                px, py = self.offset(x, y, facing, -30.0, -(counter_size * 0.5 + 120.0))
                actors.append(self.mesh(path, px, py, yaw=facing - 90.0, scale=size * goods_scale, z=z, folder=folder, ground=False))
        if banner:
            for side in (-1, 1):
                px, py = self.offset(x, y, facing, -150.0, side * (counter_size * 0.5 + 40.0))
                actors.append(self.mesh(banner, px, py, yaw=facing + 90.0, height=banner_height, z=z, folder=folder))
        return actors

    def _display_skeletal(self, path, x, y, facing, scale, top, folder):
        # Armor skeletal meshes keep their worn height, so drop them until their lowest point rests on the counter.
        # 갑옷 스켈레탈 메시는 착용 높이를 유지하므로 가장 낮은 점이 계산대에 닿도록 내립니다.
        actor = self.skeletal(path, x, y, facing, scale, None, folder=folder)
        origin, extent = actor.get_actor_bounds(False)
        location = actor.get_actor_location()
        actor.set_actor_location(vec(location.x - (origin.x - x), location.y - (origin.y - y), location.z + top - (origin.z - extent.z)), False, False)
        return actor

    # ---------- environment ----------
    def lighting(self, sun_pitch, sun_yaw, sun_lux, sun_color, sky_intensity=1.0, sky_lower=(0.05, 0.05, 0.05), fog_density=0.02, fog_color=(0.45, 0.55, 0.7),
                 fog_falloff=0.2, fog_start=2000.0, exposure=0.0, saturation=1.0, contrast=1.0, gain=(1.0, 1.0, 1.0), temperature=6500.0, bloom=0.675,
                 vignette=0.4, clouds=True, rayleigh=None, mie=None, sky_tint=None, ground_albedo=None, sun_disk=True, gamma=1.0):
        folder = GENERATED + "/Lighting"
        sun = ACTORS.spawn_actor_from_class(unreal.DirectionalLight, vec(0, 0, 1500), unreal.Rotator(roll=0.0, pitch=sun_pitch, yaw=sun_yaw))
        component = sun.light_component
        component.set_editor_property("intensity", sun_lux)
        component.set_editor_property("light_color", unreal.Color(r=sun_color[0], g=sun_color[1], b=sun_color[2], a=255))
        component.set_editor_property("atmosphere_sun_light", True)
        component.set_editor_property("forward_shading_priority", 1)
        component.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        sun.set_actor_label(self.key + "_Sun")
        sun.set_folder_path(folder)
        atmosphere = ACTORS.spawn_actor_from_class(unreal.SkyAtmosphere, vec(0, 0, 0))
        atmosphere.set_actor_label(self.key + "_SkyAtmosphere")
        atmosphere.set_folder_path(folder)
        sky_component = atmosphere.get_component_by_class(unreal.SkyAtmosphereComponent)
        if rayleigh:
            sky_component.set_editor_property("rayleigh_scattering", unreal.LinearColor(*rayleigh, 1.0))
        if mie:
            sky_component.set_editor_property("mie_scattering", unreal.LinearColor(*mie, 1.0))
        if sky_tint:
            sky_component.set_editor_property("sky_luminance_factor", unreal.LinearColor(*sky_tint, 1.0))
        if ground_albedo:
            sky_component.set_editor_property("ground_albedo", unreal.Color(r=ground_albedo[0], g=ground_albedo[1], b=ground_albedo[2], a=255))
        skylight = ACTORS.spawn_actor_from_class(unreal.SkyLight, vec(0, 0, 1600))
        sky = skylight.light_component
        sky.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        sky.set_editor_property("real_time_capture", True)
        sky.set_editor_property("intensity", sky_intensity)
        sky.set_editor_property("lower_hemisphere_color", unreal.LinearColor(*sky_lower, 1.0))
        skylight.set_actor_label(self.key + "_SkyLight")
        skylight.set_folder_path(folder)
        fog = ACTORS.spawn_actor_from_class(unreal.ExponentialHeightFog, vec(0, 0, -200))
        fog_component = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        fog_component.set_editor_property("fog_density", fog_density)
        fog_component.set_editor_property("fog_height_falloff", fog_falloff)
        fog_component.set_editor_property("start_distance", fog_start)
        fog_component.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(*fog_color, 1.0))
        fog.set_actor_label(self.key + "_Fog")
        fog.set_folder_path(folder)
        if clouds:
            cloud = ACTORS.spawn_actor_from_class(unreal.VolumetricCloud, vec(0, 0, 0))
            cloud.set_actor_label(self.key + "_Clouds")
            cloud.set_folder_path(folder)
        # An unbound grade volume: the level only becomes visible during its own town visit.
        # 무한 범위 색보정 볼륨이며 레벨은 자기 마을 방문 중에만 보입니다.
        volume = ACTORS.spawn_actor_from_class(unreal.PostProcessVolume, vec(0, 0, 0))
        volume.set_editor_property("unbound", True)
        volume.set_actor_label(self.key + "_Grade")
        volume.set_folder_path(folder)
        settings = volume.get_editor_property("settings")
        for name, value in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_MANUAL), ("auto_exposure_apply_physical_camera_exposure", False),
                            ("auto_exposure_bias", exposure), ("color_saturation", unreal.Vector4(saturation, saturation, saturation, 1.0)),
                            ("color_contrast", unreal.Vector4(contrast, contrast, contrast, 1.0)), ("color_gain", unreal.Vector4(gain[0], gain[1], gain[2], 1.0)),
                            ("color_gamma", unreal.Vector4(gamma, gamma, gamma, 1.0)), ("white_temp", temperature), ("bloom_intensity", bloom), ("vignette_intensity", vignette)):
            settings.set_editor_property("override_" + name, True)
            settings.set_editor_property(name, value)
        blendables = unreal.WeightedBlendables()
        blendables.set_editor_property("array", [unreal.WeightedBlendable(1.0, unreal.load_asset(OUTLINE_MATERIAL))])
        settings.set_editor_property("weighted_blendables", blendables)
        volume.set_editor_property("settings", settings)
        return sun

    def ground(self, material, size=24000.0, z=0.0, x=0.0, y=0.0, label="Ground"):
        # Engine plane scaled flat; the edges sit under the backdrop ring and fog.
        # 엔진 평면을 넓혀 깔며 가장자리는 배경 링과 안개 아래에 숨습니다.
        return self.mesh("/Engine/BasicShapes/Plane", x, y, stretch=(size / 100.0, size / 100.0, 1.0), z=z, material=material, folder="Ground", label=self.key + "_" + label, ground=False, shadow=False)

    def patch(self, material, x, y, radius, z=1.0, label=None):
        return self.mesh("/Engine/BasicShapes/Cylinder", x, y, stretch=(radius / 50.0, radius / 50.0, 0.01), z=z, material=material, folder="Ground", label=label, ground=False, shadow=False)

    def strip(self, material, x, y, length, width, yaw=0.0, z=1.0, label=None):
        return self.mesh("/Engine/BasicShapes/Cube", x, y, yaw=yaw, stretch=(length / 100.0, width / 100.0, 0.02), z=z, material=material, folder="Ground", label=label, ground=False, shadow=False)

    # ---------- gameplay actors ----------
    def _building(self, label, x, y, yaw, half_extent, box_center_z, camera_offset=None):
        actor = self.existing(label)
        if not actor or not isinstance(actor, unreal.TownBuilding):
            actor = ACTORS.spawn_actor_from_class(unreal.TownBuilding, vec(x, y), unreal.Rotator(0.0, 0.0, yaw))
            actor.set_actor_label(label)
        actor.set_actor_location_and_rotation(vec(x, y), unreal.Rotator(0.0, 0.0, yaw), False, False)
        actor.set_folder_path(GENERATED + "/Buildings")
        actor.set_editor_property("town_tag", make_tag(self.tag))
        box = actor.get_component_by_class(unreal.BoxComponent)
        box.set_box_extent(vec(*half_extent), False)
        box.set_relative_location(vec(0.0, 0.0, box_center_z), False, False)
        if camera_offset is not None:
            camera = actor.get_component_by_class(unreal.CameraComponent)
            camera.set_relative_location(vec(*camera_offset), False, False)
            camera.set_relative_rotation(look_rotation(vec(*camera_offset), vec(0.0, 0.0, box_center_z * 0.8)), False, False)
        return actor

    def shop(self, slot, actors, facing, keeper, keeper_offset=420.0, keeper_side=0.0, keeper_scale=1.25, camera_distance=None, label=None, padding=60.0, keeper_anim=AUTO_IDLE, max_height=None):
        # The click volume wraps the given building meshes; +X of the shop faces the plaza/camera (facing yaw) and its keeper stands there.
        # 클릭 범위는 주어진 건물 메시를 감싸며 상점의 +X는 광장·카메라 방향(facing)을 보고 그 앞에 상인이 섭니다.
        lo = [1e9, 1e9, 1e9]
        hi = [-1e9, -1e9, -1e9]
        for actor in actors:
            origin, extent = actor.get_actor_bounds(False)
            for axis, value in enumerate((origin.x, origin.y, origin.z)):
                span = (extent.x, extent.y, extent.z)[axis]
                lo[axis] = min(lo[axis], value - span)
                hi[axis] = max(hi[axis], value + span)
        cx, cy = (lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0
        top = hi[2] if not max_height else min(hi[2], lo[2] + max_height)
        radians = math.radians(facing)
        forward = (math.cos(radians), math.sin(radians))
        right = (-forward[1], forward[0])
        # Rotate the world box into the shop frame so the volume follows the building footprint.
        # 월드 상자를 상점 기준으로 돌려 범위가 건물 바닥 면적을 따르게 합니다.
        corners = [(lo[0], lo[1]), (hi[0], lo[1]), (lo[0], hi[1]), (hi[0], hi[1])]
        local_x = [abs((px - cx) * forward[0] + (py - cy) * forward[1]) for px, py in corners]
        local_y = [abs((px - cx) * right[0] + (py - cy) * right[1]) for px, py in corners]
        half = (max(local_x) * 0.82 + padding, max(local_y) * 0.82 + padding, max((top - lo[2]) / 2.0, 150.0))
        name = label or ("%s_Slot%d_%sShop" % (self.key, slot, SLOT_NAMES[slot]))
        distance = camera_distance or max(half[0], half[1]) * 2.4 + 700.0
        building = self._building(name, cx, cy, facing, half, half[2] + lo[2], (distance, 0.0, half[2] * 1.2 + 250.0))
        building.set_editor_property("slot_index", slot)
        building.set_editor_property("departure", False)
        building.set_editor_property("quest_giver", False)
        keeper_actor = None
        if keeper:
            kx = cx + forward[0] * (half[0] + keeper_offset - padding) + right[0] * keeper_side
            ky = cy + forward[1] * (half[0] + keeper_offset - padding) + right[1] * keeper_side
            keeper_actor = self.npc(keeper, kx, ky, facing, keeper_scale, anim=keeper_anim, folder="Npcs/Shopkeepers", label="%s_Slot%d_Keeper" % (self.key, slot), start=slot * 0.37)
        self.shops[slot] = {"building": building, "actors": list(actors) + ([keeper_actor] if keeper_actor else []), "keeper": keeper_actor}
        return building

    def quest(self, x, y, facing, keeper="knight", props=True, npc=None, costume=()):
        radians = math.radians(facing)
        behind = (x - math.cos(radians) * 140.0, y - math.sin(radians) * 140.0)
        extras = []
        if props:
            extras.append(self.mesh(DUNGEON + "/furniture/SM_PROP_readingstand_dungeon", behind[0], behind[1], yaw=facing + 90.0, height=150.0, folder="Quest"))
            extras.append(self.mesh(DUNGEON + "/fabrics/SM_PROP_flag_dungeon_01", behind[0] - math.sin(radians) * 150.0, behind[1] + math.cos(radians) * 150.0, yaw=facing + 90.0, height=320.0, folder="Quest"))
        if npc is None:
            npc = self.npc(keeper, x, y, facing, 1.4, folder="Quest", label=self.key + "_QuestNpc")
        building = self._building(self.key + "_QuestGiver", x, y, facing, (230.0, 230.0, 260.0), 260.0, (700.0, 0.0, 300.0))
        building.set_editor_property("quest_giver", True)
        building.set_editor_property("departure", False)
        self.quest_actors = [npc] + extras
        self.quest_highlights = [npc, *costume]
        return building

    def exit(self, x, y, facing, half_extent=(450.0, 450.0, 300.0), actors=None):
        building = self._building(self.key + "_Exit", x, y, facing, half_extent, half_extent[2], (1300.0, 0.0, 700.0))
        building.set_editor_property("departure", True)
        building.set_editor_property("quest_giver", False)
        self.exit_actors = actors or []
        return building

    def overview(self, location, target, fov=55.0):
        actor = self.existing(self.key + "_OverviewCamera")
        if not actor:
            actor = ACTORS.spawn_actor_from_class(unreal.CameraActor, vec(*location))
            actor.set_actor_label(self.key + "_OverviewCamera")
        actor.set_actor_location_and_rotation(vec(*location), look_rotation(vec(*location), vec(*target)), False, False)
        actor.set_folder_path(GENERATED + "/Cameras")
        actor.tags = [unreal.Name("TownOverview"), unreal.Name(self.tag)]
        component = actor.get_editor_property("camera_component")
        component.set_editor_property("field_of_view", fov)
        component.set_editor_property("constrain_aspect_ratio", False)
        self.camera = actor
        return actor

    def finish(self):
        # Bake focus highlights from the actors each shop was built from, so props outside the volume never light up.
        # 상점을 만든 액터로 포커스 강조를 구워 범위 밖 소품이 켜지지 않게 합니다.
        for slot, entry in self.shops.items():
            building = entry["building"]
            building.set_editor_property("highlight_actors", [actor for actor in entry["actors"] if actor and not is_foliage(actor)])
            self._focus_light(building)
        quest = self.existing(self.key + "_QuestGiver")
        if quest:
            quest.set_editor_property("highlight_actors", getattr(self, "quest_highlights", []))
            self._focus_light(quest)
        exit_actor = self.existing(self.key + "_Exit")
        if exit_actor:
            exit_actor.set_editor_property("highlight_actors", [actor for actor in getattr(self, "exit_actors", []) if not is_foliage(actor)])
            self._focus_light(exit_actor)
        missing = [SLOT_NAMES[slot] for slot in SHOP_SLOTS if slot not in self.shops]
        if missing:
            self.report["warnings"].append("missing shops: " + ", ".join(missing))
        self.report["meshes"] = self.count
        self.report["screen"] = self.check_screen()
        self.save()

    def _focus_light(self, building):
        box = building.get_component_by_class(unreal.BoxComponent)
        half = box.get_unscaled_box_extent()
        center = box.get_editor_property("relative_location")
        light = building.get_component_by_class(unreal.PointLightComponent)
        light.set_relative_location(vec(center.x + half.x + 250.0, center.y, center.z + half.z * 0.5), False, False)
        light.set_editor_property("attenuation_radius", max(half.x, half.y, half.z) * 2.0 + 800.0)

    # ---------- readability check ----------
    def check_screen(self, width=1920, height=1080, planned=()):
        # Project every label point and click volume through the overview camera: labels must stay on screen and apart,
        # and the volumes must not hide each other's labels. Development thresholds.
        # 전경 카메라로 이름표 지점과 클릭 범위를 투영해 이름표가 화면 안에서 떨어져 있고 서로 가리지 않는지 검사합니다. 개발 기준값입니다.
        camera = getattr(self, "camera", None)
        if not camera:
            return {"error": "no overview camera"}
        fov = camera.get_editor_property("camera_component").field_of_view
        transform = camera.get_actor_transform()
        tan = math.tan(math.radians(fov) / 2.0)

        def project(point):
            local = transform.inverse_transform_location(point)
            if local.x <= 1.0:
                return None
            sx = width / 2.0 + local.y / local.x / tan * (width / 2.0)
            sy = height / 2.0 - local.z / local.x / tan * (width / 2.0)
            return (sx, sy)

        # Test the centre click against each oriented box, including additions planned for an unsaved level.
        # 저장 전 배치 예정인 상자까지 포함해 각 중심 클릭이 회전된 상자 중 무엇에 먼저 닿는지 검사한다.
        def hit_time(target, box_transform, half):
            start = box_transform.inverse_transform_location(camera.get_actor_location())
            delta = box_transform.inverse_transform_location(target) - start
            near, far = 0.0, 1.0
            for origin, step, radius in zip(start.to_tuple(), delta.to_tuple(), half.to_tuple()):
                if abs(step) < 0.0001:
                    if abs(origin) > radius:
                        return math.inf
                    continue
                first, last = sorted(((-radius - origin) / step, (radius - origin) / step))
                near, far = max(near, first), min(far, last)
                if near > far:
                    return math.inf
            return near

        boxes = list(planned)
        for actor in ACTORS.get_all_level_actors():
            if not isinstance(actor, unreal.TownBuilding):
                continue
            box = actor.get_component_by_class(unreal.BoxComponent)
            boxes.append((actor.get_actor_label(), box.get_world_transform(), box.get_unscaled_box_extent()))
        entries, problems = [], []
        for name, box_transform, half in boxes:
            target = box_transform.transform_location(vec(0, 0))
            point = project(target)
            if not point or not (0 < point[0] < width and 0 < point[1] < height):
                problems.append(name + " click off screen")
            nearest = min(boxes, key=lambda other: hit_time(target, other[1], other[2]))
            if nearest[0] != name:
                problems.append(name + " click hidden by " + nearest[0])
            label = project(box_transform.transform_location(vec(0.0, 0.0, half.z)))
            corners = [project(box_transform.transform_location(vec(sx * half.x, sy * half.y, sz * half.z))) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]
            corners = [c for c in corners if c]
            rect = (min(c[0] for c in corners), min(c[1] for c in corners), max(c[0] for c in corners), max(c[1] for c in corners)) if corners else None
            entries.append({"name": name, "label": [round(v) for v in label] if label else None, "rect": [round(v) for v in rect] if rect else None})
        for entry in entries:
            label = entry["label"]
            if not label or not (110 < label[0] < width - 110 and 40 < label[1] < height - 160):
                problems.append(entry["name"] + " label off screen")
        for index, a in enumerate(entries):
            for b in entries[index + 1:]:
                if a["label"] and b["label"] and abs(a["label"][0] - b["label"][0]) < 230 and abs(a["label"][1] - b["label"][1]) < 46:
                    problems.append(a["name"] + " label overlaps " + b["name"])
        self.report["warnings"].extend(problems)
        return {"entries": entries, "problems": problems}


def is_foliage(actor):
    # Leaves (masked two-sided foliage) are left out of focus highlights: their gaps would ring the shop with jagged edges.
    # 잎(마스크드 양면 식생)은 틈 때문에 테두리가 자글자글해지므로 포커스 강조에서 뺍니다.
    for component in actor.get_components_by_class(unreal.MeshComponent):
        for material in component.get_materials():
            base = material.get_base_material() if material else None
            if base and base.get_editor_property("blend_mode") == unreal.BlendMode.BLEND_MASKED and base.get_editor_property("shading_model") == unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE:
                return True
    return False

def write_report(name, report):
    OUTPUT.mkdir(parents=True, exist_ok=True)
    path = OUTPUT / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return str(path)


def theme_asset(key, tag, level, replaces_lighting=True, combat=None):
    # One TownTheme data asset per tag; an existing asset keeps its sounds and tags, only the level link is refreshed.
    # 태그마다 TownTheme 데이터 에셋 하나를 두며 기존 에셋은 소리·태그를 유지하고 레벨 연결만 갱신합니다.
    name = "DA_TownTheme_" + key
    path = THEME_DIR + "/" + name
    if ASSETS.does_asset_exist(path):
        asset = unreal.load_asset(path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.TownThemeDataAsset)
        asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, THEME_DIR, unreal.TownThemeDataAsset, factory)
        require(asset, "Could not create " + path)
    asset.set_editor_property("town_tag", make_tag(tag))
    asset.set_editor_property("level", require(unreal.load_asset(level), level))
    if combat:
        asset.set_editor_property("combat_level", require(unreal.load_asset(combat), combat))
    asset.set_editor_property("replaces_world_lighting", replaces_lighting)
    require(ASSETS.save_loaded_asset(asset), "Could not save " + path)
    return path


def capture(location, rotation, fov, path, width=1600, height=900):
    world = unreal.EditorLevelLibrary.get_editor_world()
    target = unreal.RenderingLibrary.create_render_target2d(world, width, height, unreal.TextureRenderTargetFormat.RTF_RGBA8, unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    actor = ACTORS.spawn_actor_from_class(unreal.SceneCapture2D, location, rotation)
    component = actor.get_editor_property("capture_component2d")
    component.set_editor_property("texture_target", target)
    component.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    component.set_editor_property("fov_angle", fov)
    component.capture_scene()
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    unreal.RenderingLibrary.export_render_target(world, target, str(path.parent), path.name)
    ACTORS.destroy_actor(actor)
    return str(path)


def capture_town(key, suffix=""):
    # Overview plus every shop camera of the open town level, written under Saved/Automation/TownThemes/<key>.
    # 열린 마을 레벨의 전경과 모든 상점 카메라를 Saved/Automation/TownThemes/<key>에 저장합니다.
    written = []
    for actor in ACTORS.get_all_level_actors():
        if isinstance(actor, unreal.CameraActor) and any(str(tag) == "TownOverview" for tag in actor.tags):
            camera = actor.get_editor_property("camera_component")
            written.append(capture(actor.get_actor_location(), actor.get_actor_rotation(), camera.field_of_view, OUTPUT / key / ("Overview" + suffix + ".png")))
        elif isinstance(actor, unreal.TownBuilding) and not actor.get_editor_property("departure"):
            camera = actor.get_component_by_class(unreal.CameraComponent)
            written.append(capture(camera.get_world_location(), camera.get_world_rotation(), camera.field_of_view, OUTPUT / key / (actor.get_actor_label() + suffix + ".png"), 800, 450))
    return written
