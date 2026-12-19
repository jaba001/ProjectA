import re

import unreal


def validate_ids(ids):
    if (not ids or any(not re.fullmatch(r"[A-Za-z0-9_]+", key) for key in ids)
            or len({key.casefold() for key in ids}) != len(ids)):
        raise ValueError("텍스처를 만들 ID가 비어 있거나 올바르지 않거나 중복되었습니다.")


def dirty_packages():
    return {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}


def check_texture(texture, package):
    expected = package + "." + package.rsplit("/", 1)[1]
    if not isinstance(texture, unreal.Texture2D) or texture.get_path_name() != expected:
        raise RuntimeError(f"경로 또는 자료형이 다른 텍스처를 보존합니다. {package}")


def needs_import(package, overwrite, dirty):
    if package in dirty:
        if overwrite:
            raise RuntimeError(f"저장되지 않은 텍스처를 보존합니다. {package}")
        return False
    if not unreal.EditorAssetLibrary.does_asset_exist(package):
        return True
    if not overwrite:
        return False
    check_texture(unreal.load_asset(package), package)
    return True


def make_task(png, package, overwrite):
    directory, name = package.rsplit("/", 1)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(png))
    task.set_editor_property("destination_path", directory)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", overwrite)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    return task


def save_import(task, package, force_srgb=False):
    # Use the result of this import. A failed job can leave a previous texture at the same path.
    # 실패한 작업의 경로에 이전 텍스처가 남아 있을 수 있어 이번 임포트 결과만 사용합니다.
    objects = task.get_objects()
    if len(objects) != 1:
        raise RuntimeError(f"텍스처 임포트 결과를 확인하세요. {package}")
    texture = objects[0]
    check_texture(texture, package)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    if force_srgb:
        texture.set_editor_property("srgb", True)
    if not unreal.EditorAssetLibrary.save_loaded_asset(texture, False):
        raise RuntimeError(f"텍스처 저장 실패 {package}")
