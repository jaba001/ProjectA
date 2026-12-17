import json
import sys
from pathlib import Path

import unreal

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ConfigureRogAppearance import CATALOG_PATH, MANNY, PROFESSIONS, ROOT, UNARMED_SOURCE, load, require, save
from ConfigureWarriorContent import ASSETS, HELPER
from ConfigureWitchAssassin import components

PRIMITIVE_BODIES = [("Male", "남자", "/Game/Primitive_Characters_Pack/Mesh/Primitive_01/Mesh_UE5/Separate/SKM_Primitive_Charater_01_Body"), ("Female", "여자", "/Game/Primitive_Characters_Pack/Mesh/Primitive_02/Mesh_UE5/Separate/SKM_Primitive_02_Body")]
# ROG garments are authored on these bodies, so -RogBodies replaces the Primitive bodies with the same Male/Female ids.
# ROG 의상은 이 몸체에 맞춰 제작되었으므로 -RogBodies는 같은 Male/Female ID로 Primitive 몸체를 교체합니다.
ROG_BODIES = [("Male", "남자", "/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Manny/SK_Manny"), ("Female", "여자", "/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Quinn/SK_Quinn")]


def select_bodies(command_line):
    # configure() rewrites the catalogue and every unit and preview mesh, so the body set must be chosen explicitly.
    # configure()는 카탈로그와 모든 유닛·프리뷰 메시를 다시 쓰므로 몸체 세트를 명시적으로 선택해야 합니다.
    rog = "-RogBodies" in command_line
    primitive = "-PrimitiveBodies" in command_line
    require(rog != primitive, "Pass exactly one of -RogBodies or -PrimitiveBodies to choose the body set")
    return ROG_BODIES if rog else PRIMITIVE_BODIES


ROG_PHYSICS = "/Game/ROG_Modular_Armor/Characters/UE5_Mannequins/Common/PA_Mannequin"
PRIMITIVE_SKELETON ="/Game/Primitive_Characters_Pack/Demoscene_UE5/Mesh/SKM_Manny_Skeleton.SKM_Manny_Skeleton"
ROG_BODY_PARENT = "/Game/ROG_Modular_Armor/Common/Materials/M_Character_DEMO"
ROG_BODY_MATERIAL = ROOT + "/Assets/ROG_Modular_Armor/MI_RogBody_Neutral"
ROG_BODY_COLOR = unreal.LinearColor(0.4, 0.4, 0.4, 1.0)


def configure_rog_body_material(mesh):
    # The pack colours each body part for demo purposes; one neutral project instance replaces every slot.
    # 팩은 시연용으로 부위마다 색을 칠하므로 프로젝트 소유 중립 재질 하나로 모든 슬롯을 바꿉니다.
    material = unreal.load_asset(ROG_BODY_MATERIAL)
    if not material:
        folder, name = ROG_BODY_MATERIAL.rsplit("/", 1)
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        material.set_editor_property("parent", load(ROG_BODY_PARENT))
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(material, "SolidColor", ROG_BODY_COLOR)
    require(ASSETS.save_loaded_asset(material, only_if_is_dirty=False), "Could not save the ROG body material")
    slots = list(mesh.get_editor_property("materials"))
    for slot in slots:
        slot.set_editor_property("material_interface", material)
    mesh.set_editor_property("materials", slots)
    require(ASSETS.save_loaded_asset(mesh, only_if_is_dirty=False), "Could not save the ROG body materials: " + mesh.get_path_name())
    return all(slot.material_interface == material for slot in mesh.get_editor_property("materials"))


def configure_animation_skeleton(mesh, source_skeleton):
    skeleton = mesh.get_editor_property("skeleton")
    if skeleton.get_path_name() == PRIMITIVE_SKELETON:
        return unreal.CharacterAppearanceAssetLibrary.configure_body_animation_skeleton(mesh, source_skeleton)
    # The editor library accepts only the Primitive skeleton; other bodies register the same compatibility through reflected properties.
    # 에디터 라이브러리는 Primitive 뼈대만 받으므로 다른 몸체는 리플렉션 속성으로 같은 호환 설정을 등록합니다.
    # ROG bodies ship without a physics asset; the pack's mannequin asset supplies the death ragdoll bodies.
    # ROG 몸체에는 물리 에셋이 없으므로 같은 팩의 마네킹 물리 에셋으로 사망 래그돌을 구성합니다.
    if not mesh.get_editor_property("physics_asset"):
        mesh.set_editor_property("physics_asset", load(ROG_PHYSICS))
        require(ASSETS.save_loaded_asset(mesh, only_if_is_dirty=True), "Could not save the body physics asset: " + mesh.get_path_name())
    compatible = list(skeleton.get_editor_property("compatible_skeletons"))
    if source_skeleton not in compatible:
        skeleton.set_editor_property("compatible_skeletons", compatible + [source_skeleton])
    if not skeleton.get_editor_property("use_retarget_modes_from_compatible_skeleton"):
        skeleton.set_editor_property("use_retarget_modes_from_compatible_skeleton", True)
    return source_skeleton in list(skeleton.get_editor_property("compatible_skeletons"))


