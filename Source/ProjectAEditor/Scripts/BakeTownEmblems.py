import sys
from pathlib import Path

import unreal
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from TownArchitecture import PALETTE
from TownEmblems import engrave
from TownCraft import pigments


UI = "/Game/User_JeHoon/UI/Gameplay"
ATLAS = "T_TownEmblems"
TILE = 128
COLUMNS = 8
ASSETS = unreal.EditorAssetLibrary


# Draw the same front-facing polygons as the engraved plaza seals, with supersampled edges.
# 광장의 양각 문장과 같은 정면 도안을 고해상도로 그린 뒤 테두리를 부드럽게 축소합니다.
class Seal:
    def __init__(self, key):
        canvas = Image.new("RGBA", (TILE * 4, TILE * 4))
        self.draw = ImageDraw.Draw(canvas)
        engrave(key, self)
        self.image = canvas.resize((TILE, TILE), Image.Resampling.LANCZOS)

    def face(self, points, mat):
        self.draw.polygon([((128 + x) * 2, (128 + y) * 2) for y, x, _ in points], fill="#" + PALETTE[mat][0])


def bake():
    blueprint = unreal.load_asset(UI + "/WBP_RunEncounterWidget")
    defaults = unreal.get_default_object(blueprint.generated_class())
    switches = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())[1]
    replace = "ReplaceTownEmblems" in switches
    saved_regions = defaults.get_editor_property("town_emblem_regions")
    assigned = defaults.get_editor_property("town_emblem_atlas") or saved_regions
    existing = assigned or ASSETS.does_asset_exist(UI + "/" + ATLAS)
    if existing and not replace:
        unreal.log("기존 마을 문장을 유지합니다.")
        return

    pigments()
    folder = "/Game/User_JeHoon/Town/Themes"
    paths = sorted(path for path in ASSETS.list_assets(folder, recursive=False) if path.startswith(folder + "/DA_TownTheme_"))
    themes = [unreal.load_asset(path) for path in paths]
    if not themes:
        raise RuntimeError("마을 테마를 찾지 못했습니다.")
    # Keep the original tile order and append new tags before normalizing UVs to the expanded sheet.
    # 기존 칸 순서 뒤에 새 태그를 추가하고 늘어난 아틀라스 크기에 맞춰 UV를 계산한다.
    order = {tag.export_text(): (box.min.y, box.min.x) for tag, box in saved_regions.items()}
    themes.sort(key=lambda theme: order.get(theme.get_editor_property("town_tag").export_text(), (1, 1)))
    rows = (len(themes) + COLUMNS - 1) // COLUMNS
    sheet = Image.new("RGBA", (COLUMNS * TILE, rows * TILE))
    regions = {}
    for index, theme in enumerate(themes):
        key = theme.get_name().removeprefix("DA_TownTheme_")
        tag = theme.get_editor_property("town_tag")
        if tag in regions:
            raise RuntimeError("마을 태그 중복 " + key)
        row, col = divmod(index, COLUMNS)
        sheet.paste(Seal(key).image, (col * TILE, row * TILE))
        box = unreal.Box2D()
        box.import_text(f"(Min=(X={col / COLUMNS},Y={row / rows}),Max=(X={(col + 1) / COLUMNS},Y={(row + 1) / rows}),bIsValid=True)")
        regions[tag] = box

    png = Path(unreal.Paths.project_saved_dir()).resolve() / "TownEmblems" / (ATLAS + ".png")
    png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(png)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(png))
    task.set_editor_property("destination_path", UI)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", replace)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = task.get_objects()
    if len(imported) != 1 or not isinstance(imported[0], unreal.Texture2D):
        raise RuntimeError("마을 문장 텍스처 임포트 실패")
    texture = imported[0]
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("never_stream", True)
    blueprint.modify()
    defaults.set_editor_property("town_emblem_atlas", texture)
    defaults.set_editor_property("town_emblem_regions", regions)
    if not ASSETS.save_loaded_asset(texture) or not ASSETS.save_loaded_asset(blueprint):
        raise RuntimeError("마을 문장 저장 실패")
    unreal.log(f"마을 문장 {len(regions)}종 연결 완료")


bake()
