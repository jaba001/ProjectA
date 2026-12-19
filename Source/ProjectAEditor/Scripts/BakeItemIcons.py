import csv
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import UiTextureBake as bake

ROOT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = ROOT / "Saved" / "ArmoryIcons" / "Tiles"
DESTINATION = "/Game/User_JeHoon/UI/Shared/ItemIcons"
SWITCHES = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())[1]
OVERWRITE = "ItemIconOverwrite" in SWITCHES


def import_icons():
    with (ROOT / "DataCatalogs" / "ITEM_DESIGN_DRAFT.csv").open(encoding="utf-8-sig", newline="") as catalog:
        ids = [row[0] for row in list(csv.reader(catalog))[1:] if row]
    bake.validate_ids(ids)
    dirty = bake.dirty_packages()
    jobs = []
    missing = []
    for item_id in ids:
        name = f"T_Item_{item_id}"
        package = f"{DESTINATION}/{name}"
        source = SOURCE / f"{name}.png"
        # Keep designer revisions unless the caller explicitly requests a reimport.
        # 재임포트를 명시한 경우에만 편집한 에셋을 덮어씁니다.
        if not bake.needs_import(package, OVERWRITE, dirty):
            continue
        if not source.is_file():
            missing.append(item_id)
            continue
        jobs.append((source, package))
    if missing and "ItemIconPartial" not in SWITCHES:
        raise RuntimeError(f"그림 누락 {len(missing)}건 {missing[:10]}")
    if "DryRun" in SWITCHES:
        unreal.log(f"ItemIconBake 미리보기 전체 {len(ids)}건 임포트 예정 {len(jobs)}건 그림 누락 {len(missing)}건")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for start in range(0, len(jobs), 32):
        batch = [(bake.make_task(source, package, OVERWRITE), package) for source, package in jobs[start:start + 32]]
        tools.import_asset_tasks([job for job, _ in batch])
        for job, package in batch:
            bake.save_import(job, package, force_srgb=True)
    unreal.log(f"ItemIconBake total={len(ids)} imported={len(jobs)} missing={len(missing)}")


import_icons()