def mesh_transform(component):
    return unreal.Transform(location=component.get_editor_property("relative_location"), rotation=component.get_editor_property("relative_rotation"), scale=unreal.Vector(1.0, 1.0, 1.0))


def clear_default_staff(blueprint):
    # Keep the attachment point and original equipment assets for future item use.
    # 향후 아이템 사용을 위해 부착 지점과 원본 장비 에셋은 보존합니다.
    for handle, component, name in components(blueprint):
        if name == "Staff":
            require(isinstance(component, unreal.StaticMeshComponent), "Unexpected Staff component type")
            component.set_static_mesh(None)
            component.set_editor_property("override_materials", [])
            component.set_visibility(False)
            component.set_hidden_in_game(True)
            component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)


def configure_mage_defaults():
    paths = [ROOT + "/Blueprint/Unit/BP_MageUnit", ROOT + "/Blueprint/Unit/BP_MageSnapshotOpponent", ROOT + "/Blueprint/UI/BP_MageMenuPreview"]
    for path in paths:
        blueprint = load(path)
        clear_default_staff(blueprint)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        save(blueprint)
    report = {"blueprints": paths, "default_staffs": 0, "source_assets_copied": 0, "gameplay_test": "not run"}
    Path(unreal.Paths.project_saved_dir(), "Automation/MageDefaultStaffConfigure.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("MAGE_DEFAULT_STAFF_REMOVED")


def configure_preview_facing():
    catalog = load(CATALOG_PATH)
    variants = list(catalog.get_editor_property("body_variants"))
    for variant in variants:
        if str(variant.body_id) in {body[0] for body in PRIMITIVE_BODIES}:
            transform = variant.preview_mesh_transform
            transform.rotation = unreal.Rotator().quaternion()
            variant.set_editor_property("preview_mesh_transform", transform)
    catalog.set_editor_property("body_variants", variants)
    save(catalog)
    # Slot anchors own the front-facing yaw; root meshes must not apply the same correction twice.
    # 정면 Yaw는 슬롯 앵커가 담당하므로 루트 메시에서 같은 보정을 중복 적용하지 않습니다.
    for profession, unit_name, preview_name in PROFESSIONS:
        blueprint = load(ROOT + "/Blueprint/UI/" + preview_name)
        mesh = unreal.get_default_object(blueprint.generated_class()).get_editor_property("skeletal_mesh_component")
        mesh.set_editor_property("relative_rotation", unreal.Rotator())
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        save(blueprint)
    world = require(unreal.EditorLoadingAndSavingUtils.load_map(ROOT + "/LEVEL/Core/MainMenu"), "Missing MainMenu map")
    stages = [actor for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors() if isinstance(actor, unreal.MainMenuPreviewStage)]
    require(len(stages) == 1, "MainMenu requires one preview stage")
    stage = stages[0]
    camera = stage.get_editor_property("preview_camera")
    location = camera.get_editor_property("relative_location")
    location.x = -500.0
    camera.set_editor_property("relative_location", location)
    for index in range(4):
        stage.get_editor_property("slot%d_anchor" % index).set_editor_property("relative_rotation", unreal.Rotator(pitch=0.0, yaw=90.0, roll=0.0))
    require(unreal.EditorLoadingAndSavingUtils.save_map(world, ROOT + "/LEVEL/Core/MainMenu"), "Could not save preview facing")
    unreal.log("PRIMITIVE_PREVIEW_FACING_CONFIGURED")


def configure(bodies):
    catalog = load(CATALOG_PATH)
    preserved = {field: [entry.export_text() for entry in catalog.get_editor_property(field)] for field in ["slots", "items", "body_parts"]}
    source_skeleton = load(MANNY).get_editor_property("skeleton")
    animation = load(UNARMED_SOURCE + "/ABP_Unarmed").generated_class()
    idle = load(UNARMED_SOURCE + "/MM_Idle")
    unit = unreal.get_default_object(load(ROOT + "/Blueprint/Unit/BP_PlayerUnit").generated_class()).get_editor_property("mesh")
    preview = unreal.get_default_object(load(ROOT + "/Blueprint/UI/BP_PartyMenuPreview").generated_class()).get_editor_property("skeletal_mesh_component")
    preview_transform = mesh_transform(preview)
    preview_transform.rotation = unreal.Rotator().quaternion()
    # Keep authored human faces and clothing when the animation source is refreshed.
    # 애니메이션 원본을 갱신해도 작성한 사람 얼굴과 기본 옷을 유지합니다.
    existing = {str(entry.body_id): entry for entry in catalog.get_editor_property("body_variants")}
    variants = []
    for body_id, title, path in bodies:
        mesh = load(path)
        require(configure_animation_skeleton(mesh, source_skeleton),"Could not configure compatible body animations: " + path)
        require(path not in {body[2] for body in ROG_BODIES} or configure_rog_body_material(mesh), "Could not apply the ROG body material: " + path)
        require(HELPER.validate_character_physics(mesh), "Invalid original body physics: " + path)
        skeleton = mesh.get_editor_property("skeleton")
        # Register Unreal's animation compatibility without copying meshes, skeletons, or animation assets.
        # 메시·뼈대·애니메이션을 복제하지 않고 Unreal의 애니메이션 호환 설정을 등록합니다.
        require(ASSETS.save_loaded_asset(skeleton, only_if_is_dirty=True), "Could not save the original skeleton compatibility")
        variant = existing.get(body_id, unreal.CharacterAppearanceBodyVariant())
        for field, value in {"body_id": body_id, "display_name": title, "mesh": mesh, "animation_class": animation, "preview_animation": idle, "mesh_transform": mesh_transform(unit), "preview_mesh_transform": preview_transform}.items():
            variant.set_editor_property(field, value)
        variants.append(variant)
    known_ids = {entry[0] for entry in bodies}
    variants.extend(entry for entry in catalog.get_editor_property("body_variants") if str(entry.body_id) not in known_ids)
    catalog.set_editor_property("body_variants", variants)
    catalog.set_editor_property("default_body_id", "Male")
    catalog.set_editor_property("enable_outfits", False)
    save(catalog)
    require(preserved == {field: [entry.export_text() for entry in catalog.get_editor_property(field)] for field in preserved}, "Preserved outfit catalogue definitions changed")
    male = load(bodies[0][2])
    for profession, unit_name, preview_name in PROFESSIONS:
        for name in [unit_name, "BP_" + profession + "SnapshotOpponent"]:
            blueprint = load(ROOT + "/Blueprint/Unit/" + name)
            defaults = unreal.get_default_object(blueprint.generated_class())
            mesh = defaults.get_editor_property("mesh")
            mesh.set_editor_property("skeletal_mesh_asset", male)
            mesh.set_editor_property("override_materials", [])
            mesh.set_editor_property("physics_asset_override", None)
            mesh.set_editor_property("anim_class", animation)
            appearance = defaults.get_editor_property("character_appearance")
            appearance.set_editor_property("appearance_catalog", catalog)
            appearance.set_editor_property("hidden_mesh_bones", [])
            if profession == "Mage":
                clear_default_staff(blueprint)
            unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
            save(blueprint)
        blueprint = load(ROOT + "/Blueprint/UI/" + preview_name)
        mesh = unreal.get_default_object(blueprint.generated_class()).get_editor_property("skeletal_mesh_component")
        mesh.set_editor_property("skeletal_mesh_asset", male)
        mesh.set_editor_property("override_materials", [])
        mesh.set_editor_property("physics_asset_override", None)
        mesh.set_editor_property("relative_rotation", unreal.Rotator())
        mesh.override_animation_data(idle, True, True, 0.0, 1.0)
        if profession == "Mage":
            clear_default_staff(blueprint)
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
        save(blueprint)
    report = {"catalog": catalog.get_path_name(), "bodies": [{"id": str(entry.body_id), "mesh": entry.mesh.get_path_name()} for entry in variants], "outfits_enabled": False, "preserved_outfit_items": len(preserved["items"]), "source_assets_copied": 0, "retargeted_assets": 0, "gameplay_test": "not run"}
    Path(unreal.Paths.project_saved_dir(), "Automation/PrimitiveAppearanceConfigure.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    unreal.log("PRIMITIVE_APPEARANCE_CONFIGURED")


if __name__ == "__main__":
    if "-RogBodyMaterialOnly" in unreal.SystemLibrary.get_command_line():
        for body in ROG_BODIES:
            require(configure_rog_body_material(load(body[2])), "Could not apply the ROG body material: " + body[2])
        unreal.log("ROG_BODY_MATERIAL_CONFIGURED")
    elif "-PrimitiveMageDefaultsOnly" in unreal.SystemLibrary.get_command_line():
        configure_mage_defaults()
    elif "-PrimitivePreviewFacingOnly" in unreal.SystemLibrary.get_command_line():
        configure_preview_facing()
    else:
        configure(select_bodies(unreal.SystemLibrary.get_command_line()))
