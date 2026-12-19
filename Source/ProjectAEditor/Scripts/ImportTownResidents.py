import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BakeFormFrameEquipment import EDIT, LIBRARY, TOOLS, require, save
from FormFrameResidents import PATTERNS, WORK
from TownThemeLib import MATERIAL_DIR

FOLDER = "/Game/User_JeHoon/Town/Residents"
SURFACE = MATERIAL_DIR + "/MI_TownAlloy"
SKELETON = FOLDER + "/SK_Hearth_Skeleton"
IDLE = FOLDER + "/SK_Hearth_Anim"
USAGE = unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH


def import_rig(source, skeleton, replace, animation_only=False):
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.set_editor_property("scene_name_sub_folder", False)
    pipeline.set_editor_property("asset_type_sub_folders", False)
    pipeline.material_pipeline.set_editor_property("import_materials", False)
    pipeline.mesh_pipeline.set_editor_property("build_nanite", False)
    pipeline.mesh_pipeline.set_editor_property("create_physics_asset", False)
    pipeline.mesh_pipeline.set_editor_property("import_static_meshes", False)
    pipeline.common_meshes_properties.set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    pipeline.common_meshes_properties.set_editor_property("recompute_normals", False)
    pipeline.animation_pipeline.set_editor_property("import_animations", source.stem == "SK_Hearth")
    if skeleton:
        pipeline.common_skeletal_meshes_and_animations_properties.set_editor_property("skeleton", skeleton)
    if animation_only:
        pipeline.common_skeletal_meshes_and_animations_properties.set_editor_property("import_only_animations", True)
    stack = unreal.InterchangePipelineStackOverride()
    stack.add_pipeline(pipeline)
    task = unreal.AssetImportTask()
    if animation_only:
        task.set_editor_property("destination_name", IDLE.rsplit("/", 1)[1])
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("async_", False)
    task.set_editor_property("save", False)
    task.set_editor_property("replace_existing", replace)
    task.set_editor_property("options", stack)
    TOOLS.import_asset_tasks([task])
    assets = {asset.get_path_name().split(".")[0]: asset for asset in task.get_objects()}
    expected = {IDLE} if animation_only else {FOLDER + "/" + source.stem}
    if source.stem == "SK_Hearth" and not animation_only:
        # Reimporting a known mesh returns only that mesh. Update its sequence separately.
        # 기존 메시 재임포트는 메시만 반환하므로 공통 대기 동작은 별도 갱신한다.
        if (replace and skeleton
                and IDLE not in assets):
            assets.update(import_rig(source, skeleton, replace, True))
        expected.add(IDLE)
        if not skeleton:
            expected.add(SKELETON)
    require(set(assets) == expected, f"{source.name} 임포트 결과 불일치 {list(assets)}")
    return assets


def validate(mesh, skeleton, material):
    path = mesh.get_path_name()
    require(isinstance(mesh, unreal.SkeletalMesh) and mesh.get_editor_property("skeleton") == skeleton, path + " 공통 스켈레톤 불일치")
    slots = mesh.get_editor_property("materials")
    require(len(slots) == 1 and slots[0].material_interface == material, path + " 재질 불일치")
    # Verify the two UV sets after Interchange conversion, including the metallic and roughness channel.
    # 인터체인지 변환 후 금속성과 거칠기 채널을 포함한 UV 두 벌을 검사한다.
    dynamic, result = unreal.GeometryScript_AssetUtils.copy_mesh_from_skeletal_mesh(mesh, unreal.DynamicMesh(), unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())
    require(result == unreal.GeometryScriptOutcomePins.SUCCESS, path + " 메시 검사 실패")
    require(mesh.has_vertex_colors() and unreal.GeometryScript_MeshQueries.get_num_uv_sets(dynamic) == 2, path + " 색상 또는 UV 누락")


def run():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    replace = "ResidentsOverwrite" in switches
    create = "ResidentsCreate" in switches or replace
    names = set(options["ResidentsOnly"].split(",")) if "ResidentsOnly" in options else set(PATTERNS)
    require(names.issubset(PATTERNS), "알 수 없는 주민 " + str(names.difference(PATTERNS)))
    paths = {name: FOLDER + "/SK_" + name for name in sorted(names, key=lambda name: (name != "Hearth", name))}
    pending = {name for name, path in paths.items() if replace or (create and not LIBRARY.does_asset_exist(path))}
    if pending:
        dirty = [p.get_path_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()]
        require(not any(path.startswith(FOLDER + "/") or path == SURFACE for path in dirty), "저장되지 않은 마을 주민 에셋이 있습니다.")
        for name in pending:
            require((WORK / f"SK_{name}.glb").is_file(), name + " GLB 누락")
    material = require(unreal.load_asset(SURFACE), SURFACE)
    if not EDIT.has_material_usage(material, USAGE):
        require(replace, "마을 재질의 스켈레탈 메시 지원을 켜려면 -ResidentsOverwrite를 지정하세요.")
        EDIT.set_material_usage_override(material, USAGE, True, True)
        require(EDIT.has_material_usage(material, USAGE), SURFACE)
        save(material)
    skeleton = unreal.load_asset(SKELETON) if LIBRARY.does_asset_exist(SKELETON) else None
    idle = unreal.load_asset(IDLE) if LIBRARY.does_asset_exist(IDLE) else None
    if not skeleton or not idle:
        require("Hearth" in pending and (not idle or replace), "공통 스켈레톤과 대기 동작을 위해 Hearth를 먼저 임포트하세요.")
    for name, path in paths.items():
        assets = {}
        if name in pending:
            assets = import_rig(WORK / f"SK_{name}.glb", skeleton, replace)
            skeleton = assets.get(SKELETON, skeleton)
            idle = assets.get(IDLE, idle)
            mesh = assets[path]
            slots = mesh.get_editor_property("materials")
            require(len(slots) == 1, path + " 재질 슬롯 수 오류")
            slot = slots[0].copy()
            slot.material_interface = material
            mesh.set_editor_property("materials", [slot])
        else:
            mesh = require(unreal.load_asset(path), path)
        require(isinstance(skeleton, unreal.Skeleton) and isinstance(idle, unreal.AnimSequence), "공통 스켈레톤 또는 대기 동작 오류")
        require(idle.get_editor_property("skeleton") == skeleton and idle.get_play_length() > 0, IDLE)
        validate(mesh, skeleton, material)
        for asset in assets.values():
            save(asset)
    unreal.log(f"마을 주민 {len(paths)}종 검사 완료, {len(pending)}종 임포트")


if __name__ == "__main__":
    run()
