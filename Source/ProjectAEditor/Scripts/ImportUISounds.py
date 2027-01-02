import re
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from SoundWaveTools import check_asset, check_wave, import_wave, save, source_duration


ROOT = "/Game/User_JeHoon/UI/Shared"
CATALOG = f"{ROOT}/DA_UISounds"
SOUNDS = f"{ROOT}/Sounds"
NAMES = "Hover Press Select ToggleOn ToggleOff Open Close Page Confirm Error Drag Drop Equip Buy Sell Refresh Notice Reward Battle Victory Defeat".split()
EVENTS = {f"S_UI_{name}": getattr(unreal.ProjectUISound, re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper()) for name in NAMES}
ASSETS = unreal.EditorAssetLibrary


def verify(catalog, durations):
    sounds = catalog.get_editor_property("sounds")
    if len(sounds) != len(EVENTS):
        raise RuntimeError(f"UI 음원 수를 확인하세요. {len(sounds)}/{len(EVENTS)}")
    for name, event in EVENTS.items():
        check_wave(sounds.get(event), SOUNDS, name, durations.get(name))
    unreal.log(f"UI 음원 {len(sounds)}개 참조 및 재생 속성 확인 완료")


def main():
    _, switches, options = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    overwrite = "OverwriteUISounds" in switches
    verify_only = "VerifyUISounds" in switches
    catalog = check_asset(unreal.load_asset(CATALOG), CATALOG, unreal.ProjectUISoundSet) if ASSETS.does_asset_exist(CATALOG) else None
    if (catalog and not overwrite
            and not verify_only):
        unreal.log("기존 UI 음원 설정을 유지합니다. 다시 임포트하려면 -OverwriteUISounds를 지정하세요.")
        return
    source = options.get("UISoundDir")
    directory = Path(source) if source else None
    if (not directory and not verify_only
            or directory and (not directory.is_absolute() or not directory.is_dir())):
        raise ValueError("-UISoundDir에 WAV 폴더의 절대 경로를 지정하세요.")
    if verify_only:
        if not catalog:
            raise RuntimeError(f"UI 음원 설정이 없습니다. {CATALOG}")
        verify(catalog, {name: source_duration(directory / f"{name}.wav") for name in EVENTS} if directory else {})
        return
    # Check every input and destination before the first write to preserve unsaved edits.
    # 저장하지 않은 편집 내용을 보호하기 위해 쓰기 전에 모든 원본과 대상 경로를 검사합니다.
    dirty = {package.get_name() for package in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    conflicts = dirty.intersection({CATALOG, *(f"{SOUNDS}/{name}" for name in EVENTS)})
    if conflicts:
        raise RuntimeError(f"저장하지 않은 변경이 있습니다. {sorted(conflicts)}")
    sounds = {}
    durations = {}
    for name, event in EVENTS.items():
        package = f"{SOUNDS}/{name}"
        if ASSETS.does_asset_exist(package):
            sound = check_asset(unreal.load_asset(package), package, unreal.SoundWave)
            if not overwrite:
                check_wave(sound, SOUNDS, name)
                sounds[event] = sound
                continue
        durations[name] = source_duration(directory / f"{name}.wav")

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, duration in durations.items():
        sounds[EVENTS[name]] = import_wave(tools, SOUNDS, directory, name, duration, overwrite)
    if not catalog:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ProjectUISoundSet)
        catalog = check_asset(tools.create_asset("DA_UISounds", ROOT, None, factory), CATALOG, unreal.ProjectUISoundSet)
    catalog.set_editor_property("sounds", sounds)
    verify(catalog, durations)
    save(catalog)
    unreal.log(f"UI 음원 {len(durations)}개 임포트 및 설정 저장 완료")


main()
