import unreal


# Create missing layouts by default and keep edited Widget Blueprints intact.
# 기본 실행은 누락된 배치만 생성하고 편집한 위젯 블루프린트를 보존합니다.
switches = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())[1]
overwrite = "TownChoicesOverwrite" in switches
dry_run = "DryRun" in switches

if not unreal.TownChoiceBakeLibrary.bake_town_choices(overwrite, dry_run):
    raise RuntimeError("다음 마을 선택 위젯 생성에 실패했습니다.")

if not dry_run:
    for name in ("WBP_TownChoiceCard", "WBP_TownChoiceThumbnail", "WBP_TownChoiceWidget"):
        path = f"/Game/User_JeHoon/UI/Gameplay/{name}"
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            raise RuntimeError(f"다음 마을 선택 위젯을 확인할 수 없습니다. {path}")
        unreal.log(f"마을 선택 위젯 확인 완료  {path}")
