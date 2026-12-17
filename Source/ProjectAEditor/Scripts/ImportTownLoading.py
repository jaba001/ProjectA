from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_content_dir()).resolve()
FOLDER = "User_JeHoon/UI/Loading/Towns"
DEST = "/Game/" + FOLDER
THEMES = "/Game/User_JeHoon/Town/Themes/DA_TownTheme_"
ASSETS = unreal.EditorAssetLibrary


def import_art(png):
    package = DEST + "/" + png.stem
    if ASSETS.does_asset_exist(package):
        existing = unreal.load_asset(package)
        if not isinstance(existing, unreal.Texture2D):
            raise RuntimeError("Expected a texture at " + package)
        return existing
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(png))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", png.stem)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(package)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError("Could not import " + str(png))
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    texture.set_editor_property("srgb", True)
    if not ASSETS.save_loaded_asset(texture):
        raise RuntimeError("Could not save " + package)
    return texture


def main():
    sources = sorted((ROOT / FOLDER).glob("T_Loading_*.png"))
    if not sources:
        raise RuntimeError("No town illustrations found")
    for png in sources:
        key = png.stem.removeprefix("T_Loading_")
        theme = unreal.load_asset(THEMES + key)
        if not isinstance(theme, unreal.TownThemeDataAsset):
            raise RuntimeError("Missing theme for " + key)
        # Preserve authored assignments on later runs.
        # 다시 실행해도 에디터에서 지정한 그림을 유지합니다.
        if theme.get_editor_property("loading_illustration"):
            continue
        texture = import_art(png)
        theme.set_editor_property("loading_illustration", texture)
        if not ASSETS.save_loaded_asset(theme):
            raise RuntimeError("Cannot save theme " + key)
        unreal.log("Town loading illustration linked: " + key)
    unreal.log("Town loading illustrations processed: " + str(len(sources)))


main()
