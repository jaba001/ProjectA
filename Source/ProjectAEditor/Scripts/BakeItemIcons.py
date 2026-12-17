import csv
from pathlib import Path

import unreal


ROOT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = ROOT / "Saved" / "ArmoryIcons" / "Tiles"
DESTINATION = "/Game/User_JeHoon/UI/Shared/ItemIcons"
ARGS = unreal.SystemLibrary.get_command_line().split()
OVERWRITE = "-ItemIconOverwrite" in ARGS
ASSETS = unreal.EditorAssetLibrary


def import_icons():
    with (ROOT / "DataCatalogs" / "ITEM_DESIGN_DRAFT.csv").open(encoding="utf-8-sig", newline="") as catalog:
        ids = [row[0] for row in list(csv.reader(catalog))[1:] if row]
    if not ids or len(ids) != len(set(ids)):
        raise ValueError("장비 ID 목록을 확인하세요.")
    jobs = []
    missing = []
    for item_id in ids:
        name = f"T_Item_{item_id}"
        package = f"{DESTINATION}/{name}"
        source = SOURCE / f"{name}.png"
        # Keep designer revisions unless the caller explicitly requests a reimport.
        # 재임포트를 명시한 경우에만 편집한 에셋을 덮어씁니다.
        if ASSETS.does_asset_exist(package) and not OVERWRITE:
            continue
        if not source.is_file():
            missing.append(item_id)
            continue
        job = unreal.AssetImportTask()
        job.set_editor_property("automated", True)
        job.set_editor_property("filename", str(source))
        job.set_editor_property("destination_path", DESTINATION)
        job.set_editor_property("replace_existing", OVERWRITE)
        job.set_editor_property("save", False)
        jobs.append((job, package))
    if missing and "-ItemIconPartial" not in ARGS:
        raise RuntimeError(f"그림 누락 {len(missing)}건 {missing[:10]}")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for start in range(0, len(jobs), 32):
        batch = jobs[start:start + 32]
        tools.import_asset_tasks([job for job, _ in batch])
        for job, package in batch:
            textures = job.get_objects()
            if len(textures) != 1 or not isinstance(textures[0], unreal.Texture2D) or textures[0].get_path_name().split(".")[0] != package:
                raise RuntimeError(f"아이콘 경로 또는 자료형 오류 {package}")
            texture = textures[0]
            texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            texture.set_editor_property("never_stream", True)
            texture.set_editor_property("srgb", True)
            if not ASSETS.save_loaded_asset(texture, False):
                raise RuntimeError(f"아이콘 저장 실패 {package}")
    unreal.log(f"ItemIconBake total={len(ids)} imported={len(jobs)} missing={len(missing)}")


import_icons()
