from pathlib import Path

import unreal


# Extract the Fab FBX archive into Downloads/Realistic Dragon Textures before running the Python commandlet.
# Fab FBX 압축을 Downloads/Realistic Dragon Textures에 풀고 아래 옵션으로 Python 명령렛을 실행한다.
# -AllowCommandletRendering -RenderOffscreen -ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=0 -ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.Texture=0
PACK = "/Game/RealisticDragonTextures"
LIBRARY = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary
PARTS = ("body", "eyes", "Teeth", "Tongue")
CHANNELS = ("BaseColor", "Normal", "Metallic", "Roughness")


def require(value, message):
    if not value:
        raise RuntimeError(message)
    return value


def import_file(source, path, factory, asset_type, options=None):
    require(source.is_file(), str(source))
    require(not LIBRARY.does_asset_exist(path), path)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", path.rsplit("/", 1)[0])
    task.set_editor_property("destination_name", path.rsplit("/", 1)[1])
    task.set_editor_property("factory", factory)
    task.set_editor_property("automated", True)
    task.set_editor_property("async_", False)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", False)
    if options:
        task.set_editor_property("options", options)
    TOOLS.import_asset_tasks([task])
    objects = list(task.get_objects())
    require(len(objects) == 1 and isinstance(objects[0], asset_type), str(objects))
    asset = objects[0]
    require(asset.get_path_name().split(".")[0] == path, asset.get_path_name())
    return asset


def import_mesh(source, path):
    options = unreal.FbxImportUI()
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("original_import_type", unreal.FBXImportType.FBXIT_STATIC_MESH)
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("import_animations", False)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    data = options.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("convert_scene_unit", True)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return import_file(source, path, unreal.FbxFactory(), unreal.StaticMesh, options)


def slots(mesh):
    return [str(item.get_editor_property("material_slot_name")) for item in mesh.get_editor_property("static_materials")]


def import_texture(source, name, channel):
    texture = import_file(source, PACK + "/Textures/" + name, unreal.TextureFactory(), unreal.Texture2D)
    compression = unreal.TextureCompressionSettings.TC_MASKS
    if channel == "BaseColor":
        compression = unreal.TextureCompressionSettings.TC_DEFAULT
    elif channel == "Normal":
        compression = unreal.TextureCompressionSettings.TC_NORMALMAP
        texture.set_editor_property("flip_green_channel", True)
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("srgb", channel == "BaseColor")
    return texture


def make_material(part, maps):
    material = require(TOOLS.create_asset("M_Dragon_" + part, PACK + "/Materials", unreal.Material, unreal.MaterialFactoryNew()), part)
    material.set_editor_property("two_sided", part == "body")
    properties = [unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_NORMAL, unreal.MaterialProperty.MP_METALLIC, unreal.MaterialProperty.MP_ROUGHNESS]
    samplers = [unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS]
    for index, channel in enumerate(CHANNELS):
        sample = EDIT.create_material_expression(material, unreal.MaterialExpressionTextureSample, -420, index * 310)
        sample.set_editor_property("texture", maps[channel])
        sample.set_editor_property("sampler_type", samplers[index])
        require(EDIT.connect_material_property(sample, "RGB" if index < 2 else "R", properties[index]), part + channel)
    EDIT.recompile_material(material)
    return material


def restore(source):
    # Rebuild only a missing pack. Never overwrite manual edits.
    # 원본 팩이 없을 때만 복원하여 직접 수정한 에셋을 보호한다.
    if LIBRARY.does_directory_exist(PACK):
        require(not LIBRARY.list_assets(PACK), "이미 에셋이 존재합니다. " + PACK)
    mesh = import_mesh(source / "source/dragonn.fbx", PACK + "/SM_RealisticDragon")
    names = slots(mesh)
    require(sorted(names) == sorted(PARTS), str(names))
    assets = []
    for index, part in enumerate(names):
        maps = {}
        for channel in CHANNELS:
            path = source / "textures" / f"dragonn_{part}_{channel}.1001.png"
            maps[channel] = import_texture(path, f"T_Dragon_{part}_{channel}", channel)
        assets.extend(maps.values())
        material = make_material(part, maps)
        assets.append(material)
        mesh.set_material(index, material)
    # The ground occlusion map is a separate source texture, outside the dragon's UV layout.
    # 바닥 오클루전 맵은 드래곤의 UV와 별개인 원본 텍스처다.
    assets.append(import_texture(source / "textures/internal_ground_ao_texture.jpeg", "T_Dragon_GroundAO", "AO"))
    for asset in assets + [mesh]:
        require(LIBRARY.save_loaded_asset(asset, only_if_is_dirty=False), asset.get_path_name())
    unreal.log("DRAGON_RESTORED " + mesh.get_path_name())


if __name__ == "__main__":
    restore(Path.home() / "Downloads/Realistic Dragon Textures")
