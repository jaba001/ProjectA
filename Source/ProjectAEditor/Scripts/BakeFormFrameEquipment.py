import csv
import json
from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_dir()).resolve()
WORK = ROOT / "Saved/FormFrame/Atelier"
FOLDER = "/Game/User_JeHoon/Assets/Weapons"
LIBRARY = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary


def require(value, reason):
    if not value:
        raise RuntimeError(reason)
    return value


def save(asset):
    require(LIBRARY.save_loaded_asset(asset, only_if_is_dirty=False), f"저장 실패 {asset.get_path_name()}")


def armory_material(create, update):
    path = FOLDER + "/M_Armory"
    if LIBRARY.does_asset_exist(path):
        material = require(unreal.load_asset(path), path)
        if not update:
            return material
        material.modify()
        for expression in list(EDIT.get_material_expressions(material)):
            EDIT.delete_material_expression(material, expression)
    else:
        require(create, path)
        material = TOOLS.create_asset("M_Armory", FOLDER, unreal.Material, unreal.MaterialFactoryNew())

    def node(kind, x, y):
        return EDIT.create_material_expression(material, kind, x, y)

    def link(source, output, target, pin):
        require(EDIT.connect_material_expressions(source, output, target, pin), f"재질 연결 오류 {output} {pin}")

    def output(source, prop):
        require(EDIT.connect_material_property(source, "", prop), f"재질 출력 오류 {prop}")

    def sample(name, sampler, y):
        texture = require(unreal.load_asset("/Game/ROG_Modular_Armor/Common/Textures/" + name), name)
        expression = node(unreal.MaterialExpressionTextureSample, -1480, y)
        expression.set_editor_property("texture", texture)
        expression.set_editor_property("sampler_type", sampler)
        return expression

    def vary(low, high, y):
        blend = node(unreal.MaterialExpressionLinearInterpolate, -970, y)
        blend.set_editor_property("const_a", low)
        blend.set_editor_property("const_b", high)
        link(variation, "R", blend, "Alpha")
        return blend

    # The original ROG textures use UV0. UV1 carries metallic and roughness independently of texel density.
    # ROG 원본 텍스처에는 UV0을 쓴다. UV1은 무늬 크기와 별개로 금속성과 거칠기를 담는다.
    variation = sample("T_MacroVariation", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 0)
    detail = sample("T_Detail_N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 510)
    color = node(unreal.MaterialExpressionVertexColor, -970, -260)
    uv = node(unreal.MaterialExpressionTextureCoordinate, -970, 350)
    uv.set_editor_property("coordinate_index", 1)
    paint = node(unreal.MaterialExpressionMultiply, -460, -140)
    link(color, "", paint, "A")
    link(vary(0.68, 1.22, -40), "", paint, "B")
    output(paint, unreal.MaterialProperty.MP_BASE_COLOR)
    for prop, channel, y in [(unreal.MaterialProperty.MP_METALLIC, "r", 180), (unreal.MaterialProperty.MP_ROUGHNESS, "g", 340)]:
        mask = node(unreal.MaterialExpressionComponentMask, -660, y)
        for axis in "rgba":
            mask.set_editor_property(axis, axis == channel)
        link(uv, "", mask, "")
        if channel == "g":
            rough = node(unreal.MaterialExpressionAdd, -380, y)
            link(mask, "", rough, "A")
            link(vary(-0.07, 0.16, 145), "", rough, "B")
            output(rough, prop)
        else:
            output(mask, prop)
    normal = node(unreal.MaterialExpressionLinearInterpolate, -480, 540)
    flat = node(unreal.MaterialExpressionConstant3Vector, -970, 560)
    flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 1))
    normal.set_editor_property("const_alpha", 0.16)
    link(flat, "", normal, "A")
    link(detail, "", normal, "B")
    output(normal, unreal.MaterialProperty.MP_NORMAL)
    strength = node(unreal.MaterialExpressionScalarParameter, -950, 830)
    strength.set_editor_property("parameter_name", "보석 발광")
    strength.set_editor_property("default_value", 0.36)
    glow = node(unreal.MaterialExpressionMultiply, -510, 830)
    link(color, "A", glow, "A")
    link(strength, "", glow, "B")
    tint = node(unreal.MaterialExpressionMultiply, -240, 770)
    link(color, "", tint, "A")
    link(glow, "", tint, "B")
    output(tint, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    EDIT.recompile_material(material)
    save(material)
    return material


def import_mesh(item, material, update, folder=FOLDER, work=WORK):
    name = "SM_" + item
    source = work / (name + ".glb")
    require(source.is_file(), str(source))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("async_", False)
    task.set_editor_property("save", False)
    task.set_editor_property("replace_existing", update)
    # Keep all assets directly in the equipment folder and bind the shared material after import.
    # 장비 폴더 바로 아래에 임포트하고 공통 재질을 연결한다.
    pipeline = unreal.InterchangeGenericAssetsPipeline()
    pipeline.set_editor_property("scene_name_sub_folder", False)
    pipeline.set_editor_property("asset_type_sub_folders", False)
    pipeline.material_pipeline.set_editor_property("import_materials", False)
    pipeline.mesh_pipeline.set_editor_property("build_nanite", False)
    pipeline.mesh_pipeline.set_editor_property("collision", False)
    stack = unreal.InterchangePipelineStackOverride()
    stack.add_pipeline(pipeline)
    task.set_editor_property("options", stack)
    TOOLS.import_asset_tasks([task])
    assets = list(task.get_objects())
    paths = [asset.get_path_name() for asset in assets]
    meshes = [asset for asset in assets if isinstance(asset, unreal.StaticMesh)]
    require(len(meshes) == 1, str(paths))
    mesh = meshes[0]
    require(mesh.get_path_name() == f"{folder}/{name}.{name}", str(paths))
    mesh.set_material(0, material)
    save(mesh)
    return mesh


def run(create=False, only=None, update=False, update_material=False):
    with (ROOT / "DataCatalogs/ITEM_DESIGN_DRAFT.csv").open(encoding="utf-8-sig", newline="") as stream:
        items = {row["아이템 ID"]: row["외형 에셋"] for row in csv.DictReader(stream) if row["분류"] == "무기"}
    if only:
        items = {only: items[only]}
    for item, path in items.items():
        require(path == f"{FOLDER}/SM_{item}", path)
        if update or (create and not LIBRARY.does_asset_exist(path)):
            require((WORK / f"SM_{item}.glb").is_file(), f"모델 파일이 없습니다. {item}")
    if update or update_material:
        dirty = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
        require(not any(asset.get_path_name().startswith(FOLDER + "/") for asset in dirty), "저장하지 않은 장비 에셋이 있습니다.")
    material = armory_material(create, update_material)
    for item, path in items.items():
        if update or (create and not LIBRARY.does_asset_exist(path)):
            mesh = import_mesh(item, material, update)
        else:
            require(LIBRARY.does_asset_exist(path), path)
            mesh = unreal.load_asset(path)
        require(isinstance(mesh, unreal.StaticMesh), path)
        require(len(mesh.get_editor_property("static_materials")) == 1 and mesh.get_material(0) == material, f"전용 재질 오류 {item}")
        bounds = mesh.get_bounding_box()
        size = bounds.max - bounds.min
        report = WORK / (item + ".json")
        if report.exists():
            x, y, z = json.loads(report.read_text(encoding="utf-8"))["bbox"]["size_m"]
            expected = unreal.Vector(z, x, y) if item.startswith("Weapon_Bow_") else unreal.Vector(x, z, y)
            require((size - expected * 100).length() < 0.1, f"크기 불일치 {item} {size} {expected}")
        unreal.log(f"FormFrame {item} {size}")
    unreal.log(f"FormFrame 장비 {len(items)}종 검사 완료")


if __name__ == "__main__":
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    run("FormFrameCreate" in switches, options.get("FormFrameItem"), "FormFrameUpdate" in switches, "FormFrameUpdateMaterial" in switches)
